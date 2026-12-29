#!/usr/bin/env python3
"""Cathode, the picture shader (docs/api.md 5.1), in numbers, headless:

    python3 tests/cathode/cathode.py --tests build/checks/tests [--sizes 1371x893,1920x1080] [--prove]

--tests: the folder holding the check programs (built with -DNPCE_TESTS=ON and a renderer). Each is run at each size
(RR_SIZE), and those that hold light on a display brighter than its white with RR_HDR=2.2 too; what each holds is in its
own comment:
- energy  light, edges, the gaps between lines, the phosphor's tail, a list and the console's own picture, and off again
- look    tones, primaries, 56 colours, dithers, strokes, writing at 512 across, the halo, the picture's shape
- dots    a layer or sprites on every other dot, see-through, and what is behind as sharp as without it
- scroll  a stroke at eleven parts of a dot, each way: its light and its place
- shade   a backdrop's steps, and the same asked for smooth
- surge   the supply: a picture suddenly brighter swells and comes back
- over    an empty overlay changes nothing, an opaque one covers its place alone; three stretches of a line as ten rows;
          lines of 512 above and below one of 256 held against it by place
- scan    the beam over several refreshes adds up to the steady picture, and what it has not reached is the picture before
- twice   an update drawn three times is the same picture to the bit, and a draw that changes something is seen
- still   scenes that stand for some updates are what they are when each is drawn whole, to the bit
- seldom  a picture is the same whether or not those before it were read
- paused  one update drawn 300 times: the picture stays, and settles
Each prints its numbers with RR_SAY=1 and exits 1 on a failure.

--prove (--out: a folder for it; --render; --plant: only those) builds the engine with one fault planted in a copy of its source, for each
fault, and each must fail the checks named; and energy run with a brightness it is not told of must miss its light."""
import argparse, os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "draw"))
import draw

HDR = {"RR_HDR": "2.2"}
# program, updates, the least size, settings beside the plain run
CHECKS = [("energy", 9, (256, 224), []), ("look", 138, (256, 224), [HDR]), ("dots", 150, (512, 448), []),
          ("scroll", 140, (512, 448), []), ("shade", 24, (256, 892), []), ("surge", 130, (256, 224), [HDR]), ("over", 100, (512, 448), []),
          ("scan", 40, (256, 224), [{"RR_SCAN": "2"}, dict(HDR, RR_SCAN="4")]),
          ("twice", 60, (256, 224), []), ("still", 460, (256, 224), [{"RR_SCAN": "2", "RR_DRAWS": "2"}]), ("seldom", 120, (256, 224), []),
          ("paused", 30, (256, 224), [])]
COMPOSE, SHADER = "src/engine/compose.c", "src/engine/cathode.c"
PLANTS = [
    ("across", [(COMPOSE, "    if (P->plain || r == P->sh)\n        return 0;\n    at = words", "    if (P->plain || r <= P->sh)\n        return 0;\n    at = words")],
     "lines of 512 among lines of 256 taken for lines of 256", ["look"]),
    ("finer", [(COMPOSE, "    if (!nfills)\n        return 0;\n    pass_begin(RR_TARGET_LIGHT);", "    nfills = 0;\n    if (!nfills)\n        return 0;\n    pass_begin(RR_TARGET_LIGHT);")],
     "finer tiles taken for a dither", ["look"]),
    ("behind", [(SHADER, "int even = t.lines == P->sh &&", "int even = 0 && t.lines == P->sh &&")],
     "a see-through layer's dots run together with what is behind them", ["dots"]),
    ("peel", [(COMPOSE, "            d->read_mask = SB_SPRITE | off;\n            d->write_mask = SB_SPRITE;\n        } else if (off) {",
               "            d->read_mask = SB_SPRITE;\n            d->write_mask = SB_SPRITE;\n        } else if (off) {")],
     "sprites on every other dot not lifted off what is behind them", ["dots"]),
    ("samples", [(COMPOSE, "                    F->uniforms[d->uniform].i[7][1] = 1;", "                    F->uniforms[d->uniform].i[7][1] = 0;")],
     "the scene between dots drawn sharpened for a window", ["scroll"]),
    ("smooth", [(COMPOSE, "        if (shade[y].on) {", "        if (0 && shade[y].on) {")], "a shade asked for left in steps", ["shade"]),
    ("scan", [(SHADER, "    scan.end += scan.step * (double)(1 + lost);", "    scan.end += 1.02 * scan.step * (double)(1 + lost);")],
     "the beam a little further each refresh than it draws", ["scan"]),
    ("kept", [(SHADER, "        seconds = (float)(at - before_at);", "        seconds = 1.0f;")], "the phosphor's glow gone at once", ["energy", "look"]),
    ("widths", [("src/render/shaders/cathode/cathode.glsl", "        if (mine != its)", "        if (false)")],
     "the line above taken for one of this line's pixel width", ["over"]),
    ("part", [(COMPOSE, "        part[k] = to - from;", "        part[k] = 1.0f / (float)(ncuts + 1);")], "each stretch of a line counted for as much", ["over"]),
    ("down", [(COMPOSE, "            to->down = 0.5f - raster_at[k];", "            to->down = 0.5f - raster_at[0];")], "every stretch of a line drawn at the first's height", ["over", "scroll"]),
    ("reached", [(SHADER, "                reached = LIGHT_OF(LAID_NEAR);", "                reached = LIGHT_OF(LAID_NEAR) * 0;")], "an overlay left out of the beam on a scene of whole dots", ["over"]),
    ("writes", [(SHADER, "same = textures_same() && !F->nshaders;", "same = F->ntexops == 0;")], "a picture that writes what is there already taken for a new one", ["twice"]),
    ("stands", [(SHADER, "    scene.changed |= !same || scene.draws;", "    scene.changed |= scene.draws;")], "a tile written while the scene stands not seen", ["still"]),
    ("unread", [("src/render/" + f, "ps->target == RR_TARGET_TEXTURE || ps->target == RR_TARGET_LIGHT || sized(ps) ? again : !window;",
                 "ps->target == RR_TARGET_TEXTURE || sized(ps) ? again : !window;") for f in ("metal/rr_metal.m", "vulkan/rr_vulkan.c")],
     "the light kept for later pictures drawn only for a read", ["seldom"]),
    ("paused", [(SHADER, "held.times > 0 && held.times < KEPT_FOR", "held.times > 0")], "a paused picture held until its light is let go", ["paused"]),
    ("crossing", [(SHADER, "LIGHT_OF(TUBE + (tubed > 1 ? before : now))", "LIGHT_OF(TUBE + now)")], "what the beam has not reached yet shown as the new picture", ["scan"]),
]
SIZES = "1371x893,1920x1080,1191x893,2560x1440"


