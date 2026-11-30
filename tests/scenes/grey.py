"""grey.py: the engine's grey (npce_screen.grey, NPCE_LINE_GREY: hardware-rules.md C-8, the engine's provisional rule),
held to greys worked out here from the rule (scenes.py runs it with --player, and with --prove plants a wrong weight in
a copy of the engine, which must fail). No oracle: the console's greys are UNSOURCED, and Beetle PCE's are recorded
beside the engine's by the `grey` and `line-grey` WITNESS scenes, with no verdict.

The rule: a colour shown with the colour burst off is its brightness by ITU-R BT.601's weights, 0.299 red + 0.587 green
+ 0.114 blue, of the colour as the window shows it (C-1's levels, n x 255 / 7 rounded, for a palette entry), on each
pixel of the picture, the backdrop and the border, where the screen or its line asks for it; an overlay is the game's
and is not the console's picture.

Each scene is played at the console's size (a window pixel a screen pixel) and each point named below is read from the
picture and held to the value worked out here: y = 0.299 r + 0.587 g + 0.114 b on 0-255 levels, written as a whole
level. The GPU writes the shader's float into the picture's 8 bits by its API's own conversion, which need not round
to nearest: Direct3D allows any result within 0.6 of a level of the exact value (and gives 133 for 133.57, where Metal
gives 134), so a grey is held to the whole levels within 0.6 of y: the nearest, and the other only where y is that
near it. A colour not grey must be its levels exactly (they are whole steps of 1/255, which every API converts exactly).
"""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))

W, H, M = 256, 240, 8                   # the picture, and a border of 8 all round
SW, SH = W + 2 * M, H + 2 * M
WEIGHTS = (0.299, 0.587, 0.114)


def level(n):
    """a 3-bit step as the window shows it (picture.c shown(), C-1's reading)"""
    return n * 255 // 7 + (n * 255 % 7 >= 4)


def rgb9(e):
    """a 9-bit colour (C-1: blue bits 0-2, red 3-5, green 6-8) as 0-255 levels"""
    return level(e >> 3 & 7), level(e >> 6 & 7), level(e & 7)


def grey(c):
    """the rule's grey of (r, g, b): its exact value on 0-255, and the whole levels a GPU may write for it (those within
    0.6 of it, Direct3D's conversion tolerance; the nearest first)"""
    y = WEIGHTS[0] * c[0] + WEIGHTS[1] * c[1] + WEIGHTS[2] * c[2]
    return y, sorted((v for v in (int(y), int(y) + 1) if abs(v - y) <= 0.6), key=lambda v: abs(v - y))


def planar8(tex):
    """an 8 x 8 tile's texels in the console's planar format (V-1): 16 little-endian words"""
    out = bytearray()
    for pair in (0, 1):
        for row in tex:
            out += bytes([sum((t >> (2 * pair) & 1) << (7 - x) for x, t in enumerate(row)),
                          sum((t >> (2 * pair + 1) & 1) << (7 - x) for x, t in enumerate(row))])
    return bytes(out)


def planar16(tex):
    """a 16 x 16 cell's texels in the console's planar format (V-12): 16 rows of plane 0, then 1, 2 and 3"""
    out = bytearray(128)
    for p in range(4):
        for y in range(16):
            w = sum((tex[y][x] >> p & 1) << (15 - x) for x in range(16))
            out[(p * 16 + y) * 2], out[(p * 16 + y) * 2 + 1] = w & 255, w >> 8
    return bytes(out)


# the layer's sixteen colours (palette 0; entry 0 the backdrop) and the sprites' (entries 256-271; 256 the border)
BG = [((t * 3) % 8) << 6 | ((t * 5 + 1) % 8) << 3 | (t * 7 + 2) % 8 for t in range(16)]
SP = [((k * 5 + 2) % 8) << 6 | ((k * 3) % 8) << 3 | (k + 4) % 8 for k in range(16)]


def words_hex(ws):
    return b"".join(bytes([w & 255, w >> 8]) for w in ws).hex()


