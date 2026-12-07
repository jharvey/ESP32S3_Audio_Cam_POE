# Frames for three videos of the case.
#   python render_video.py assembly|finished|office <frames-dir> [board.vtp] [--every N] [--size WxH] [--part i/n] [--at t1,t2,...]
# assembly: the room case is put together ON THE WALL: the cable hangs out of a hole in the wall, the back plate is
#           screwed on over it, the cell goes onto the back of the board, the board onto its posts, the plug into the
#           jack and the spare cable back into the wall, the front cover onto its hooks, the screw from below, the use
#           card from the top. A light-switch plate (70 x 114 mm) is on the wall beside it for scale.
# finished: the closed room case on the wall: a slow swing, the lid over the red button opening and closing, then the
#           unit off the wall and turned round to show its back, then back on the wall.
# office:   the short office and mobile case on a desk beside the room case: the cable plugging in from below, a full
#           turn, then its back (closed, speaker grille, feet). A banana and a bank card lie beside it for scale.
# --part i/n renders every n-th frame starting at i (run n of them side by side); --at renders only the named seconds.
# Reads the parts case_clam.py wrote (STL, case coordinates in mm: x right, y up the face, z out of the front, z = 0 at
# the board's front face) and its points.json (where the screws, the hinge, the jack ... are): CASE_PARTS (room case,
# default out_clam, built WITHOUT CASE_KNOCK: the cable goes into the wall) and CASE_PARTS_DESK (default
# out_clam_office). board.vtp is the board with its parts, made by glb2vtp.py from "kicad-cli pcb export glb"; without
# it the plain board stand-in is shown. Uses VTK (comes with CadQuery).
# Writes f00000.jpg ... and captions.txt (start|end|text) into the frames folder; make_mp4.sh makes the mp4.
import json, math, os, sys
import vtk

MODE, OUT = sys.argv[1], sys.argv[2]
BOARD = next((a for a in sys.argv[3:] if a.endswith(".vtp")), None)
EVERY = int(sys.argv[sys.argv.index("--every") + 1]) if "--every" in sys.argv else 1
W, H = (int(v) for v in (sys.argv[sys.argv.index("--size") + 1] if "--size" in sys.argv else "1920x1080").split("x"))
here = os.path.dirname(os.path.abspath(__file__))
PARTS = os.environ.get("CASE_PARTS", os.path.join(here, "out_clam"))
PARTS_DESK = os.environ.get("CASE_PARTS_DESK", os.path.join(here, "out_clam_office"))
PART = [int(v) for v in sys.argv[sys.argv.index("--part") + 1].split("/")] if "--part" in sys.argv else [0, 1]
AT = [float(v) for v in sys.argv[sys.argv.index("--at") + 1].split(",")] if "--at" in sys.argv else None
CARD = os.environ.get("CASE_CARD", os.path.join(here, "card", "use_card_front.png"))
FPS = 30
os.makedirs(OUT, exist_ok=True)
RP = json.load(open(os.path.join(PARTS, "points.json")))          # the room case's points
ZB = RP["z_back"]                                                 # the back of the case: the wall, or the desk
ON_WALL = MODE != "office"                                        # assembly and finished: upright on a wall (y is up)

beige, grey, dark, black = (0.87, 0.80, 0.66), (0.80, 0.80, 0.78), (0.30, 0.31, 0.34), (0.05, 0.05, 0.05)
steel, white = (0.72, 0.73, 0.76), (0.96, 0.96, 0.94)
FLOOR_Z = ZB - 1.55                                # office video: the desk top (the desk case stands on feet 1.5 mm high)
KEEP = []


def mesh_actor(src, color, opacity=1.0, flat=False, feature=40):
    n = vtk.vtkPolyDataNormals(); n.SetInputConnection(src.GetOutputPort()); n.SetFeatureAngle(feature)
    m = vtk.vtkPolyDataMapper(); m.SetInputConnection(n.GetOutputPort()); m.ScalarVisibilityOff()
    a = vtk.vtkActor(); a.SetMapper(m); p = a.GetProperty(); p.SetColor(*color); p.SetOpacity(opacity)
    if flat: p.LightingOff()
    else: p.SetAmbient(0.22); p.SetDiffuse(0.8); p.SetSpecular(0.12); p.SetSpecularPower(20)
    KEEP.append((src, n)); return a


DIR = PARTS                                        # the folder stl() reads from (set per unit)


def stl(name, color, **kw):
    r = vtk.vtkSTLReader(); r.SetFileName(os.path.join(DIR, name + ".stl")); r.Update()
    return mesh_actor(r, color, **kw)


def clear(name, color=(0.42, 0.74, 0.96), opacity=0.5):   # a clear part: tinted, with its edges drawn so it is seen
    r = vtk.vtkSTLReader(); r.SetFileName(os.path.join(DIR, name + ".stl")); r.Update()
    a = mesh_actor(r, color, opacity=opacity); a.GetProperty().SetSpecular(0.5); a.GetProperty().SetSpecularPower(40)
    fe = vtk.vtkFeatureEdges(); fe.SetInputConnection(r.GetOutputPort()); fe.BoundaryEdgesOff(); fe.NonManifoldEdgesOff(); fe.ManifoldEdgesOff(); fe.FeatureEdgesOn(); fe.SetFeatureAngle(30); fe.ColoringOff()
    m = vtk.vtkPolyDataMapper(); m.SetInputConnection(fe.GetOutputPort()); m.ScalarVisibilityOff()
    e = vtk.vtkActor(); e.SetMapper(m); e.GetProperty().SetColor(0.10, 0.36, 0.62); e.GetProperty().SetLineWidth(2.5); e.GetProperty().LightingOff()
    KEEP.append((r, fe)); return [a, e]


