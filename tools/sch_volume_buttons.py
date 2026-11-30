# Schematic: two front buttons for the speaker volume, on U22's spare inputs (TCA9555, I2C 0x21).
#   PB13 VOL+  -> BTN.VOL_UP_SW   - R118 1k - BTN.VOL_UP   -> U22 P15 (pin 18)
#   PB14 VOL-  -> BTN.VOL_DOWN_SW - R119 1k - BTN.VOL_DOWN -> U22 P16 (pin 19)
# Same switch as the other buttons (C318884), pin 2 to COM, pin 4 to the input (U22's internal pull-up, pressed = low).
# 1k in series as on TALK and OFFICE, for ESD: people touch these. U22 P17 stays spare.
# Run from the project folder, once:  python tools/sch_volume_buttons.py
import re, uuid

P = "ESP32S3_Audio_Cam_POE.kicad_sch"
raw = open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
for r in ("PB13", "PB14", "R118", "R119"):
    assert '"%s"' % r not in s, "already done"

def U():
    return str(uuid.uuid4())

def span(ref):
    i = s.find('(property "Reference" "%s"' % ref)
    assert i > 0, ref
    st = s.rfind('\n\t(symbol\n\t\t(lib_id', 0, i)
    en = s.find('\n\t)', i) + 3
    assert s[st:en].count('(property "Reference"') == 1, ref
    return st, en

def block(ref):
    st, en = span(ref)
    return s[st:en]

def newuuids(b):
    for u in set(re.findall(r'\(uuid "([0-9a-f-]+)"\)', b)):
        b = b.replace(u, U())
    return b

def place(b, x, y):
    m = re.search(r'\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)', b)
    dx, dy = x - float(m.group(1)), y - float(m.group(2))
    return re.sub(r'\(at ([-\d.]+) ([-\d.]+)( [-\d.]+)?\)',
                  lambda k: "(at %.2f %.2f%s)" % (float(k.group(1)) + dx, float(k.group(2)) + dy, k.group(3) or ""), b)

def setref(b, old, new):
    b = b.replace('(property "Reference" "%s"' % old, '(property "Reference" "%s"' % new)
    return b.replace('(reference "%s")' % old, '(reference "%s")' % new)

LABEL = ('\n\t(label "%s"\n\t\t(at %.2f %.2f %d)\n\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n'
         '\t\t\t(justify %s bottom)\n\t\t)\n\t\t(uuid "%s")\n\t)')
def label(name, x, y, left=True):
    return LABEL % (name, x, y, 0 if left else 180, "left" if left else "right", U())

def wire(x0, y0, x1, y1):
    return ('\n\t(wire\n\t\t(pts\n\t\t\t(xy %.2f %.2f) (xy %.2f %.2f)\n\t\t)\n\t\t(stroke\n\t\t\t(width 0)\n\t\t\t(type default)\n'
            '\t\t)\n\t\t(uuid "%s")\n\t)' % (x0, y0, x1, y1, U()))

TEXT = ('\n\t(text "%s"\n\t\t(exclude_from_sim no)\n\t\t(at %.2f %.2f 0)\n\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n'
        '\t\t\t(justify left bottom)\n\t\t)\n\t\t(uuid "%s")\n\t)')

PWR = [max(int(v) for v in re.findall(r'"#PWR0*(\d+)"', s)) + 1]
COM_T = block("#PWR0368")   # the COM symbol at PB1's pin 2, rotation 0
assert '"COM"' in COM_T and "(at 262.89 240.03 0)" in COM_T
def com(x, y):
    b = newuuids(setref(place(COM_T, x, y), "#PWR0368", "#PWR%04d" % PWR[0]))
    PWR[0] += 1
    return b

# U22 at (185.42, 266.7): P15 ends at (203.2, 281.94), P16 at (203.2, 284.48); both were open, without a no-connect mark
assert "(at 185.42 266.7 0)" in block("U22")
for y in (281.94, 284.48):
    assert "(xy 203.2 %s)" % y not in s and "(at 203.2 %s" % y not in s, "something is already on U22 P15/P16"
new = ""
new += wire(203.2, 281.94, 208.28, 281.94) + label("BTN.VOL_UP", 208.28, 281.94)
new += wire(203.2, 284.48, 208.28, 284.48) + label("BTN.VOL_DOWN", 208.28, 284.48)

# series resistors: copies of R111 (0402 1k, lying down: pins at x -3.81 and +3.81)
R_T = block("R111")
assert 'lib_id "JLCPCB-Resistors:0402,1kΩ"' in R_T and "(at 222.25 246.38 90)" in R_T
for ref, net, y in (("R118", "BTN.VOL_UP", 299.72), ("R119", "BTN.VOL_DOWN", 307.34)):
    new += newuuids(setref(place(R_T, 222.25, y), "R111", ref))
    new += label(net, 218.44, y, False) + label(net + "_SW", 226.06, y)

# buttons: copies of PB5 (rotation 0). Pins: 2 at (+5.08, -2.54) -> COM, 4 at (+5.08, +5.08) -> the input
B_T = block("PB5")
assert "(at 255.27 285.75 0)" in B_T
for ref, net, x, note in (("PB13", "BTN.VOL_UP_SW", 255.27, "VOL+"), ("PB14", "BTN.VOL_DOWN_SW", 289.56, "VOL-")):
    y = 299.72
    new += newuuids(setref(place(B_T, x, y), "PB5", ref))
    new += wire(x + 5.08, y - 2.54, x + 7.62, y - 2.54) + com(x + 7.62, y - 2.54)
    new += wire(x + 5.08, y + 5.08, x + 10.16, y + 5.08) + label(net, x + 10.16, y + 5.08)
    new += TEXT % (note, x - 5.08, y + 8.89, U())

k = s.rfind("\n\t(sheet_instances")
if k < 0:
    k = s.rstrip().rfind("\n)")
s = s[:k] + new + s[k:]
if crlf:
    s = s.replace("\n", "\r\n")
open(P, "w", encoding="utf-8", newline="").write(s)
print("ok: PB13 (VOL+, U22 P15), PB14 (VOL-, U22 P16), R118, R119")