def picture_scene(grey_on, lines):
    """the layer of sixteen bands of solid tiles, 16 pixels each, tile t of colour t (t 0 blank: the backdrop) on lines
    0-159, the backdrop below; fifteen sprites of colours 1-15 side by side on lines 180-195; the border all round"""
    tiles = b"".join(planar8([[t] * 8] * 8) for t in range(16))
    cells = b"".join(planar16([[k + 1] * 16] * 16) for k in range(15))
    mp = [((x // 2) % 16 if y < 20 else 0) for y in range(30) for x in range(32)]
    out = [f"screen {W} {H} 0 {grey_on} 0 {M} {M} {M} {M}", "limits 16 1",
           f"palette 0 {words_hex(BG)}", f"palette 256 {words_hex(SP)}",
           f"tiles 1 8 16 0 16 {tiles.hex()}", f"tiles 2 16 15 0 15 {cells.hex()}",
           f"map 1 32 30 {words_hex(mp)}", "layer 0 1 1 1 0 0 0 0"]
    out += [f"sprite 0 {16 * k} 180 16 16 2 {k} 0 1 0 0 0" for k in range(15)]
    return "\n".join(out + lines) + "\n"


def picture_points(grey_rows, grey_from=None):
    """(x, y) in the screen's pixels -> the colour there, and whether grey: a row is grey where grey_rows holds it (its
    picture line, or -1 for the border's rows above), and on grey_from's (line -> first picture column) from that column"""
    pts = []

    def at(x, y, c, line):
        g = line in grey_rows or (grey_from and line in grey_from and x - M >= grey_from[line])
        pts.append((x, y, c, g))
    at(2, 2, rgb9(SP[0]), -1)                                      # the border above the picture
    for line in (30, 90, 150):
        for t in range(16):                                        # each band; band 0 the backdrop
            at(M + 16 * t + 8, M + line, rgb9(BG[t]), line)
        at(2, M + line, rgb9(SP[0]), line)                         # the left border
        at(SW - 3, M + line, rgb9(SP[0]), line)                    # the right border
    for k in range(15):
        at(M + 16 * k + 8, M + 188, rgb9(SP[k + 1]), 188)          # each sprite
    for line in (200, 210):
        for x in (M + 64, M + 200):
            at(x, M + line, rgb9(BG[0]), line)                     # the backdrop
        at(2, M + line, rgb9(SP[0]), line)
        at(SW - 3, M + line, rgb9(SP[0]), line)
    return pts


IMG = [(17 + 37 * k % 239, 230 - 41 * k % 223, 11 + 59 * k % 241) for k in range(16)]      # 16 bands, full colour
LIST = (0x3C, 0x8A, 0xD2)                                         # a list's triangle


def image_scene():
    """an image in layer 0's place: 16 bands of full colour, 16 pixels each; grey from line 120 on"""
    tex = b"".join(bytes([IMG[x // 16][2], IMG[x // 16][1], IMG[x // 16][0], 255]) for _ in range(H) for x in range(W))
    return "\n".join([f"screen {W} {H} 0 0 0 {M} {M} {M} {M}", f"image 1 {W} {H} 1 {tex.hex()}", "layer_image 0 1",
                      "line 120 18 1"]) + "\n"


def image_points():
    return [(M + 16 * k + 8, M + y, IMG[k], y >= 120) for k in range(16) for y in (60, 180)]


def list_scene():
    """a draw list in layer 0's place: one triangle over the whole picture; grey from line 120 on, by row"""
    c = 0xFF000000 | LIST[0] << 16 | LIST[1] << 8 | LIST[2]
    return "\n".join([f"screen {W} {H} 0 0 0 {M} {M} {M} {M}", f"layer_list 0 {W} {H} -10 -10 1000 -10 -10 1000 {c:08X}",
                      "line 120 18 1"]) + "\n"


def list_points():
    return [(M + x, M + y, LIST, y >= 120) for x in (40, 200) for y in (60, 118, 122, 180)]


SCENES = [
    ("screen", lambda: picture_scene(1, []), lambda: picture_points(set(range(-1, H)))),
    ("by-line", lambda: picture_scene(0, ["line 60 18 1", "line 120 18 0", "line_from 200 128 18 1", "line 220 18 0"]),
     # npce_line_from's change holds from its column on, and on the lines after (api.md 3.6): line 200 grey from column
     # 128, lines 201 to 219 whole
     lambda: picture_points(set(range(60, 120)) | set(range(201, 220)), {200: 128})),
    ("image", image_scene, image_points),
    ("list", list_scene, list_points),
]


def read_ppm(path):
    d = open(path, "rb").read()
    parts = d.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3]


def run(player, out):
    """every scene; the count of failures"""
    bad = 0
    for name, scene, points in SCENES:
        d = os.path.abspath(os.path.join(out, "grey", name))
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        sc = os.path.join(d, name + ".scene")
        with open(sc, "w") as f:
            f.write(scene())
        r = subprocess.run([os.path.abspath(player), "--headless", "--updates", "1", "--scene", sc, "--shots", d],
                           capture_output=True, text=True, timeout=300,
                           env=dict(os.environ, RR_SIZE=f"{SW}x{SH}", SCENE_ASPECT="-1"), cwd=d)
        shot = os.path.join(d, "000000.ppm")
        if r.returncode or not os.path.exists(shot):
            print(f"FAIL    grey-{name:17} exit {r.returncode}: {(r.stdout + r.stderr).strip()[-300:]}")
            bad += 1
            continue
        w, h, px = read_ppm(shot)
        wrong, greys = [], 0
        for x, y, c, g in points():
            got = tuple(px[(y * w + x) * 3:(y * w + x) * 3 + 3])
            if g:
                exact, levels = grey(c)
                ok = got[0] == got[1] == got[2] and got[0] in levels
                greys += 1
            else:
                ok = got == tuple(c)
            if not ok:
                wrong.append(f"({x}, {y}) {got}, want " + (f"grey {' or '.join(map(str, grey(c)[1]))} "
                                                            f"({grey(c)[0]:.2f})" if g else str(tuple(c))))
        bad += bool(wrong)
        print(f"{'OWN    ' if not wrong else 'FAIL   '} grey-{name:17} " + (
            f"{len(points())} points as worked out ({greys} grey, {len(points()) - greys} in colour)" if not wrong else
            f"{len(wrong)} of {len(points())} points wrong: " + "; ".join(wrong[:4])))
    return bad


# ---- a fault planted in a copy of the engine, which must fail ----
PLANTS = [("weights", [("src/engine/shaders/common.glsl", "const vec3 GREY_WEIGHTS = vec3(0.299, 0.587, 0.114);",
                         "const vec3 GREY_WEIGHTS = vec3(0.587, 0.299, 0.114);   /* PLANT */")],
           "red's and green's weights exchanged")]


def plant_player(out, name, patches, render):
    base = os.path.join(out, "plant", name)
    tree = os.path.join(base, "tree")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake", "tools"):
        shutil.copytree(os.path.join(TOP, d), os.path.join(tree, d),
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build", "toolchains"))
    shutil.copy(os.path.join(TOP, "CMakeLists.txt"), tree)
    for path, old, new in patches:
        p = os.path.join(tree, path)
        s = open(p).read()
        if s.count(old) != 1:
            raise RuntimeError(f"plant {name}: '{old[:60]}' found {s.count(old)} times in {path}")
        open(p, "w").write(s.replace(old, new))
    r = subprocess.run(["sh", os.path.join(tree, "src", "render", "shaders", "build.sh")], capture_output=True, text=True,
                       timeout=600)
    if r.returncode:
        raise RuntimeError(f"plant {name}: shaders/build.sh: {r.stderr[-800:]}")
    b = os.path.join(base, "build")
    for cmd in (["cmake", "-S", tree, "-B", b, "-DNPCE_TESTS=ON", "-DNPCE_RENDER=" + render],
                ["cmake", "--build", b, "--target", "scene_player", "-j8"]):
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
        if r.returncode:
            raise RuntimeError(f"plant {name}: {' '.join(cmd[:3])}: {(r.stdout + r.stderr)[-800:]}")
    for p in (os.path.join(b, "tests", "scene_player.app", "Contents", "MacOS", "scene_player"),
              os.path.join(b, "tests", "scene_player")):
        if os.path.exists(p):
            return p
    raise RuntimeError(f"plant {name}: no scene_player built")


def render_of(player):
    """the renderer the player was built with, from its build's cache"""
    d = os.path.dirname(os.path.abspath(player))
    for _ in range(6):
        c = os.path.join(d, "CMakeCache.txt")
        if os.path.exists(c):
            for line in open(c):
                if line.startswith("NPCE_RENDER:"):
                    return line.split("=", 1)[1].strip()
        d = os.path.dirname(d)
    return "metal" if sys.platform == "darwin" else "vulkan"


def prove(player, out):
    """each plant built with the player's renderer, every scene run: each must fail; the count of plants that did not"""
    bad = 0
    for name, patches, what in PLANTS:
        p = plant_player(out, name, patches, render_of(player))
        print(f"\n[grey {name}] {what}:")
        n = run(p, os.path.join(out, "plant", name, "run"))
        print(("ok   " if n else "FAIL ") + f"[grey {name}] fails, as it must ({n} scenes failed)")
        bad += not n
    return bad


if __name__ == "__main__":
    sys.exit(1 if run(sys.argv[1], sys.argv[2]) else 0)