def box(x0, x1, y0, y1, z0, z1, color, **kw):
    c = vtk.vtkCubeSource(); c.SetBounds(x0, x1, y0, y1, z0, z1); return mesh_actor(c, color, **kw)


def rod(p0, p1, r, color, sides=40, **kw):         # a round bar from p0 to p1 (sides=6: a hexagon, so a turn is seen)
    ls = vtk.vtkLineSource(); ls.SetPoint1(*p0); ls.SetPoint2(*p1)
    tube = vtk.vtkTubeFilter(); tube.SetInputConnection(ls.GetOutputPort()); tube.SetRadius(r); tube.SetNumberOfSides(sides); tube.CappingOn()
    KEEP.append(ls); return mesh_actor(tube, color, feature=50 if sides > 8 else 20, **kw)


def disc(x, y, z, r_in, r_out, color, res=120, **kw):   # a flat ring facing the room
    d = vtk.vtkDiskSource(); d.SetInnerRadius(r_in); d.SetOuterRadius(r_out); d.SetCircumferentialResolution(res); d.SetRadialResolution(1)
    a = mesh_actor(d, color, **kw); a.SetPosition(x, y, z); return a


def board_actors():
    if not BOARD:
        return [stl("board_standin", (0.10, 0.30, 0.16))]
    r = vtk.vtkXMLPolyDataReader(); r.SetFileName(BOARD); r.Update()
    b = r.GetOutput().GetBounds()
    # the GLB is in metres, y up, the board's front towards +y: turn it into case coordinates
    t = vtk.vtkTransform(); t.PostMultiply()
    ext = [b[1] - b[0], b[3] - b[2], b[5] - b[4]]
    if max(ext) < 5: t.Scale(1000, 1000, 1000)
    thin = ext.index(min(ext))
    if thin == 1: t.RotateX(90)                    # y up -> z up
    f = vtk.vtkTransformPolyDataFilter(); f.SetTransform(t); f.SetInputConnection(r.GetOutputPort()); f.Update()
    n = vtk.vtkPolyDataNormals(); n.SetInputConnection(f.GetOutputPort()); n.SetFeatureAngle(40)
    m = vtk.vtkPolyDataMapper(); m.SetInputConnection(n.GetOutputPort()); m.SetScalarModeToUseCellData(); m.ScalarVisibilityOn()
    a = vtk.vtkActor(); a.SetMapper(m); a.GetProperty().SetAmbient(0.3); a.GetProperty().SetDiffuse(0.8)
    KEEP.append((r, f, n))
    a.BOARD_SHIFT = BOARD_SHIFT if BOARD_SHIFT else (0, 0, 0)   # the board's own corner to the case's (x 0..100, top edge at y 0)
    return [a]


BOARD_SHIFT = tuple(float(v) for v in os.environ.get("BOARD_SHIFT", "-50,50,-1.6").split(","))   # (in the GLB the board's BACK is at z 0: its front face goes to z 0 here)


def card_face(png):                               # the printed use card in its holder; the print keeps its shape
    r = vtk.vtkSTLReader(); r.SetFileName(os.path.join(DIR, "use_card.stl")); r.Update(); cb = r.GetOutput().GetBounds()
    pr = vtk.vtkPNGReader(); pr.SetFileName(png); pr.Update(); d = pr.GetOutput().GetDimensions()
    t = vtk.vtkTexture(); t.SetInputConnection(pr.GetOutputPort()); t.InterpolateOn()
    z = cb[5] + 0.05; cw, ch = cb[1] - cb[0], cb[3] - cb[2]; k = min(cw / d[0], ch / d[1]); mx, my = (cw - k * d[0]) / 2, (ch - k * d[1]) / 2
    pl = vtk.vtkPlaneSource(); pl.SetOrigin(cb[0] + mx, cb[2] + my, z); pl.SetPoint1(cb[1] - mx, cb[2] + my, z); pl.SetPoint2(cb[0] + mx, cb[3] - my, z)
    m = vtk.vtkPolyDataMapper(); m.SetInputConnection(pl.GetOutputPort())
    a = vtk.vtkActor(); a.SetMapper(m); a.SetTexture(t); a.GetProperty().SetAmbient(0.75); a.GetProperty().SetDiffuse(0.3)
    KEEP.append((pr, pl)); return [stl("use_card", white), a]


