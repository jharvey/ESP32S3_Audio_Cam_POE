# Move footprint reference designators to clear places on the silkscreen.
#
#   "C:\Program Files\KiCad\10.0\bin\python.exe" tools/pcb_silk_refs.py board.kicad_pcb drc.json [--all]
#
# drc.json is a KiCad DRC report (kicad-cli pcb drc --format json). Every reference it names in a silkscreen
# warning (silk_overlap, silk_over_copper, silk_edge_clearance) is placed again; with --all, every visible
# reference is. For each one the script tries places round the part, nearest first: above, below, left and
# right of its pads, upright or turned 90 degrees, at the board's normal reference size (1.0 mm) and then at
# 0.8 mm. A place is taken only if the text keeps CLR from every exposed pad on that side, from all other
# silkscreen (outlines, board text, references already placed) and EDGE from the board edge. A place over
# another part's body is taken only if nothing else is free. A reference that fits nowhere is hidden (it stays
# in the fabrication layer and in KiCad, only the print loses it). References of test points parked outside
# the board are hidden as well.
import json, math, re, sys
import pcbnew

path, drc_path = sys.argv[1], sys.argv[2]
ALL = '--all' in sys.argv
b = pcbnew.LoadBoard(path)
M, MM = pcbnew.ToMM, pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(MM(x), MM(y))
CLR = 0.15        # silk to silk and silk to exposed copper
EDGE = 0.5        # silk to the board edge
MASK = 0.05       # solder mask opening round a pad
SIZES = ((1.0, 0.15), (0.8, 0.15))

# ---- which references to place ------------------------------------------------------------------------------
want = set()
if ALL:
    want = {f.GetReference() for f in b.GetFootprints() if f.Reference().IsVisible()}
else:
    d = json.load(open(drc_path))
    for v in d['violations']:
        if v['type'].startswith('silk'):
            for i in v['items']:
                m = re.match(r'Reference field of (\S+)', i['description'])
                if m: want.add(m.group(1))
fps = {f.GetReference(): f for f in b.GetFootprints()}
want = {r for r in want if r in fps}

# ---- the board outline --------------------------------------------------------------------------------------
outline = pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(outline, False)
OSEG = []      # every edge of the board: the outline and the cut-outs inside it (battery, jacks, card)
def chain_segs(ch):
    pts = [(M(ch.CPoint(i).x), M(ch.CPoint(i).y)) for i in range(ch.PointCount())]
    return [(pts[i], pts[(i + 1) % len(pts)]) for i in range(len(pts))]
for i in range(outline.OutlineCount()):
    OSEG += chain_segs(outline.Outline(i))
    for h in range(outline.HoleCount(i)): OSEG += chain_segs(outline.Hole(i, h))
def inside(x, y): return outline.Contains(V(x, y))

# ---- geometry helpers -----------------------------------------------------------------------------------------
def seg_hits_rect(ax, ay, bx, by, r):
    """Does segment a-b touch rectangle r = (x0, y0, x1, y1)?  (Liang-Barsky)"""
    x0, y0, x1, y1 = r
    dx, dy = bx - ax, by - ay
    t0, t1 = 0.0, 1.0
    for p, q in ((-dx, ax - x0), (dx, x1 - ax), (-dy, ay - y0), (dy, y1 - ay)):
        if p == 0:
            if q < 0: return False
        else:
            t = q / p
            if p < 0:
                if t > t1: return False
                t0 = max(t0, t)
            else:
                if t < t0: return False
                t1 = min(t1, t)
    return True
def rect_hit(a, c): return a[0] < c[2] and c[0] < a[2] and a[1] < c[3] and c[1] < a[3]
def grow(r, g): return (r[0] - g, r[1] - g, r[2] + g, r[3] + g)
def bbox_mm(bb): return (M(bb.GetLeft()), M(bb.GetTop()), M(bb.GetRight()), M(bb.GetBottom()))

# ---- obstacles, per side ----------------------------------------------------------------------------------------
SIDES = {pcbnew.F_SilkS: pcbnew.F_Cu, pcbnew.B_SilkS: pcbnew.B_Cu}
CELL = 4.0
class Grid:
    def __init__(self): self.c = {}
    def keys(self, r):
        for i in range(int(math.floor(r[0] / CELL)), int(math.floor(r[2] / CELL)) + 1):
            for j in range(int(math.floor(r[1] / CELL)), int(math.floor(r[3] / CELL)) + 1): yield (i, j)
    def add(self, r, item):
        for k in self.keys(r): self.c.setdefault(k, []).append(item)
    def near(self, r):
        seen = set()
        for k in self.keys(r):
            for it in self.c.get(k, ()):
                if id(it) not in seen: seen.add(id(it)); yield it
obst = {s: Grid() for s in SIDES}      # ('rect', r) or ('seg', ax, ay, bx, by, halfwidth)
body = {s: Grid() for s in SIDES}      # other parts' courtyards, a soft obstacle
def add_rect(side, r, tag):
    it = ('rect', r, tag); obst[side].add(r, it)
