# Put the parked test points (net "<net>_DISABLED_TPnn", outside the outline) back on their nets.
# Order of preference for each: (1) on an existing via of the net, pad on the back; (2) on a back-side track of the
# net; (3) a new via on a short straight top-side stub from a pad or track corner of the net, pad on the back;
# (4) on an existing via, pad on the front. Anything else stays parked.
#   python tp_place.py board.kicad_pcb [only TPnn ...]
import pcbnew, sys, math, collections
path = sys.argv[1]; ONLY = set(sys.argv[2:])
b = pcbnew.LoadBoard(path); M = pcbnew.ToMM; MM = pcbnew.FromMM; V = pcbnew.VECTOR2I
F, B = pcbnew.F_Cu, pcbnew.B_Cu
TP_R, TP_CY, CLR, VIA_R, TRK_W = 0.5, 1.05, 0.2, 0.3, 0.2032
TP_PITCH = 2.2
copper = [l for l in b.GetEnabledLayers().Seq() if pcbnew.IsCopperLayer(l)]

outline = pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(outline, False)
edges = []
def add_edge_shape(g):
    try:
        sh = g.GetShape()
        if sh == pcbnew.SHAPE_T_SEGMENT: edges.append((M(g.GetStart().x), M(g.GetStart().y), M(g.GetEnd().x), M(g.GetEnd().y)))
        elif sh == pcbnew.SHAPE_T_RECT:
            x0, y0, x1, y1 = M(g.GetStart().x), M(g.GetStart().y), M(g.GetEnd().x), M(g.GetEnd().y)
            edges.extend([(x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)])
        else:
            bb = g.GetBoundingBox(); x0, y0, x1, y1 = M(bb.GetLeft()), M(bb.GetTop()), M(bb.GetRight()), M(bb.GetBottom())
            edges.extend([(x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)])
    except Exception: pass
for g in b.GetDrawings():
    if g.GetLayer() == pcbnew.Edge_Cuts: add_edge_shape(g)
for f in b.GetFootprints():
    for g in f.GraphicalItems():
        if g.GetLayer() == pcbnew.Edge_Cuts: add_edge_shape(g)