# ---- things for scale ------------------------------------------------------------------------------------------
def banana(cx, cy, length=190.0, bend_r=150.0, fat=17.0, turn=0.0):   # lying on the desk
    half = length / 2 / bend_r; pts = vtk.vtkPoints(); rad = vtk.vtkDoubleArray(); rad.SetName("r"); N = 60
    for i in range(N + 1):
        u = i / N; a = -half + 2 * half * u
        s = math.sin(math.pi * u) ** 0.55                       # thick in the middle, thin at both ends
        r = max(3.0, fat * (0.25 + 0.75 * s))
        if u > 0.955: r = 4.2                                   # the stem
        x, y = bend_r * math.sin(a), bend_r * (1 - math.cos(a))
        ct, st = math.cos(turn), math.sin(turn)
        pts.InsertNextPoint(cx + x * ct - y * st, cy + x * st + y * ct, FLOOR_Z + fat); rad.InsertNextValue(r)
    line = vtk.vtkPolyLine(); line.GetPointIds().SetNumberOfIds(N + 1)
    for i in range(N + 1): line.GetPointIds().SetId(i, i)
    cells = vtk.vtkCellArray(); cells.InsertNextCell(line)
    col = vtk.vtkUnsignedCharArray(); col.SetName("c"); col.SetNumberOfComponents(3)
    for i in range(N + 1):
        u = i / N
        col.InsertNextTuple3(*((70, 50, 25) if u < 0.02 else (150, 140, 60) if u > 0.955 else (112, 92, 40) if u > 0.94 else (240, 205, 55)))
    pd = vtk.vtkPolyData(); pd.SetPoints(pts); pd.SetLines(cells); pd.GetPointData().AddArray(rad); pd.GetPointData().SetActiveScalars("r")
    tube = vtk.vtkTubeFilter(); tube.SetInputData(pd); tube.SetNumberOfSides(28); tube.SetVaryRadiusToVaryRadiusByAbsoluteScalar(); tube.CappingOn()
    pd.GetPointData().AddArray(col)
    tube.Update(); out = tube.GetOutput(); out.GetPointData().SetActiveScalars("c")
    n = vtk.vtkPolyDataNormals(); n.SetInputData(out); n.SetFeatureAngle(80)
    m = vtk.vtkPolyDataMapper(); m.SetInputConnection(n.GetOutputPort()); m.SetScalarModeToUsePointFieldData(); m.SelectColorArray("c"); m.ScalarVisibilityOn()
    a = vtk.vtkActor(); a.SetMapper(m); a.GetProperty().SetAmbient(0.3); a.GetProperty().SetDiffuse(0.8); a.GetProperty().SetSpecular(0.1)
    KEEP.append((tube, n, pd)); return [a]


def bank_card(x0, y0):                            # ISO ID-1: 85.6 x 53.98 x 0.76 mm, lying on the desk
    z = FLOOR_Z
    return [box(x0, x0 + 85.6, y0, y0 + 54.0, z, z + 0.8, (0.13, 0.30, 0.58)),
            box(x0 + 9, x0 + 21, y0 + 24, y0 + 33.5, z + 0.8, z + 0.9, (0.85, 0.70, 0.30)),       # chip
            box(x0 + 9, x0 + 60, y0 + 11, y0 + 14, z + 0.8, z + 0.88, (0.85, 0.87, 0.92)),         # number line
            box(x0 + 9, x0 + 40, y0 + 5, y0 + 7.5, z + 0.8, z + 0.88, (0.70, 0.75, 0.85))]


SWITCH_W, SWITCH_H = 70.0, 114.0                   # a US single-gang toggle switch plate (2.75 x 4.5 in)


def switch_plate(cx, cy):                          # on the wall, with its toggle and two screws
    z = ZB
    tg = box(cx - 3.2, cx + 3.2, cy - 4.5, cy + 4.5, z + 3.0, z + 16.0, (0.98, 0.98, 0.97)); tg.SetUserTransform(xform([("rx", 28, cy, z + 4.0)]))
    return [box(cx - SWITCH_W / 2, cx + SWITCH_W / 2, cy - SWITCH_H / 2, cy + SWITCH_H / 2, z, z + 4.5, white),
            box(cx - 5.0, cx + 5.0, cy - 12.0, cy + 12.0, z + 4.5, z + 4.8, (0.78, 0.78, 0.76)), tg,
            rod((cx, cy + 30.15, z + 4.5), (cx, cy + 30.15, z + 5.3), 2.6, (0.90, 0.90, 0.88)), rod((cx, cy - 30.15, z + 4.5), (cx, cy - 30.15, z + 5.3), 2.6, (0.90, 0.90, 0.88))]


# ---- the cable: a blue tube through way points, and the plug at its end ---------------------------------------------
BLUE = (0.10, 0.33, 0.72)
JX, JY, JZ = RP["jack"]                            # J9: middle of its mouth, which looks down the face
PLUG_IN = 24.7                                     # the plug's tail (where the cable leaves its boot) is this far below the mouth when it is in


class Cable:
    def __init__(self):
        self.p = vtk.vtkPoints(); self.p.SetNumberOfPoints(9)
        self.sp = vtk.vtkParametricSpline(); self.sp.SetPoints(self.p)
        self.fs = vtk.vtkParametricFunctionSource(); self.fs.SetParametricFunction(self.sp); self.fs.SetUResolution(200)
        tube = vtk.vtkTubeFilter(); tube.SetInputConnection(self.fs.GetOutputPort()); tube.SetRadius(2.7); tube.SetNumberOfSides(24); tube.CappingOn()
        self.tube = mesh_actor(tube, BLUE, feature=80)
        # the plug, in its own coordinates: its tail at the origin, its nose along +y, its latch on +z
        self.plug = [rod((0, 0, 0), (0, 9.0, 0), 3.7, BLUE), box(-5.85, 5.85, 8.5, 30.7, -4.0, 4.0, (0.86, 0.90, 0.93)), box(-2.0, 2.0, 6.5, 23.7, 4.0, 5.2, (0.86, 0.90, 0.93))]
        self.acts = [self.tube] + self.plug
        for a in self.acts: ren.AddActor(a)

    def set(self, pts, turn, after=()):            # pts: 9 way points, the plug's tail first; turn: the plug's nose, degrees from "up" towards the room
        for i, q in enumerate(pts): self.p.SetPoint(i, *q)
        self.p.Modified(); self.sp.Modified(); self.fs.Modified()
        self.tube.SetUserTransform(xform(list(after)))
        for a in self.plug: a.SetUserTransform(xform([("rx", turn, 0, 0), ("t",) + tuple(pts[0])] + list(after)))

    def show(self, on):
        for a in self.acts: a.SetVisibility(1 if on else 0)


