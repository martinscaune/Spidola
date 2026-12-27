# SPDX-License-Identifier: GPL-3.0-or-later
"""Matches every resistor, capacitor, ferrite and D2 of the schematic to a JLCPCB part, checks it live and writes the Passives sheet.

Rewrites that sheet of hardware/parts-list.xlsx (the owner's yellow column is kept) and exits with 1 if a part does not
match its value, its package or the minimum stock; the workbook is then left alone.
Run: .venv/bin/python tools/passives.py  (about 50 s: JLCPCB refuses faster requests; needs kicad-cli and the network)
"""
import copy
import csv
import datetime
import json
import os
import pathlib
import re
import subprocess
import sys
import time
import urllib.request

import openpyxl

ROOT = pathlib.Path(__file__).resolve().parent.parent
SCH = ROOT / "hardware" / "Spidola_V1" / "Spidola_V1.kicad_sch"
BOOK = ROOT / "hardware" / "parts-list.xlsx"
BOM = ROOT / "build" / "check" / "bom.csv"  # inside the repo, so that KiCad on the host can write it
KICAD = os.environ.get("KICAD_CLI", "flatpak-spawn --host kicad-cli" if pathlib.Path("/.flatpak-info").exists() else "kicad-cli").split()
API = "https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList/v2"
PAUSE_S = 0.7     # s between requests; four at once gave "429 Too Many Requests"
MIN_STOCK = 1000  # pieces: well above the 210 of the commonest part (10 kΩ) for five boards
CP = "CP_Elec"    # electrolytics share values with ceramics, so their key starts with this
# LCSC number: (text the listing must contain, package, values in the schematic, note)
PARTS = {
    "C72480": ("100uF", "D8xL10.2", [CP + "100u 35V"], "50 V: same can as 35 V, more in stock."),
    "C72499": ("220uF", "D10xL10.2", [CP + "220u 35V"], "50 V: same can as 35 V, more in stock."),
    "C72485": ("10uF", "D4xL5.4", [CP + "10u 16V", CP + "10u 25V"], "35 V, one part for the 16 V and 25 V positions, same can."),
    "C72511": ("4.7uF", "D4xL5.4", [CP + "4.7u 16V"], "35 V, same can as 16 V."),
    "C14663": ("100nF", "0603", ["100n 50V X7R", "100n", "100n 50V"], "50 V X7R at every 100 nF position except C46 and C52."),
    "C13585": ("10uF", "1206", ["10u 50V X7R", "10u 50V"], "50 V X5R instead of X7R at C3: no extended type. TI allows both for the LMR51430."),
    "C15850": ("10uF", "0805", ["10u 25V X7R", "10u"], "25 V X5R instead of X7R at C6 and C7: no extended type. TI allows both for the LMR51430."),
    "C282682": ("330nF", "0603", ["330n 50V X7R"], "50 V needed: the input can reach 29.2 V while D1 clamps."),
    "C15849": ("1uF", "0603", ["1u 25V X7R", "1u"], "50 V X5R instead of 25 V X7R at C9 and C10: no extended type. TI allows both for the TPS7A20."),
    "C1779": ("4.7uF", "0805", ["4.7u"], "25 V X5R."),
    "C377773": ("2.2uF", "0805", ["2.2u"], "50 V X5R. VCAP needs a ceramic with ESR < 100 mΩ (DS12110)."),
    "C38523": ("12pF", "0603", ["12p C0G"], ""),
    "C170182": ("100nF", "1206", ["100n C0G"], "C0G in the guitar path: its value does not change with the signal voltage."),
    "C14858": ("100pF", "0603", ["100p C0G"], ""),
    "C1664": ("330pF", "0603", ["330p C0G"], ""),
    "C12891": ("22uF", "1206", ["22u 25V"], "X5R."),
    "C57112": ("10nF", "0603", ["10n"], ""),
    "C25803": ("100kΩ", "0603", ["100k", "100k 1%"], ""),
    "C137768": ("22.1kΩ", "0603", ["22.1k 1%"], ""),
    "C21189": ("0Ω", "0603", ["0R"], ""),
    "C25804": ("10kΩ", "0603", ["10k"], ""),
    "C23345": ("22Ω", "0603", ["22R"], ""),
    "C23186": ("5.1kΩ", "0603", ["5.1k"], ""),
    "C25819": ("47kΩ", "0603", ["47k"], ""),
    "C7250": ("10MΩ", "0603", ["10M"], ""),
    "C482620": ("1.1MΩ", "0603", ["1.1M"], ""),
    "C21190": ("1kΩ", "0603", ["1k", "1k 1%"], ""),
    "C4184": ("20kΩ", "0603", ["20k"], ""),
    "C23185": ("49.9Ω", "0603", ["49.9R"], ""),
    "C95204": ("10kΩ", "0603", ["10k 0.1%"], "Thin film, 25 ppm/°C: common-mode rejection of the output stages."),
    "C22775": ("100Ω", "0603", ["100R"], ""),
    "C31850": ("22kΩ", "0603", ["22k"], ""),
    "C103800": ("71.5kΩ", "0603", ["71.5k 1%"], ""),
    "C23182": ("47Ω", "0603", ["47R"], ""),
    "C23162": ("4.7kΩ", "0603", ["4.7k 1%"], ""),
    "C23179": ("470Ω", "0603", ["470R"], ""),
    "C22962": ("220Ω", "0603", ["220R"], ""),
    "C23178": ("470kΩ", "0603", ["470k"], ""),
    "C5713325": ("4.53Ω", "1206", ["4.53R 1%"], "0.25 W; dissipates 0.12 W at 160 mA."),
    "C21519": ("600Ω@100MHz", "0805", ["600R@100MHz"], "2 A, 0.1 Ω. The basic part C1017 is rated 500 mA, below the ≥ 1 A of row P14."),
    "C19077410": ("12V", "SOD-123", ["BZT52C12"], "350 mW. Gate clamp of Q1."),
}
HEAD = [("#", 5), ("Reference", 34), ("Value in the schematic", 18), ("Part number", 24), ("Manufacturer", 24), ("Package", 34), ("Qty", 6),
        ("Unit price, USD", 12), ("Line total, USD", 11), ("JLCPCB type", 12), ("LCSC #", 12), ("Listing", 40), ("Confirmed (owner)", 16), ("Stock", 14), ("Notes", 60)]


