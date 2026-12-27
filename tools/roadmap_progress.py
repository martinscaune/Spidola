# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the progress bars at the top of docs/roadmap.md from the open tasks there and the finished ones in docs/roadmap-done.md.

A task is a line `- [x] …` or `- [ ] …`; an area tag right after the box (`fw`, `hw`, `mech`, `open`) puts it in
that area's bar, and every task counts in the overall bar. Each task counts the same, so the bars are a rough
gauge, not a schedule. The bar runs to v1; the stretch after it waits for the v2 task list.
Run: .venv/bin/python tools/roadmap_progress.py  (rewrites the block between the progress markers)
"""
import pathlib
import re

ROADMAP = pathlib.Path(__file__).resolve().parent.parent / "docs" / "roadmap.md"
DONE = ROADMAP.with_name("roadmap-done.md")  # finished tasks, moved out to keep the roadmap short
AREAS = [("Overall", None), ("Software", "fw"), ("Hardware", "hw"), ("Enclosure", "mech"), ("Open source", "open")]
V1_W, V2_W = 30, 10  # characters: the stretch to v1, then the stretch to v2
LABEL_W = 13         # characters: the area names
START, END = "<!-- progress -->", "<!-- /progress -->"
TASK = re.compile(r"^- \[([ x])\]((?: `[^`]+`)*)")  # the box, then the inline tags right after it
EIGHTHS = " ▏▎▍▌▋▊▉"


def bar(frac, width):
    """A bar of `width` characters filled to `frac`, in eighths of a character."""
    full, part = divmod(round(frac * width * 8), 8)
    return "█" * full + (EIGHTHS[part] if part else "") + "░" * (width - full - (1 if part else 0))


def main():
    """Counts done and open tasks per area and replaces the progress block."""
    text = ROADMAP.read_text(encoding="utf-8")
    counts = {tag: [0, 0] for _, tag in AREAS}
    for line in (text + "\n" + DONE.read_text(encoding="utf-8")).splitlines():
        m = TASK.match(line)
        if not m:
            continue
        tags = re.findall(r"`([^`]+)`", m.group(2))
        for _, tag in AREAS:
            if tag is None or tag in tags:
                counts[tag][0] += m.group(1) == "x"
                counts[tag][1] += 1
    rows = [" " * (LABEL_W + V1_W - 1) + "v1" + " " * (V2_W - 1) + "v2"]
    for name, tag in AREAS:
        done, total = counts[tag]
        frac = done / total if total else 0.0
        rows.append(f"{name:<{LABEL_W}}{bar(frac, V1_W)}┃{bar(0.0, V2_W)}┃ {round(100 * frac):3d} % of v1 ({done}/{total} tasks)")
    block = "\n".join([START, "```text", *rows, "```",
                       "*Counted from the tasks below and in [roadmap-done.md](roadmap-done.md) by `tools/roadmap_progress.py`; each task counts the same. "
                       "The v2 stretch fills once its tasks are listed ([versions.md](versions.md)).*", END])
    head, rest = text.split(START, 1)
    ROADMAP.write_text(head + block + rest.split(END, 1)[1], encoding="utf-8")
    print("\n".join(rows))


if __name__ == "__main__":
    main()
