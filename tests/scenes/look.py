#!/usr/bin/env python3
"""look.py: a picture with several changes by line, drawn by the engine at window sizes that are not the console's,
and checked for what strips must never show (docs/native-engine-plan.md, stage 4). No oracle: this is the engine's
own drawing at the window's resolution, which the scenes compare at the console's size only.

  look.py --player PLAYER --out DIR [--size WxH ...] [--sgx] [--plant blue|red|seam]

--plant shows each check able to fail: `blue` gives the strip from line 40 a vertical fraction (NPCE_LINE_SCROLL_Y_SUB
128), so half of a blue row is shown there by right; `red` moves the sprite 3 pixels left of where the check looks;
`seam` (with --sgx) puts a region one picture column wide that hides both sets at window 1's edge.

--sgx (stage 5) adds the SuperGrafx's second layer, one colour (entry 17, a green of its own, neither red nor blue)
behind the first, and a window: window 1 covers columns 0 to 29, then from line 60 0 to 30 and from line 160 0 to 49,
by line (the sprite, at 60, stays outside it); in it the first set is hidden, so the second shows; outside it both
show, the first in front, at NPCE_ORDER_SECOND_SPRITES_BETWEEN, so the picture is drawn by the engine's stencil orders
(the second set has no sprites, so the order shows the same as the first's in front). Its check: no pixel outside
the blank lines 228 to 231 is the backdrop (red), whatever the window size: a seam at a window's edge, or between
strips, would show the backdrop through both sets.

The scene (its colours chosen so each fault has a colour of its own; GRB 9-bit, C-1):
  - the layer: solid tiles, light green (entry 1) and dark green (2) in blocks of five tile rows, each block with a
    tile row of blue (3) above and below it that no line shows: each strip of 40 lines is moved by NPCE_LINE_SCROLL_Y
    (V-5's value + 1) to show one block exactly, and by NPCE_LINE_SCROLL_X (some with a fraction) across;
  - the backdrop red (entry 0): the layer is off from line 100 to 139, so it shows there, under a sprite (entry 257,
    green) placed at a fraction of a line and a pixel (y_sub 128, x_sub 64) across line 120, where a palette change
    cuts the sprites into two strips (nativeshvc's case: a line between strips where a sprite piece had a fraction);
  - lines 200 to 239 at NPCE_PIXEL_341 (352 pixels), with NPCE_LINE_BLANK on 228 to 231 (the backdrop: red).
Checks: no pixel anywhere is blue (a strip mixing in a row it does not show); no pixel inside the sprite is red (a gap
between its strips); the PNG of each size is written for a person to look at.
"""
import argparse, os, struct, subprocess, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import compare as cmp

L_SCROLL_X, L_SCROLL_Y, L_LAYER_ON, L_SCROLL_X_SUB = 0, 2, 4, 8
L_WIDTH, L_PIXEL_WIDTH, L_BORDER_LEFT, L_BLANK, L_PALETTE = 16, 17, 19, 20, 1024
LEFT, RIGHT, TOP = 12, 12, 3            # the border margins, as the scenes' (scenes.py PLACE)
SPRITE = (60, 108, 32, 32)              # x, y, w, h in the picture, and its fraction below
X_SUB, Y_SUB = 64, 128


def planar8(tex):
    out = bytearray()
    for pair in (0, 1):
        for row in tex:
            out += bytes([sum((t >> (2 * pair) & 1) << (7 - x) for x, t in enumerate(row)),
                          sum((t >> (2 * pair + 1) & 1) << (7 - x) for x, t in enumerate(row))])
    return bytes(out)


def planar16(tex):
    out = bytearray()
    for plane in range(4):
        for row in tex:
            out += sum((t >> plane & 1) << (15 - x) for x, t in enumerate(row)).to_bytes(2, "little")
    return bytes(out)


def scene_text(plant=None, sgx=False):
    tiles = b"".join(planar8([[c] * 8] * 8) for c in (0, 1, 2, 3))
    # the map: 32 x 64 tiles, tile rows in sixes: blue, then five of a block (light, dark by turn)
    words = []
    for t in range(64):
        k, r = divmod(t, 6)
        tile = 3 if r == 0 else 1 + k % 2
        words += [tile] * 32
    pal = [0] * 512
    pal[0], pal[1], pal[2], pal[3] = 0o070, 0o700, 0o400, 0o007     # red, light green, dark green, blue
    pal[256], pal[257] = 0o100, 0o200                               # the border, the sprite
    out = ["# look: changes by line at the window's resolution",
           f"screen 256 240 0 0 0 {LEFT} {RIGHT} {TOP} 0", "limits 16 1",
           "palette 0 " + b"".join(c.to_bytes(2, "little") for c in pal).hex(),
           f"tiles 1 8 4 0 4 {tiles.hex()}",
           "map 1 32 64 " + b"".join(w.to_bytes(2, "little") for w in words).hex(),
           f"tiles 2 16 4 0 4 {(planar16([[1] * 16] * 16) * 4).hex()}",
           # block j's first row is map row (6 j + 1) x 8; strip 0 shows block 0 from npce_layer's scroll
           "layer 0 1 1 1 3 8 0 0"]
    x, y, w, h = SPRITE
    out.append(f"sprite 0 {x - (3 if plant == 'red' else 0)} {y} {w} {h} 2 0 0 1 0 0 0 {X_SUB} {Y_SUB}")
    out.append("sprites_show 0 1")
    for k, n in enumerate(range(40, 240, 40)):
        out.append(f"line {n} {L_SCROLL_Y} {(6 * (k + 1) + 1) * 8 - 1}")      # line n shows the block's first row
        out.append(f"line {n} {L_SCROLL_X} {17 * (k + 1)}")
        if k % 2 == 0:
            out.append(f"line {n} {L_SCROLL_X_SUB} {96}")
        else:
            out.append(f"line {n} {L_SCROLL_X_SUB} {0}")
    if plant == "blue":
        out.append(f"line 40 10 128")       # NPCE_LINE_SCROLL_Y_SUB
    out.append(f"line 100 {L_LAYER_ON} 0")
    out.append(f"line 120 {L_PALETTE + 2} {0o300}")
    out.append(f"line 140 {L_LAYER_ON} 1")
    out += [f"line 200 {L_PIXEL_WIDTH} 1", f"line 200 {L_WIDTH} 352", f"line 200 {L_BORDER_LEFT} 2",
            f"line 228 {L_BLANK} 1", f"line 232 {L_BLANK} 0"]
    if sgx:
        pal[17] = 0o600
        out[3] = "palette 0 " + b"".join(c.to_bytes(2, "little") for c in pal).hex()
        out += [f"tiles 3 8 1 0 1 {planar8([[1] * 8] * 8).hex()}",
                "map 2 32 32 " + (((1 << 12) | 0).to_bytes(2, "little") * 1024).hex(),
                "layer 1 1 3 2 0 0 0 0"]
        # regions packed hide_first | hide_second << 1 | order << 2: in window 1 alone, the first hidden
        if plant == "seam":
            out.append("windows 30 31 4 1 3 1")       # window 2 one column past window 1: that column hides both
        else:
            out.append("windows 30 0 4 1 0 0")
        out += ["line 60 24 31", "line 160 24 50"] + (["line 60 25 32", "line 160 25 51"] if plant == "seam" else [])
    return "\n".join(out) + "\n"


