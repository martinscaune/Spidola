# SPDX-License-Identifier: GPL-3.0-or-later
"""Fits the modelled amp and cabinet (firmware/core/tube_amp.h) to a Neural Amp Modeler capture.

Plays test signals (a quiet sweep, then guitar-like phrases from -36 to 0 dBFS) through the capture with spidola-sim,
fits the model's filters and two soft stages to the result, and prints the C++ voicings to paste into tube_amp.h.
With --check it instead plays the same signals through the built C++ model and compares the three.

Writes tools/data/processed/amp_fit_<model>.csv and docs/figures/amp/<model>_*.png. Runtime: 2–15 minutes, depending on how soon the fit settles.

    .venv/bin/python tools/fit_amp.py MODEL.nam --sim build/sim/spidola-sim [--check]
"""
import argparse
import csv
import pathlib
import subprocess
import sys
import tempfile
import time

import matplotlib
import numpy as np
from scipy import optimize, signal

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

FS = 48000                          # Hz: the pedal's rate
LEAD_S = 0.5                        # s: silence first, while the neural model fills its history
LEVELS_DB = [-36, -24, -18, -12, -6, 0]  # dBFS: phrase peaks, from a soft pick to a hot pedal into the amp
PHRASE_S = 2.5                      # s: each phrase
SWEEP_DB = -40                      # dBFS: quiet enough that the amp stays linear
FFT_SIZES = [2048, 256]             # samples: the loss compares spectra at these two resolutions (pitch and attack)
FLOOR_DB = -90                      # dB: quieter spectrum bins count as this, so noise does not steer the fit
RESP_HZ = (40, 7000)                # Hz: the small-signal response is matched here; above it the capture's own noise shows
RESP_POINTS = 120                   # log-spaced frequencies in that range
RESP_FFT = 1 << 18                  # samples: longer than the sweep (4 s = 192000), so its whole range is measured
ROOT = pathlib.Path(__file__).resolve().parent.parent
OKABE = ["#0072B2", "#D55E00", "#009E73", "#CC79A7", "#56B4E9", "#E69F00", "#000000"]


def pluck(f, n, rng, decay=0.996):
    """A Karplus-Strong string at f Hz, n samples, vectorised per period."""
    p = int(FS / f)
    y = np.zeros(n)
    y[:p] = rng.uniform(-1, 1, p)
    y[:p] -= y[:p].mean()
    for k in range(p, n, p):
        seg = y[k - p:k]
        nxt = 0.5 * (seg + np.roll(seg, -1)) * decay
        y[k:k + p] = nxt[:len(y[k:k + p])]
    return y