def mix(a, b, u):                                  # between two cable shapes (way points, turn)
    return [tuple(p + (q - p) * u for p, q in zip(pa, pb)) for pa, pb in zip(a[0], b[0])], a[1] + (b[1] - a[1]) * u


class Unit:
    def __init__(self, parts, png, shift=0.0, drop=0.0):
        global DIR
        DIR = parts; self.shift, self.drop = shift, drop
        P = self.P = json.load(open(os.path.join(parts, "points.json"))); self.desk = P["desk"]
        self.x0, self.x1, self.yb, self.yt = P["box"]; self.cx, self.cy = (self.x0 + self.x1) / 2, (self.yb + self.yt) / 2
        zf, zb = P["z_floor"], P["z_back"]; bx, by, bz, br, bl = P["battery"]; lx, lz = P["lock"]
        self.items = {
            "back": [stl("clam_back", grey), stl("servo_standin", (0.15, 0.25, 0.55)), stl("pad_closed", (0.95, 0.55, 0.10))],
            "battery": [rod((bx, by - bl / 2, bz), (bx, by + bl / 2, bz), br, (0.15, 0.45, 0.70)), rod((bx, by + bl / 2, bz), (bx, by + bl / 2 + 1.1, bz), 3.0, (0.80, 0.80, 0.82))],
            "board": board_actors(),
            "plate": [stl("inner_plate", (0.93, 0.93, 0.90))],
            "cover": [stl("clam_cover", beige), stl("paint", black, flat=True), stl("display_window", (0.12, 0.05, 0.05), opacity=0.38), stl("clam_buttons", dark),
                      stl("red_at", (0.80, 0.22, 0.18)), stl("lid_clip_left", beige), stl("lid_clip_right", beige)] + clear("led_window", opacity=0.6),
            "screw": [rod((lx, self.yb + 11.5, lz), (lx, self.yb + 1.4, lz), 1.5, steel), rod((lx, self.yb + 1.4, lz), (lx, self.yb - 0.3, lz), 2.75, steel, sides=6)],
            "lid": clear("lid"),
        }
        spk = stl("speaker_standin", (0.10, 0.10, 0.11))
        if self.desk:                              # desk case: the speaker is on the back plate, and it stands on four feet
            self.items["back"] += [spk, stl("feet_standin", (0.12, 0.12, 0.13))]
        else:                                      # room case: the speaker is in the front cover; the use card is on it
            self.items["cover"].append(spk); self.items["card"] = card_face(png)
        for i, (x, y) in enumerate(P["wall_screws"]):   # pan head in its recess, the shaft in the wall
            self.items["ws%d" % i] = [rod((x, y, zf - 0.8), (x, y, zf + 1.9), 4.0, steel, sides=24), rod((x, y, zb - 26.0), (x, y, zf - 0.8), 2.0, steel)]
        for i, (x, y) in enumerate(P["posts"]):         # the board's screws
            self.items["bs%d" % i] = [rod((x, y, 0.0), (x, y, 2.0), 2.8, steel, sides=24), rod((x, y, -9.0), (x, y, 0.0), 1.4, steel)]
        for acts in self.items.values():
            for a in acts: ren.AddActor(a)

    def pose(self, local=None, glob=(), hide=()):
        local = local or {}
        for name, acts in self.items.items():
            for a in acts:
                ops = list(local.get(name, ())) + list(glob) + [("t", self.shift, 0, self.drop)]
                s = getattr(a, "BOARD_SHIFT", None)
                if s: ops = [("t",) + tuple(s)] + ops
                a.SetUserTransform(xform(ops)); a.SetVisibility(0 if name in hide else 1)

    def turned(self, f, lift, zc):                 # turned round its upright middle line (f = 1: its back to the front), lift mm towards the viewer
        return [("ry", 180 * f, self.cx, zc), ("t", 0, 0, lift)]


def xform(ops):   # ("t", dx, dy, dz) | ("rx", degrees, y, z): about a line along x | ("ry", degrees, x, z): along y | ("rz", degrees, x, y): along z
    t = vtk.vtkTransform(); t.PostMultiply()
    for o in ops:
        if o[0] == "t": t.Translate(o[1], o[2], o[3])
        elif o[0] == "rx": t.Translate(0, -o[2], -o[3]); t.RotateX(o[1]); t.Translate(0, o[2], o[3])
        elif o[0] == "ry": t.Translate(-o[2], 0, -o[3]); t.RotateY(o[1]); t.Translate(o[2], 0, o[3])
        else: t.Translate(-o[2], -o[3], 0); t.RotateZ(o[1]); t.Translate(o[2], o[3], 0)
    return t


def ease(u):
    u = min(1.0, max(0.0, u)); return u * u * (3 - 2 * u)


def r(t, a, b): return ease((t - a) / (b - a))


