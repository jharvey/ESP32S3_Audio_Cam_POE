# Board: the two volume buttons from tools/sch_volume_buttons.py, placed and given their nets (not routed:
# the new connections are left for the router, like the other button nets).
#   PB13 VOL+  at (133.8, 60.75)   PB14 VOL-  at (133.8, 69.4)   turned 90 degrees, one above the other in the
#                                  5.5 mm gap right of the LED driver U11, left of the USB protection U3
#   R118 (VOL+), R119 (VOL-) 1k    at (63.6, 63.2) and (63.6, 64.3), left of U22's pins 18 and 19
#   U22 pin 18 = /BTN.VOL_UP, pin 19 = /BTN.VOL_DOWN
#   silkscreen "VOL+" above the upper switch and "VOL-" below the lower one
# To make room (each change is printed when the script runs):
#   * JP8 1.1 mm right, R4 0.65 mm right, R5 0.85 mm right; the three short tracks at JP8 follow it
#     (COM gets 1.1 mm more, MIC.L and Net-(JP8-B) enter their pads from above);
#   * the USB pair's jog up to U3 moves 2.4 mm left: it now climbs between the lower switch's two pad
#     columns (x 132.8 / 133.2, under the switch body) and runs east under the body at y 68.3 / 68.7;
#   * four ground stitching vias of the USB pair move out from under the new pads.
# usage (KiCad's python, from the project folder):
#   kicad-cli sch export netlist --format kicadxml -o net.xml ESP32S3_Audio_Cam_POE.kicad_sch
#   "C:\Program Files\KiCad\10.0\bin\python.exe" tools/pcb_volume_buttons.py ESP32S3_Audio_Cam_POE.kicad_pcb net.xml
import os, sys
import xml.etree.ElementTree as ET
import pcbnew

path, netxml = sys.argv[1], sys.argv[2]
PLACE = {"PB13": (133.8, 60.75, 90), "PB14": (133.8, 69.4, 90), "R118": (63.6, 63.2, 180), "R119": (63.6, 64.3, 180)}
SILK = (("VOL+", 134.3, 59.0, 0.6), ("VOL-", 133.55, 74.9, 0.6))
SHIFT = {"JP8": (1.1, 0.0), "R4": (0.65, 0.0), "R5": (0.85, 0.0)}                # part: (dx, dy)
VIAS = (((131.75, 73.0484), (130.85, 73.0484)),                                  # COM vias: from -> to
        ((134.997827, 68.097827), (135.0, 69.5)),
        ((136.3984, 65.254999), (136.45, 67.6)),
        ((136.451599, 73.134999), (136.9, 73.134999)))
JY = 57.399554   # JP8's pad row
# tracks on Top: (net, start, end) to remove, then (net, points) to add
CUT = (("/USB_D+", (119.6, 73.9), (134.9, 73.9)), ("/USB_D+", (134.9, 73.9), (135.2, 73.6)),
       ("/USB_D+", (135.2, 73.6), (135.2, 69.1)), ("/USB_D+", (135.2, 69.1), (136.0, 68.3)),
       ("/USB_D-", (119.77, 74.3), (135.3, 74.3)), ("/USB_D-", (135.3, 74.3), (135.6, 74.0)),
       ("/USB_D-", (135.6, 74.0), (135.6, 69.27)), ("/USB_D-", (135.6, 69.27), (136.17, 68.7)),
       ("/MIC.L", (137.9, 55.65), (137.9, JY)),
       ("Net-(JP8-B)", (139.55, 55.346786), (139.55, 57.049554)), ("Net-(JP8-B)", (139.55, 57.049554), (139.2, JY)))
ADD = (("/USB_D+", ((119.6, 73.9), (132.5, 73.9), (132.8, 73.6), (132.8, 68.6), (133.1, 68.3), (136.0, 68.3))),
       ("/USB_D-", ((119.77, 74.3), (132.9, 74.3), (133.2, 74.0), (133.2, 69.0), (133.5, 68.7), (136.17, 68.7))),
       ("/MIC.L", ((137.9, 55.65), (139.0, 56.75), (139.0, JY))),
       ("Net-(JP8-B)", ((139.55, 55.346786), (139.55, 56.0), (140.3, 56.75), (140.3, JY))),
       ("COM", ((136.6, JY), (137.7, JY))))
TWIN = {"PB13": "PB5", "PB14": "PB5", "R118": "R112", "R119": "R112"}
RETARGET = {("U22", "18"): "/BTN.VOL_UP", ("U22", "19"): "/BTN.VOL_DOWN"}

b = pcbnew.LoadBoard(path)
mm, M = pcbnew.FromMM, pcbnew.ToMM
here = os.path.dirname(os.path.abspath(path))
LIB = os.path.join(here, "JLCPCB-Kicad-Library", "footprints", "JLCPCB.pretty")
if not os.path.isdir(LIB):   # a copy of the board outside the project folder
    LIB = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "JLCPCB-Kicad-Library", "footprints", "JLCPCB.pretty")
for ref in PLACE:
    assert b.FindFootprintByReference(ref) is None, "already done"

tree = ET.parse(netxml)
want = {(x.get("ref"), x.get("pin")): n.get("name") for n in tree.iter("net") for x in n.iter("node")}
comps = {c.get("ref"): c for c in tree.iter("comp")}
for k, v in RETARGET.items():
    assert want[k] == v, (k, want[k])

