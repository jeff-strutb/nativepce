#!/usr/bin/env python3
"""Stage 17's checks of the drawing pipeline (docs/api.md 4 and 5's overlays), headless:

    python3 tests/draw/draw.py --tests build/s17-metal/tests --out build/draw-metal --render metal [--prove]
    python3 tests/draw/draw.py --compare build/draw-metal build/draw-d3d12

--tests: the folder holding the check programs (built with -DNPCE_TESTS=ON), or tests/remote.py's wrappers for
them; with NPCE_REMOTE=TARGET.json and no --tests, they are built from this tree for that machine and run there. Each check prints NAME: ok, or FAIL lines and NAME: FAILED, and exits 1 on a failure:
- features (from nativeshvc's tests/scenes/feature.c): a triangle by the exact rule, lines, a full-colour and an indexed
  image, a game's shader, an overlay
- mesh, depth, pixel (from nativeshvc's own, adapted to this API; depth's composed scenario rewritten for this engine's
  layers, sprites and windows, pixel's two scenarios added for its pixel widths and border)
- to_image (from nativeshvc's): lists drawn into images, and read there; lists: a picture of draw lists alone; rewrite (from nativeshvc's): a map and a tile
  written more than once between two pictures; shades_smooth: a backdrop and a border by line, drawn as one shade
- place (this engine's): a list or an image in a layer's place among both sets' layers and sprites, under each of the
  three SuperGrafx orders, with windows, regions and changes by line across it, at each pixel width with a border
Every value is worked out in the check's own comment. pixel also runs at two window sizes that are not the screen's
(RR_SIZE 640 x 360 and 360 x 640: letterboxed at the sides, and above and below). The game shaders (tests/draw/shaders) are compiled by tools/npce-shaders for every
backend (DXC names dxc for Direct3D 12's). Each check's pictures are kept (--shots) for --compare, which compares two
runs' pictures, picture for picture, and says how many pixels differ and by how much.

--prove builds the engine (and, for the shader tool's plant, the shaders) with one fault planted in a copy of its
source, for each fault, and each must fail the checks named for it (NPCE_REMOTE=TARGET.json builds and runs them on
another machine, tests/remote.py). --render names the renderer a local plant is built with.
"""
import argparse, os, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import remote

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.join(ROOT, "tests", "draw")
CHECKS = [("features", 2, {}), ("mesh", 12, {}), ("depth", 35, {}), ("pixel", 13, {}),
          ("pixel", 13, {"RR_SIZE": "640x360"}), ("pixel", 13, {"RR_SIZE": "360x640"}), ("place", 15, {}),
          ("to_image", 11, {}), ("lists", 6, {}), ("rewrite", 4, {"RR_SIZE": "256x224"}), ("shades_smooth", 5, {"RR_SIZE": "1024x896"})]
PROGRAMS = list(dict.fromkeys(c[0] for c in CHECKS))
failures = []