# ---- scene ------------------------------------------------------------------------------------------------------
ren = vtk.vtkRenderer(); ren.SetBackground(0.93, 0.94, 0.96); ren.SetBackground2(0.72, 0.76, 0.82); ren.GradientBackgroundOn()
win = vtk.vtkRenderWindow(); win.SetOffScreenRendering(1); win.SetSize(W, H); win.SetMultiSamples(int(os.environ.get("MSAA", "8"))); win.AddRenderer(ren)
if ON_WALL:
    co = RP["cable_opening"]                       # the hole in the wall is behind the back plate's cable opening
    HOLE = ((co[0] + co[1]) / 2, (co[2] + co[3]) / 2); HOLE_R = 11.0
    wall = disc(HOLE[0], HOLE[1], ZB - 0.05, HOLE_R, 9000.0, (0.95, 0.91, 0.82)); wall.GetProperty().SetSpecular(0); ren.AddActor(wall)   # light warm paint
    cs = vtk.vtkCylinderSource(); cs.SetRadius(HOLE_R); cs.SetHeight(70.0); cs.SetResolution(60); cs.CappingOff()      # the inside of the hole
    hole = mesh_actor(cs, (0.20, 0.17, 0.14), flat=True); hole.SetUserTransform(xform([("rx", 90, 0, 0), ("t", HOLE[0], HOLE[1], ZB - 35.05)])); ren.AddActor(hole)
    ren.AddActor(disc(HOLE[0], HOLE[1], ZB - 70.0, 0.0, HOLE_R + 0.5, (0.07, 0.06, 0.05), flat=True))
    for x, y in RP["wall_screws"]: ren.AddActor(disc(x, y, ZB - 0.03, 0.0, 2.4, (0.25, 0.22, 0.20), res=24, flat=True))   # the four drilled holes
    SWITCH_AT = (RP["box"][1] + 40.0 + SWITCH_W / 2, (RP["box"][2] + RP["box"][3]) / 2)
    for a in switch_plate(*SWITCH_AT): ren.AddActor(a)
    room = Unit(PARTS, CARD); desk = None
else:
    table = vtk.vtkPlaneSource(); table.SetOrigin(-6000, -6000, FLOOR_Z - 0.05); table.SetPoint1(6000, -6000, FLOOR_Z - 0.05); table.SetPoint2(-6000, 6000, FLOOR_Z - 0.05)
    ta = mesh_actor(table, (0.80, 0.72, 0.60)); ta.GetProperty().SetSpecular(0); ren.AddActor(ta)
    for a in banana(205, -150, turn=math.radians(78)) + bank_card(-175.0, -236.0): ren.AddActor(a)
    room = Unit(PARTS, CARD, shift=-150.0, drop=FLOOR_Z - ZB)      # the room case lies flat on the desk
    desk = Unit(PARTS_DESK, CARD)
cable = Cable()
if os.environ.get("PEEL", "0") == "1": ren.SetUseDepthPeeling(1); ren.SetMaximumNumberOfPeels(int(os.environ.get("PEELS", "6"))); ren.SetOcclusionRatio(0.05); win.SetAlphaBitPlanes(1)
if ON_WALL:                                        # the room's own lights, fixed to the wall, so the wall keeps its colour as the camera moves
    ren.AutomaticLightCreationOff()
    for (dx, dy, dz), power in (((-0.45, 0.75, 1.0), 0.80), ((0.9, 0.15, 0.7), 0.50), ((-0.2, -1.0, 0.45), 0.24)):
        lt = vtk.vtkLight(); lt.SetLightTypeToSceneLight(); lt.SetPositional(False); lt.SetFocalPoint(0, 0, 0); lt.SetPosition(dx, dy, dz); lt.SetIntensity(power); ren.AddLight(lt)
else:
    kit = vtk.vtkLightKit(); kit.SetKeyLightIntensity(0.95); kit.SetKeyToFillRatio(2.5); kit.SetKeyToHeadRatio(4); kit.SetKeyLightAngle(50, 25); kit.AddLightsToRenderer(ren)
try:
    if os.environ.get("SSAO") == "0": raise RuntimeError("off")
    ren.SetUseSSAO(True); ren.SetSSAORadius(12.0); ren.SetSSAOBias(0.6); ren.SetSSAOKernelSize(int(os.environ.get("SSAO", "32"))); ren.SetSSAOBlur(True)
except Exception as e:
    print("no SSAO:", e)
cam = ren.GetActiveCamera(); cam.SetViewAngle(28)


def look(az, el, dist, fx, fy, fz):                # az: round the upright line (0 = straight in front), el: from above (+) or below (-)
    a, e = math.radians(az), math.radians(el)
    cam.SetFocalPoint(fx, fy, fz)
    if ON_WALL:                                    # y is up, the wall is behind
        cam.SetPosition(fx + dist * math.cos(e) * math.sin(a), fy + dist * math.sin(e), fz + dist * math.cos(e) * math.cos(a)); cam.SetViewUp(0, 1, 0)
    else:                                          # z is up, the units lie on the desk
        cam.SetPosition(fx + dist * math.cos(e) * math.sin(a), fy - dist * math.cos(e) * math.cos(a), fz + dist * math.sin(e)); cam.SetViewUp(0, 0, 1)
    ren.ResetCameraClippingRange()


def look_keys(keys, t):                            # keys: (time, az, el, dist, fx, fy, fz); eased from one to the next
    v = keys[0][1:] if t <= keys[0][0] else keys[-1][1:]
    for a, b in zip(keys, keys[1:]):
        if a[0] <= t <= b[0]:
            u = ease((t - a[0]) / (b[0] - a[0])); v = [p + (q - p) * u for p, q in zip(a[1:], b[1:])]; break
    look(*v)


