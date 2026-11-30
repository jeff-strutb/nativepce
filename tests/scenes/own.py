"""own.py: the scene player's checks of what the engine answers a game, held to values worked out by hand here
(after stage 16; scenes.py runs them with --player, and plants a fault in a copy of the engine for each with --prove).
No oracle: the rules' timing is OPEN (V-19, V-20) or the answer is the engine's own reading of a voice's state, so
each is held to api.md's definitions, as the orders' twins are.

  npce_sprites_events (api.md 3.4, V-19, V-20): for each set, the first line on which the console's limit of 16 cells
  would have left a sprite out (whatever npce_limits says), and the first line on which a texel (not 0) of the list's
  first sprite fell on another sprite's texel (not 0), within the picture, among the cells the console's limit keeps;
  -1 for none. The player prints them each picture (SCENE_EVENTS=1).

  npce_psg_read (api.md 6.3): a voice's step and output at the music code's tick. The player's `read` op prints them.
"""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))
import remote  # noqa: E402

# ---- sprite cells in the console's planar format (V-12): 16 rows of each plane, a little-endian word a row, the
# leftmost texel bit 15 ----

def cell(texel):
    """a 16 x 16 cell, texel(x, y) its colour 0-15, as the 128 bytes the console's video memory held"""
    out = bytearray(128)
    for p in range(4):
        for y in range(16):
            w = 0
            for x in range(16):
                w |= ((texel(x, y) >> p) & 1) << (15 - x)
            out[(p * 16 + y) * 2] = w & 255
            out[(p * 16 + y) * 2 + 1] = w >> 8
    return bytes(out)


SOLID = cell(lambda x, y: 1)            # cell 0: every texel 1
LEFT = cell(lambda x, y: 2 if x < 8 else 0)   # cell 1: texel 2 in columns 0-7, 0 in 8-15
CELLS = SOLID + LEFT + SOLID + SOLID    # cells 0-3 (a 16 x 32 sprite of cell 0 takes cells 0 and 2: V-13)


def sprite(set_, x, y, w, h, c, hflip=0):
    # sprite SET X Y W H TILES CELL PALETTE IN_FRONT HFLIP VFLIP PLANES
    return f"sprite {set_} {x} {y} {w} {h} 1 {c} 0 1 {hflip} 0 0"


def row_of(set_, n, y, x0=0, w=32, c=0):
    """n sprites w wide side by side from x0 on line y, 16 high"""
    return [sprite(set_, x0 + k * w, y, w, 16, c) for k in range(n)]


# Each case: the lists (set 0, then set 1), and what each set's events must be, worked out here.
CASES = []

# at the limit: eight sprites 32 wide (two cells each) on lines 10-25 side by side: 16 cells a line, none left out;
# none overlaps the first. A limit of the game's own (8 cells) changes nothing: the console's 16 is the measure.
CASES.append(("at-limit", ["limits 8 0"] + row_of(0, 8, 10), {0: (-1, -1), 1: (-1, -1)}))

# past it: the same and a ninth, 16 wide, on lines 20-35 at x 100 (over the fourth's, x 96-127): 17 cells on lines
# 20-25, so the console left a cell out first on line 20. The first sprite (x 0-31) overlaps nothing: no hit.
CASES.append(("past-limit", row_of(0, 8, 10) + [sprite(0, 100, 20, 16, 16, 0)], {0: (20, -1), 1: (-1, -1)}))

# a hit on texels: the first sprite is cell 1 at (50, 30), its texels not 0 in columns 50-57 only. The second, solid
# at (58, 34), covers columns 58-73, where the first's texels are all 0: no hit. The third, solid at (40, 37), covers
# columns 40-55 of lines 37-52: over the first's 50-55 on lines 37-45: the hit is line 37, not 34
CASES.append(("hit", [sprite(0, 50, 30, 16, 16, 1), sprite(0, 58, 34, 16, 16, 0), sprite(0, 40, 37, 16, 16, 0)],
              {0: (-1, 37), 1: (-1, -1)}))

# flipped: the first as above mirrored (V-14): its texels in columns 58-65, under the second (58, 34): hit 34
CASES.append(("hit-flipped", [sprite(0, 50, 30, 16, 16, 1, hflip=1), sprite(0, 58, 34, 16, 16, 0)],
              {0: (-1, 34), 1: (-1, -1)}))

