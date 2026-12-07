"""JLCPCB order pack for the intercom board. Never writes the board: it works on a temporary copy.

    python tools/jlc_pack.py                 BOM, placement, hand-fit list, LCSC order, printed parts, full unit list, cost report
    python tools/jlc_pack.py --gerbers       also gerbers + drill files, zipped
    python tools/jlc_pack.py --refresh       look the LCSC numbers up again (type, price)
    python tools/jlc_pack.py --qty 5,45      order sizes for the cost report

Output goes to jlc-order/. Assembly is top side only; everything else is listed for hand fitting.
"""
import argparse, collections, csv, glob, json, os, re, shutil, subprocess, sys, tempfile, time, urllib.request, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "ESP32S3_Audio_Cam_POE"
OUT = os.path.join(ROOT, "jlc-order")
CACHE = os.path.join(ROOT, "tools", "jlc_parts_cache.json")
OVER = json.load(open(os.path.join(ROOT, "tools", "jlc_overrides.json"), encoding="utf-8"))
# Fees: check the live quote before ordering, JLCPCB changes them.
EXT_FEE = 3.0          # per different extended part, per order
SETUP = {"economic": 8.0, "standard": 25.0}
STENCIL = 1.5
NYLON_G = 0.275        # USD per gram, MJF PA12 (JLC3DP notice of August 2025)
NYLON_DENS = 1.01      # g per cm3
ASA_DENS = 1.07        # g per cm3, printed solid (FDM parts with infill weigh less)


def kicad_cli():
    c = sorted(glob.glob(r"C:\Program Files\KiCad\*\bin\kicad-cli.exe"), key=lambda p: float(p.split(os.sep)[3]))
    return c[-1] if c else (shutil.which("kicad-cli") or sys.exit("kicad-cli not found"))


def footprints(text):
    out = []
    for f in re.split(r"\n\t\(footprint ", text)[1:]:
        f = re.split(r"\n\t\((?:gr_|segment|via|zone|embedded)", f)[0]
        g = lambda k: (re.search(r'\(property "%s" "([^"]*)"' % re.escape(k), f) or [None, ""])[1].strip()
        a = re.search(r"\n\t\t\(attr ([^)]*)\)", f)
        out.append(dict(ref=g("Reference"), val=g("Value"), lcsc=g("LCSC"), fp=re.match(r'"([^"]*)"', f).group(1).split(":")[-1],
                        side="bottom" if re.search(r'\(layer "([^"]*)"\)', f).group(1) == "B.Cu" else "top",
                        attr=a.group(1) if a else "", off=float(g("JLCPCB Rotation Offset") or 0),
                        tht=len(re.findall(r'\(pad "[^"]*" thru_hole', f))))
    return out


