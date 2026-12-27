# SPDX-License-Identifier: GPL-3.0-or-later
"""Copies part numbers (MPN) and LCSC numbers from hardware/parts-list.xlsx into the schematic symbols and the board's footprints.

Changes only these two fields, and an empty cell changes nothing; passives need the owner's "yes" in the yellow column. Running it twice changes nothing.
Run with KiCad closed: .venv/bin/python tools/part_fields.py  (about 1 s), then tools/check.py hw
"""
import pathlib
import re
import sys
import uuid

import openpyxl

ROOT = pathlib.Path(__file__).resolve().parent.parent
PROJECT = ROOT / "hardware" / "Spidola_V1"
BOOK = ROOT / "hardware" / "parts-list.xlsx"
# Row of the Power and Signal sheets: its references. Rows with an open choice are left out until the owner has picked.
ROWS = {"P1": "J1", "P2": "F1", "P3": "Q1", "P4": "D1", "P6": "U1", "P7": "L1", "P8": "U14", "P9": "L2", "P10": "D9", "P11": "U2", "P12": "U3",
        "S1": "U4", "S2": "Y1", "S4": "U6", "S5": "U7", "S6": "J2", "S7": "U5", "S8": "J3", "S9": "SW1, SW2", "S10": "U13", "S11": "U8-U12", "S13": "K1", "S15": "D4-D6",
        "S16": "J6, J7", "S17": "J8", "S19": "J9", "S20": "SW3-SW5", "S22": "SW6, SW7", "S23": "SW8, SW9", "S25": "J4, J5"}


def expand(refs):
    """Turns "C1, C3-C5" into C1, C3, C4, C5."""
    for part in refs.split(", "):
        kind, first, last = re.fullmatch(r"([A-Z]+)(\d+)(?:-[A-Z]+(\d+))?", part).groups()
        yield from (f"{kind}{n}" for n in range(int(first), int(last or first) + 1))


def parts():
    """Reads {reference: {"MPN": ..., "LCSC": ...}} from the parts list."""
    book, found = openpyxl.load_workbook(BOOK, read_only=True), {}
    for sheet in book:
        for r in sheet.iter_rows(min_row=6, values_only=True):
            passive = sheet.title == "Passives"
            refs = (r[1] if str(r[12]).startswith("yes") else None) if passive else ROWS.get(r[0])
            for ref in expand(refs) if refs else ():
                found[ref] = {"MPN": r[3].split(" (")[0], "LCSC": r[10]}  # "FC68148 (DC10A)": without the note
    return found


def fill(block, fields):
    """Sets both fields in one symbol or footprint; a missing MPN becomes a copy of the LCSC field."""
    lcsc = re.search(r'\n\t\t\(property "LCSC" .*?\n\t\t\)', block, re.S)[0]
    if '(property "MPN"' not in block:
        copy = re.sub(r'\(uuid "[^"]*"\)', lambda _: f'(uuid "{uuid.uuid4()}")', lcsc.replace('"LCSC"', '"MPN"', 1))
        block = block.replace(lcsc, lcsc + copy)
    for name, value in fields.items():
        if value:  # an empty cell never erases a number
            block = re.sub(rf'(\(property "{name}" )"[^"]*"', lambda m: f'{m[1]}"{value}"', block)
    return block


def main():
    """Fills the fields in every page and in the board."""
    if list(PROJECT.glob("~*.lck")):
        sys.exit("KiCad has the project open: close it first")
    wanted, done = parts(), set()

    def edit(m):
        ref = re.search(r'\(property "Reference" "([^"]*)"', m[0])
        if not ref or ref[1] not in wanted:
            return m[0]
        done.add(ref[1])
        return fill(m[0], wanted[ref[1]])

    for path in [*PROJECT.glob("*.kicad_sch"), *PROJECT.glob("*.kicad_pcb")]:
        old = path.read_text(encoding="utf-8")
        new = re.sub(r'\n\t\((?:symbol\n|footprint ").*?\n\t\)(?=\n)', edit, old, flags=re.S)
        if new != old:
            path.write_text(new, encoding="utf-8")
            print("changed", path.name)
    print(f"{len(done)} of {len(wanted)} parts filled", *sorted(set(wanted) - done))


if __name__ == "__main__":
    main()