def say(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures.append(text)
    return ok


def shaders(tool, out):
    """the game shaders compiled for every backend into out/shaders"""
    d = os.path.join(out, "shaders")
    os.makedirs(d, exist_ok=True)
    r = subprocess.run([sys.executable, tool, os.path.join(HERE, "shaders"), d], capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise RuntimeError(f"npce-shaders: {r.stdout}{r.stderr}")
    return out


def run_check(exe, updates, env_extra, res, shots, timeout=300):
    """one check program, headless; (passed, its output)"""
    env = dict(os.environ)
    env["PORT_RESDIR"] = res
    env.update(env_extra)
    args = [exe, "--headless", "--updates", str(updates)] + (["--shots", shots] if shots else [])
    try:
        p = subprocess.run(args, capture_output=True, text=True, timeout=timeout, env=env)
    except subprocess.TimeoutExpired:
        return False, "timed out"
    return p.returncode == 0, (p.stdout + p.stderr).strip()


def checks(tests, out, res, label="", only=None, keep=True):
    """each check in turn; the names of those that failed"""
    bad = []
    for name, updates, env in CHECKS:
        if only and name not in only:
            continue
        tag = name + ("-" + env["RR_SIZE"] if env else "")
        exe = os.path.join(tests, name)
        if not os.path.exists(exe) and os.path.exists(exe + ".exe"):
            exe += ".exe"
        shots = os.path.join(out, "shots", tag) if keep else None
        if shots and os.path.exists(shots):
            shutil.rmtree(shots)
        ok, text = run_check(exe, updates, env, res, shots)
        if shots and ok:
            # the folder is not made here: the engine makes it (api.md 10; docs/native-engine-plan.md stage 15, rough edge 7)
            got = len([f for f in os.listdir(shots) if f.endswith(".ppm")]) if os.path.isdir(shots) else 0
            if got != updates:
                ok, text = False, f"FAIL --shots into a folder not yet made: {got} of {updates} pictures written"
        lines = [l for l in text.splitlines() if l.startswith("FAIL")] + \
                [l for l in text.splitlines() if l.startswith(("shows", "a1", "a2"))]
        if label:
            print(f"     {label} {tag}: {'passed' if ok else 'failed'}" + (f" ({lines[0][:150]})" if lines and not ok else ""))
        else:
            say(ok, f"{tag}" + ("" if ok else ": " + " | ".join(lines[:4])[:400] or text[-300:]))
            for l in lines:
                if l.startswith(("shows", "a1", "a2")):
                    print("       " + l)
        if not ok:
            bad.append(name)
    return bad


# ---- faults planted in a copy of the engine ----
PLANTS = [
    ("exact-rule", [("src/engine/draw.c", "            o->x = floorf(o->x + 0.5f);\n", "")],
     "the exact rule leaving x where given", ["features"]),
    ("list-depth-swap", [("src/engine/compose.c", "            u->f[6][2] = l->order == NPCE_DEPTH_NEAR_1 ? z : nearz;\n            u->f[6][3] = l->order == NPCE_DEPTH_NEAR_1 ? nearz : z;",
                          "            u->f[6][2] = z;\n            u->f[6][3] = nearz;")],
     "a list's z reversed in its slice (NEAR_0)", ["mesh", "depth"]),
    ("cull-flip", [("src/engine/compose.c", "        d->front_ccw = cm->front_ccw;", "        d->front_ccw = !cm->front_ccw;")],
     "the front face's winding taken the other way", ["depth"]),
    ("keep-ignored", [("src/engine/compose.c", "d->depth = cm->keep ? RR_DEPTH_KEEP : RR_DEPTH_LEQUAL;",
                       "d->depth = RR_DEPTH_LEQUAL;")],
     "depth_keep writing the depth", ["depth"]),
    ("mesh-size", [("src/engine/shaders/list_mesh.vert", "vec3 d = model * inst.w + inst.xyz", "vec3 d = model + inst.xyz")],
     "a mesh's instances drawn at size 1 (the vertex stage)", ["mesh"]),
    ("origin-border", [("src/engine/compose.c", "        u->f[7][0] = (float)(P->left * ENG_UNITS(P->pixel_width));",
                        "        u->f[7][0] = 0.0f;")],
     "a list placed from the screen's left edge, not the picture's", ["pixel", "place"]),
    ("no-overlay", [("src/engine/compose.c", "        if (!o->image || o->alpha <= 0)\n            continue;",
                     "        if (1)\n            continue;")],
     "the overlays not drawn", ["features"]),
    ("unkept-list", [("src/engine/compose.c", "            d->stencil = id == inpass_list ? RR_STENCIL_MARK : RR_STENCIL_EQUAL;",
                      "            d->stencil = id == inpass_list ? RR_STENCIL_MARK : RR_STENCIL_OFF;")],
     "a list's draws not kept to its strips", ["place"]),
    ("placed-in-front", [("src/engine/compose.c", "        u->f[3][0] = at_depth(DEPTH_LAYER[GENERAL][SET]);\n        d->tex[0] = RR_TEX_SIDE0",
                          "        u->f[3][0] = at_depth(DEPTH_FRONT[GENERAL][SET]);\n        d->tex[0] = RR_TEX_SIDE0")],
     "a list drawn apart placed at its set's sprites' front depth", ["depth", "place"]),
    ("slice-past-sprites", [("src/engine/compose.c", "static const float LIST_FAR[2] = { 0.5f, 0.875f };",
                             "static const float LIST_FAR[2] = { 0.8f, 0.875f };")],
     "set 0's list slice reaching past its sprites behind (0.7376 to 0.8)", ["depth"]),
    ("palette-box", [("src/engine/compose.c", "            if (pal >= 0 && p != pal)\n                return -1;\n            pal = p;",
                      "            if (pal >= 0)\n                return pal;\n            pal = p;")],
     "a list taking one palette version for its whole box", ["place"]),
    ("image-scroll", [("src/engine/compose.c", "    putf(&w[4], (float)((double)s->scroll_x[k] + (double)s->scroll_x_sub[k] / 256.0));",
                       "    putf(&w[4], (float)((double)s->scroll_x_sub[k] / 256.0));")],
     "an image layer not scrolled across", ["place"]),
    ("image-row0", [("src/engine/compose.c", "    putf(&w[5], (float)((double)s->row0[k] + (double)s->scroll_y_sub[k] / 256.0));",
                     "    putf(&w[5], (float)((double)P->layer[k].scroll_y + (double)s->scroll_y_sub[k] / 256.0));")],
     "an image layer's vertical scroll by line not kept (V-5)", ["place"]),
    ("inpass-depth", [("src/engine/compose.c", "            frexpf(at_depth(DEPTH_LAYER[0][k]), &e);\n            d->depth_max = ldexpf(0.5f, e);",
                       "            frexpf(at_depth(DEPTH_LAYER[0][k]), &e);\n            d->depth_max = 0.0f;")],
     "the list drawn in the picture's pass over all of its depth, past its layer's", ["depth"]),
    ("inpass-unset", [("src/engine/compose.c", "        if (pass && id == inpass_list) {", "        if (pass && !id) {")],
     "that list's samples not set to its layer's depth", ["place"]),
    ("lists-depth", [("src/engine/compose.c", "        if (drawn) {\n            fill_shade", "        if (0 && drawn) {\n            fill_shade")],
     "one list's depth hiding the next's, in a picture of lists alone", ["lists"]),
    ("lists-border", [("src/engine/compose.c", "    if ((d = fills_draw(NULL)))\n        d->depth = RR_DEPTH_OFF;\n    overlay_draws();", "    nfills = 0;\n    overlay_draws();")],
     "a list drawn past its picture seen in the border", ["lists"]),
    ("to-image-order", [("src/engine/compose.c", "        ps->depth_clear = near1 ? 0.0f : 1.0f;     /* the farthest */", "        ps->depth_clear = near1 ? 1.0f : 1.0f;")],
     "an image's list cleared to the near end of its depth", ["to_image"]),
    ("to-image-palette", [("src/engine/compose.c", "    int pal = side == S_IMAGE ? image_pal :", "    int pal = side == S_IMAGE ? image_pal + 1 :")],
     "an indexed image drawn into an image through a later line's palette", ["to_image"]),
    ("shade-edge", [("src/engine/picture.c", "abs(shade_step(to - 1, k) - shade_step(to, k)) <= shades_most", "abs(shade_step(to - 1, k) - shade_step(to, k)) <= 7")],
     "an edge smoothed as a shade", ["shades_smooth"]),
    ("shade-parts", [("src/engine/picture.c", "                shade_val[r] = -1;\n    }", "                shade_val[r] = shade_val[r];\n    }")],
     "a line of two colours smoothed as one", ["shades_smooth"]),
    ("shots-folder", [("src/engine/loop.c", "            shots_dir = argv[++i], shots_folder();", "            shots_dir = argv[++i];")],
     "--shots not making its folder", ["features"]),
    ("pixel-half", [("tools/npce-shaders", "vec2 npce_pixel() { return (npce_p - npce_u.f[7].xy) / npce_u.f[6].xy; }",
                     "vec2 npce_pixel() { return (npce_p - npce_u.f[7].xy) / npce_u.f[6].xy + 0.5; }")],
     "npce_pixel() half a list pixel off (the shader tool)", ["pixel"]),
]


def plant_tree(a, name, patches):
    base = os.path.join(a.out, "plant", name)
    tree = os.path.join(base, "tree")
    if os.path.exists(base):
        shutil.rmtree(base)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake", "tools"):
        if os.path.exists(os.path.join(ROOT, d)):
            shutil.copytree(os.path.join(ROOT, d), os.path.join(tree, d),
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build"))
    shutil.copy(os.path.join(ROOT, "CMakeLists.txt"), tree)
    for path, old, new in patches:
        p = os.path.join(tree, path)
        s = open(p).read()
        if s.count(old) != 1:
            raise RuntimeError(f"plant {name}: '{old}' found {s.count(old)} times in {path}")
        open(p, "w").write(s.replace(old, new))
    if any(p[0].startswith(("src/engine/shaders", "src/render/shaders")) for p in patches):
        r = subprocess.run(["sh", os.path.join(tree, "src", "render", "shaders", "build.sh")], capture_output=True, text=True,
                           timeout=600)
        if r.returncode or "warning" in r.stderr:
            raise RuntimeError(f"plant {name}: shaders/build.sh: {r.stderr[-800:]}")
    return base, tree


def build_checks(a, base, tree):
    """the checks built from the tree; the folder holding them (or their wrappers)"""
    t = remote.target_of_env()
    if t:
        d = os.path.join(base, "wrappers")
        os.makedirs(d, exist_ok=True)
        for n in PROGRAMS:
            w = remote.build(t, tree, base, n)
            shutil.copy(w, os.path.join(d, n))
            os.chmod(os.path.join(d, n), 0o755)
        return d
    b = os.path.join(base, "build")
    for cmd in (["cmake", "-S", tree, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DNPCE_TESTS=ON", "-DNPCE_HOST=null",
                 "-DNPCE_RENDER=" + a.render],
                ["cmake", "--build", b, "--target", *PROGRAMS]):
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
        if r.returncode:
            raise RuntimeError(f"{' '.join(cmd)}: {r.stdout[-1500:]}{r.stderr[-1500:]}")
    return os.path.join(b, "tests")


def prove(a, res):
    print("\n-- faults planted (each must fail the checks named) --")

    def built(name, patches):
        """the plant's folder and the programs built from it, or what stopped it"""
        try:
            base, tree = plant_tree(a, name, patches)
            if name == "pixel-half":
                return base, a.tests, shaders(os.path.join(tree, "tools", "npce-shaders"), os.path.join(base, "res"))
            return base, build_checks(a, base, tree), res
        except RuntimeError as e:
            return e
    # a few built side by side, and each one's checks run in turn
    pool = ThreadPoolExecutor(max_workers=1 if remote.target_of_env() else 4)
    chosen = [p for p in PLANTS if not a.plants or p[0] in a.plants.split(",")]
    ready = {p[0]: pool.submit(built, p[0], p[1]) for p in chosen if p[0] != "shots-folder" or not remote.target_of_env()}
    for name, patches, what, must in chosen:
        if name == "shots-folder" and remote.target_of_env():
            # tests/remote.py makes --shots's folder there before every run, so the engine's own making of it cannot
            # be seen on another machine
            print(f"\n[{name}] not run on another machine: tests/remote.py makes --shots's folder there itself")
            continue
        print(f"\n[{name}] {what}: must fail {', '.join(must)}")
        got = ready[name].result()
        if isinstance(got, RuntimeError):
            say(False, f"[{name}] not built: {str(got)[:400]}")
            continue
        base, tests, pres = got
        bad = checks(tests, os.path.join(base, "out"), pres, label=" ", only=set(must), keep=True)
        shutil.rmtree(base)
        say(set(must) <= set(bad), f"[{name}] fails {', '.join(sorted(set(bad))) or 'nothing'}, as it must ({', '.join(must)})")


# ---- comparing two runs' pictures ----
def ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts, i = [], 0
    while len(parts) < 4:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        parts.append(data[i:j])
        i = j
    w, h = int(parts[1]), int(parts[2])
    return w, h, data[i + 1:i + 1 + w * h * 3]


def compare(a_dir, b_dir):
    print(f"-- pictures of {a_dir} against {b_dir} --")
    total_diff = 0
    for root, _, files in sorted(os.walk(os.path.join(a_dir, "shots"))):
        for f in sorted(files):
            if not f.endswith(".ppm"):
                continue
            rel = os.path.relpath(os.path.join(root, f), a_dir)
            other = os.path.join(b_dir, rel)
            if not os.path.exists(other):
                print(f"     {rel}: missing in {b_dir}")
                continue
            wa, ha, pa = ppm(os.path.join(root, f))
            wb, hb, pb = ppm(other)
            if (wa, ha) != (wb, hb):
                print(f"     {rel}: {wa} x {ha} against {wb} x {hb}")
                total_diff += 1
                continue
            n, most, at = 0, 0, None
            for k in range(0, len(pa), 3):
                if pa[k:k + 3] != pb[k:k + 3]:
                    d = max(abs(pa[k + c] - pb[k + c]) for c in range(3))
                    n += 1
                    if d > most:
                        most, at = d, (k // 3 % wa, k // 3 // wa)
            if n:
                total_diff += 1
                print(f"     {rel}: {n} of {wa * ha} pixels differ, at most by {most} of 255 (the largest at {at})")
    print(f"     {total_diff} pictures differ")
    return total_diff


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tests")
    ap.add_argument("--out")
    ap.add_argument("--render", default="metal")
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--compare", nargs=2)
    ap.add_argument("--plants", default="", help="with --prove, only these plants (comma separated)")
    a = ap.parse_args()
    if a.compare:
        compare(*a.compare)
        return 0
    a.out = os.path.abspath(a.out)
    if not a.tests:
        if not remote.target_of_env():
            sys.exit("--tests, or NPCE_REMOTE naming a target the checks are built for")
        # the checks built from this tree for the other machine (as a plant with no fault), run through wrappers
        base, tree = plant_tree(a, "none", [])
        a.tests = build_checks(a, base, tree)
    a.tests = os.path.abspath(a.tests)
    res = shaders(os.path.join(ROOT, "tools", "npce-shaders"), os.path.join(a.out, "res"))
    print("-- the checks --")
    checks(a.tests, a.out, res)
    if a.prove:
        prove(a, res)
    print(f"\n{len(failures)} failed" + (": " + "; ".join(failures[:10]) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
