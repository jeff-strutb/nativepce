#!/usr/bin/env python3
"""Stage 16's speed measure: the engine's own work per thread, read from its profiler (docs/checks.md section 14).

    python3 tests/speed/speed.py --build build/s16-metal --out build/s16-speed/mac [--label "..."]
    python3 tests/speed/speed.py --build build/s16-win-d3d12 --remote build/remote/win-d3d12.json --out ... [--label ...]
    python3 tests/speed/speed.py --remote build/remote/linux-lvp.json --build-there --out ... [--label ...]

--build: a Release build with -DNPCE_TESTS=ON -DNPCE_EXAMPLES=ON (tests/speed_scenes, glowjar_speed, driftwood_speed,
speed_decode). --remote: the programs run on that machine through tests/remote.py (cross-built here and sent, or with
--build-there sent as source and built there in Release). Nothing here judges a figure: the figures are printed and
written to OUT/speed.json, with the machine they were taken on as --label gives it.

What is measured (tests/speed/bench.c reads the profiler each picture; the first 10 pictures are left out):
- pictures, headless with every picture drawn (RR_DRAW=1) at each window size (RR_SIZE; "screen" is none, the screen's
  own pixels): the speed scenes idle, tiles, heavy, order0, order1, order2 (tests/speed/scenes.c), and each example's
  replay. Per picture: engine (the game thread in the engine), render (the render thread's CPU, handing the picture to
  the GPU and waiting for a frame in flight; not the GPU's own time), and the game's own update and draw.
- sound, headless: the scenes sound (every voice) and sound_music (and a FLAC track); "between", the time from an
  update's end to the next draw's start, is that update's sound made on the game thread (headless, sound.c) and, with a
  track, the wait for the decoder thread to fill its ring (music.c); per second of sound it is its mean x 60.
- the decoder: tests/speed/decode.c, the music player's decoders on their own, per second of sound.
"""
import argparse, json, os, platform, shlex, shutil, subprocess, sys, tarfile, io, wave, struct, math

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import remote  # noqa: E402

SCENES = ["idle", "tiles", "heavy", "heavy_nopal", "order0", "order1", "order2"]
SIZES = ["screen", "1280x720", "1920x1080", "3840x2160"]
EXAMPLES = {"glowjar": 1600, "driftwood": 2400}


class Runner:
    def __init__(self, a):
        self.a = a
        self.t = remote.load(a.remote) if a.remote else None
        self.exe_suffix = ".exe" if self.t and self.t["shell"] == "cmd" else ""

    def local_exe(self, name):
        b = self.a.build
        for p in (os.path.join(b, "tests", name + ".app", "Contents", "MacOS", name), os.path.join(b, "tests", name),
                  os.path.join(b, "tests", name + ".exe")):
            if os.path.exists(p):
                return p
        raise SystemExit("speed: no %s in %s" % (name, b))

    def run(self, name, args, env):
        if not self.t:
            r = subprocess.run([self.local_exe(name)] + args, env=dict(os.environ, **env), capture_output=True,
                               text=True, timeout=1800)
            return r.returncode, r.stdout, r.stderr
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "remote.py"), "run", self.t["path"],
                            "speed/" + name + self.exe_suffix, "--"] + args, env=dict(os.environ, **env),
                           capture_output=True, text=True, timeout=3600)
        return r.returncode, r.stdout, r.stderr

    def prepare(self):
        """the programs there: sent from the build here, or built there in Release"""
        if not self.t or self.a.no_build:
            return
        names = ["speed_scenes", "glowjar_speed", "driftwood_speed", "speed_decode"]
        if self.a.build_there:
            t = self.t
            rt = t["dir"] + "/src/speed"
            buf = io.BytesIO()
            with tarfile.open(fileobj=buf, mode="w", format=tarfile.GNU_FORMAT) as tar:
                for d in ("CMakeLists.txt", "cmake", "include", "src", "third_party", "tests", "examples", "tools"):
                    tar.add(os.path.join(ROOT, d), arcname="tree/" + d,
                            filter=lambda i: None if "/build" in i.name[5:] else i)
            cfg = " ".join(shlex.quote(c) for c in t.get("configure", []))
            cp = " ".join("b/tests/%s" % n for n in names)
            cmd = (f"rm -rf {rt} && mkdir -p {rt} && cd {rt} && tar -xf - && "
                   f"cmake -S tree -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DNPCE_TESTS=ON -DNPCE_EXAMPLES=ON {cfg} "
                   f"> cfg.log 2>&1 && cmake --build b --target {' '.join(names)} > build.log 2>&1 && "
                   f"mkdir -p {t['dir']}/bin/speed && cp {cp} {t['dir']}/bin/speed/ && "
                   f"grep -c 'warning:' build.log; true || {{ tail -40 cfg.log build.log; exit 1; }}")
            r = subprocess.run(remote.ssh_cmd(t) + [cmd], input=buf.getvalue(), capture_output=True,
                               env=remote.ssh_env(), timeout=3600)
            print("built there: warnings %s %s" % (r.stdout.decode().strip(), r.stderr.decode()[-500:]))
            if r.returncode:
                raise SystemExit("speed: the build there failed")
        else:
            for n in names:
                remote.send(self.t, os.path.join(self.a.build, "tests", n + self.exe_suffix), "speed")


def speed_of(out):
    for line in out.splitlines():
        if line.startswith("SPEED "):
            return json.loads(line[6:])
    return None


