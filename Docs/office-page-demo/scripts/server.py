#!/usr/bin/env python3
"""Fake office unit for the demo videos: serves the real /school page and /floorplan.js (taken verbatim from a copy of
firmware/src/core/SchoolPage.cpp and FloorPlanJs.cpp) and answers /api/school with a scripted set of 35 units whose
mmWave sensors report people (the same JSON fields WebUi::schoolJson() sends). Nothing here is the real school.
  python3 server.py <core-dir> [port]      POST /api/_scene?name=people|idle restarts the scene clock."""
import json, math, random, re, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

CORE = sys.argv[1]
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 8104
FW = re.search(r'kFirmwareVersion\s*=\s*"([^"]+)"', open(CORE + "/Config.h").read()).group(1)


def raw(path, tag):
    s = open(path, encoding="utf-8").read()
    a = s.index('R"' + tag + "(") + len(tag) + 3
    return s[a:s.index(")" + tag + '"', a)]


PAGE = raw(CORE + "/SchoolPage.cpp", "PAGE")
PLANJS = raw(CORE + "/FloorPlanJs.cpp", "JS")

# ---- the made-up school: 3 floors, 35 units (34 rooms + one hallway sensor) ------------------------------------
ROOMS = list(range(101, 113)) + list(range(201, 213)) + list(range(301, 311))
HALL = 150
UNITS = ROOMS[:]
UNITS.insert(UNITS.index(112) + 1, HALL)
QUIET = {r: random.Random(r).randint(4, 55) for r in UNITS}  # minutes since the sensor last saw anyone (empty rooms)
QUIET.update({301: 254, 302: 254})  # empty all morning

scene = {"name": "idle", "t0": time.time()}


def noise(seed, k, amp):
    return amp * (random.Random(seed * 7919 + k).random() * 2 - 1)


# People sitting or standing in a room: (x across, y out from the sensor) in mm, a little radar jitter per frame,
# the odd one moving slowly (a teacher). Each room's unit is just inside its door, looking into the room.
SEATED = {
    101: [(-1800, 2600), (1200, 3400)],
    102: [(-600, 3000), (2100, 2200)],
    103: [(900, 2900)],
    104: [(-1400, 1600)],                 # office: one person at the desk
    107: [(-2200, 3100), (700, 2500)],
    110: [(1600, 3300), (-900, 2100)],
    203: [(300, 2800)],
}
TEACHER = {102: 1, 107: 0}  # index of the person who walks about slowly


def room_people(room, t, k):
    out = []
    for i, (x, y) in enumerate(SEATED.get(room, [])):
        if TEACHER.get(room) == i:
            x += 1500 * math.sin(t / 7.0 + room)
            y += 700 * math.sin(t / 5.0 + room)
        out.append((x + noise(room * 10 + i, k, 90), y + noise(room * 10 + i + 5, k, 90)))
    return out


def lerp(t, t0, t1, a, b):
    return a + (b - a) * (t - t0) / (t1 - t0)


def people_scene(t):
    """Scene 'people': who each sensor sees at time t (s). Returns {room: [(x,y),...]}."""
    k = int(t * 10)
    seen = {r: room_people(r, t, k) for r in SEATED}
    hall = []
    # A walks west towards the hall sensor and past it (into room 103, behind the sensor)
    if 0 <= t < 9:
        hall.append((-450 + noise(1, k, 60), lerp(t, 0, 9, 5600, 650)))
    if t >= 11:
        seen[103].append((-1500 + noise(31, k, 80), 1900 + noise(32, k, 80)))
    # B walks east from under the sensor to the office door and goes in; comes out again and walks back west
    if 2 <= t < 10.5:
        hall.append((520 + noise(2, k, 60), lerp(t, 2, 10.5, 700, 5100)))
    if 11.5 <= t < 22:
        seen[104].append((900 + noise(41, k, 70), lerp(min(t, 15), 11.5, 15, 600, 2300)))
    if 22.5 <= t < 31:
        hall.append((-350 + noise(3, k, 60), lerp(t, 22.5, 31, 5100, 700)))
    # C, a pupil, leaves room 110 (across the hall from the office), walks west past the sensor into room 109
    if t >= 12.5:
        seen[110] = seen[110][1:]
    if 13 <= t < 22:
        hall.append((300 + noise(4, k, 60), lerp(t, 13, 22, 5000, 700)))
    if t >= 24:
        seen.setdefault(109, []).append((600 + noise(91, k, 80), 1800 + noise(92, k, 80)))
    seen[HALL] = hall
    return seen