def add_seg(side, ax, ay, bx, by, hw, tag):
    r = (min(ax, bx) - hw, min(ay, by) - hw, max(ax, bx) + hw, max(ay, by) + hw)
    obst[side].add(r, ('seg', ax, ay, bx, by, hw, tag))
def filled(g):
    for n in ('IsSolidFill', 'IsFilled'):
        if hasattr(g, n): return getattr(g, n)()
    return False
def add_shape(side, g, tag):
    w = M(g.GetWidth()) / 2 if g.GetWidth() > 0 else 0.0
    sh = g.GetShape()
    if sh == pcbnew.SHAPE_T_SEGMENT:
        add_seg(side, M(g.GetStart().x), M(g.GetStart().y), M(g.GetEnd().x), M(g.GetEnd().y), w, tag)
    elif sh == pcbnew.SHAPE_T_RECT and not filled(g):
        x0, y0, x1, y1 = M(g.GetStart().x), M(g.GetStart().y), M(g.GetEnd().x), M(g.GetEnd().y)
        for a, c in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))): add_seg(side, *a, *c, w, tag)
    elif sh == pcbnew.SHAPE_T_CIRCLE and not filled(g):
        cx, cy = M(g.GetCenter().x), M(g.GetCenter().y); r = M(g.GetRadius())
        pts = [(cx + r * math.cos(2 * math.pi * k / 24), cy + r * math.sin(2 * math.pi * k / 24)) for k in range(25)]
        for a, c in zip(pts, pts[1:]): add_seg(side, *a, *c, w, tag)
    elif sh == pcbnew.SHAPE_T_POLY and not filled(g):
        ps = g.GetPolyShape()
        if ps.OutlineCount():
            o = ps.Outline(0); pts = [(M(o.CPoint(k).x), M(o.CPoint(k).y)) for k in range(o.PointCount())]
            for a, c in zip(pts, pts[1:] + pts[:1]): add_seg(side, *a, *c, w, tag)
    else:   # arcs, filled shapes, beziers: their box
        add_rect(side, grow(bbox_mm(g.GetBoundingBox()), 0), tag)

for f in b.GetFootprints():
    ref = f.GetReference()
    for p in f.Pads():
        for side, cu in SIDES.items():
            if p.IsOnLayer(cu) or p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH):
                add_rect(side, grow(bbox_mm(p.GetBoundingBox()), MASK), 'pad ' + ref)
    for g in f.GraphicalItems():
        if g.GetLayer() in SIDES and g.GetClass() == 'PCB_SHAPE': add_shape(g.GetLayer(), g, 'outline ' + ref)
        if g.GetLayer() in SIDES and g.GetClass() in ('PCB_TEXT',) and g.IsVisible(): add_rect(g.GetLayer(), bbox_mm(g.GetBoundingBox()), 'text ' + ref)
    for fld in (f.Value(),):
        if fld.IsVisible() and fld.GetLayer() in SIDES: add_rect(fld.GetLayer(), bbox_mm(fld.GetBoundingBox()), 'value ' + ref)
    r = f.Reference()
    if r.IsVisible() and r.GetLayer() in SIDES and ref not in want: add_rect(r.GetLayer(), bbox_mm(r.GetBoundingBox()), 'ref ' + ref)
    for side, cu in SIDES.items():
        cy = f.GetCourtyard(pcbnew.F_CrtYd if cu == pcbnew.F_Cu else pcbnew.B_CrtYd)
        if cy.OutlineCount(): body[side].add(bbox_mm(cy.BBox()), (bbox_mm(cy.BBox()), ref))
for g in b.GetDrawings():
    if g.GetLayer() in SIDES:
        if g.GetClass() == 'PCB_SHAPE': add_shape(g.GetLayer(), g, 'board shape')
        elif g.GetClass() in ('PCB_TEXT', 'PCB_TEXTBOX'): add_rect(g.GetLayer(), bbox_mm(g.GetBoundingBox()), 'board text')

for g in b.GetDrawings():      # mask openings drawn on the board (the camera heatsink pad): bare copper under them
    for side, mk in ((pcbnew.F_SilkS, pcbnew.F_Mask), (pcbnew.B_SilkS, pcbnew.B_Mask)):
        if g.GetLayer() == mk: add_rect(side, bbox_mm(g.GetBoundingBox()), 'mask opening')
def clear(side, r, own):
    rr = grow(r, CLR)
    for it in obst[side].near(rr):
        if it[0] == 'rect':
            if rect_hit(rr, it[1]): return False
        else:
            _, ax, ay, bx, by, hw, tag = it
            if tag.endswith(' ' + own) and tag.startswith('outline'):    # own outline: keep CLR as well
                pass
            if seg_hits_rect(ax, ay, bx, by, grow(rr, hw)): return False
    # board edge
    for (x, y) in ((r[0], r[1]), (r[2], r[1]), (r[0], r[3]), (r[2], r[3])):
        if not inside(x, y): return False
    re_ = grow(r, EDGE)
    for (x1, y1), (x2, y2) in OSEG:
        if seg_hits_rect(x1, y1, x2, y2, re_): return False
    return True