w2i = vtk.vtkWindowToImageFilter(); w2i.SetInput(win); w2i.ReadFrontBufferOff()
jw = vtk.vtkJPEGWriter(); jw.SetQuality(95); jw.SetInputConnection(w2i.GetOutputPort())


def snap(k):
    win.Render(); w2i.Modified(); jw.SetFileName(os.path.join(OUT, "f%05d.jpg" % k)); jw.Write()


def inch(mm): return "%.1f" % (mm / 25.4)


RW, RH, RD = RP["box"][1] - RP["box"][0], RP["box"][3] - RP["box"][2], 15.05 - ZB      # the room case, outside (15.05: the lid's hinge posts)
SIZE = "%.0f x %.0f x %.0f mm (%s x %s x %s in)" % (RW, RH, RD, inch(RW), inch(RH), inch(RD))
if ON_WALL:
    hx, hy = HOLE
    IN_WALL = [(hx, hy, ZB - 34.0), (hx, hy, ZB - 64.0)]
    # cable shapes: 9 way points from the plug's tail to inside the wall, and the way the plug points (0 up, 90 at the room, 180 down)
    HANG = ([(hx, hy - 106, -10), (hx, hy - 96, -10), (hx, hy - 66, -10), (hx, hy - 36, -8.5), (hx, hy - 16, -7), (hx, hy - 5, -12), (hx, hy - 0.8, ZB + 3)] + IN_WALL, 180.0)
    PULLED = ([(hx, hy, 62), (hx, hy, 50), (hx, hy, 36), (hx, hy, 22), (hx, hy, 8), (hx, hy, -6), (hx, hy, ZB + 3)] + IN_WALL, 90.0)      # held straight out, for the back plate to go over it
    TY = JY - PLUG_IN                              # the plug's tail when it is in the jack
    SLACK = ([(JX, TY, JZ), (JX, TY - 7.5, JZ + 1.5), (JX - 0.4, TY - 22, 11), (JX - 1.2, TY - 33, 0), (JX - 2.8, TY - 23, -12), (JX - 4.8, TY - 7, -17.5), (hx + 0.3, hy - 2.5, ZB - 2.5)] + IN_WALL, 0.0)
    READY = ([(JX, TY - 24, JZ), (JX, TY - 30, JZ + 1.5), (JX - 0.4, TY - 40, 11), (JX - 1.2, TY - 45, 0), (JX - 2.8, TY - 30, -12), (JX - 4.8, TY - 9, -17.5), (hx + 0.3, hy - 2.5, ZB - 2.5)] + IN_WALL, 0.0)   # just below the jack
    # in the jack, the spare cable pushed back into the wall: down from the plug, round, and up the back plate into the opening
    PLUGGED = ([(JX, TY, JZ), (JX, TY - 4.5, JZ - 0.7), (JX - 0.7, TY - 12, -4.0), (JX - 2.2, TY - 14.5, -11.5), (JX - 3.8, TY - 9.5, -17.6), (JX - 5.0, TY - 0.5, -21.5), (hx + 0.3, hy - 3.0, ZB - 4.5)] + IN_WALL, 0.0)