def listing(code):
    """Returns JLCPCB's current entry for an LCSC number."""
    body = json.dumps({"keyword": code, "currentPage": 1, "pageSize": 5}).encode()
    req = urllib.request.Request(API, body, {"Content-Type": "application/json", "User-Agent": "Mozilla/5.0"})
    found = json.load(urllib.request.urlopen(req, timeout=40))["data"]["componentPageInfo"]["list"] or []
    time.sleep(PAUSE_S)
    return next(p for p in found if p["componentCode"] == code)


def bom():
    """Exports the schematic's parts, grouped by value, and keeps the passives, ferrites and D2 without an exact part yet."""
    BOM.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([*KICAD, "sch", "export", "bom", "--fields", "Reference,Value,Footprint,${QUANTITY},${DNP}", "--group-by", "Value,Footprint,${DNP}",
                    "-o", str(BOM), str(SCH)], check=True, stdout=subprocess.DEVNULL)
    with open(BOM, encoding="utf-8") as f:
        return [r for r in csv.DictReader(f) if re.match(r"(C|R|FB)\d|D2$", r["Reference"]) and r["Reference"] != "R1"]  # R1: parts chosen 2026-12-27


def main():
    """Checks every line against its live listing, then writes the sheet."""
    by_value = {v: code for code, part in PARTS.items() for v in part[2]}
    rows, live, bad = bom(), {code: listing(code) for code in PARTS}, 0
    for r in rows:
        r["code"] = code = by_value[(CP if CP in r["Footprint"] else "") + r["Value"]]
        p, (text, package, _, _) = live[code], PARTS[code]
        size = re.search(r"_(0603|0805|1206)_", r["Footprint"])
        if text not in p["describe"].split() or package not in p["componentSpecificationEn"] or (size and size[1] != package) or p["stockCount"] < MIN_STOCK:
            bad += 1
            print("MISMATCH", r["Reference"], r["Value"], r["Footprint"], code, p["describe"], p["componentSpecificationEn"], p["stockCount"])
    fitted = [r for r in rows if not r["DNP"]]
    extended = {r["code"] for r in fitted if live[r["code"]]["componentLibraryType"] != "base" and not live[r["code"]]["preferredComponentFlag"]}
    cost = sum(int(r["QUANTITY"]) * live[r["code"]]["componentPrices"][0]["productPrice"] for r in fitted)
    print(f"{len(rows)} lines, {len(PARTS)} parts, {sum(int(r['QUANTITY']) for r in fitted)} fitted pieces, ${cost:.2f} per board, {len(extended)} extended types, {bad} mismatches")
    if bad:
        sys.exit(1)

    book = openpyxl.load_workbook(BOOK)
    like = book["Power"]  # the sheet whose look is copied
    confirmed = {}
    if "Passives" in book.sheetnames:
        confirmed = {r[1].value: r[12].value for r in book["Passives"].iter_rows(min_row=6)}
        del book["Passives"]
    w = book.create_sheet("Passives")

    def put(cell, value, model):
        w[cell] = value
        for a in ("font", "fill", "border", "alignment", "number_format"):
            setattr(w[cell], a, copy.copy(getattr(like[model], a)))

    put("A1", "Spīdola parts list: passives, ferrites and D2", "A1")
    put("A2", f"Prices (smallest quantity) and stock: JLCPCB, read {datetime.date.today()}. Each extended type adds a loading fee per order. Written by tools/passives.py.", "A2")
    put("A3", "Yellow column: for the owner to confirm; kept when the sheet is rewritten. Quantity 0 = not fitted.", "A3")
    for col, (title, width) in zip("ABCDEFGHIJKLMNO", HEAD):
        put(f"{col}5", title, "A5")
        w.column_dimensions[col].width = width
    for n, r in enumerate(rows, 1):
        p, i, refs = live[r["code"]], n + 5, r["Reference"].replace(",", ", ")
        kind = "basic" if p["componentLibraryType"] == "base" else "preferred" if p["preferredComponentFlag"] else "extended"
        values = [n, refs, r["Value"], p["componentModelEn"], p["componentBrandEn"], r["Footprint"], 0 if r["DNP"] else int(r["QUANTITY"]),
                  p["componentPrices"][0]["productPrice"], f"=G{i}*H{i}", kind, r["code"], f"https://www.lcsc.com/product-detail/{r['code']}.html",
                  confirmed.get(refs), p["stockCount"], PARTS[r["code"]][3]]
        for col, v in zip("ABCDEFGHIJKLMNO", values):
            put(f"{col}{i}", v, "M6" if col == "M" else "I6" if col == "I" else "C6")
        w[f"H{i}"].number_format, w[f"I{i}"].number_format = "0.0000", "0.000"
    last = len(rows) + 5
    put(f"H{last + 1}", "Total", "C6")
    put(f"I{last + 1}", f"=SUM(I6:I{last})", "I6")
    w.freeze_panes, w.auto_filter.ref = "D6", f"A5:O{last}"
    book.save(BOOK)


if __name__ == "__main__":
    main()