def write_png(path, w, h, px):
    raw = b"".join(b"\0" + px[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--player", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", action="append", default=[])
    ap.add_argument("--plant", choices=["blue", "red", "seam"])
    ap.add_argument("--sgx", action="store_true")
    a = ap.parse_args()
    sizes = a.size or ["1280x960", "1000x777"]
    os.makedirs(a.out, exist_ok=True)
    scene = os.path.join(a.out, "look.scene")
    with open(scene, "w") as f:
        f.write(scene_text(a.plant, a.sgx))
    bad = 0
    for size in sizes:
        d = os.path.join(a.out, size)
        os.makedirs(d, exist_ok=True)
        shot = os.path.join(d, "000000.ppm")
        if os.path.exists(shot):
            os.remove(shot)
        env = dict(os.environ, RR_SIZE=size)
        env.pop("SCENE_ASPECT", None)       # shown at the console's shape (aspect 0)
        r = subprocess.run([a.player, "--headless", "--updates", "1", "--scene", scene, "--shots", d], env=env,
                           capture_output=True, text=True, timeout=120)
        if r.returncode or not os.path.exists(shot):
            print(f"{size}: the player failed: {r.stderr.strip()}")
            bad += 1
            continue
        w, h, px = cmp.read_ppm(shot)
        write_png(os.path.join(d, "look.png"), w, h, px)
        # the frame as shown: the box of pixels that are not the letterbox's black
        xs = [x for x in range(w) if any(px[(y * w + x) * 3:(y * w + x) * 3 + 3] != b"\0\0\0" for y in range(0, h, 7))]
        ys = [y for y in range(h) if any(px[(y * w + x) * 3:(y * w + x) * 3 + 3] != b"\0\0\0" for x in range(0, w, 7))]
        bx0, bx1, by0, by1 = xs[0], xs[-1] + 1, ys[0], ys[-1] + 1
        sx, sy = (bx1 - bx0) / 280.0, (by1 - by0) / 243.0          # window pixels a screen pixel, a line
        blue = [(x, y) for y in range(h) for x in range(w) if px[(y * w + x) * 3 + 2] > 0]
        # the sprite's inside: its rectangle at its fraction, less a window pixel at each edge
        x, y, sw, sh = SPRITE
        fx0 = bx0 + (LEFT + x + X_SUB / 256) * sx
        fy0 = by0 + (TOP + y + Y_SUB / 256) * sy
        ix = range(int(fx0) + 2, int(fx0 + sw * sx) - 1)
        iy = range(int(fy0) + 2, int(fy0 + sh * sy) - 1)
        red = [(xx, yy) for yy in iy for xx in ix if px[(yy * w + xx) * 3] > 0]
        cut = by0 + (TOP + 120) * sy
        seam = ""
        if a.sgx:
            # the backdrop (red, entry 0: 0o070 is red 7) anywhere but the blank lines and the window pixel either side
            b0, b1 = by0 + (TOP + 228) * sy - 1, by0 + (TOP + 232) * sy + 1
            back = [(xx, yy) for yy in range(by0, by1) if not b0 <= yy <= b1 for xx in range(bx0, bx1)
                    if px[(yy * w + xx) * 3:(yy * w + xx) * 3 + 3] == bytes([255, 0, 0])]
            seam = f"; the backdrop outside the blank lines (a seam): {len(back)}{' at ' + str(back[:4]) if back else ''}"
            bad += bool(back)
        print(f"{size}: shown {bx1 - bx0} x {by1 - by0} at ({bx0}, {by0}), {sx:.3f} x {sy:.3f} a pixel; "
              f"blue pixels (a row a strip does not show) {len(blue)}{' at ' + str(blue[:4]) if blue else ''}; "
              f"red pixels inside the sprite, across its strips' edge at window row {cut:.2f}: {len(red)}"
              f"{' at ' + str(red[:4]) if red else ''}{seam}")
        bad += bool(blue) + bool(red)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