# among the cells kept: the first is solid, 16 x 32 at (0, 60), lines 60-91, one cell a line. Seven more, 32 wide, on
# lines 60-75 at x 32-255: 1 + 14 = 15 cells. The ninth, 32 wide at (-16, 60), wants two and has one place left: it
# keeps its left column (x -16 to -1, off the picture) and its right (x 0-15, over the first) is left out, so lines
# 60-75 hold 17 wanted cells: overflow 60, and no hit there. The tenth, solid at (8, 70), lines 70-85: on 70-75 every
# place is taken (it keeps none); from 76, the seven and the ninth having ended, it is kept, over the first at x 8-15:
# the hit is line 76.
CASES.append(("hit-cut", [sprite(0, 0, 60, 16, 32, 0)] + row_of(0, 7, 60, x0=32) +
              [sprite(0, -16, 60, 32, 16, 0), sprite(0, 8, 70, 16, 16, 0)], {0: (60, 76), 1: (-1, -1)}))

# within the picture: the first solid at (250, 100), the second at (258, 100): they overlap in columns 258-265, past
# the picture's 256: no hit. Above it: the first at (100, -10) and the second at (100, -8) overlap from line -8 to 5:
# the hit is line 0, the picture's first
CASES.append(("outside", [sprite(0, 250, 100, 16, 16, 0), sprite(0, 258, 100, 16, 16, 0)], {0: (-1, -1), 1: (-1, -1)}))
CASES.append(("above", [sprite(0, 100, -10, 16, 16, 0), sprite(0, 100, -8, 16, 16, 0)], {0: (-1, 0), 1: (-1, -1)}))

# the second set (S-1: each set its own controller, with its own limit and its own first sprite): set 1 holds the
# past-limit list, set 0 the hit list: each answers for its own
CASES.append(("sets", [sprite(0, 50, 30, 16, 16, 1), sprite(0, 58, 34, 16, 16, 0), sprite(0, 40, 37, 16, 16, 0)] +
              [l.replace("sprite 0 ", "sprite 1 ", 1) for l in row_of(0, 8, 10) + [sprite(0, 100, 20, 16, 16, 0)]],
              {0: (-1, 37), 1: (20, -1)}))
# and set 1 at the limit with a hit in it, set 0 empty: the hit of "hit" moved down 100 lines in set 1
CASES.append(("set1", [l.replace("sprite 0 ", "sprite 1 ", 1) for l in
                       [sprite(0, 50, 130, 16, 16, 1), sprite(0, 58, 134, 16, 16, 0), sprite(0, 40, 137, 16, 16, 0)]]
              + row_of(1, 8, 200), {0: (-1, -1), 1: (-1, 137)}))


def events_scene(lines):
    """a scene file: the cells (tile set 1, sixteen of 16 x 16), a palette and the lists"""
    return "\n".join(["tiles 1 16 16 0 4 " + CELLS.hex(), "palette 256 " + bytes(32).hex()] + lines) + "\n"