def sd(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay; L = dx * dx + dy * dy
    u = 0 if L == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(px - ax - u * dx, py - ay - u * dy)

# ---- rule areas
iso = None; keep = []
for z in b.Zones():
    if not z.GetIsRuleArea(): continue
    o = z.Outline().Outline(0); pts = [(M(o.CPoint(i).x), M(o.CPoint(i).y)) for i in range(o.PointCount())]
    if z.GetZoneName() == 'PoE isolation': iso = pts
    else: keep.append(pts)
def inside(pts, x, y):
    c = False; n = len(pts)
    for i in range(n):
        (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
    return c
def edge_dist(pts, x, y): return min(sd(x, y, *pts[i], *pts[(i + 1) % len(pts)]) for i in range(len(pts)))

# ---- copper index (2 mm buckets)
CELL = 2.0
def cells(x0, y0, x1, y1):
    for i in range(int(math.floor(x0 / CELL)), int(math.floor(x1 / CELL)) + 1):
        for j in range(int(math.floor(y0 / CELL)), int(math.floor(y1 / CELL)) + 1): yield (i, j)
segs = collections.defaultdict(list)    # (layer, cell) -> (ax, ay, bx, by, hw, net)
vias = collections.defaultdict(list)    # cell -> (x, y, r, net)
padsI = collections.defaultdict(list)   # cell -> pad
court = {F: [], B: []}                  # (x0, y0, x1, y1, ref)
def add_seg(l, ax, ay, bx, by, hw, net):
    for c in cells(min(ax, bx) - 2, min(ay, by) - 2, max(ax, bx) + 2, max(ay, by) + 2): segs[(l, c)].append((ax, ay, bx, by, hw, net))
def add_via(x, y, r, net):
    for c in cells(x - 2, y - 2, x + 2, y + 2): vias[c].append((x, y, r, net))
net_vias = collections.defaultdict(list); net_segs = collections.defaultdict(list)
for t in b.GetTracks():
    n = t.GetNetname()
    if t.GetClass() == 'PCB_VIA':
        x, y = M(t.GetPosition().x), M(t.GetPosition().y); add_via(x, y, M(t.GetWidth(F)) / 2, n); net_vias[n].append((x, y))
    else:
        a, c = t.GetStart(), t.GetEnd(); add_seg(t.GetLayer(), M(a.x), M(a.y), M(c.x), M(c.y), M(t.GetWidth()) / 2, n)
        net_segs[n].append((t.GetLayer(), M(a.x), M(a.y), M(c.x), M(c.y)))
net_pads = collections.defaultdict(list)
parked = []
for f in b.GetFootprints():
    ref = f.GetReference()
    is_tp = ref.startswith('TP')
    pl = list(f.Pads())
    if is_tp and '_DISABLED_TP' in pl[0].GetNetname(): parked.append(f); continue
    for p in pl:
        bb = p.GetBoundingBox()
        for c in cells(M(bb.GetLeft()) - 2, M(bb.GetTop()) - 2, M(bb.GetRight()) + 2, M(bb.GetBottom()) + 2): padsI[c].append(p)
        if not is_tp: net_pads[p.GetNetname()].append(p)
    for side in (F, B):
        cy = f.GetCourtyard(side)
        through = ref.startswith('H') or any(p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH) for p in pl)
        if cy.OutlineCount() == 0 and not (through and side != f.GetLayer()): continue
        if cy.OutlineCount(): bb = cy.BBox()
        elif ref.startswith('H'): bb = f.GetCourtyard(f.GetLayer()).BBox()
        else: continue
        court[side].append((M(bb.GetLeft()), M(bb.GetTop()), M(bb.GetRight()), M(bb.GetBottom()), ref))
placed = collections.defaultdict(list)   # side -> (x, y)
for f in b.GetFootprints():
    if f.GetReference().startswith('TP') and f not in parked: placed[f.GetLayer()].append((M(f.GetPosition().x), M(f.GetPosition().y)))

LINE = set()
for n, pl in net_pads.items():
    if any(inside(iso, M(p.GetPosition().x), M(p.GetPosition().y)) for p in pl): LINE.add(n)

def region_ok(x, y, net, r):
    if not outline.Contains(V(MM(x), MM(y))): return False
    if edges and min(sd(x, y, *e) for e in edges) < r + 0.5: return False
    for k in keep:
        if inside(k, x, y) or edge_dist(k, x, y) < r + 0.2: return False
    ins = inside(iso, x, y); d = edge_dist(iso, x, y)
    if net in LINE: return ins and d >= r + 2.0
    return (not ins) and d >= r + 0.5
def copper_ok(x, y, layer, net, r, any_pad_blocks):
    c = (int(math.floor(x / CELL)), int(math.floor(y / CELL)))
    for (ax, ay, bx, by, hw, n) in segs.get((layer, c), ()):
        if n != net and sd(x, y, ax, ay, bx, by) < r + hw + CLR: return False
    for (vx, vy, vr, n) in vias.get(c, ()):
        if n != net and math.hypot(vx - x, vy - y) < r + vr + CLR: return False
    pt = V(MM(x), MM(y))
    for p in padsI.get(c, ()):
        if not p.IsOnLayer(layer): continue
        same = p.GetNetname() == net
        if same and not any_pad_blocks: continue
        if p.HitTest(pt, MM(r + (0.1 if same else CLR))): return False
    return True
def tp_ok(x, y, side, net):
    if not region_ok(x, y, net, TP_R): return False
    if not copper_ok(x, y, side, net, TP_R, True): return False
    for (x0, y0, x1, y1, ref) in court[side]:
        if x0 - TP_CY < x < x1 + TP_CY and y0 - TP_CY < y < y1 + TP_CY: return False
    for (px, py) in placed[side]:
        if math.hypot(px - x, py - y) < TP_PITCH: return False
    return True
def via_ok(x, y, net):
    if not region_ok(x, y, net, VIA_R): return False
    for l in copper:
        if not copper_ok(x, y, l, net, VIA_R, True): return False
    c = (int(math.floor(x / CELL)), int(math.floor(y / CELL)))
    for (vx, vy, vr, n) in vias.get(c, ()):
        if math.hypot(vx - x, vy - y) < VIA_R + vr + 0.15: return False
    return True
def stub_ok(ax, ay, bx, by, layer, net):
    n = max(2, int(math.hypot(bx - ax, by - ay) / 0.05))
    for i in range(1, n + 1):
        x, y = ax + (bx - ax) * i / n, ay + (by - ay) * i / n
        if not copper_ok(x, y, layer, net, TRK_W / 2, False): return False
    return True

net_of = lambda f: list(f.Pads())[0].GetNetname().split('_DISABLED_TP')[0]
def put(f, x, y, side, net, how):
    if f.GetLayer() != side: f.SetLayerAndFlip(side)
    f.SetPosition(V(MM(x), MM(y)))
    for p in f.Pads(): p.SetNet(b.FindNet(net))
    placed[side].append((x, y))
    bb = (x - TP_CY, y - TP_CY, x + TP_CY, y + TP_CY, f.GetReference()); court[side].append(bb)
    print('%-6s %-26s %s at %.2f, %.2f  (%s)' % (f.GetReference(), net, 'back ' if side == B else 'FRONT', x, y, how))
def new_via(x, y, net):
    v = pcbnew.PCB_VIA(b); v.SetPosition(V(MM(x), MM(y))); v.SetWidth(F, MM(0.6)); v.SetDrill(MM(0.3)); v.SetNet(b.FindNet(net)); v.SetLayerPair(F, B); b.Add(v)
    add_via(x, y, VIA_R, net); net_vias[net].append((x, y))
def new_trk(ax, ay, bx, by, layer, net):
    t = pcbnew.PCB_TRACK(b); t.SetStart(V(MM(ax), MM(ay))); t.SetEnd(V(MM(bx), MM(by))); t.SetWidth(MM(TRK_W)); t.SetLayer(layer); t.SetNet(b.FindNet(net)); b.Add(t)
    add_seg(layer, ax, ay, bx, by, TRK_W / 2, net)

failed = []
key = lambda f: int(''.join(ch for ch in f.GetReference() if ch.isdigit()))
for f in sorted(parked, key=key):
    if ONLY and f.GetReference() not in ONLY: continue
    net = net_of(f)
    if b.FindNet(net) is None: failed.append((f.GetReference(), net, 'net not on the board')); continue
    done = False
    if net == 'COM':     # ground: anywhere on the back pour, near the lower left corner first
        for d in range(0, 400):
            for (x, y) in ((54 + d * 0.25, 147.5), (52.5, 147.5 - d * 0.25)):
                if tp_ok(x, y, B, net): put(f, x, y, B, net, 'on the back ground pour'); done = True; break
            if done: break
    if not done:
        for (x, y) in net_vias[net]:
            if tp_ok(x, y, B, net): put(f, x, y, B, net, 'on an existing via'); done = True; break
    if not done:
        for (l, ax, ay, bx, by) in net_segs[net]:
            if l != B: continue
            n = max(1, int(math.hypot(bx - ax, by - ay) / 0.25))
            for i in range(n + 1):
                x, y = ax + (bx - ax) * i / n, ay + (by - ay) * i / n
                if tp_ok(x, y, B, net): put(f, x, y, B, net, 'on a back-side track'); done = True; break
            if done: break
    if not done:
        srcs = [(M(p.GetPosition().x), M(p.GetPosition().y), F) for p in net_pads[net] if p.IsOnLayer(F)]
        srcs += [(ax, ay, F) for (l, ax, ay, bx, by) in net_segs[net] if l == F] + [(bx, by, F) for (l, ax, ay, bx, by) in net_segs[net] if l == F]
        best = None
        for r10 in range(3, 25):
            r = r10 * 0.25
            for (sx, sy, sl) in srcs:
                for k in range(48):
                    a = 2 * math.pi * k / 48; x, y = sx + r * math.cos(a), sy + r * math.sin(a)
                    if via_ok(x, y, net) and tp_ok(x, y, B, net) and stub_ok(sx, sy, x, y, sl, net): best = (sx, sy, x, y, sl); break
                if best: break
            if best: break
        if best:
            sx, sy, x, y, sl = best
            new_via(x, y, net); new_trk(sx, sy, x, y, sl, net); put(f, x, y, B, net, 'new via, %.1f mm stub' % math.hypot(x - sx, y - sy)); done = True
    if not done:
        for (x, y) in net_vias[net]:
            if tp_ok(x, y, F, net): put(f, x, y, F, net, 'on an existing via'); done = True; break
    if not done: failed.append((f.GetReference(), net, 'no clear place found'))
print('\nNOT PLACED (%d):' % len(failed))
for r in failed: print('  %-6s %-28s %s' % r)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(path, b); print('saved')