def resources(a, name):
    """the folder a program's files are read from (PORT_RESDIR): the example's package, or the speed scenes' track"""
    d = os.path.join(a.out, "res-" + name)
    if os.path.isdir(d):
        return d
    os.makedirs(d)
    if name == "scenes":
        shutil.copy(os.path.join(ROOT, "examples", "driftwood", "data", "music.flac"), os.path.join(d, "track.flac"))
        return d
    b = a.res_build or a.build
    for p in (os.path.join(b, "tests", name + "_speed.app", "Contents", "Resources"), os.path.join(b, "tests")):
        if os.path.isdir(os.path.join(p, "shaders")):
            shutil.copytree(os.path.join(p, "shaders"), os.path.join(d, "shaders"))
            break
    if name == "driftwood":
        for f in os.listdir(os.path.join(ROOT, "examples", "driftwood", "data")):
            shutil.copy(os.path.join(ROOT, "examples", "driftwood", "data", f), d)
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build")
    ap.add_argument("--res-build", help="where the examples' compiled shaders are, if not --build")
    ap.add_argument("--remote")
    ap.add_argument("--build-there", action="store_true")
    ap.add_argument("--no-build", action="store_true", help="the programs are there already (sent or built before)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--label", default="")
    ap.add_argument("--sizes", default=",".join(SIZES))
    ap.add_argument("--updates", type=int, default=600)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    os.makedirs(a.out, exist_ok=True)
    R = Runner(a)
    R.prepare()
    res = {"label": a.label, "here": platform.platform(), "pictures": {}, "examples": {}, "sound": {}, "decode": {}}
    only = set(a.only.split(",")) if a.only else None
    sizes = a.sizes.split(",")

    def want(k):
        return not only or k in only

    for sc in SCENES:
        if not want(sc):
            continue
        for sz in sizes:
            env = {"RR_DRAW": "1"}
            if sz != "screen":
                env["RR_SIZE"] = sz
            rc, so, se = R.run("speed_scenes", ["--headless", "--updates", str(a.updates), "--part", sc], env)
            s = speed_of(so)
            res["pictures"]["%s@%s" % (sc, sz)] = s if not rc else {"failed": rc, "stderr": se[-500:]}
            print("%-8s %-10s engine %s render %s" % (sc, sz, fmt(s, "engine"), fmt(s, "render")), flush=True)
    for ex, n in EXAMPLES.items():
        if not want(ex):
            continue
        for sz in sizes:
            env = {"RR_DRAW": "1", "PORT_RESDIR": resources(a, ex),
                   "PORT_SAVEDIR": os.path.join(a.out, "saves-" + ex + "-" + sz)}
            shutil.rmtree(env["PORT_SAVEDIR"], ignore_errors=True)
            os.makedirs(env["PORT_SAVEDIR"])
            if sz != "screen":
                env["RR_SIZE"] = sz
            rc, so, se = R.run(ex + "_speed", ["--headless", "--updates", str(n), "--input",
                                               os.path.join(ROOT, "examples", ex, "replay.txt")], env)
            s = speed_of(so)
            state = [l for l in so.splitlines() if " state " in l]
            res["examples"]["%s@%s" % (ex, sz)] = dict(s or {}, state=state[0] if state else None) if not rc else \
                {"failed": rc, "stderr": se[-500:]}
            print("%-8s %-10s engine %s render %s update %s draw %s  %s" % (
                ex, sz, fmt(s, "engine"), fmt(s, "render"), fmt(s, "update"), fmt(s, "draw"),
                state[0] if state else "rc %d %s" % (rc, se[-200:])), flush=True)
    for sc in ("sound", "sound_music"):
        if not want(sc):
            continue
        rc, so, se = R.run("speed_scenes", ["--headless", "--updates", "1200", "--part", sc],
                           {"PORT_RESDIR": resources(a, "scenes")})
        s = speed_of(so)
        res["sound"][sc] = s if not rc else {"failed": rc, "stderr": se[-500:]}
        b = (s or {}).get("between") or {}
        print("%-12s between an update: median %.4f ms, mean %.4f ms: %.3f ms per second of sound" % (
            sc, b.get("median", -1), b.get("mean", -1), b.get("mean", -1) * 60), flush=True)
    if want("decode"):
        files = decode_files(a)
        rc, so, se = R.run("speed_decode", [os.path.join(resources(a, "decode"), f) for f in files],
                           {"PORT_RESDIR": resources(a, "decode")})
        for line in so.splitlines():
            if line.startswith("DECODE "):
                d = json.loads(line[7:])
                res["decode"][os.path.basename(d["file"])] = d
                print("decode %-16s %6u Hz %u ch: %.4f ms per second of sound" % (
                    os.path.basename(d["file"]), d["rate"], d["channels"], d["ms_per_s"]), flush=True)
        if rc:
            print("decode failed: %s" % se[-300:])
    json.dump(res, open(os.path.join(a.out, "speed.json"), "w"), indent=1)


def decode_files(a):
    """a 48 kHz and a 44.1 kHz stereo file, ten seconds each, as WAV and FLAC (flac makes the FLAC)"""
    d = resources(a, "decode")
    out = []
    for rate in (48000, 44100):
        w = os.path.join(d, "s%d.wav" % rate)
        if not os.path.exists(w):
            with wave.open(w, "wb") as f:
                f.setnchannels(2)
                f.setsampwidth(2)
                f.setframerate(rate)
                f.writeframes(b"".join(struct.pack("<hh", int(9000 * math.sin(i * 0.031)), int(9000 * math.sin(i * 0.017)))
                                       for i in range(rate * 10)))
            subprocess.run(["flac", "-s", "-f", "-o", w[:-4] + ".flac", w], check=True)
        out += [os.path.basename(w), os.path.basename(w)[:-4] + ".flac"]
    return out


def fmt(s, k):
    v = (s or {}).get(k)
    return "%.4f/%.4f" % (v["median"], v["p95"]) if v else "-"


if __name__ == "__main__":
    main()
