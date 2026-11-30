#!/usr/bin/env python3
"""Stage 16's inspection check (docs/api.md section 10, docs/checks.md section 13).

    python3 tests/inspect/inspect.py --build build/s16-metal --out build/s16-inspect [--prove]

--build: a build with -DNPCE_TESTS=ON (tests/inspect_scene) and, for the second half, -DNPCE_EXAMPLES=ON.

1. Known content. tests/inspect/scene.c sets every part of the engine an inspection describes (the screen, limits, both
   layers, both sprite sets, the windows, changes by line, the palette, a tile set of each size, a map, a draw list with
   triangles, a line, an image and a mesh under a depth state, two images, an overlay, PSG voices with a wave, noise,
   modulation and a sample, a sample voice playing ADPCM, a music track) and is inspected at update 30 headless. Every
   value below is stated here, worked out by hand from the calls scene.c makes (the tiles from the console's planar
   rule, V-12, decoded here on their own), and the inspection must equal each, field by field. Values that move with
   time are worked out from the headless run's arithmetic, each said where it is.
2. Not disturbed. Each example's replay is run headless twice, with every picture and the sound kept: once plain, once
   inspected at every update (--inspect to a file, --inspect-at 1-N). The pictures, the sound and the state hash must
   be the same byte for byte.

3. The inspection key (the maintainer, 2026-11-30: hidden from the game whenever inspection is on). scene.c run under a
   replay that holds F12 from update 5 to 8 and A from 9 to 11, printing what the game is given of each (--keys): without
   --inspect the game is given F12 as any key; with --inspect it is never given F12, the replay's press asks for one
   inspection at the end of the picture after that update (update 6), and A reaches the game as before. In a window
   the same rule is loop.c's, not reached headless: --window BUILD (a macOS host build, -DNPCE_HOST=macos) runs scene.c
   in a window, with and without --inspect, presses F12 and then A through System Events (the terminal needs
   Accessibility), and holds the same: F12 the game's without --inspect, and with it one inspection and never the game's.

--prove: 1 with each of scene.c's plants (a value set other than stated: the screen, a sprite, the windows, a change by
line, the palette, the map, the draw list, the overlay, a PSG voice, a sample voice, the music player), each of which
must fail the field it changes and those that follow from it, and no other; and 2 against a run whose replay has one line changed, which must differ; and 3 against the engine with the key let
through to the game under a replay (built from a copy of the tree), which must fail.
"""
import argparse, filecmp, math, os, re, shutil, struct, subprocess, sys, wave

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def run(cmd, env=None, cwd=None):
    r = subprocess.run(cmd, env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=600)
    return r.returncode, r.stdout, r.stderr


def parse(path):
    """the inspections in a file: a list of {key: values}"""
    out, cur = [], None
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("inspection "):
            cur = {}
            out.append(cur)
        if cur is None or not line:
            continue
        k, _, v = line.partition(" ")
        cur[k] = v
    return out


# ---- 1. what scene.c sets, stated here --------------------------------------------------------------------------------

def planar16(cell):
    """a 16 x 16 cell in the console's planar form (V-12): 16 rows of plane 0, then planes 1, 2, 3, a little-endian word
    a row, the leftmost texel bit 15; as one hex digit a texel"""
    t = []
    for y in range(16):
        for x in range(16):
            v = 0
            for p in range(4):
                w = cell[(p * 16 + y) * 2] | cell[(p * 16 + y) * 2 + 1] << 8
                v |= ((w >> (15 - x)) & 1) << p
            t.append(v)
    return "".join("%x" % v for v in t)


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def g9(x):
    """a float as the engine writes it: its float32 value, %.9g"""
    return "%.9g" % f32(x)


