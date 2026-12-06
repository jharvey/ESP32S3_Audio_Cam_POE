# Which parts stand higher than a given height above the board's front: their boxes, for the inner cover plate.
# Input: the board exported with its 3D models:
#   kicad-cli pcb export step --subst-models --no-dnp -o board.step ESP32S3_Audio_Cam_POE.kicad_pcb
# Run with the CadQuery python:  python board_tall.py board.step  ->  board_tall.json
# (mm, origin at the board's top-left corner, y down as in KiCad; height above the board's front face)
import json, os, sys
import cadquery as cq
X0, Y0, TOP = 50.0, 50.0, 1.6          # board corner in KiCad, and the z of its front face in the STEP file
MIN_H = 2.0                            # ignore anything lower than this
w = cq.importers.importStep(sys.argv[1])
boxes = []
for s in w.solids().vals():
    b = s.BoundingBox()
    if b.zmax - TOP < MIN_H or b.zmin < -0.2 or (b.xmax - b.xmin) > 90: continue      # low, on the back, or the board itself
    boxes.append([b.xmin - X0, -b.ymax - Y0, b.xmax - X0, -b.ymin - Y0, b.zmax - TOP])
merged = True
while merged:                          # join boxes that touch or overlap (a part is many solids)
    merged = False
    for i in range(len(boxes)):
        for j in range(i + 1, len(boxes)):
            a, c = boxes[i], boxes[j]
            if a[0] <= c[2] + 0.3 and c[0] <= a[2] + 0.3 and a[1] <= c[3] + 0.3 and c[1] <= a[3] + 0.3:
                boxes[i] = [min(a[0], c[0]), min(a[1], c[1]), max(a[2], c[2]), max(a[3], c[3]), max(a[4], c[4])]; del boxes[j]; merged = True; break
        if merged: break
boxes = [[round(v, 2) for v in bx] for bx in sorted(boxes)]
json.dump({"min_h": MIN_H, "boxes": boxes}, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "board_tall.json"), "w"), indent=1)
for bx in boxes: print(bx)
