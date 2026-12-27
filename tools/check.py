# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the whole project and prints a short result, so nobody has to read build, ERC or DRC logs.

fw: configures and builds firmware/ in build/check/ and runs its tests; hw: KiCad ERC and DRC with schematic parity.
Run: .venv/bin/python tools/check.py [fw] [hw] [--full]  (no part = both; --full also builds the plugins and the lab)
Runtime: hw about 3 s; fw about 7 s from an empty build/check/ (20 cores), 2 s after that.
"""
import collections
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "check"  # inside the repo, so that KiCad on the host can write its reports here
PROJECT = ROOT / "hardware" / "Spidola_V1" / "Spidola_V1"
KNOWN = {  # (check, type): accepted number of errors
    ("ERC", "pin_to_pin"): 1,      # KiCad's STM32H743 symbol: both VCAP pins are power outputs (docs/issues.md)
    ("DRC", "hole_clearance"): 4,  # KiCad's USB4105 footprint (docs/issues.md)
}
ALLOW_UNROUTED = True  # until the layout is routed
LOG_LINES = 30         # lines of a failed build or test log that are shown
SHOWN = 3              # unexpected errors printed per type, so that the output stays short
ERROR_LINES = 10       # lines printed per unexpected error


def run(cmd):
    """Runs a command and returns its exit code and combined output."""
    p = subprocess.run([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    return p.returncode, p.stdout


def fw(full=False):
    """Configures, builds and tests the firmware; returns True if all of it passed."""
    start, on = time.time(), "ON" if full else "OFF"
    deps = [f"-DFETCHCONTENT_SOURCE_DIR_{d.name[:-4].upper()}={d}" for d in (ROOT / "build" / "_deps").glob("*-src")]
    steps = [("configure", ["cmake", "-S", ROOT / "firmware", "-B", OUT, "-G", "Ninja",
                            f"-DSPIDOLA_PLUGIN={on}", f"-DSPIDOLA_LAB={on}", *deps]),
             ("build", ["cmake", "--build", OUT]),
             ("tests", ["ctest", "--test-dir", OUT, "--output-on-failure"])]
    for name, cmd in steps:
        code, log = run(cmd)
        if code:
            break
    tests = re.findall(r"^ *\d+/\d+ Test +#.*$", log, re.M) if name == "tests" else []
    passed = sum(" Passed " in t for t in tests)
    ok = not code and bool(tests)
    result = f"{passed} tests passed, {len(tests) - passed} failed" if tests else f"{name} failed"
    print(f"fw: {result} ({time.time() - start:.0f} s)")
    if not ok:  # without the progress and status lines
        print("\n".join([line for line in log.splitlines() if line and not re.match(r"\[\d+/\d+\]|-- ", line)][-LOG_LINES:]))
    return ok


def kicad(args, source):
    """Runs one KiCad check and returns its JSON report, or None after printing why there is none."""
    cli = os.environ.get("KICAD_CLI") or shutil.which("kicad-cli")
    report = OUT / f"{source.suffix[1:]}.json"
    report.unlink(missing_ok=True)
    cmd = [cli] if cli else ["flatpak-spawn", "--host", "kicad-cli"]
    code, log = run([*cmd, *args, "--severity-all", "--format", "json", "-o", report, source])
    if code or not report.exists():
        print(f"{source.name}: KiCad failed (exit {code})", *log.strip().splitlines()[-ERROR_LINES:], sep="\n")
        return None
    return json.loads(report.read_text(encoding="utf-8"))


def judge(check, violations, extra=""):
    """Prints one check's errors against the known ones; returns True if there are no new errors."""
    errors = collections.defaultdict(list)
    for v in violations:
        if v["severity"] == "error":
            errors[v["type"]].append(v)
    bad = {t: v for t, v in errors.items() if len(v) > KNOWN.get((check, t), 0)}
    known = sum(len(v) for t, v in errors.items() if t not in bad)
    new = sum(map(len, bad.values()))
    print(f"{check}: {known} known errors, {new} unexpected{extra}")
    for kind, found in bad.items():
        print(f"  {len(found)} x {kind}, {KNOWN.get((check, kind), 0)} accepted")
        for v in found[:SHOWN]:
            lines = [f"  - {v['type']}: {v['description']}", *("      " + i["description"] for i in v["items"])]
            print("\n".join(lines[:ERROR_LINES]))
    return not bad


def hw(project=PROJECT):
    """Runs ERC and DRC on a KiCad project (path without suffix); returns True if nothing unexpected is found."""
    OUT.mkdir(parents=True, exist_ok=True)
    erc = kicad(["sch", "erc"], project.with_suffix(".kicad_sch"))
    drc = kicad(["pcb", "drc", "--schematic-parity"], project.with_suffix(".kicad_pcb"))
    ok, warnings = erc is not None and drc is not None, []
    if erc:
        found = [v for sheet in erc["sheets"] for v in sheet["violations"]]
        ok &= judge("ERC", found)
        warnings += found
    if drc:
        parity, unrouted = drc["schematic_parity"], len(drc["unconnected_items"])
        ok &= judge("DRC", drc["violations"], f", {len(parity)} parity, {unrouted} unrouted")
        ok &= not parity and (ALLOW_UNROUTED or not unrouted)
        for v in parity[:SHOWN]:
            print(f"  - parity {v['type']}: {v['description']}")
        warnings += drc["violations"]
    counts = collections.Counter(v["type"] for v in warnings if v["severity"] == "warning")
    if counts:
        print("warnings:", ", ".join(f"{n} {kind}" for kind, n in counts.most_common()))
    return ok


def main():
    """Runs the chosen parts and ends with OK or FAILED."""
    args = sys.argv[1:]
    if set(args) - {"fw", "hw", "--full"}:
        sys.exit(__doc__)
    parts = [p for p in ("fw", "hw") if p in args] or ["fw", "hw"]
    failed = [p for p in parts if not (fw("--full" in args) if p == "fw" else hw())]
    print(f"FAILED: {', '.join(failed)}" if failed else "OK")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