if MODE == "assembly":
    TOTAL = 66.0
    caps = [(0.0, "The wall: the network cable hangs out of a hole, four screw holes are drilled. A light-switch plate for scale."),
            (4.0, "Back plate: the cable is pulled through its opening and the plate goes flat on the wall"),
            (9.0, "Four screws through the round holes hold it on the wall (or two screws into a wall box)"),
            (13.5, "18650 cell: clips into the holder on the BACK of the board (the board is seen from behind here)"),
            (19.0, "Board R0.1, front side out, goes onto its four posts. Four screws, then a thin cover plate over it."),
            (25.5, "The plug goes up into the jack. The spare cable is pushed back into the wall."),
            (31.5, "Front cover: it hangs on two hooks at the top of the back plate, then swings shut"),
            (40.0, "One screw, from below, holds the cover shut"),
            (44.0, "Use card: slides down into its holder from the top"),
            (48.5, "Clear flip lid over the red LOCKDOWN button, and a clear window over the status light"),
            (53.5, "Headphone jack on the right side. The SD card and USB are inside: take the cover off to reach them."),
            (57.5, "Finished: " + SIZE + ". No cable shows, from either side or from below.")]
    KEYS = [(0, -20, 8, 800, 90, -105, 0), (3.8, 12, 8, 800, 90, -105, 0), (5.0, 34, 14, 640, 70, -100, 30), (8.9, 26, 12, 560, 62, -105, 5),
            (9.8, -22, 10, 560, 50, -78, 0), (13.3, -14, 10, 540, 50, -78, 0), (14.3, 10, 5, 440, 50, -50, 150), (18.8, -10, 5, 420, 50, -50, 150),
            (20.0, 28, 14, 640, 50, -65, 40), (25.2, 22, 14, 560, 50, -65, 10), (26.2, 40, -6, 330, 76, -134, 0), (31.2, 30, -10, 300, 76, -134, -4),
            (32.4, -20, 30, 250, 50, 0, -15), (36.2, -32, 28, 250, 50, 0, -12), (37.3, -58, 10, 620, 45, -78, 10), (39.8, -44, 8, 620, 45, -78, 5),
            (40.8, -12, -40, 330, 40, -148, -10), (43.8, 2, -40, 320, 40, -148, -10), (44.8, -24, 12, 440, 50, -112, 14), (48.3, -16, 12, 430, 50, -112, 12),
            (49.3, -20, 10, 240, 72, -62, 14), (53.3, -8, 10, 230, 72, -62, 12), (54.3, 66, 6, 340, 100, -42, 0), (57.3, 58, 6, 340, 100, -42, 0),
            (58.5, 0, 5, 780, 90, -90, 0), (60.2, -58, 5, 700, 60, -80, 0), (62.4, 58, 5, 700, 60, -80, 0), (64.2, 12, -55, 520, 45, -110, 0), (TOTAL, -12, -55, 520, 45, -110, 0)]
    T_BACK, T_WS, T_BOARD, T_PLUG, T_COVER, T_SCREW, T_CARD = 4.3, 9.3, 13.6, 25.8, 31.6, 40.3, 44.2
    TOP_Y, ZF = RP["hooks"][1] + 1.5, RP["z_floor"]

    def frame(t):
        L, hide = {}, set()
        # the back plate: the cable is held straight out, the plate goes over it to the wall, the cable drops again
        L["back"] = [("t", 0, 0, 210 * (1 - r(t, T_BACK + 1.6, T_BACK + 3.6)))]
        if t < T_BACK + 1.5: hide.add("back")
        for i in range(len(RP["wall_screws"])):
            a = T_WS + 0.3 + 0.7 * i; sd = 1 - r(t, a, a + 1.3)
            L["ws%d" % i] = [("rz", 1440 * sd, RP["wall_screws"][i][0], RP["wall_screws"][i][1]), ("t", 0, 0, 110 * sd)]
            if t < a: hide.add("ws%d" % i)
        # the board: shown from behind, the cell clips in, it turns front side out and goes onto its posts
        f = r(t, T_BOARD + 5.7, T_BOARD + 7.3); e = r(t, T_BOARD, T_BOARD + 1.3); s = r(t, T_BOARD + 7.6, T_BOARD + 9.2)
        board = [("ry", 180 * (1 - f), 50, -0.8), ("t", 0, 330 * (1 - e), 125 * (1 - s))]
        L["board"] = board; L["battery"] = [("t", 0, 0, -75 * (1 - r(t, T_BOARD + 1.9, T_BOARD + 3.9)))] + board
        if t < T_BOARD: hide.update(("board", "battery"))
        for i in range(len(RP["posts"])):
            a = T_BOARD + 9.3 + 0.3 * i; sd = 1 - r(t, a, a + 0.9)
            L["bs%d" % i] = [("rz", 1080 * sd, RP["posts"][i][0], RP["posts"][i][1]), ("t", 0, 0, 80 * sd)]
            if t < a: hide.add("bs%d" % i)
        L["plate"] = [("t", 0, 0, 110 * (1 - r(t, T_BOARD + 10.5, T_BOARD + 11.6)))]
        if t < T_BOARD + 10.5: hide.add("plate")
        # the cable
        if t < T_BACK + 2: c = mix(HANG, PULLED, r(t, T_BACK + 0.2, T_BACK + 1.5))
        elif t < T_PLUG: c = mix(PULLED, HANG, r(t, T_BACK + 3.7, T_BACK + 4.7))
        elif t < T_PLUG + 2.0:
            u = r(t, T_PLUG + 0.2, T_PLUG + 2.0); c = mix(HANG, READY, u); b = 38 * math.sin(math.pi * u)      # the plug swings out towards the room on its way up
            c = ([(x, y, z + b * (1 - i / 6.0)) if i < 6 else (x, y, z) for i, (x, y, z) in enumerate(c[0])], c[1])
        elif t < T_PLUG + 3.4: c = mix(READY, SLACK, r(t, T_PLUG + 2.1, T_PLUG + 3.0))
        else: c = mix(SLACK, PLUGGED, r(t, T_PLUG + 3.5, T_PLUG + 5.2))
        cable.set(*c)
        # the front cover: tilted, down onto the hooks, then swung shut
        # (it is drawn see-through while it goes onto the hooks, so they are seen)
        arr = r(t, T_COVER + 1.5, T_COVER + 3.5); shut = r(t, T_COVER + 5.6, T_COVER + 7.6)
        L["cover"] = [("rx", -24 * (1 - shut), TOP_Y, ZF + 1.5), ("t", 0, 34 * (1 - arr), 190 * (1 - r(t, T_COVER + 1.5, T_COVER + 3.0)))]
        room.items["cover"][0].GetProperty().SetOpacity(0.38 + 0.62 * r(t, T_COVER + 4.5, T_COVER + 5.3))
        L["lid"] = [("rx", -135 * r(t, 50.0, 51.0) * (1 - r(t, 51.9, 52.9)), RP["hinge"][0], RP["hinge"][1])] + L["cover"]
        if t < T_COVER + 1.5: hide.update(("cover", "lid"))
        sd = 1 - r(t, T_SCREW + 0.4, T_SCREW + 2.6)
        L["screw"] = [("ry", 1800 * sd, RP["lock"][0], RP["lock"][1]), ("t", 0, -70 * sd, 0)]
        if t < T_SCREW: hide.add("screw")
        a, b = r(t, T_CARD, T_CARD + 1.5), r(t, T_CARD + 1.7, T_CARD + 3.3)
        L["card"] = [("t", 0, 47 * (1 - b) + 40 * (1 - a), 1.0 * (1 - b) + 160 * (1 - a))]
        if t < T_CARD: hide.add("card")
        room.pose(L, hide=hide); look_keys(KEYS, t)