def phrase(rng):
    """A few chords and single notes with uneven picking, PHRASE_S long, peak 1."""
    n = int(PHRASE_S * FS)
    out = np.zeros(n)
    t = 0
    while t < n - FS // 4:
        if rng.random() < 0.4:  # a chord: five strings strummed
            root = 82.41 * 2 ** (rng.integers(0, 12) / 12)
            for i, r in enumerate([1, 1.5, 2, 2.52, 3]):
                s = t + i * int(rng.integers(150, 500))
                if s < n:
                    out[s:] += 0.25 * rng.uniform(0.6, 1) * pluck(root * r, n - s, rng)
        else:  # a single note, higher up the neck
            f = 196 * 2 ** (rng.integers(0, 24) / 12)
            out[t:] += rng.uniform(0.4, 1) * pluck(f, n - t, rng, 0.998)
        t += int(rng.integers(FS // 6, FS // 2))
    return out / np.abs(out).max()


def test_signal(seed):
    """Lead silence, the quiet sweep, then one phrase per level; returns the signal and each section's start/end."""
    rng = np.random.default_rng(seed)
    gap = np.zeros(int(0.3 * FS))
    t = np.arange(int(4 * FS)) / FS
    sweep = 10 ** (SWEEP_DB / 20) * signal.chirp(t, 30, t[-1], 16000, method="logarithmic")
    parts, spans, pos = [np.zeros(int(LEAD_S * FS))], [], int(LEAD_S * FS)
    for name, x in [("sweep", sweep)] + [(f"{lv} dBFS", 10 ** (lv / 20) * phrase(rng)) for lv in LEVELS_DB]:
        parts += [x, gap]
        spans.append((name, pos, pos + len(x)))
        pos += len(x) + len(gap)
    return np.concatenate(parts), spans


def write_wav(path, x):
    """Mono 32-bit float WAV."""
    data = np.asarray(x, "<f4").tobytes()
    hdr = b"RIFF" + (36 + len(data)).to_bytes(4, "little") + b"WAVEfmt " + (16).to_bytes(4, "little")
    hdr += (3).to_bytes(2, "little") + (1).to_bytes(2, "little") + FS.to_bytes(4, "little") + (FS * 4).to_bytes(4, "little")
    hdr += (4).to_bytes(2, "little") + (32).to_bytes(2, "little") + b"data" + len(data).to_bytes(4, "little")
    pathlib.Path(path).write_bytes(hdr + data)


def read_wav(path):
    """The first channel of a 16-bit or float WAV."""
    b = pathlib.Path(path).read_bytes()
    i, fmt, ch = 12, 1, 1
    while i < len(b):
        cid, sz = b[i:i + 4], int.from_bytes(b[i + 4:i + 8], "little")
        if cid == b"fmt ":
            fmt, ch = int.from_bytes(b[i + 8:i + 10], "little"), int.from_bytes(b[i + 10:i + 12], "little")
        if cid == b"data":
            d = b[i + 8:i + 8 + sz]
            break
        i += 8 + sz + (sz & 1)
    x = np.frombuffer(d, "<f4") if fmt == 3 else np.frombuffer(d, "<i2") / 32768.0
    return x.reshape(-1, ch)[:, 0].astype(float)


def run_sim(sim, args, x, tmp):
    """Plays x through spidola-sim with these options; returns the output and the reported CPU line."""
    src, dst = tmp / "in.wav", tmp / "out.wav"
    write_wav(src, x)
    r = subprocess.run([sim, *args, str(src), str(dst)], capture_output=True, text=True, check=True)
    return read_wav(dst)[:len(x)], r.stdout.strip().splitlines()[-1]


# --- The model, exactly as tube_amp.h computes it (RBJ biquads, transposed direct form II) --------------------------

def peak(hz, q, db):
    a, w = 10 ** (db / 40), 2 * np.pi * hz / FS
    al = np.sin(w) / (2 * q)
    return np.array([1 + al * a, -2 * np.cos(w), 1 - al * a]), np.array([1 + al / a, -2 * np.cos(w), 1 - al / a])


def lowpass(hz, q):
    w = 2 * np.pi * hz / FS
    c, al = np.cos(w), np.sin(w) / (2 * q)
    return np.array([(1 - c) / 2, 1 - c, (1 - c) / 2]), np.array([1 + al, -2 * c, 1 - al])


def highpass(hz, q):
    w = 2 * np.pi * hz / FS
    c, al = np.cos(w), np.sin(w) / (2 * q)
    return np.array([(1 + c) / 2, -(1 + c), (1 + c) / 2]), np.array([1 + al, -2 * c, 1 - al])


def stage(x, d, b):
    t = np.tanh(d * b)
    return (np.tanh(d * (x + b)) - t) / (d * (1 - t * t))


# Parameter vector: name, start, lower, upper. Frequencies, Q and drives are fitted as log2 values.
SPEC = [("hp_hz", 40, 10, 200)]
SPEC += [(f"pre{k}_{p}", v, lo, hi) for k, f0 in enumerate([700, 3000]) for p, v, lo, hi in
         [("hz", f0, 100, 10000), ("q", 0.7, 0.2, 4), ("db", 0, -15, 15)]]
SPEC += [("d1", 1.0, 0.05, 60), ("b1", 0.1, -1, 1)]
SPEC += [(f"mid{k}_{p}", v, lo, hi) for k, f0 in enumerate([400, 1500]) for p, v, lo, hi in
         [("hz", f0, 80, 8000), ("q", 0.7, 0.2, 4), ("db", 0, -15, 15)]]
SPEC += [("d2", 1.0, 0.05, 60), ("b2", 0.0, -1, 1), ("amp_out_db", 0, -40, 40)]
SPEC += [("cab_hp_hz", 90, 30, 300), ("cab_hp_q", 1.0, 0.3, 4)]
SPEC += [(f"cab{k}_{p}", v, lo, hi) for k, f0 in enumerate([150, 600, 2000, 4500]) for p, v, lo, hi in
         [("hz", f0, 60, 12000), ("q", 1.0, 0.2, 6), ("db", 0, -20, 20)]]
SPEC += [("cab_lp_hz", 5000, 1500, 16000), ("cab_lp_q", 0.7, 0.3, 3), ("cab_out_db", 0, -40, 40)]
NAMES = [s[0] for s in SPEC]
LOGS = {n for n in NAMES if n.endswith(("_hz", "_q")) or n in ("hp_hz", "d1", "d2")}


def to_vec(p):
    return np.array([np.log2(p[n]) if n in LOGS else p[n] for n in NAMES])


def to_par(v):
    return {n: (2 ** x if n in LOGS else x) for n, x in zip(NAMES, v)}


def bounds():
    f = lambda n, x: np.log2(x) if n in LOGS else x
    return np.array([f(n, lo) for n, _, lo, _ in SPEC]), np.array([f(n, hi) for n, _, _, hi in SPEC])


def model(p, x, amp_input_db=0.0):
    """The amp then the cabinet, sample for sample as in C++ (float64 here)."""
    y = x * 10 ** (amp_input_db / 20)
    y = signal.lfilter(*highpass(p["hp_hz"], 0.7071), y)
    for k in range(2):
        y = signal.lfilter(*peak(p[f"pre{k}_hz"], p[f"pre{k}_q"], p[f"pre{k}_db"]), y)
    y = stage(y, p["d1"], p["b1"])
    for k in range(2):
        y = signal.lfilter(*peak(p[f"mid{k}_hz"], p[f"mid{k}_q"], p[f"mid{k}_db"]), y)
    y = stage(y, p["d2"], p["b2"]) * 10 ** (p["amp_out_db"] / 20)
    y = signal.lfilter(*highpass(p["cab_hp_hz"], p["cab_hp_q"]), y)
    for k in range(4):
        y = signal.lfilter(*peak(p[f"cab{k}_hz"], p[f"cab{k}_q"], p[f"cab{k}_db"]), y)
    lp = lowpass(p["cab_lp_hz"], p["cab_lp_q"])
    return signal.lfilter(*lp, signal.lfilter(*lp, y)) * 10 ** (p["cab_out_db"] / 20)


def lin_response(p, f):
    """The model's small-signal response (both stages at gain 1), dB, at frequencies f."""
    w = 2 * np.pi * f / FS
    h = signal.freqz(*highpass(p["hp_hz"], 0.7071), worN=w)[1]
    for ba in [peak(p[f"pre{k}_hz"], p[f"pre{k}_q"], p[f"pre{k}_db"]) for k in range(2)] + \
              [peak(p[f"mid{k}_hz"], p[f"mid{k}_q"], p[f"mid{k}_db"]) for k in range(2)] + \
              [highpass(p["cab_hp_hz"], p["cab_hp_q"])] + \
              [peak(p[f"cab{k}_hz"], p[f"cab{k}_q"], p[f"cab{k}_db"]) for k in range(4)] + [lowpass(p["cab_lp_hz"], p["cab_lp_q"])] * 2:
        h = h * signal.freqz(*ba, worN=w)[1]
    return 20 * np.log10(np.abs(h) + 1e-12) + p["amp_out_db"] + p["cab_out_db"]


def band_power(y, x, fc, n=RESP_FFT):
    """Measured power gain |Y/X|^2 of the sweep section, each the mean over 1/6 octave around a frequency in fc."""
    fy = np.fft.rfftfreq(n, 1 / FS)
    h2 = np.abs(np.fft.rfft(y, n)) ** 2 / (np.abs(np.fft.rfft(x, n)) ** 2 + 1e-20)
    c = np.concatenate([[0.0], np.cumsum(h2)])
    lo = np.searchsorted(fy, fc * 2 ** (-1 / 12))
    hi = np.maximum(np.searchsorted(fy, fc * 2 ** (1 / 12), side="right"), lo + 1)
    return (c[np.minimum(hi, len(h2))] - c[lo]) / (np.minimum(hi, len(h2)) - lo)


def grid_response(y, x, f):
    """Measured response from the sweep section at frequencies f, dB, each the power average over 1/6 octave."""
    return 10 * np.log10(band_power(y, x, f))


def logspec(x, n):
    """Log-magnitude STFT frames, dB, floored at FLOOR_DB."""
    _, _, z = signal.stft(x, nperseg=n, noverlap=n // 2, window="hann", boundary=None, padded=False)
    return 20 * np.log10(np.abs(z) + 10 ** (FLOOR_DB / 20))


def esr(ref, y):
    """Error-to-signal ratio, dB: lower is closer (-20 dB: 1 % of the energy differs)."""
    return 10 * np.log10(np.sum((ref - y) ** 2) / np.sum(ref ** 2))


def spec_dist(ref, y):
    """Mean absolute difference of the log spectra, dB, over both resolutions."""
    return float(np.mean([np.mean(np.abs(logspec(ref, n) - logspec(y, n))) for n in FFT_SIZES]))


def fit(x, target, mask, sweep):
    """First the filters alone on the quiet sweep's response, then everything on that response plus the log spectra
    (both resolutions) of the sounding parts; each part weighs as its mean squared error in dB."""
    _, a, b = sweep
    f = np.geomspace(*RESP_HZ, RESP_POINTS)
    resp = grid_response(target[a:b], x[a:b], f)
    tspec = [logspec(target[mask], n) for n in FFT_SIZES]
    weight = [1 / np.sqrt(s.size) for s in tspec]
    lin = lambda v: (lin_response(to_par(v), f) - resp) / np.sqrt(len(f))

    def residual(v):
        y = model(to_par(v), x)[mask]
        return np.concatenate([lin(v)] + [((logspec(y, n) - t) * w).ravel() for n, t, w in zip(FFT_SIZES, tspec, weight)])

    lo, hi = bounds()
    v0 = np.clip(to_vec({n: s for n, s, _, _ in SPEC}), lo + 1e-6, hi - 1e-6)
    start = time.time()
    filt = np.array([n not in ("d1", "b1", "d2", "b2") for n in NAMES])  # the response sees only the filters

    def lin_filters(u):
        v = v0.copy()
        v[filt] = u
        return lin(v)

    v0[filt] = optimize.least_squares(lin_filters, v0[filt], bounds=(lo[filt], hi[filt]), diff_step=1e-3).x
    print(f"filters on the sweep: {np.sqrt(np.mean((lin(v0) * np.sqrt(len(f))) ** 2)):.2f} dB RMS after {time.time() - start:.0f} s")
    r = optimize.least_squares(residual, v0, bounds=(lo, hi), diff_step=1e-3, max_nfev=200, verbose=0)
    print(f"fit: {r.nfev} evaluations in {time.time() - start:.0f} s, response {np.sqrt(np.mean((lin(r.x) * np.sqrt(len(f))) ** 2)):.2f} dB RMS")
    return to_par(r.x)


def cpp(p, stem):
    """The two voicings as C++ initialisers for tube_amp.h."""
    f = lambda v: f"{v:.6g}f" if "." in f"{v:.6g}" or "e" in f"{v:.6g}" else f"{v:.6g}.0f"
    band = lambda k: "{" + ", ".join(f(p[f"{k}_{x}"]) for x in ("hz", "q", "db")) + "}"
    amp = (f'{{"Steel Clean", {f(p["hp_hz"])}, {{{band("pre0")}, {band("pre1")}}}, {f(p["d1"])}, {f(p["b1"])}, '
           f'{{{band("mid0")}, {band("mid1")}}}, {f(p["d2"])}, {f(p["b2"])}, {f(p["amp_out_db"])}}}')
    cab = (f'{{"Steel 1x12", {f(p["cab_hp_hz"])}, {f(p["cab_hp_q"])}, {{{", ".join(band(f"cab{k}") for k in range(4))}}}, '
           f'{f(p["cab_lp_hz"])}, {f(p["cab_lp_q"])}, {f(p["cab_out_db"])}}}')
    return f"// fitted to {stem}\nconstexpr AmpVoicing STEEL_CLEAN = {amp};\nconstexpr CabVoicing STEEL_CAB = {cab};"


def response(p, n=1 << 16):
    """The fitted model's small-signal frequency response (stages at gain 1), dB, at rfft frequencies."""
    imp = np.zeros(n)
    imp[0] = 1
    lin = dict(p, d1=1e-3, d2=1e-3)
    return 20 * np.log10(np.abs(np.fft.rfft(model(lin, imp))) + 1e-12)


def measured(y, x):
    """Measured small-signal response from the sweep section at the rfft frequencies, dB, smoothed over 1/6 octave."""
    return 10 * np.log10(band_power(y, x, np.fft.rfftfreq(RESP_FFT, 1 / FS)) + 1e-24)


def figures(stem, x, spans, nam, fitted, cpp_out):
    """Frequency response, loudness per input level, and the spectrum of one loud phrase: capture vs model."""
    plt.style.use(ROOT / "tools" / "paper.mplstyle")
    out = ROOT / "docs" / "figures" / "amp"
    out.mkdir(parents=True, exist_ok=True)
    name, a, b = spans[0]
    f = np.fft.rfftfreq(RESP_FFT, 1 / FS)
    sel = (f >= 30) & (f <= 16000)
    fig, ax = plt.subplots()
    ax.semilogx(f[sel], measured(nam[a:b], x[a:b])[sel], color=OKABE[0], label="Neural capture")
    ax.semilogx(f[sel], measured(fitted[a:b], x[a:b])[sel], color=OKABE[1], ls="--", label="Modelled amp + cabinet")
    if cpp_out is not None:
        ax.semilogx(f[sel], measured(cpp_out[a:b], x[a:b])[sel], color=OKABE[2], ls=":", label="C++ model")
    ax.set(xlabel="Frequency, Hz", ylabel="Gain, dB", title=f"Small-signal response at {SWEEP_DB} dBFS", xlim=(30, 16000))
    ax.legend(loc="lower center")
    fig.savefig(out / f"{stem}_response.png")
    plt.close(fig)

    lv = [s for s in spans if s[0] != "sweep"]
    rms = lambda y: 20 * np.log10(np.sqrt(np.mean(y ** 2)) + 1e-12)
    fig, ax = plt.subplots(2, 1, figsize=(8, 7))
    ins = [rms(x[a:b]) for _, a, b in lv]
    ax[0].plot(ins, [rms(nam[a:b]) for _, a, b in lv], "o-", color=OKABE[0], label="Neural capture")
    ax[0].plot(ins, [rms(fitted[a:b]) for _, a, b in lv], "s--", color=OKABE[1], label="Modelled amp + cabinet")
    if cpp_out is not None:
        ax[0].plot(ins, [rms(cpp_out[a:b]) for _, a, b in lv], "^:", color=OKABE[2], label="C++ model")
    ax[0].set(xlabel="Input level (RMS), dBFS", ylabel="Output level (RMS), dBFS", title="Loudness per input level")
    ax[0].legend(loc="upper left")
    name, a, b = lv[-1]
    fq, pn = signal.welch(nam[a:b], FS, nperseg=8192)
    _, pf = signal.welch(fitted[a:b], FS, nperseg=8192)
    s2 = (fq >= 30) & (fq <= 16000)
    ax[1].semilogx(fq[s2], 10 * np.log10(pn[s2] + 1e-20), color=OKABE[0], label="Neural capture")
    ax[1].semilogx(fq[s2], 10 * np.log10(pf[s2] + 1e-20), color=OKABE[1], ls="--", label="Modelled amp + cabinet")
    ax[1].set(xlabel="Frequency, Hz", ylabel="Power, dB/Hz", title=f"Spectrum of the phrase at {name}", xlim=(30, 16000))
    ax[1].legend(loc="lower left")
    fig.tight_layout()
    fig.savefig(out / f"{stem}_levels.png")
    plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("model")
    ap.add_argument("--sim", default=str(ROOT / "build" / "sim" / "spidola-sim"))
    ap.add_argument("--check", action="store_true", help="compare the built C++ model with the capture and the fit")
    a = ap.parse_args()
    stem = pathlib.Path(a.model).stem.split(" ")[0].lower() + "_" + pathlib.Path(a.model).stem.split(" ")[1].lower()
    csv_path = ROOT / "tools" / "data" / "processed" / f"amp_fit_{stem}.csv"
    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        x, spans = test_signal(1)
        xv, spans_v = test_signal(2)  # validation: other phrases
        nam, nam_cpu = run_sim(a.sim, ["--amp", a.model], x, tmp)
        nam_v, _ = run_sim(a.sim, ["--amp", a.model], xv, tmp)
        mask = np.zeros(len(x), bool)
        for _, s, e in spans:
            mask[s:e] = True
        if a.check:
            with open(csv_path) as fcsv:
                p = {r["name"]: float(r["value"]) for r in csv.DictReader(fcsv)}
        else:
            p = fit(x, nam, mask, spans[0])
            csv_path.parent.mkdir(parents=True, exist_ok=True)
            with open(csv_path, "w", newline="") as fcsv:
                w = csv.writer(fcsv)
                w.writerow(["name", "value"])
                w.writerows([[n, f"{p[n]:.6g}"] for n in NAMES])
        fitted_v = model(p, xv)
        cpp_v, cpp_cpu = run_sim(a.sim, ["--amp", "modelled", "--cab", "builtin"], xv, tmp) if a.check else (None, "")
        mv = np.zeros(len(xv), bool)
        for _, s, e in spans_v:
            mv[s:e] = True
        print(f"validation (other phrases): fit vs capture ESR {esr(nam_v[mv], fitted_v[mv]):.1f} dB, "
              f"spectrum {spec_dist(nam_v[mv], fitted_v[mv]):.2f} dB")
        print(f"neural capture: {nam_cpu}")
        if a.check:
            print(f"C++ vs capture ESR {esr(nam_v[mv], cpp_v[mv]):.1f} dB, spectrum {spec_dist(nam_v[mv], cpp_v[mv]):.2f} dB; "
                  f"C++ vs fit ESR {esr(fitted_v[mv], cpp_v[mv]):.1f} dB")
            print(f"modelled amp + cabinet: {cpp_cpu}")
        figures(stem, xv, spans_v, nam_v, fitted_v, cpp_v)
        print(cpp(p, pathlib.Path(a.model).name))


if __name__ == "__main__":
    sys.exit(main())
