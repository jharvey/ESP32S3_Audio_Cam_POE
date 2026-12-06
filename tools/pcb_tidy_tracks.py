# Track tidy:
#   1. a segment that lies wholly on a longer segment of the same net and layer is removed (stacked duplicates);
#   2. a segment that is not horizontal, vertical or 45 degrees becomes a 45 + straight dogleg, if that is clear;
#   3. a track end inside a pad but off its middle gets a short link to the middle of the pad.
# Locked tracks and the protected nets (RF, USB, Ethernet line side, camera bus) are left alone.
#   python tidy2.py board.kicad_pcb        (then refill the zones in a second run: refill.py)
import pcbnew, sys, math, collections
path = sys.argv[1]; STEP3 = 'no3' not in sys.argv
b = pcbnew.LoadBoard(path); M = pcbnew.ToMM; MM = pcbnew.FromMM; V = pcbnew.VECTOR2I
CLR = 0.15
def protected(n):
    return n.startswith(('/W_', '/RF', '/LORA1', '/USB', '/CAM.', '/OSC', '/FLASH')) or n in ('/FGND1',)
tracks = [t for t in b.GetTracks() if t.GetClass() == 'PCB_TRACK']
vias = [t for t in b.GetTracks() if t.GetClass() == 'PCB_VIA']
pads = [p for f in b.GetFootprints() for p in f.Pads()]
CELL = 2.0
def cells(x0, y0, x1, y1):
    for i in range(int(math.floor(x0 / CELL)), int(math.floor(x1 / CELL)) + 1):
        for j in range(int(math.floor(y0 / CELL)), int(math.floor(y1 / CELL)) + 1): yield (i, j)
T = []   # ax, ay, bx, by, hw, net, layer, obj, alive
for t in tracks:
    a, c = t.GetStart(), t.GetEnd(); T.append([M(a.x), M(a.y), M(c.x), M(c.y), M(t.GetWidth()) / 2, t.GetNetname(), t.GetLayer(), t, True])
segI = collections.defaultdict(list)
def index_seg(i):
    ax, ay, bx, by = T[i][:4]
    for c in cells(min(ax, bx) - 1, min(ay, by) - 1, max(ax, bx) + 1, max(ay, by) + 1): segI[(T[i][6], c)].append(i)
for i in range(len(T)): index_seg(i)
viaI = collections.defaultdict(list)
for v in vias:
    x, y = M(v.GetPosition().x), M(v.GetPosition().y)
    for c in cells(x - 1, y - 1, x + 1, y + 1): viaI[c].append((x, y, M(v.GetWidth(pcbnew.F_Cu)) / 2, v.GetNetname()))
padI = collections.defaultdict(list)
for p in pads:
    bb = p.GetBoundingBox()
    for c in cells(M(bb.GetLeft()) - 1, M(bb.GetTop()) - 1, M(bb.GetRight()) + 1, M(bb.GetBottom()) + 1): padI[c].append(p)