# ---- npce_psg_read: voice 0 on a wave whose step k is k (its output is its step), period 100, the music code at 240
# ticks a second. A PSG count is 11 / 39,375,000 s (315/88 MHz), a step `period` counts, a tick 1 / 240 s: a tick is
# 39,375,000 / (240 x 11 x 100) = 13125 / 88 = 149.148 steps of period 100. Each call at a tick sees the steps that
# began before it (the engine runs the voices to the tick, then the music code); a step's length is the period it has
# when it begins (a period changed takes effect from the next step, provisional reading P-2).
#   tick 0: the wave, period 100, on: step 0, output 0
#   tick 1: 149 steps: 149 mod 32 = 21                                    -> 21 21
#   tick 2: floor(298.295) = 298: 298 mod 32 = 10                          -> 10 10
#   tick 3: floor(447.443) = 447 mod 32 = 31; turned off: it keeps its step, its output 0 (api.md 13, Sound 1)
#                                                                          -> 31 0
#   tick 5: still off                                                      -> 31 0
#           turned on: step 31 begins afresh (P-3's reading)               -> 31 31
#   tick 6: 149 steps on from 31: 180 mod 32 = 20                          -> 20 20
#   tick 7: direct value 17, then direct mode: the step held where it was, floor(298.295) = 298 on from 31: 329 mod 32
#           = 9; the output the direct value                               -> 9 17
#   tick 8: wave mode again, out of direct mode: from step 0 (P-3)         -> 0 0
#   tick 9: 149 steps                                                      -> 21 21
#           period 300: the step running (149, from 149 to 150 in units of period 100's step) ends as it began; then
#           steps of 3 units: at tick 11 (447.443 units from tick 8) the steps begun are 149 + the boundaries at 150,
#           153, ..., 447 (150 + 3k < 447.443: k = 0 to 99, 100 of them) = 249: 249 mod 32 = 25 (taken at once, the
#           period would give 248, step 24)
#   tick 11:                                                               -> 25 25
#   voice 1, never set: off, step 0, output 0                              -> 0 0
READ_SCENE = """music 240
@0 psg_wave 0 %s
@0 psg_period 0 100
@0 psg_volume 0 31 15 15
@0 psg_mode 0 1
@0 read 0
@1 read 0
@2 read 0
@3 psg_mode 0 0
@3 read 0
@5 read 0
@5 psg_mode 0 1
@5 read 0
@6 read 0
@7 psg_direct 0 17
@7 psg_mode 0 2
@7 read 0
@8 psg_mode 0 1
@8 read 0
@9 read 0
@9 psg_period 0 300
@11 read 0
@11 read 1
""" % bytes(range(32)).hex()
READ_WANT = [(0, 0, 0, 0), (1, 0, 21, 21), (2, 0, 10, 10), (3, 0, 31, 0), (5, 0, 31, 0), (5, 0, 31, 31), (6, 0, 20, 20),
             (7, 0, 9, 17), (8, 0, 0, 0), (9, 0, 21, 21), (11, 0, 25, 25), (11, 1, 0, 0)]


def play(player, scene, out, env_extra, updates):
    os.makedirs(out, exist_ok=True)
    r = subprocess.run([os.path.abspath(player), "--headless", "--updates", str(updates), "--scene", os.path.abspath(scene)],
                       capture_output=True, text=True,
                       timeout=300, env=dict(os.environ, **env_extra), cwd=out)
    if r.returncode:
        return None, f"exit {r.returncode}: {(r.stdout + r.stderr).strip()[-300:]}"
    return r.stdout, None


def run(player, out):
    """every case; the count of failures"""
    bad = 0
    for name, lines, want in CASES:
        d = os.path.join(out, "events", name)
        os.makedirs(d, exist_ok=True)
        sc = os.path.join(d, name + ".scene")
        with open(sc, "w") as f:
            f.write(events_scene(lines))
        text, why = play(player, sc, d, {"SCENE_EVENTS": "1"}, 1)
        got = {}
        for l in (text or "").splitlines():
            f_ = l.split()
            if f_[:2] == ["events", "set"]:
                got[int(f_[2])] = (int(f_[4]), int(f_[6]))
        ok = why is None and got == want
        bad += not ok
        print(f"{'OWN    ' if ok else 'FAIL   '} events-{name:18} " + (why or ", ".join(
            f"set {k} overflow {got.get(k, ('?', '?'))[0]} hit {got.get(k, ('?', '?'))[1]}" +
            ("" if got.get(k) == want[k] else f" (want {want[k][0]}, {want[k][1]})") for k in (0, 1))))
    d = os.path.join(out, "psg-read")
    os.makedirs(d, exist_ok=True)
    sc = os.path.join(d, "psg-read.scene")
    with open(sc, "w") as f:
        f.write(READ_SCENE)
    text, why = play(player, sc, d, {}, 6)
    got = []
    for l in (text or "").splitlines():
        f_ = l.split()
        if f_[:2] == ["read", "tick"]:
            got.append((int(f_[2]), int(f_[4]), int(f_[6]), int(f_[8])))
    ok = why is None and got == READ_WANT
    bad += not ok
    wrong = [f"tick {w[0]} voice {w[1]}: {g[2]} {g[3]}, want {w[2]} {w[3]}" for g, w in zip(got, READ_WANT) if g != w]
    print(f"{'OWN    ' if ok else 'FAIL   '} psg-read                  " + (why or (
        f"{len(got)} reads as worked out (step, output: " + ", ".join(f"{g[2]} {g[3]}" for g in got) + ")" if ok else
        f"{len(got)} reads of {len(READ_WANT)}; " + "; ".join(wrong))))
    return bad


