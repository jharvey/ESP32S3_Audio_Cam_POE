# Board: make every 3D model the board uses a file inside this repo, so the 3D view and STEP export work on any
# machine with only the repo (and its JLCPCB-Kicad-Library submodule).
#   * models from KiCad's own library (${KICAD10_3DMODEL_DIR}, ${KICAD8_3DMODEL_DIR}) are copied into
#     Project_Specific/Libs.pretty/3D/ and the board points there;
#   * models under the plugin folder (${KICAD8_3RD_PARTY}/.../JLCPCB.3dshapes) point at the same file in the
#     JLCPCB-Kicad-Library submodule;
#   * a model whose file exists nowhere is taken off its footprint (printed), if the footprint has another one.
# The board is changed as text (only the model lines), so nothing else in the file moves. Close KiCad first.
# usage (any python 3, from the project folder):
#   python tools/pcb_models_in_repo.py ESP32S3_Audio_Cam_POE.kicad_pcb [KiCad 3dmodels folder]
import os, re, shutil, sys

path = sys.argv[1]
stock = sys.argv[2] if len(sys.argv) > 2 else r"C:\Program Files\KiCad\10.0\share\kicad\3dmodels"
proj = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OWN = "Project_Specific/Libs.pretty/3D"
JLC = "JLCPCB-Kicad-Library/3dmodels/JLCPCB.3dshapes"

s = open(path, encoding="utf-8", newline="").read()
changed, copied, dropped = {}, [], []

def block_end(i):   # index after the bracket that closes the one opened at s[i]
    depth = 0
    for k in range(i, len(s)):
        if s[k] == "(":
            depth += 1
        elif s[k] == ")":
            depth -= 1
            if depth == 0:
                return k + 1
    raise ValueError

def new_path(old):
    m = re.match(r"\$\{KICAD\d+_3DMODEL_DIR\}/(.+)$", old)
    if m:
        src = os.path.join(stock, m.group(1))
        assert os.path.isfile(src), src
        name = os.path.basename(src)
        dst = os.path.join(proj, OWN, name)
        if not os.path.isfile(dst):
            shutil.copyfile(src, dst)
            copied.append(name)
        return "${KIPRJMOD}/%s/%s" % (OWN, name)
    m = re.match(r"\$\{KICAD\d+_3RD_PARTY\}/3dmodels/com_github_CDFER_JLCPCB-Kicad-Library/JLCPCB\.3dshapes/(.+)$", old)
    if m:
        assert os.path.isfile(os.path.join(proj, JLC, m.group(1))), m.group(1)
        return "${KIPRJMOD}/%s/%s" % (JLC, m.group(1))
    m = re.match(r"\$\{KIPRJMOD\}/(.+)$", old)
    assert m, "model path not understood: " + old
    return old if os.path.isfile(os.path.join(proj, m.group(1))) else None

out, pos = [], 0
for m in re.finditer(r'\(model "([^"]+)"', s):
    if m.start() < pos:
        continue
    old = m.group(1)
    new = new_path(old)
    if new is None:   # no such file anywhere: take the model off, with the white space before it
        st = m.start()
        while s[st - 1] in " \t":
            st -= 1
        if s[st - 1] == "\n":
            st -= 2 if s[st - 2] == "\r" else 1
        out.append(s[pos:st]); pos = block_end(m.start())
        dropped.append(old)
    elif new != old:
        out.append(s[pos:m.start(1)] + new); pos = m.end(1)
        changed[old] = changed.get(old, 0) + 1
out.append(s[pos:])
s = "".join(out)

for name in copied:
    print("copied into %s: %s" % (OWN, name))
for old, n in sorted(changed.items()):
    print("%3d x now in the repo: %s" % (n, old))
for old in dropped:
    print("taken off (no such file): " + old)
left = sorted(set(p for p in re.findall(r'\(model "([^"]+)"', s) if not p.startswith("${KIPRJMOD}/")))
assert not left, left
if changed or dropped:
    open(path, "w", encoding="utf-8", newline="").write(s)
    print("saved")
else:
    print("nothing to change")