def over_body(side, r, own):
    for (cb, ref) in body[side].near(r):
        if ref != own and rect_hit(r, cb): return True
    return False

# ---- place them ---------------------------------------------------------------------------------------------
placed = moved = shrunk = hidden = 0
log = []
order = sorted(want, key=lambda r: -(M(fps[r].GetBoundingBox(False, False).GetWidth()) * M(fps[r].GetBoundingBox(False, False).GetHeight())))
for ref in order:
    f = fps[ref]; t = f.Reference()
    side = t.GetLayer() if t.GetLayer() in SIDES else (pcbnew.F_SilkS if f.GetLayer() == pcbnew.F_Cu else pcbnew.B_SilkS)
    cu = SIDES[side]
    pads = [p for p in f.Pads() if p.IsOnLayer(cu) or p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
    if not inside(M(f.GetPosition().x), M(f.GetPosition().y)):          # a part parked outside the board
        t.SetVisible(False); hidden += 1; log.append((ref, 'hidden (outside the board)')); continue
    box = bbox_mm(f.GetBoundingBox(False, False)) if not pads else None
    if pads:
        rs = [bbox_mm(p.GetBoundingBox()) for p in pads]
        box = (min(r[0] for r in rs), min(r[1] for r in rs), max(r[2] for r in rs), max(r[3] for r in rs))
    cx, cy_ = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
    old = (t.GetPosition(), t.GetTextAngle(), t.GetTextHeight(), t.GetTextWidth(), t.GetTextThickness(), t.GetHorizJustify(), t.GetVertJustify())
    t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER); t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)   # its position is then its middle
    best = None
    for si, (h, th) in enumerate(SIZES):
        t.SetTextSize(pcbnew.VECTOR2I(MM(h), MM(h))); t.SetTextThickness(MM(th))
        for ang in (0, 90):
            t.SetTextAngleDegrees(ang)
            t.SetPosition(V(cx, cy_)); tb = bbox_mm(t.GetBoundingBox())
            tw, tht = tb[2] - tb[0], tb[3] - tb[1]
            cands = [(cx, cy_)]                       # on the part's own body, between its pads
            for gap in (0.2, 0.35, 0.5, 0.7, 1.0, 1.4, 2.0, 2.8):
                for slide in (0, -0.4, 0.4, -0.8, 0.8, -1.3, 1.3, -2.0, 2.0, -3.0, 3.0):
                    cands += [(cx + slide, box[1] - gap - tht / 2), (cx + slide, box[3] + gap + tht / 2),
                              (box[0] - gap - tw / 2, cy_ + slide), (box[2] + gap + tw / 2, cy_ + slide)]
            for (x, y) in cands:
                r = (x - tw / 2, y - tht / 2, x + tw / 2, y + tht / 2)
                if not clear(side, r, ref): continue
                cost = math.hypot(x - cx, y - cy_) + 2.5 * si + (1.5 if (x, y) == (cx, cy_) else 0) + (0.4 if (ang == 90) != (box[3] - box[1] > box[2] - box[0]) else 0)
                if over_body(side, r, ref): cost += 6.0
                if best is None or cost < best[0]: best = (cost, x, y, ang, h, th, r)
    if best is None:
        t.SetPosition(old[0]); t.SetTextAngle(old[1]); t.SetTextSize(pcbnew.VECTOR2I(old[3], old[2])); t.SetTextThickness(old[4]); t.SetHorizJustify(old[5]); t.SetVertJustify(old[6])
        t.SetVisible(False); hidden += 1; log.append((ref, 'hidden (no clear place)')); continue
    _, x, y, ang, h, th, r = best
    t.SetTextSize(pcbnew.VECTOR2I(MM(h), MM(h))); t.SetTextThickness(MM(th)); t.SetTextAngleDegrees(ang); t.SetPosition(V(x, y))
    t.SetVisible(True)
    add_rect(side, bbox_mm(t.GetBoundingBox()), 'ref ' + ref)
    moved += 1
    if h < SIZES[0][0]: shrunk += 1
    log.append((ref, 'moved to %.2f, %.2f, %d deg, %.1f mm' % (x, y, ang, h)))

# the reminder on Cmts.User for the radar note is done (the note is on the silk)
for g in list(b.GetDrawings()):
    if g.GetClass() == 'PCB_TEXT' and g.GetText().startswith('TO DO BEFORE THE JLC ORDER: add a silkscreen note beside R113'):
        b.Remove(g); log.append(('-', 'removed the done reminder about the R113/R114 note'))
pcbnew.SaveBoard(path, b)
print('references placed: %d (%d at 0.8 mm), hidden: %d' % (moved, shrunk, hidden))
for r, s in log:
    if 'hidden' in s or 'removed' in s: print('  ', r, s)