elif MODE == "finished":
    TOTAL = 45.0
    caps = [(0.0, "The finished intercom, room version, on the wall: " + SIZE + ". Light-switch plate for scale."),
            (9.0, "The clear lid over the red LOCKDOWN button flips up to press it. A clear window covers the status light."),
            (16.5, "Taken off the wall to show its back (cable left out): round holes for the wall screws, and the cable opening"),
            (27.0, "The back plate, taken off and turned round: posts for the board, and at its top the two hooks for the front cover"),
            (36.5, "Back on the wall. No cable shows: it goes from the jack straight into the wall behind the case.")]
    ZC = (ZB + 15.05) / 2
    KEYS = [(0, -36, 8, 600, 75, -75, 0), (4.5, 36, 8, 600, 75, -75, 0), (9.0, -30, 8, 600, 75, -75, 0), (10.2, -22, 12, 260, 70, -64, 14), (16.2, -6, 12, 250, 70, -64, 12),
            (17.4, 0, 8, 700, 60, -75, 60), (20.0, -14, 10, 470, 43, -75, 200), (26.6, 16, 6, 450, 43, -75, 200), (29.3, 0, 10, 600, -30, -72, 260), (30.4, -10, 26, 260, -100, -8, 322), (32.4, 12, 24, 260, -100, -8, 322), (34.0, 0, 12, 560, 20, -72, 220),
            (36.8, -30, 8, 620, 75, -75, 0), (40.5, 40, 8, 620, 75, -75, 0), (42.6, 14, -50, 520, 45, -105, 0), (TOTAL, -10, -50, 520, 45, -105, 0)]

    def frame(t):
        f = r(t, 17.0, 19.6) * (1 - r(t, 34.2, 36.6))
        g1 = r(t, 27.2, 28.0) * (1 - r(t, 33.5, 34.1)); g2 = r(t, 28.0, 29.2) * (1 - r(t, 32.6, 33.5))   # the back plate: pulled off, then turned round beside the unit
        L = {"lid": [("rx", -135 * r(t, 11.2, 12.3) * (1 - r(t, 13.9, 15.0)), RP["hinge"][0], RP["hinge"][1])],
             "back": [("t", 0, 0, -110 * g1), ("ry", -180 * g2, room.cx, ZB - 110), ("t", 150 * g2, 0, 0)]}
        room.pose(L, room.turned(f, 200 * f, ZC), hide=["ws%d" % i for i in range(4)]); cable.show(False); look_keys(KEYS, t)
else:
    TOTAL = 41.0
    DP = desk.P; DH = DP["box"][3] - DP["box"][2]
    caps = [(0.0, "Office and mobile case (right) beside the room case: %.0f mm tall, not %.0f (%s in, not %s). Banana and card for scale." % (DH, RH, inch(DH), inch(RH))),
            (8.0, "The network cable plugs in from below, straight into the jack. It stays in sight; the latch is in reach at the edge."),
            (15.0, "All round: nothing below the board, no use card. Headphone jack on the right side. The speaker is inside, at the back."),
            (25.0, "Its back: closed, no screw holes, no cable opening. Speaker grille in the middle; four small feet let the sound out.")]
    zt = FLOOR_Z + 2.7; TY = JY - PLUG_IN
    LIE = [(JX, TY, JZ), (JX, TY - 12, JZ - 0.6), (JX, TY - 30, JZ - 6), (JX, TY - 52, zt + 7), (JX + 1, TY - 76, zt + 0.6), (JX + 6, TY - 125, zt), (JX + 18, TY - 200, zt), (JX + 30, TY - 300, zt), (JX + 36, TY - 420, zt)]
    AWAY = [(x, y - 75, z) for x, y, z in LIE]
    KEYS = [(0, -30, 32, 720, -20, -80, -10), (7.8, 25, 32, 720, -20, -80, -10), (9.0, 14, 24, 300, 79, -128, -5), (14.6, -12, 27, 300, 79, -128, -5),
            (15.6, 0, 30, 560, 43, -60, -8), (24.8, 360, 30, 560, 43, -60, -8), (26.0, 360, 34, 560, 43, -60, -8), (28.4, 360, 58, 400, 43, -52, 0), (34.5, 386, 46, 400, 43, -52, 0), (TOTAL, 334, 48, 400, 43, -52, 0)]
    ZC = (ZB + 16.65) / 2                           # turned over, it lies on the lid's clips

    def frame(t):
        f = r(t, 26.0, 28.2); u = r(t, 10.0, 11.6) * (1 - r(t, 24.8, 25.8))
        room.pose({}); desk.pose({}, [("ry", 180 * f, desk.cx, ZC), ("t", 0, 0, 75 * math.sin(math.pi * f) - 1.5 * f)])
        cable.set(*mix((AWAY, 0.0), (LIE, 0.0), u)); look_keys(KEYS, t)

for a, text in caps: assert len(text) <= 120 and "%" not in text, (len(text), text)   # one line of the caption bar; make_mp4.sh expands % signs
ks = [int(round(t * FPS)) for t in AT] if AT else [k for k in range(0, int(TOTAL * FPS), EVERY) if (k // EVERY) % PART[1] == PART[0]]
for k in ks:
    frame(k / FPS); snap(k if AT else k // EVERY)
if PART[0] == 0 and not AT:                        # each caption ends one frame before the next begins
    with open(os.path.join(OUT, "captions.txt"), "w") as f:
        for i, (a, text) in enumerate(caps):
            b = caps[i + 1][0] - 1.0 / FPS if i + 1 < len(caps) else TOTAL
            f.write("%.3f|%.3f|%s\n" % (a, b, text))
print("frames:", len(ks), "seconds:", TOTAL)
