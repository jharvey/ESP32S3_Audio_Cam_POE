#!/usr/bin/env python3
"""Open the real office page (served by server.py) in headless Chromium, give it a made-up demo floor plan (a DXF
built here, loaded through the page's own DXF reader), start a scene and save screenshots with their times.
  venv/bin/python record.py <scene> <seconds> <outdir>"""
import json, os, sys, time, urllib.request
from playwright.sync_api import sync_playwright

SCENE, SECS, OUT = sys.argv[1], float(sys.argv[2]), sys.argv[3]
BASE = "http://127.0.0.1:8104"
os.makedirs(OUT, exist_ok=True)

# ---- a plain made-up school in mm: rooms 9 m x 7.5 m either side of a 2.6 m corridor, a door in each -------------
W, D, C, G = 9000, 7500, 2600, 450


def dxf():
    blk = ("0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n2\nDOOR\n10\n0\n20\n0\n"
           "0\nLINE\n8\n0\n10\n0\n20\n0\n11\n0\n21\n900\n"
           "0\nARC\n8\n0\n10\n0\n20\n0\n40\n900\n50\n0\n51\n90\n0\nENDBLK\n0\nENDSEC\n")
    o = ["0\nSECTION\n2\nENTITIES\n"]
    L = lambda lay, x1, y1, x2, y2: o.append(f"0\nLINE\n8\n{lay}\n10\n{x1}\n20\n{y1}\n11\n{x2}\n21\n{y2}\n")
    T = lambda lay, x, y, s: o.append(f"0\nTEXT\n8\n{lay}\n10\n{x}\n20\n{y}\n40\n400\n1\n{s}\n")
    I = lambda lay, x, y, rot: o.append(f"0\nINSERT\n8\n{lay}\n2\nDOOR\n10\n{x}\n20\n{y}\n50\n{rot}\n")
    names = {104: "OFFICE", 105: "OFFICE"}
    for f, rooms in ((1, list(range(101, 113))), (2, list(range(201, 213))), (3, list(range(301, 311)))):
        lay, half = f"FLOOR{f}", len(rooms) // 2
        for i, r in enumerate(rooms):
            top = i < half
            x = (i if top else i - half) * W
            y0, y1 = (C / 2, C / 2 + D) if top else (-C / 2, -C / 2 - D)
            mid = x + W / 2
            L(lay, x, y0, x, y1); L(lay, x + W, y0, x + W, y1); L(lay, x, y1, x + W, y1)
            L(lay, x, y0, mid - G, y0); L(lay, mid + G, y0, x + W, y0)
            if top: I(lay, mid - G, y0, 0)
            else: I(lay, mid + G, y0, 180)
            ly = y0 + 2600 if top else y0 - 2600  # label between the door and the middle of the room
            T(lay, mid - 900, ly, f"{names.get(r, 'CLASSROOM')} {r}")
        n = half * W
        L(lay, 0, -C / 2, 0, C / 2); L(lay, n, -C / 2, n, C / 2)
        if f == 1:
            T(lay, n / 2, 0, "HALL 150")
    return blk + "".join(o) + "0\nENDSEC\n0\nEOF\n"


def post(path):
    urllib.request.urlopen(urllib.request.Request(BASE + path, data=b"", method="POST")).read()


# The page's clock: a school morning (the "via unit 104 · time" line shows it)
START = {"people": "2026-12-01T10:14:06", "idle": "2026-12-01T13:41:22"}[SCENE]
FAKE_TIME = """(()=>{const RD=Date,off=new RD('%s').getTime()-RD.now();
class D extends RD{constructor(...a){if(a.length)super(...a);else super(RD.now()+off)}static now(){return RD.now()+off}}
window.Date=D;})();""" % START

with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/chromium", args=["--no-sandbox", "--disable-dev-shm-usage", "--disable-gpu", "--force-color-profile=srgb"])
    ctx = b.new_context(viewport={"width": 1600, "height": 834}, device_scale_factor=1.2, locale="en-US",
                        timezone_id="UTC", color_scheme="light")
    ctx.add_init_script(FAKE_TIME)
    pg = ctx.new_page()
    post("/api/_scene?name=idle")
    pg.goto(BASE + "/school")
    pg.wait_for_function("window.planLoadText && document.querySelectorAll('#sum .n').length>3")
    pg.evaluate("t=>planLoadText(t)", dxf())
    pg.evaluate("""()=>{const d=planApi.data();d.plan.upm=1000;  // the plan's scale (the drawing is in mm)
      planApi.restore({plan:d.plan,place:{"150":{f:0,x:26000,y:0}},areas:{},roomAreas:{}});}""")
    info = pg.evaluate("""()=>({spots:[101,104,110,150].map(n=>{const s=planSpots(n);return [n,s&&s.spots.length]}),
      hall:planRoomAt(0,30000,0),cls:document.body.className})""")
    print("plan:", json.dumps(info), flush=True)
    time.sleep(4.5)  # two refreshes with the plan
    post("/api/_scene?name=" + SCENE)
    t0 = time.time()
    times, k = [], 0
    while True:
        t = time.time() - t0
        if t > SECS:
            break
        pg.screenshot(path=f"{OUT}/f{k:05d}.jpg", type="jpeg", quality=93)
        times.append(t)
        k += 1
    times.append(time.time() - t0)
    with open(f"{OUT}/list.txt", "w") as f:
        for i in range(k):
            f.write(f"file 'f{i:05d}.jpg'\nduration {times[i + 1] - times[i]:.4f}\n")
        f.write(f"file 'f{k - 1:05d}.jpg'\n")
    print("frames", k, "in", round(times[-1], 1), "s", flush=True)
    b.close()