def run(tests, name, updates, size, env):
    exe = os.path.join(os.path.abspath(tests), "cathode_" + name)
    if not os.path.exists(exe):
        exe += ".exe"
    e = dict(os.environ, RR_SIZE=size, **env)
    try:
        p = subprocess.run([exe, "--headless", "--updates", str(updates)], capture_output=True, text=True, env=e, timeout=300)
    except subprocess.TimeoutExpired:
        return name, size, env, False, "timed out"
    text = (p.stdout + p.stderr).strip()
    # a run that ends before its last check would exit 0 and say nothing
    return name, size, env, p.returncode == 0 and " ok" in text, text


def planted(a, name, patches, what, must):
    """the engine built with the fault; whether each check named passed"""
    base, tree = draw.plant_tree(a, name, patches)
    b = os.path.join(base, "build")
    for cmd in (["cmake", "-S", tree, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DNPCE_TESTS=ON", "-DNPCE_RENDER=" + a.render],
                ["cmake", "--build", b, "--target"] + ["cathode_" + n for n in must]):
        subprocess.run(cmd, check=True, capture_output=True, text=True)
    got = {}
    for check, updates, _, more in CHECKS:
        if check in must:
            got[check] = all(run(os.path.join(b, "tests"), check, updates, "1371x893", env)[3] for env in [{}] + more)
    shutil.rmtree(base)
    return name, what, got


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--tests", required=True)
    a.add_argument("--sizes", default=SIZES)
    a.add_argument("--only")
    a.add_argument("--plant")
    a.add_argument("--jobs", type=int, default=4)
    a.add_argument("--prove", action="store_true")
    a.add_argument("--out")
    a.add_argument("--render", default="metal")
    a = a.parse_args()
    if a.prove and not a.out:
        sys.exit("--prove needs --out")
    bad = []
    pool = ThreadPoolExecutor(max_workers=a.jobs)
    runs = []
    for name, updates, least, more in CHECKS:
        if a.only and name not in a.only.split(","):
            continue
        for size in a.sizes.split(","):
            w, h = (int(v) for v in size.split("x"))
            if w >= least[0] and h >= least[1]:
                runs += [pool.submit(run, a.tests, name, updates, size, env) for env in [{}] + more]
    for r in runs:
        name, size, env, ok, text = r.result()
        what = f"{name} {size}" + "".join(f" {k}={v}" for k, v in env.items())
        print(("ok   " if ok else "FAIL ") + what + ("" if ok else ": " + " | ".join(text.splitlines()[:4])[:500]))
        if not ok:
            bad.append(what)
    if a.prove:
        print("\n-- must fail --")
        ok = run(a.tests, "energy", 9, "1371x893", HDR)[3]
        print(("FAIL " if ok else "ok   ") + "energy with RR_HDR=2.2, which it knows nothing of: " + ("passed" if ok else "failed, as it must"))
        if ok:
            bad.append("proof energy")
        a.out = os.path.abspath(a.out)
        plants = ThreadPoolExecutor(max_workers=4)
        for name, what, got in plants.map(lambda p: planted(a, *p), [p for p in PLANTS if not a.plant or p[0] in a.plant.split(",")]):
            missed = [k for k, v in got.items() if v]
            print(("FAIL " if missed else "ok   ") + f"[{name}] {what}: " + ", ".join(f"{k} {'passed' if v else 'failed'}" for k, v in got.items()))
            if missed:
                bad.append("proof " + name)
    print(f"\n{len(bad)} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