def net(name):
    n = b.FindNet(name)
    if not n:
        n = pcbnew.NETINFO_ITEM(b, name)
        b.Add(n)
    return n

def near(p, xy, tol=0.003):
    return abs(M(p.x) - xy[0]) < tol and abs(M(p.y) - xy[1]) < tol

# ---- make room: find everything first, so nothing is changed if the board is not as expected -----------------
cuts = []
for name, a, e in CUT:
    hit = [t for t in b.GetTracks() if t.Type() == pcbnew.PCB_TRACE_T and t.GetLayer() == pcbnew.F_Cu and t.GetNetname() == name
           and ((near(t.GetStart(), a) and near(t.GetEnd(), e)) or (near(t.GetStart(), e) and near(t.GetEnd(), a)))]
    assert len(hit) == 1, ("track not found", name, a, e)
    assert not hit[0].IsLocked(), ("locked", name, a, e)
    cuts.append(hit[0])
vias = []
for a, e in VIAS:
    hit = [t for t in b.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetname() == "COM" and near(t.GetPosition(), a)]
    assert len(hit) == 1 and not hit[0].IsLocked(), ("via", a)
    vias.append((hit[0], e))
width = cuts[0].GetWidth()
for t in cuts:
    print("track removed  %-12s (%.2f, %.2f) - (%.2f, %.2f)" % (t.GetNetname(), M(t.GetStart().x), M(t.GetStart().y), M(t.GetEnd().x), M(t.GetEnd().y)))
    b.Delete(t)
for name, pts in ADD:
    for a, e in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(b)
        t.SetStart(pcbnew.VECTOR2I(mm(a[0]), mm(a[1]))); t.SetEnd(pcbnew.VECTOR2I(mm(e[0]), mm(e[1])))
        t.SetLayer(pcbnew.F_Cu); t.SetWidth(width); t.SetNet(net(name))
        b.Add(t)
        print("track added    %-12s (%.2f, %.2f) - (%.2f, %.2f)" % (name, a[0], a[1], e[0], e[1]))
for v, e in vias:
    print("via moved      COM          (%.2f, %.2f) -> (%.2f, %.2f)" % (M(v.GetPosition().x), M(v.GetPosition().y), e[0], e[1]))
    v.SetPosition(pcbnew.VECTOR2I(mm(e[0]), mm(e[1])))
for ref, (dx, dy) in SHIFT.items():
    f = b.FindFootprintByReference(ref)
    assert not f.IsLocked(), ref
    p = f.GetPosition()
    f.SetPosition(pcbnew.VECTOR2I(p.x + mm(dx), p.y + mm(dy)))
    print("part moved     %-12s (%.2f, %.2f) -> (%.2f, %.2f)" % (ref, M(p.x), M(p.y), M(p.x) + dx, M(p.y) + dy))

# ---- the new parts ---------------------------------------------------------------------------------------
for ref, (x, y, rot) in PLACE.items():
    c = comps[ref]
    lib, name = c.findtext("footprint").split(":", 1)
    assert lib == "JLCPCB", lib
    f = pcbnew.FootprintLoad(LIB, name)
    f.SetFPID(pcbnew.LIB_ID(lib, name))
    f.SetParent(b)
    f.SetReference(ref)
    f.SetValue(c.findtext("value"))
    sheet = c.find("sheetpath")
    f.SetPath(pcbnew.KIID_PATH((sheet.get("tstamps") if sheet is not None else "/") + (c.findtext("tstamps") or "").split()[0]))
    f.SetSheetname(sheet.get("names") if sheet is not None else "/")
    f.SetSheetfile("ESP32S3_Audio_Cam_POE.kicad_sch")
    for fld in c.iter("field"):
        f.SetField(fld.get("name"), fld.text or "")
    for fld in f.GetFields():
        if fld.GetName() != "Value":
            fld.SetVisible(False)   # as on the other buttons and 0402s of this board: no reference on the silkscreen
    # the 3D model path of the same part already on the board (the library's own path does not resolve here)
    twin = b.FindFootprintByReference(TWIN[ref])
    assert twin.GetFPID().GetUniStringLibItemName() == name, (ref, name)
    f.Models().clear()
    for m in twin.Models():
        f.Models().push_back(m)
    b.Add(f)
    f.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
    f.SetOrientationDegrees(rot)
    for p in f.Pads():
        p.SetNet(net(want[(ref, p.GetNumber())]))
    print("placed", ref, "at", (x, y, rot), [(p.GetNumber(), p.GetNetname()) for p in f.Pads()])

u22 = b.FindFootprintByReference("U22")
for p in u22.Pads():
    k = ("U22", p.GetNumber())
    if k in RETARGET:
        assert p.GetNetname().startswith("unconnected-"), p.GetNetname()
        p.SetNet(net(RETARGET[k]))
        print("U22 pin", p.GetNumber(), "->", p.GetNetname())

for text, x, y, h in SILK:
    t = pcbnew.PCB_TEXT(b)
    t.SetText(text)
    t.SetLayer(pcbnew.F_SilkS)
    t.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
    t.SetTextSize(pcbnew.VECTOR2I(mm(h), mm(h)))
    t.SetTextThickness(mm(0.12))
    b.Add(t)

# The zones are left as they are (this board is kept unfilled while it is being routed).
b.Save(path)
print("saved")