def sd(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay; L = dx * dx + dy * dy
    u = 0 if L == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(px - ax - u * dx, py - ay - u * dy)
def pt_ok(x, y, layer, net, hw):
    c = (int(math.floor(x / CELL)), int(math.floor(y / CELL)))
    for i in segI.get((layer, c), ()):
        s = T[i]
        if s[8] and s[5] != net and sd(x, y, s[0], s[1], s[2], s[3]) < hw + s[4] + CLR: return False
    for (vx, vy, vr, n) in viaI.get(c, ()):
        if n != net and math.hypot(vx - x, vy - y) < hw + vr + CLR: return False
    pt = V(MM(x), MM(y))
    for p in padI.get(c, ()):
        if p.GetNetname() != net and p.IsOnLayer(layer) and p.HitTest(pt, MM(hw + CLR)): return False
    return True
def seg_ok(ax, ay, bx, by, layer, net, hw):
    n = max(1, int(math.hypot(bx - ax, by - ay) / 0.05))
    return all(pt_ok(ax + (bx - ax) * k / n, ay + (by - ay) * k / n, layer, net, hw) for k in range(n + 1))
new = []; doomed = []
def add(ax, ay, bx, by, hw, net, layer):
    if math.hypot(bx - ax, by - ay) < 0.001: return
    T.append([ax, ay, bx, by, hw, net, layer, None, True]); index_seg(len(T) - 1); new.append(len(T) - 1)

# 1. stacked duplicates
by_nl = collections.defaultdict(list)
for i, s in enumerate(T): by_nl[(s[5], s[6])].append(i)
n1 = 0
for (n, l), ids in by_nl.items():
    if protected(n): continue
    ids = sorted(ids, key=lambda i: -math.hypot(T[i][2] - T[i][0], T[i][3] - T[i][1]))
    for a in range(len(ids)):
        la = T[ids[a]]
        if not la[8]: continue
        for c in range(a + 1, len(ids)):
            s = T[ids[c]]
            if not s[8] or s[7].IsLocked() or s[4] > la[4] + 1e-6: continue
            if sd(s[0], s[1], la[0], la[1], la[2], la[3]) < 0.02 and sd(s[2], s[3], la[0], la[1], la[2], la[3]) < 0.02:
                s[8] = False; doomed.append(s[7]); n1 += 1
# ends of other items, to keep junctions
ends = collections.defaultdict(list)
for i, s in enumerate(T):
    if s[8]: ends[(s[5], s[6])] += [(s[0], s[1], i), (s[2], s[3], i)]
vends = collections.defaultdict(list)
for v in vias: vends[v.GetNetname()].append((M(v.GetPosition().x), M(v.GetPosition().y)))
# 2. odd angles
n2 = n2skip = 0
for i in range(len(T)):
    s = T[i]
    if not s[8] or s[7] is None or s[7].IsLocked() or protected(s[5]): continue
    ax, ay, bx, by, hw, net, layer = s[:7]
    dx, dy = bx - ax, by - ay; adx, ady = abs(dx), abs(dy); L = math.hypot(dx, dy)
    if L <= 0.12 or adx < 0.011 or ady < 0.011 or abs(adx - ady) < 0.016: continue
    # something joins this segment along its length? then leave it
    junction = any(j != i and 0.03 < math.hypot(ex - ax, ey - ay) and 0.03 < math.hypot(ex - bx, ey - by) and sd(ex, ey, ax, ay, bx, by) < 0.05 for (ex, ey, j) in ends[(net, layer)])
    junction = junction or any(0.03 < math.hypot(ex - ax, ey - ay) and 0.03 < math.hypot(ex - bx, ey - by) and sd(ex, ey, ax, ay, bx, by) < 0.3 for (ex, ey) in vends[net])
    if junction: n2skip += 1; continue
    d = min(adx, ady); sx, sy = (1 if dx > 0 else -1), (1 if dy > 0 else -1)
    # 45 first then straight, or straight first then 45
    m1 = (ax + sx * d, ay + sy * d); m2 = (bx - sx * d, by - sy * d)
    s[8] = False; done = False
    for m in (m1, m2):
        if seg_ok(ax, ay, m[0], m[1], layer, net, hw) and seg_ok(m[0], m[1], bx, by, layer, net, hw):
            add(ax, ay, m[0], m[1], hw, net, layer); add(m[0], m[1], bx, by, hw, net, layer); doomed.append(s[7]); done = True; n2 += 1; break
    if not done: s[8] = True; n2skip += 1
# 3. ends to pad middles
n3 = 0
seen = set()
for i in (range(len(T)) if STEP3 else ()):
    s = T[i]
    if not s[8] or protected(s[5]): continue
    for (ex, ey) in ((s[0], s[1]), (s[2], s[3])):
        pt = V(MM(ex), MM(ey))
        for p in padI.get((int(math.floor(ex / CELL)), int(math.floor(ey / CELL))), ()):
            if p.GetNetname() != s[5] or not p.IsOnLayer(s[6]) or not p.HitTest(pt, 0): continue
            px, py = M(p.GetPosition().x), M(p.GetPosition().y); d = math.hypot(px - ex, py - ey)
            k = (p.GetParentFootprint().GetReference(), p.GetNumber(), round(ex, 3), round(ey, 3), s[6])
            if d <= 0.03 or k in seen: continue
            seen.add(k)
            bb = p.GetBoundingBox(); hw = min(s[4], M(min(bb.GetWidth(), bb.GetHeight())) / 2)
            if any(t2[8] and t2[5] == s[5] and t2[6] == s[6] and min(math.hypot(t2[0] - px, t2[1] - py), math.hypot(t2[2] - px, t2[3] - py)) < 0.03 and sd(ex, ey, t2[0], t2[1], t2[2], t2[3]) < 0.03 for t2 in (T[j] for j in segI.get((s[6], (int(math.floor(ex / CELL)), int(math.floor(ey / CELL)))), ()))): continue
            if d > 2.5: continue           # a big pad (battery clip, module): the track is well inside it already
            if seg_ok(ex, ey, px, py, s[6], s[5], hw): add(ex, ey, px, py, hw, s[5], s[6]); n3 += 1
for i in new:
    ax, ay, bx, by, hw, net, layer = T[i][:7]
    t = pcbnew.PCB_TRACK(b); t.SetStart(V(MM(ax), MM(ay))); t.SetEnd(V(MM(bx), MM(by))); t.SetWidth(MM(hw * 2)); t.SetLayer(layer); t.SetNet(b.FindNet(net)); b.Add(t)
print('stacked duplicates removed:', n1)
print('odd-angle segments made 45 + straight:', n2, '| left as they are:', n2skip)
print('ends linked to the pad middle:', n3)
for t in doomed: b.Remove(t)
pcbnew.SaveBoard(path, b); print('saved')