def expected():
    e = {}
    # the screen (scene.c's draw): 320 x 200 at the middle pixel width, border 4 6 8 10
    e.update({"update": "30", "screen.width": "320", "screen.height": "200", "screen.pixel_width": "1",
              "screen.grey": "0", "screen.blank": "0", "screen.border": "4 6 8 10", "screen.aspect": "0"})
    sw, sh = 4 + 320 + 6, 8 + 200 + 10
    shape = f32(f32(sw * f32(6.0 / 7.0)) / sh)          # C-6's 6:7 at 341, in float as the engine: each step rounded
    e["screen.drawn"] = "%d %d units %d shape %s" % (sw, sh, sw * 3, "%.9g" % shape)
    e.update({"limits.sprite_cells_per_line": "16", "limits.sprites_clip": "1", "limits.save_bytes": "2048"})
    e.update({"layer.0.enabled": "1", "layer.0.kind": "tiles", "layer.0.tiles": "1", "layer.0.map": "1",
              "layer.0.image": "0", "layer.0.draw_list": "0", "layer.0.scroll": "5 -3", "layer.0.scroll_sub": "64 -32",
              "layer.0.outside": "1", "layer.0.planes": "1"})
    e.update({"layer.1.enabled": "1", "layer.1.kind": "draw_list", "layer.1.tiles": "0", "layer.1.map": "0",
              "layer.1.image": "0", "layer.1.draw_list": "1", "layer.1.scroll": "0 0", "layer.1.scroll_sub": "0 0",
              "layer.1.outside": "0", "layer.1.planes": "0"})
    e.update({"sprites.0.shown": "1", "sprites.0.count": "3", "sprites.1.shown": "0", "sprites.1.count": "2"})
    for i in range(3):
        e["sprites.0.%d" % i] = "%d %d %d 16 2 %d %d %d %d %d %d %d %d" % (
            10 + 20 * i, 30 - i, 16 * (i + 1), i, i + 2, i & 1, int(i == 2), int(i == 1), 2 if i == 2 else 0, i * 10, -i)
    for i in range(2):
        e["sprites.1.%d" % i] = "%d 100 16 32 2 2 15 0 0 0 0 0 0" % (-5 + i)
    e.update({"windows.right": "100 50", "windows.region.0": "0 0 0", "windows.region.1": "1 0 0",
              "windows.region.2": "0 1 1", "windows.region.3": "0 0 2"})
    # the palette: 0-31 = 13 i & 0x1ff, 300-301 past 9 bits, the rest never written (0)
    pal = ["000"] * 512
    for i in range(32):
        pal[i] = "%03x" % ((i * 13) & 0x1FF)
    pal[300], pal[301] = "#123456", "#abcdef"
    for k in range(0, 512, 16):
        e["palette.%d" % k] = " ".join(pal[k:k + 16])
    # the changes by line, in the order they take effect (by line, then column)
    e["lines.count"] = "7"
    for k, v in enumerate(["10 - scroll_x.0 7", "20 30 palette.5 511", "40 - window_right.1 1", "41 - window_right.1 2",
                           "42 - window_right.1 3", "60 - region.2 5", "70 - scroll_y.1 33"]):
        e["lines.%d" % k] = v
    e["rows.count"] = str(sh)
    e["palette_versions.count"] = "2"
    e["palette_versions.1"] = "5= 1ff"
    # tile sets: the layer's, tile n's texel i (i + n) % 16; the sprites', byte i of cell c (7 i + 31 c) & 255, planar
    e["tiles.1"] = "size 8 count 3 texels_per_pixel 1"
    for n in range(3):
        e["tiles.1.%d" % n] = "".join("%x" % ((i + n) % 16) for i in range(64))
    e["tiles.2"] = "size 16 count 4 texels_per_pixel 1"
    for c in range(4):
        e["tiles.2.%d" % c] = planar16(bytes(((i * 7 + c * 31) & 255) for i in range(128)))
    # the map: rows 0-1 tile (x + y) % 3 and palette x y; row 2 the console's words 0x1000 (x + 5) + 2
    e["map.1"] = "width 4 height 3"
    for y in range(2):
        e["map.1.%d" % y] = " ".join("%x.%x" % ((x + y) % 3, x * y) for x in range(4))
    e["map.1.2"] = " ".join("2.%x" % (x + 5) for x in range(4))
    # the overlay and the images (an RGBA texel's bytes as memory holds 0xAARRGGBB: B G R A)
    e["overlay.3"] = "image 2 corners 10 20 110 20 10 70 alpha 0.5"
    e["image.1"] = "width 4 height 2 format indexed"
    e["image.1.0"], e["image.1.1"] = "01020304", "05060708"
    e["image.2"] = "width 2 height 2 format rgba"
    argb = [0xFF102030, 0x80405060, 0x00708090, 0xFFA0B0C0]
    e["image.2.0"] = struct.pack("<II", *argb[:2]).hex()
    e["image.2.1"] = struct.pack("<II", *argb[2:]).hex()
    # the draw list: a smooth triangle, then under the exact rule a line and the image (vertices on whole pixels:
    # floor(x + 0.5)), then a mesh under the depth state
    L = "draw_list.1"
    e[L] = "width 64 height 48 rule exact samples 4 depth_own 1 depth_order 1"
    e[L + ".vertices.count"] = "11"
    for i in range(3):
        e[L + ".vertices.%d" % i] = "%s %s %s 1 0.5 1.5 %08x" % (g9(1.3 + 10 * i), g9(2.6 + 5 * i), g9(0.125 * i),
                                                                0xFF00FF00 + i)
    e[L + ".vertices.3"] = "1 3 0 0 0 0 ffffffff"
    e[L + ".vertices.4"] = "41 30 0 0 0 0 ffffffff"
    quad = [(10, 12, 0, 0), (18, 12, 4, 0), (10, 16, 0, 2), (10, 16, 0, 2), (18, 12, 4, 0), (18, 16, 4, 2)]
    for k, (x, y, u, v) in enumerate(quad):
        e[L + ".vertices.%d" % (5 + k)] = "%d %d 0 1 %d %d ffffffff" % (x, y, u, v)
    e[L + ".commands.count"] = "4"
    e[L + ".commands.0"] = "triangles 0 3 0 0 0 0 0 0 - 0.5 0 0 0 0 0 0 -2"
    e[L + ".commands.1"] = "lines 3 2 0 0 0 0 0 0 - 0 0 0 0 0 0 0 0"
    e[L + ".commands.2"] = "image 5 6 0 0 0 0 0 1 - 0 0 0 0 0 0 0 0"
    e[L + ".commands.3"] = "mesh 1 2 1 1 0 2 0.5 0 - 0 0 0 0 0 0 0 0"
    e[L + ".commands.3.view"] = "0 0 -10 1 0 0 0 1 0 0 0 1 64 32 24 1 0 -1 1"
    e[L + ".commands.3.instance.0"] = "1 2 3 1.5"
    e[L + ".commands.3.instance.1"] = "-4 5 -6 0.25"
    e["mesh.1"] = "max 6 count 3"
    for i in range(3):
        e["mesh.1.%d" % i] = "%s %s 2 0.25 0.75 %08x" % (g9(i), g9(0.5 * i), 0xFF000000 | 0x111111 * (i + 1))
    # the sound at update 30, headless (48,000 Hz, the mix in order): output sample 30 x 48,000 / 60
    rate, at = 48000, 30 * 48000 // 60
    e.update({"sound.at_sample": str(at), "sound.rate": str(rate), "sound.muted": "0", "music_code.hz": "60",
              "music_code.queue": "0 of 64"})
    # the music code's ticks: one at each k / 60 s up to and at the synthesis's reach, which is HALF + 1 = 17 samples past
    # the samples given (sound.c make: a tick due at the reach itself runs)
    reach = at + 17
    e["music_code.ticks"] = str(sum(1 for k in range(100) if k * rate <= reach * 60))
    e.update({"sound.limits": "psg_voices 0 sample_voices 0 sample_bytes 0", "sound.adpcm_bytes": "64",
              "samples.count": "2", "samples.1": "steps 16 16", "samples.2": "adpcm 64 128",
              "psg.balance": "14 13", "psg.lfo": "depth 2 rate 7 hold 0", "psg.count": "5"})
    wave = bytes(list(range(16)) + list(range(31, 15, -1))).hex()
    e["psg.0.wave"] = e["psg.1.wave"] = wave
    e["psg.2.wave"] = e["psg.4.wave"] = "00" * 32
    # voices 0 and 1 run under modulation, voice 4 is noise: their step and output move with time and are not held here
    e["psg.0"] = ("wave 300 31 15 12 0 0", None)
    e["psg.1"] = ("wave 1000 0 0 0 0 0", None)
    e["psg.2"] = "direct 0 0 0 0 0 0 0 0 0 1 0"         # a value a second: the first step, 0, all the run
    e["psg.4"] = ("wave 0 20 9 8 1 29", None)
    # the sample voice: ADPCM rate 12 is the base / 4 codes a second; the codes reached by the synthesis's reach, from
    # start 4 looping over 100: the code moves at each k / r s, k >= 1, before the reach
    r = 32087.5 / 4
    n = math.ceil(reach / rate * r) - 1
    e["voices.count"] = "1"
    e["voices.0"] = "2 4 100 0 12 loop 1 0 %d 100 200 0 0" % (4 + n % 100)
    # the music player: tone.wav, 44,100 Hz, 2 channels, 44,100 frames, from 100 looping from 50, volume 200; the frame
    # heard at output sample `at`: the last sample given is at - 1, at 44,100 / 48,000 frames a sample
    e.update({"music.state": "playing", "music.track": "1", "music.rate": "44100", "music.frames": "44100",
              "music.from": "100", "music.loop": "1 from 50", "music.paused": "0", "music.volume": "200",
              "music.fade": "to 0 samples 0", "music.silence": "waiting 0 behind 0",
              "tracks.1": "tone.wav 44100 2 44100"})
    e["music.frame"] = str(100 + (at - 1) * 44100 // 48000)
    e["end"] = "1"
    return e


def compare(got, exp):
    """the fields that differ, as (key, expected, got)"""
    bad = []
    for k, v in exp.items():
        g = got.get(k)
        if isinstance(v, tuple):                        # a prefix held, the rest moving with time
            if g is None or not g.startswith(v[0] + " "):
                bad.append((k, v[0] + " ...", g))
        elif g != v:
            bad.append((k, v, g))
    # rows and states: what the changes made, by line (V-5, 3.6): rows above the picture the border's state 0; the row
    # of line 20 cut at its column 30 in the middle width's units, (4 + 30) x 3, into a state with palette version 1;
    # line 10 on scroll_x.0 7; line 70 on row0.1 = 33 + 1 - 70
    states = {int(k.split(".")[1]): v.split() for k, v in got.items() if re.fullmatch(r"states\.\d+", k)}
    cols = got.get("states.columns", "").split()

    def st(row, unit=0):
        parts = [p.split(":") for p in got.get("rows.%d" % row, "").split()]
        s = None
        for x0, sid in parts:
            if int(x0) <= unit:
                s = int(sid)
        return dict(zip(cols, states.get(s, []))) if s is not None else {}

    checks = [("rows.0", st(0).get("width"), "0"), ("rows.7", st(7).get("width"), "0"),
              ("rows.8 scroll_x.0", st(8).get("scroll_x.0"), "5"), ("rows.18 scroll_x.0", st(18).get("scroll_x.0"), "7"),
              ("rows.28 palette_version", st(28, 101).get("palette_version"), "0"),
              ("rows.28 palette_version at 102", st(28, 102).get("palette_version"), "1"),
              ("rows.48 window_right.1", st(48).get("window_right.1"), "1"),
              ("rows.50 window_right.1", st(50).get("window_right.1"), "3"),
              ("rows.68 region.2", st(68).get("region.2"), "5"),
              ("rows.78 row0.1", st(78).get("row0.1"), str(33 + 1 - 70)),
              ("rows.217 width", st(217).get("width"), "0")]
    for name, g, v in checks:
        if g != v:
            bad.append((name, v, g))
    return bad


def part1(a, plant=None):
    out = os.path.join(a.out, "scene" + ("-" + plant if plant else ""))
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    with wave.open(os.path.join(out, "tone.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(b"".join(struct.pack("<hh", (i * 97) % 2000 - 1000, (i * 31) % 2000 - 1000) for i in range(44100)))
    env = dict(os.environ, PORT_RESDIR=out)
    cmd = [os.path.join(a.build, "tests", "inspect_scene"), "--headless", "--updates", "40", "--inspect",
           os.path.join(out, "inspect.txt"), "--inspect-at", "30"] + (["--plant", plant] if plant else [])
    rc, so, se = run(cmd, env=env, cwd=out)
    if rc:
        return [("run", "exit 0", "exit %d: %s" % (rc, se.strip()[-300:]))]
    got = parse(os.path.join(out, "inspect.txt"))
    if len(got) != 1:
        return [("inspections", "1", str(len(got)))]
    return compare(got[0], expected())


# ---- 2. inspection disturbs nothing --------------------------------------------------------------------------------

EXAMPLES = {"glowjar": 1600, "driftwood": 2400}


def example_run(a, name, inspected, replay, tag):
    exe = os.path.join(a.build, "examples", name, name + ".app", "Contents", "MacOS", name)
    if not os.path.exists(exe):
        exe = os.path.join(a.build, "examples", name, name)
    out = os.path.join(a.out, name + "-" + tag)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    saves = os.path.join(out, "saves")
    os.makedirs(saves)
    env = dict(os.environ, PORT_SAVEDIR=saves)
    n = EXAMPLES[name]
    cmd = [exe, "--headless", "--updates", str(n), "--input", replay, "--shots", os.path.join(out, "shots"),
           "--sound", os.path.join(out, "sound.raw")]
    if inspected:
        cmd += ["--inspect", os.path.join(out, "inspect.txt"), "--inspect-at", "1-%d" % n]
    rc, so, se = run(cmd, env=env, cwd=out)
    state = re.search(r"state ([0-9a-f]{16})", so)
    return out, rc, state.group(1) if state else None


def same_run(x, y):
    """what differs between two runs' folders: their pictures, their sound, their state"""
    bad = []
    if x[1] or y[1]:
        bad.append("exit %d and %d" % (x[1], y[1]))
    if x[2] != y[2]:
        bad.append("state %s and %s" % (x[2], y[2]))
    if not filecmp.cmp(os.path.join(x[0], "sound.raw"), os.path.join(y[0], "sound.raw"), shallow=False):
        bad.append("the sound")
    sx, sy = sorted(os.listdir(os.path.join(x[0], "shots"))), sorted(os.listdir(os.path.join(y[0], "shots")))
    if sx != sy:
        bad.append("%d and %d pictures" % (len(sx), len(sy)))
    else:
        d = [s for s in sx if not filecmp.cmp(os.path.join(x[0], "shots", s), os.path.join(y[0], "shots", s),
                                               shallow=False)]
        if d:
            bad.append("%d pictures differ, the first %s" % (len(d), d[0]))
    return bad


def part2(a, prove=False):
    failed = 0
    for name in EXAMPLES:
        replay = os.path.join(ROOT, "examples", name, "replay.txt")
        plain = example_run(a, name, False, replay, "plain")
        if prove:
            # one line of the replay changed: the comparison must see it
            lines = open(replay).read().splitlines(True)
            k = next(i for i, l in enumerate(lines) if "key=" in l and not l.startswith("#"))   # its first key, an update later
            f, rest = lines[k].split(None, 1)
            lines[k] = "%d %s" % (int(f) + 1, rest)
            planted = os.path.join(a.out, name + "-replay-planted.txt")
            open(planted, "w").write("".join(lines))
            other = example_run(a, name, True, planted, "planted")
            bad = same_run(plain, other)
            print("%s %s: a replay with one line moved %s" % ("ok" if bad else "FAIL", name,
                                                              "differs: " + "; ".join(bad) if bad else "was not seen"))
            failed += not bad
            continue
        insp = example_run(a, name, True, replay, "inspected")
        bad = same_run(plain, insp)
        n = len(parse(os.path.join(insp[0], "inspect.txt")))
        if n != EXAMPLES[name]:
            bad.append("%d inspections for %d updates" % (n, EXAMPLES[name]))
        print("%s %s: plain and inspected at every update (%d inspections): %s" % (
            "FAIL" if bad else "ok", name, n, "; ".join(bad) if bad else
            "the same %d pictures, sound and state %s" % (len(os.listdir(os.path.join(plain[0], "shots"))), plain[2])))
        failed += bool(bad)
    return failed


# ---- 3. the inspection key ------------------------------------------------------------------------------------------

KEY_REPLAY = "5 key=7B\n9 key=41\n12\n"
# what the game is given (update, key, held, down, up), as --input numbers updates: F12 held from 5 to 8, A from 9 to 11
KEYS_GIVEN = [(5, "7B", 1, 1, 0), (6, "7B", 1, 0, 0), (7, "7B", 1, 0, 0), (8, "7B", 1, 0, 0), (9, "7B", 0, 0, 1),
              (9, "41", 1, 1, 0), (10, "41", 1, 0, 0), (11, "41", 1, 0, 0), (12, "41", 0, 0, 1)]


def part3(a, exe):
    """[] when the key is the game's without --inspect and the inspection's with it; else what is wrong"""
    out = os.path.join(a.out, "key")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    with wave.open(os.path.join(out, "tone.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(b"\0" * 44100 * 4)
    open(os.path.join(out, "replay.txt"), "w").write(KEY_REPLAY)
    env = dict(os.environ, PORT_RESDIR=out)
    bad = []
    for inspected in (0, 1):
        cmd = [exe, "--headless", "--updates", "16", "--input", "replay.txt", "--keys"]
        if inspected:
            cmd += ["--inspect", "inspect.txt"]
        rc, so, se = run(cmd, env=env, cwd=out)
        if rc:
            bad.append("exit %d: %s" % (rc, se.strip()[-200:]))
            continue
        got = [(int(m[0]), m[1], int(m[2]), int(m[3]), int(m[4]))
               for m in re.findall(r"^keys (\d+) (\w+) held (\d) down (\d) up (\d)$", so, re.M)]
        want = [k for k in KEYS_GIVEN if not (inspected and k[1] == "7B")]
        if got != want:
            bad.append("%s: the game was given %s, expected %s" % ("inspected" if inspected else "not inspected", got, want))
        if inspected:
            ins = parse(os.path.join(out, "inspect.txt"))
            ups = [i.get("update") for i in ins]
            if ups != ["6"]:
                bad.append("inspected: inspections at updates %s, expected one at 6" % ups)
    return bad


def plant_key(a):
    """scene.c built from a copy of the tree in which a replayed F12 reaches the game while the run inspects"""
    base = os.path.join(a.out, "plant-key")
    tree = os.path.join(base, "tree")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake", "tools"):
        shutil.copytree(os.path.join(ROOT, d), os.path.join(tree, d), ignore=shutil.ignore_patterns("__pycache__", "build"))
    shutil.copy(os.path.join(ROOT, "CMakeLists.txt"), tree)
    p = os.path.join(tree, "src", "engine", "input.c")
    s = open(p).read()
    old = "        in->keys[ENG_INSPECT_KEY >> 5] &= ~bit;\n"
    if s.count(old) != 1:
        raise SystemExit("plant key: the line is not in input.c once")
    open(p, "w").write(s.replace(old, ""))
    cache = open(os.path.join(a.build, "CMakeCache.txt")).read()
    opts = ["-D%s=%s" % (k, re.search(r"^%s:\w+=(.*)$" % k, cache, re.M).group(1)) for k in ("NPCE_HOST", "NPCE_RENDER")]
    b = os.path.join(base, "build")
    for cmd in (["cmake", "-S", tree, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DNPCE_TESTS=ON"] + opts,
                ["cmake", "--build", b, "--target", "inspect_scene"]):
        rc, so, se = run(cmd)
        if rc:
            raise SystemExit("plant key: %s failed\n%s%s" % (cmd[1], so[-1500:], se[-1500:]))
    return os.path.join(b, "tests", "inspect_scene")


def window_run(exe, inspected, out):
    """scene.c in a window, F12 and then A pressed through System Events: (the game's key lines, inspections' updates)"""
    import time
    for f in ("inspect.txt",):
        if os.path.exists(os.path.join(out, f)):
            os.remove(os.path.join(out, f))
    cmd = [exe, "--keys"] + (["--inspect", "inspect.txt"] if inspected else [])
    p = subprocess.Popen(cmd, cwd=out, env=dict(os.environ, PORT_RESDIR=out), stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True)
    try:
        time.sleep(3)
        for code in (111, 0):           # F12, then A
            subprocess.run(["osascript", "-e", 'tell application "System Events" to key code %d' % code], check=True,
                           timeout=30)
            time.sleep(1)
    finally:
        p.terminate()
        so = p.communicate(timeout=30)[0]
    keys = sorted(set(re.findall(r"^keys \d+ (\w+) ", so, re.M)))
    ins = [i.get("update") for i in parse(os.path.join(out, "inspect.txt"))] if inspected else []
    return keys, ins


def part3_window(a):
    exe = os.path.join(a.window, "tests", "inspect_scene")
    out = os.path.join(a.out, "key-window")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    with wave.open(os.path.join(out, "tone.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(b"\0" * 44100 * 4)
    bad = []
    keys, _ = window_run(exe, False, out)
    if keys != ["41", "7B"]:
        bad.append("not inspected: the game was given %s, expected F12 and A" % keys)
    keys, ins = window_run(exe, True, out)
    if keys != ["41"]:
        bad.append("inspected: the game was given %s, expected A alone" % keys)
    if len(ins) != 1:
        bad.append("inspected: %d inspections, expected 1" % len(ins))
    return bad


# each plant, and every field it must fail: the field it sets, and what follows from it (a border one line taller
# makes the screen drawn and its rows one taller; a scroll by line changes the state of the line it is on)
PLANTS = {"screen": ["screen.border", "screen.drawn", "rows.count"], "sprite": ["sprites.0.1"],
          "windows": ["windows.region.3"], "lines": ["lines.0", "rows.18 scroll_x.0"], "palette": ["palette.0"],
          "map": ["map.1.2"], "draw_list": ["draw_list.1.vertices.2"], "overlay": ["overlay.3"], "psg": ["psg.0"],
          "voice": ["voices.0"], "music": ["music.volume"]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--no-examples", action="store_true")
    ap.add_argument("--window", help="a macOS host build: the inspection key in a window as well (part 3)")
    a = ap.parse_args()
    a.build, a.out = os.path.abspath(a.build), os.path.abspath(a.out)
    if a.window:
        a.window = os.path.abspath(a.window)
    os.makedirs(a.out, exist_ok=True)
    failed = 0
    if a.prove:
        for plant, field in PLANTS.items():
            bad = part1(a, plant)
            keys = [b[0] for b in bad]
            ok = keys == field
            print("%s plant %s: fails %s" % ("ok" if ok else "FAIL", plant, ", ".join(keys) or "nothing"))
            failed += not ok
        if not a.no_examples:
            failed += part2(a, prove=True)
        bad = part3(a, plant_key(a))
        print("%s plant key: the key let through to the game %s" % ("ok" if bad else "FAIL",
                                                                    "fails: " + bad[0][:200] if bad else "was not seen"))
        failed += not bad
    else:
        bad = part1(a)
        for k, v, g in bad:
            print("FAIL %s: expected %s, got %s" % (k, v, g))
        print("%s known content: %d fields held%s" % ("FAIL" if bad else "ok", len(expected()) + 11,
                                                       ", %d differ" % len(bad) if bad else ""))
        failed += bool(bad)
        bad = part3(a, os.path.join(a.build, "tests", "inspect_scene"))
        for b in bad:
            print("FAIL the inspection key: %s" % b)
        print("%s the inspection key: the game's without --inspect, the inspection's with it (one inspection, at update 6)"
              % ("FAIL" if bad else "ok"))
        failed += bool(bad)
        if a.window:
            bad = part3_window(a)
            for b in bad:
                print("FAIL the inspection key in a window: %s" % b)
            print("%s the inspection key in a window: F12 the game's without --inspect; with it one inspection, A alone "
                  "given" % ("FAIL" if bad else "ok"))
            failed += bool(bad)
        if not a.no_examples:
            failed += part2(a)
    print("inspect: %s" % ("FAILED" if failed else "passed"))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