# ---- faults planted in a copy of the engine, each of which must fail ----
P = "src/engine/picture.c"
S = "src/engine/sound.c"
PLANTS = [
    ("overflow-17", [(P, "        if (want > 16)\n", "        if (want > 17)   /* PLANT */\n")],
     "the overflow raised past 17 cells, not 16"),
    ("hit-uncut", [(P, "            int ka = cl.kept[cl.start[0] + (size_t)(y - a->y)];",
                    "            int ka = a->width / 16;   /* PLANT: the limit's cut ignored */"),
                   (P, "                kb = cl.kept[cl.start[i] + (size_t)(y - b->y)];",
                    "                kb = b->width / 16;   /* PLANT */")],
     "a hit counted on cells the console's limit left out"),
    ("hit-on-0", [(P, "                    if (sprite_texel(a, x - a->x, y - a->y) && sprite_texel(b, x - b->x, y - b->y)) {",
                   "                    if (sprite_texel(b, x - b->x, y - b->y)) {   /* PLANT: the first's texel 0 a hit */")],
     "a hit where the first sprite's texel is 0"),
    ("no-flip", [(P, "    if (s->hflip)\n        px = s->width - 1 - px;", "    /* PLANT: no flip */")],
     "the events reading a flipped sprite unflipped"),
    ("one-set", [(P, "    list = sprites[set];\n    n = nsprites[set];", "    list = sprites[0];\n    n = nsprites[0];   /* PLANT */")],
     "set 1 answered with set 0's list"),
    ("read-off", [(S, "    if (x->mode == NPCE_PSG_WAVE)\n        st.output", "    if (x->mode != NPCE_PSG_DIRECT)   /* PLANT */\n        st.output")],
     "npce_psg_read giving an off voice's wave step as its output"),
    ("read-direct", [(S, "        st.output = x->direct5;", "        st.output = x->wave[x->idx];   /* PLANT */")],
     "npce_psg_read giving a direct voice's wave step, not its value"),
    ("period-now", [(S, "    voice[v].period = period;                               /* from the next step (provisional) */",
                     "    voice[v].period = period;\n    if (voice[v].running)\n"
                     "        voice[v].t_step = now + step_tu((int)v, now);   /* PLANT: the period at once */")],
     "a period taking effect at once, not from the next step"),
]


def plant_player(out, name, patches):
    base = os.path.join(out, "plant", name)
    tree = os.path.join(base, "tree")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake", "tools"):
        if os.path.exists(os.path.join(TOP, d)):
            shutil.copytree(os.path.join(TOP, d), os.path.join(tree, d),
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build", "toolchains"))
    shutil.copy(os.path.join(TOP, "CMakeLists.txt"), tree)
    for path, old, new in patches:
        p = os.path.join(tree, path)
        s = open(p).read()
        if s.count(old) != 1:
            raise RuntimeError(f"plant {name}: '{old[:60]}' found {s.count(old)} times in {path}")
        open(p, "w").write(s.replace(old, new))
    b = os.path.join(base, "build")
    for cmd in (["cmake", "-S", tree, "-B", b, "-DNPCE_TESTS=ON", "-DNPCE_RENDER=none"],
                ["cmake", "--build", b, "--target", "scene_player", "-j8"]):
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
        if r.returncode:
            raise RuntimeError(f"plant {name}: {' '.join(cmd[:3])}: {(r.stdout + r.stderr)[-800:]}")
    return os.path.join(b, "tests", "scene_player")


def prove(out):
    """each plant built (no renderer: the events and the reads are worked out on the CPU), every case run: each must
    fail; the count of plants that did not"""
    bad = 0
    for name, patches, what in PLANTS:
        player = plant_player(out, name, patches)
        print(f"\n[{name}] {what}:")
        n = run(player, os.path.join(out, "plant", name, "run"))
        print(("ok   " if n else "FAIL ") + f"[{name}] fails, as it must ({n} cases failed)")
        bad += not n
    return bad