def idle_scene(t):
    k = int(t * 10)
    return {r: room_people(r, t, k) for r in SEATED}


def unit_json(room, t, scene_fn):
    rnd = random.Random(room * 1000 + int(t / 2))
    now = scene_fn(t).get(room, [])
    most = max(len(scene_fn(max(0.0, t - d)).get(room, [])) for d in (0, 0.5, 1, 1.5, 2, 2.5, 3))  # most seen in 3 s
    q = 0 if most else min(254, QUIET[room] + int(t / 60)) if QUIET[room] < 254 else 254
    radar = [2]
    for x, y in now[:3]:
        radar += [int(x), int(y)]
    return {"unit": str(room), "room": room, "ip": "10.42.%d.%d" % (room // 100, room % 100), "group": room,
            "link": "ethernet", "power": "poe", "battery": 0, "flags": 0, "fault": 0, "online": True,
            "age_s": 0.0 if room == 104 else round(0.2 + 1.6 * rnd.random(), 1), "fw": FW, "emergency": 0,
            "flags2": 0, "sync": 1, "radar": radar, "ppl": [min(3, most), q]}


def school_json():
    t = time.time() - scene["t0"]
    fn = people_scene if scene["name"] == "people" else idle_scene
    us = [unit_json(r, t, fn) for r in UNITS]
    us.sort(key=lambda u: u["room"] != 104)  # this unit first, as the firmware does
    return {"self": "104", "fw": FW, "tests_locked": False,
            "site": {"ok": False, "rev": 0, "hash": 0, "size": 0}, "pinbad": [],
            "features": 1 | 2 | 8 | 64 | 128, "conwatch": 0, "vollimit": [-40, 12], "seq": [7, 7, 7], "office": 104, "standin": 105, "acting": 104,
            "offices": [104, 105], "zones": [], "queue": [], "units": us,
            # The office's LXMF address (Setup, S.7 Radio messages). Made-up addresses and people.
            "lxmf": {"on": True, "addr": "4543f8b8cbc3ba214e35e4447e495b4a", "name": "School office", "radio": True, "speaker": 301, "me": False,
                     "clock": True, "max": 200,
                     "to": [{"a": "6bc54aceb0b34e3746a8fc62b78b94d9", "n": "Robin", "heard": None, "as": ""},
                            {"a": "0d2f6a1c9b7e4a53810c5e7f9a2b4c6d", "n": "Sage", "heard": None, "as": ""}],
                     "in": [{"t": int(time.time()) - 600, "a": "6bc54aceb0b34e3746a8fc62b78b94d9", "n": "Robin", "x": "Robin here, back at 1:15.", "v": True}],
                     "sent": ["radio message delivered to Robin: Lunch is 10 minutes late today."]}}


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="text/plain"):
        b = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(b)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        p = self.path.split("?")[0]
        if p == "/school":
            return self.send(200, raw(CORE + "/SchoolPage.cpp", "PAGE"), "text/html")
        if p == "/floorplan.js":
            return self.send(200, PLANJS, "application/javascript")
        if p == "/api/school":
            return self.send(200, json.dumps(school_json()), "application/json")
        if p == "/api/log":
            return self.send(200, '{"next":0,"events":[]}', "application/json")
        if p == "/api/replies":
            return self.send(200, '{"next":0,"lines":[]}', "application/json")
        if p == "/api/status":
            return self.send(401, "")
        return self.send(404, "")

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        self.rfile.read(n)
        p, _, qs = self.path.partition("?")
        if p == "/api/_scene":
            scene["name"] = dict(x.split("=") for x in qs.split("&") if "=" in x).get("name", "idle")
            scene["t0"] = time.time()
            return self.send(200, "ok")
        if p == "/api/cmd":
            return self.send(200, "")
        return self.send(404, "")


ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