def lookup(nums, refresh):
    cache = json.load(open(CACHE, encoding="utf-8")) if os.path.exists(CACHE) else {}
    for n in sorted(nums):
        if n in cache and not refresh:
            continue
        for u in ("https://jlcsearch.tscircuit.com/components/list.json?search=" + n, "https://jlcsearch.tscircuit.com/api/search?limit=3&q=" + n):
            try:
                d = json.load(urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "bom-check"}), timeout=25))
                c = [x for x in d.get("components", []) if "C%s" % x["lcsc"] == n]
                if c:
                    cache.setdefault(n, {}).update({k: v for k, v in c[0].items() if v is not None})
            except Exception as e:
                print("lookup failed", n, e)
            time.sleep(0.15)
    json.dump(cache, open(CACHE, "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    return cache


def unit(price, q):
    if isinstance(price, (int, float)):
        return float(price)
    best = None
    for t in str(price or "").split(","):
        if ":" in t:
            lo = int(t.split(":")[0].split("-")[0])
            if best is None or q >= lo:
                best = float(t.split(":")[1])
    return best or 0.0


def kind(v):
    return "basic" if v.get("is_basic") else "preferred" if v.get("is_preferred") else "extended"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--gerbers", action="store_true")
    ap.add_argument("--refresh", action="store_true")
    ap.add_argument("--qty", default="5,45")
    a = ap.parse_args()
    qtys = [int(x) for x in a.qty.split(",")]
    os.makedirs(OUT, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="jlcpack_")
    for ext in ("kicad_pcb", "kicad_pro", "kicad_dru"):
        if os.path.exists(os.path.join(ROOT, NAME + "." + ext)):
            shutil.copy(os.path.join(ROOT, NAME + "." + ext), tmp)
    pcb = os.path.join(tmp, NAME + ".kicad_pcb")
    cli = kicad_cli()
    fps = footprints(open(pcb, encoding="utf-8").read())
    for f in fps:
        f["lcsc"] = f["lcsc"] or OVER["lcsc"].get(f["ref"], "")
        if f["ref"] in OVER.get("swap", {}):   # fitted with another part than the board names (same footprint)
            f["lcsc"], f["val"] = OVER["swap"][f["ref"]]["lcsc"], OVER["swap"][f["ref"]]["val"]
    # parts JLCPCB must not place although the board has them on top: {"ref": true to still buy from LCSC, false to skip}
    skip = OVER.get("not_placed", {})
    for f in fps:
        if f["ref"] in OVER.get("turn", {}):   # turn seen wrong in JLCPCB's placement preview: replaces the board's own offset
            f["off"] = float(OVER["turn"][f["ref"]])
    force = set(OVER.get("force_place", []))   # placed by JLCPCB although the footprint says "exclude from BOM"
    placed = [f for f in fps if ("exclude_from_bom" not in f["attr"] or f["ref"] in force) and "board_only" not in f["attr"] and f["side"] == "top" and f["ref"] not in skip]
    hand = [f for f in fps if f not in placed and f["lcsc"] and "dnp" not in f["attr"] and skip.get(f["ref"], True)]
    info = lookup({f["lcsc"] for f in fps if f["lcsc"]} | {x["lcsc"] for x in OVER["hand_fit_extra"]}, a.refresh)

    # BOM
    grp = collections.defaultdict(list)
    for f in placed:
        grp[(f["lcsc"], f["val"], f["fp"])].append(f["ref"])
    with open(os.path.join(OUT, "BOM_jlc.csv"), "w", newline="", encoding="utf-8-sig") as fh:
        w = csv.writer(fh)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC"])
        for (l, v, fp), refs in sorted(grp.items(), key=lambda kv: kv[1][0]):
            w.writerow([v, ",".join(sorted(refs)), fp, l])
    missing = sorted(f["ref"] for f in placed if not f["lcsc"])

    # placement
    pos = os.path.join(tmp, "pos.csv")
    subprocess.run([cli, "pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "front", "--exclude-dnp", "-o", pos, pcb], check=True, capture_output=True)
    off = {f["ref"]: f["off"] for f in placed}
    n = 0
    with open(os.path.join(OUT, "CPL_jlc.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in csv.DictReader(open(pos, encoding="utf-8")):
            if r["Ref"] in off:
                w.writerow([r["Ref"], "%.4fmm" % float(r["PosX"]), "%.4fmm" % float(r["PosY"]), "Top", "%g" % ((float(r["Rot"]) + off[r["Ref"]]) % 360)])
                n += 1
    # parts whose turn JLC's preview must confirm: polarised, or more than two pins
    risk = sorted(f["ref"] for f in placed if re.match(r"(U|Q|D|T|Y|X|J|FPC|CARD|CN|DISP|ANT|PB|BOOT)\d", f["ref"]))

    # hand-fit list
    hrows = [(f["ref"] + " " + f["val"], f["side"] + " side", f["lcsc"], 1) for f in hand]
    hrows += [(x["item"], "in the case", x["lcsc"], x["qty"]) for x in OVER["hand_fit_extra"]]
    with open(os.path.join(OUT, "hand_fit_lcsc.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["Item", "Where", "LCSC", "Qty per unit", "Unit price USD", "Part name"])
        for it, wh, l, q in hrows:
            w.writerow([it, wh, l, q, "%.4f" % unit(info.get(l, {}).get("price"), q * qtys[0]), info.get(l, {}).get("mfr", "")])
    with open(os.path.join(OUT, "printed_parts.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["Part", "File", "Qty per unit", "Volume cm3 each", "Material", "For"])
        for p in OVER["printed"]:
            w.writerow([p["part"], p["file"], p["qty"], p["cm3"], p.get("material") or ("clear acrylic 2 mm" if p["file"].startswith("lid.") else "ASA"), p.get("for", "all")])

    # LCSC order: what JLCPCB does not place and LCSC sells (upload to LCSC's BOM tool and pick the two columns)
    lc = collections.OrderedDict()
    for it, wh, l, q in hrows:
        lc.setdefault(l, [it, 0]); lc[l][1] += q
    with open(os.path.join(OUT, "lcsc_order.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["LCSC Part Number", "Part", "Qty per unit"] + ["Qty for %d units" % q for q in qtys] + ["Unit price USD"])
        for l, (it, q) in lc.items():
            w.writerow([l, it, q] + [q * n_ for n_ in qtys] + ["%.4f" % unit(info.get(l, {}).get("price"), q * qtys[0])])

    # everything one finished unit needs, in one list
    with open(os.path.join(OUT, "unit_bom.csv"), "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["Group", "Item", "Qty per unit", "Buy from", "Part number or file", "For", "Note"])
        w.writerow(["Board", "Intercom board R0.1, top side assembled (%d parts placed)" % len(placed), 1, "JLCPCB", "GERBER_jlc.zip + BOM_jlc.csv + CPL_jlc.csv", "all", "4 layers, 100 x 100 mm"])
        for it, wh, l, q in hrows:
            w.writerow(["Hand-fit", it, q, "LCSC", l, "all", "solder or plug in by hand: " + wh])
        for x in OVER.get("other", []):
            w.writerow([x["group"], x["item"], x["qty"], x.get("from", ""), x.get("pn", ""), x.get("for", "all"), x.get("note", "")])
        for p in OVER["printed"]:
            w.writerow(["Printed or cut", p["part"], p["qty"], "3D print / laser cut", "enclosure/out_clam*/" + p["file"], p.get("for", "all"),
                        "%s, %.2f cm3" % (p.get("material") or ("clear acrylic 2 mm" if p["file"].startswith("lid.") else "ASA"), p["cm3"])])

    if a.gerbers:
        gd = os.path.join(tmp, "gerber")
        os.makedirs(gd)
        # only the layers the board house needs (no courtyard, comment or drawing layers)
        subprocess.run([cli, "pcb", "export", "gerbers", "--no-protel-ext", "--layers", "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts", "-o", gd + os.sep, pcb], check=True, capture_output=True)
        subprocess.run([cli, "pcb", "export", "drill", "--format", "excellon", "--excellon-separate-th", "-o", gd + os.sep, pcb], check=True, capture_output=True)
        with zipfile.ZipFile(os.path.join(OUT, "GERBER_jlc.zip"), "w", zipfile.ZIP_DEFLATED) as z:
            for p in sorted(glob.glob(os.path.join(gd, "*"))):
                z.write(p, os.path.basename(p))

    # cost report
    uniq = collections.Counter(f["lcsc"] for f in placed if f["lcsc"])
    kinds = collections.Counter(kind(info.get(l, {})) for l in uniq)
    L = ["# JLCPCB order report", "",
         "Made by `tools/jlc_pack.py`. Prices are list prices from a public parts index; stock is not checked. Confirm in JLCPCB's quote.", "",
         "- Parts placed by JLCPCB (top side): **%d**, %d different part numbers: %d basic, %d preferred, %d extended." % (len(placed), len(uniq), kinds["basic"], kinds["preferred"], kinds["extended"]),
         "- Placed parts with no LCSC number: %s" % (", ".join(missing) or "none"),
         "- Fitted by hand: %d items (see `hand_fit_lcsc.csv`)." % len(hrows), "",
         "| Order size | Placed parts, each | Extended fees, each | Setup + stencil, each | Hand-fit parts, each | Electronics, each (no bare board, no shipping) |",
         "|---|---|---|---|---|---|"]
    for q in qtys:
        parts = sum(unit(info.get(l, {}).get("price"), k * q) * k for l, k in uniq.items())
        hp = sum(unit(info.get(l, {}).get("price"), k * q) * k for _, _, l, k in hrows)
        fee = kinds["extended"] * EXT_FEE / q
        su = (SETUP["economic"] + STENCIL) / q
        L.append("| %d | $%.2f | $%.2f | $%.2f | $%.2f | **$%.2f** |" % (q, parts, fee, su, hp, parts + fee + su + hp))
    vol = sum(p["cm3"] * p["qty"] for p in OVER["printed"] if p.get("for", "all") in ("all", "room"))
    L += ["", "## Extended parts (each adds a one-time fee per order, about $%.0f)" % EXT_FEE, "", "| LCSC | Part | Qty | Used at |", "|---|---|---|---|"]
    for l, k in sorted(uniq.items(), key=lambda kv: -unit(info.get(kv[0], {}).get("price"), 5) * kv[1]):
        if kind(info.get(l, {})) == "extended":
            L.append("| %s | %s | %d | %s |" % (l, info.get(l, {}).get("mfr", "?"), k, " ".join(sorted(f["ref"] for f in placed if f["lcsc"] == l))[:60]))
    L += ["", "## Printed parts", "",
          "**Material: ASA** (FDM), chosen because it does not yellow or turn brittle with age as ABS does. JLC3DP lists ASA in black and white, "
          "250 x 250 x 250 mm largest part, +/-0.3 mm; the clear lockdown lid is laser-cut acrylic, not printed. Prototypes: PETG.", "",
          "Total %.0f cm3 per room unit (at most %.0f g in ASA, printed solid); the two case halves are most of it. "
          "**ASA price (JLC3DP live quote, 28 Nov 2026, black, no finish, 35 of each):** front $34.01, back $21.96, so $55.97 per unit for the two halves ($1,958.95 for 35, no quantity discount), plus $127.92 UPS Express Saver DDP for 11.95 kg; about $60 per unit delivered. Whether the 40%% US duty that JLC3DP pre-charges on plastic prints is inside that figure was not shown on the quote page: check at checkout. A US print service or the school's own enclosed printer is likely cheaper (see Docs/case_and_cost_notes.md)." % (vol, vol * ASA_DENS), "",
          "**JLC3DP live quotes, 7 Dec 2026, one of each part, 3-day build, before shipping and tax** (room case: all eight part files uploaded; "
          "desk case: back, both covers and the QUIET cap uploaded, nylon figures for the desk case worked out from the same price per cm3): "
          "9600 resin (SLA, white) $15.95 per room unit, $13.31 office, $12.97 mobile; SLS nylon 3201PA-F (grey-black) $44.73 room, about $38 office, about $37 mobile; "
          "MJF nylon PA12 (dyed black) $63.85 room. Shipping for one room set (0.48 kg): $13.70, 8 to 10 business days. "
          "JLC3DP marks the cover and the inner plate 'thin walls detected' (it wants walls over 1.2 mm); its FDM plastics refuse the small parts (smallest part 30 x 30 x 10 mm), "
          "so buttons, clips and paddle need resin or nylon there. Resin is cheap but brittle: the cover's snap tongues, hooks and screw pilots are safer in nylon or FDM.", "",
          "**ASA (FDM, black, no finish), same day, one of each:** room back $21.98, room cover $35.44 ($57.42 for the two halves); desk back $16.01, office cover $23.38 ($39.39). "
          "ASA is refused for the button caps and the inner plate (smallest part 30 x 30 x 10 mm), so those go in SLS nylon (+$9.97 room, +$11.02 office) or resin (+$3.46 room, +$3.78 office): "
          "ASA room unit $67.39 with nylon small parts or $60.88 with resin ones; ASA office unit $50.41 or $43.17. White ASA was not priced.", "",
          "## Check these turns in JLCPCB's placement preview", "", " ".join(risk), ""]
    open(os.path.join(OUT, "cost_report.md"), "w", encoding="utf-8").write("\n".join(L))
    shutil.rmtree(tmp, ignore_errors=True)
    print("\n".join(L[:13]))
    print("placement rows", n, "| wrote", OUT)


if __name__ == "__main__":
    main()
