#!/usr/bin/env python3
"""Stage 8's feature check (docs/api.md 7, 8 and 10), run headless and, given --app, in the macOS app.

    python3 tests/feature/feature.py --feature build/stage8-none/tests/feature --out build/feature8 [--app PATH.app] [--prove]

--feature: the headless build's check (tests/feature/feature.c). --app: the same game packaged by tools/npce-build macos
(tests/feature: an .app with assets/ in its Resources), run with its window. Each check prints ok or FAIL; the run exits 1
on any FAIL. --prove builds the engine with one fault planted in a copy of its source, for each fault, and each must
fail the check it is planted for.

What each check must give (worked out by hand in feature.c or below):
- replay: every update's keys, eight controllers, sticks, triggers, pointer (movement too), fingers and typed text
  as tabled in feature.c (1.2: typed text kept only while text input is on, from update 6's input to update 10's, so
  Z before it and Space after it never appear); the picture under 13 window pixels; two runs of the same file write the
  same log
- places in the picture's pixels (1.2, place.txt): headless, the window pixels worked out by hand (the border and both
  pixel widths); in the app (--app) in windows of two shapes, the picture's places read back by npce_window_to_picture as
  given; the three runs' logs of what the game read the same, and window pixels as given unchanged
- npce_pause (api.md 1): headless ignored (the updates run on); in the app, no update while on, pictures going on, turned
  off from draw, and nothing caught up after
- timing: the log of a run with random sleeps in update, draw and jobs, under a busy machine, and (--app) of the
  window's run in real time, the same as the plain run's, byte for byte
- saves: written in one run, read back byte for byte in the next; a deleted and a never-written save missing; the
  same name written twice ending as the second; the size limit refusing exactly the writes tabled in feature.c, with
  a line saying why, counting the folder's saves at start; a write held on a FIFO leaving the game running, and the
  write after it not done first; the headless save folder build/<id>/save whatever the game asks; the room left and the
  list of saves (1.1) at each step of the limit's table, with the two writes held, after a delete and in a new run;
  eight unusual names listed in byte order, the same list in three runs
- assets: data.bin byte for byte, sub/nested.txt, a missing file id 0, from PORT_RESDIR and, with no PORT_RESDIR, from
  beside the program run from another folder (the package tools/npce-build headless makes)
- the app (--app): the same assets from its bundle; the save folder ~/Library/Application Support/<id> without the
  flag; <id>-save beside the .app with it (npce_save_in_game_folder 1), carrying the system's saves over once; the
  fallback to the system's folder when beside the .app cannot be written; save beside a bare executable
"""
import argparse, array, os, shutil, stat, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import remote     # NPCE_REMOTE=target.json: the check run on another machine (tests/remote.py), its folder synced

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.join(ROOT, "tests", "feature")
REPLAY = os.path.join(HERE, "replay.txt")
CALLS = os.path.join(HERE, "calls.txt")
PLACE = os.path.join(HERE, "place.txt")
ASSETS = os.path.join(HERE, "assets")
GAME_ID = "npce-feature"
SYSTEM_DIR = os.path.expanduser(f"~/Library/Application Support/{GAME_ID}")

failures = []
not_run = []    # checks this machine cannot run, each said with its reason


def say(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures.append(text)
    return ok


def run(exe, args, cwd, env_extra=None, timeout=120):
    """one run of the check, with a time limit: a run that hangs is killed and fails"""
    env = dict(os.environ)
    env.pop("PORT_RESDIR", None)
    env.pop("PORT_SAVEDIR", None)
    if env_extra:
        env.update(env_extra)
    os.makedirs(cwd, exist_ok=True)
    try:
        p = subprocess.run([exe] + args, cwd=cwd, env=env, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        return 124, (e.stdout or b"").decode() if isinstance(e.stdout, bytes) else (e.stdout or ""), "timed out"
    return p.returncode, p.stdout, p.stderr


def game_part(exe, name, args, cwd, label, env_extra=None, timeout=120, show=True):
    rc, out, err = run(exe, ["--part", name] + args, cwd, env_extra, timeout)
    lines = [l for l in out.splitlines() if l.strip()]
    for l in lines:
        if show and (l.startswith("FAIL") or l.startswith("     ")):
            print("     " + l.strip())
    tail = lines[-1] if lines else "(no output)"
    say(rc == 0, f"{label}: {tail.strip()}" + ("" if rc == 0 else f" (exit {rc}; {err.strip()[-300:]})"))
    return rc, out, err


def headless(args, n):
    return ["--headless", "--updates", str(n)] + args


def save_dir(cwd):
    return os.path.join(cwd, "build", GAME_ID, "save")


def fresh(path):
    if os.path.lexists(path):
        if os.path.isdir(path) and not os.path.islink(path):
            shutil.rmtree(path)
        else:
            os.remove(path)


def pattern(n, seed):
    return bytes(((i * 131 + seed * 7 + (i >> 8)) & 255) for i in range(n))


def same_file(a, b):
    return os.path.exists(a) and os.path.exists(b) and open(a, "rb").read() == open(b, "rb").read()


# ---- the checks ----

UPDATES = 300


def replay_checks(exe, out):
    print("\n-- input replay (api.md 7, 10) --")
    cwd = os.path.join(out, "replay")
    fresh(cwd)
    logs = []
    for k in (1, 2):
        log = os.path.join(cwd, f"plain{k}.log")
        game_part(exe, "replay", headless(["--input", REPLAY, "--log", log], UPDATES), cwd, f"replay, run {k}")
        logs.append(log)
    say(same_file(logs[0], logs[1]), f"the same file twice: the two logs the same ({UPDATES} updates)")
    return logs[0]


def place_checks(exe, out, app):
    print("\n-- places in the picture's pixels (api.md 7, 1.2) --")
    cwd = os.path.join(out, "place")
    fresh(cwd)
    log = os.path.join(cwd, "headless.log")
    rc, so, se = game_part(exe, "place", headless(["--input", PLACE, "--log", log], 30), cwd,
                           "headless: each place's window pixels as worked out, and read back as given")
    say("update 18: picture_pointer=256,10 is on no pixel of the picture" in se,
        "a place on no pixel reported: " + next((l for l in se.splitlines() if "picture_pointer" in l), "(no line)"))
    if not app:
        return
    at = []
    for aspect, shape in (("0", "4:3, the picture's sides bare"), ("1", "square, above and below bare")):
        wlog = os.path.join(cwd, f"window{aspect}.log")
        rc, so, se = game_part(app_exe(app), "place", ["--input", PLACE, "--log", wlog, "--window", "--aspect", aspect,
                                                      "--updates", "30"], cwd, f"in a window {shape}: read back as given",
                               env_extra={"PORT_NOACTIVATE": "1"}, timeout=120)
        lines = [l for l in so.splitlines() if l.startswith("at update")]
        for l in lines:
            print("     " + l)
        at.append(lines)
        say(same_file(wlog, log), f"window {shape}: what the game read the same as headless, update by update")
    say(len(at) == 2 and len(at[0]) == 3 and all(a != b for a, b in zip(at[0], at[1])),
        "the two windows put the same picture places at other window pixels")


def pause_checks(exe, out, app):
    print("\n-- npce_pause, the system's suspension (api.md 1) --")
    cwd = os.path.join(out, "pause")
    fresh(cwd)
    game_part(exe, "pause", headless([], 90), cwd, "headless: ignored, the updates run on to the end")
    if app:
        rc, so, se = game_part(app_exe(app), "pause", ["--window", "--updates", "90"], cwd,
                               "in a window: no update while on, pictures on, turned off from draw, nothing caught up",
                               env_extra={"PORT_NOACTIVATE": "1"}, timeout=120)
        for l in so.splitlines():
            if l.startswith("paused for"):
                print("     " + l)


class LocalBusy:
    def __init__(self, n):
        self.ps = [subprocess.Popen([sys.executable, "-c", "while True: pass"]) for _ in range(n)]
        self.n = n

    def stop(self):
        for h in self.ps:
            h.kill()
        for h in self.ps:
            h.wait()


def busy():
    """every core of the machine the check runs on kept busy"""
    t = remote.target_of_env()
    return remote.Busy(t) if t else LocalBusy(os.cpu_count() or 4)


def timing_checks(exe, out, plain_log, app):
    print("\n-- game state from the updates and their input alone, under varied thread timing (api.md 1, 7) --")
    cwd = os.path.join(out, "timing")
    fresh(cwd)
    hogs = busy()
    try:
        for k in (1, 2):
            log = os.path.join(cwd, f"jitter{k}.log")
            t0 = time.time()
            game_part(exe, "replay", headless(["--input", REPLAY, "--log", log, "--jitter"], UPDATES), cwd,
                      f"replay with random sleeps in update, draw and jobs, {hogs.n} busy processes, run {k}")
            print(f"     ({time.time() - t0:.2f} s)")
            say(same_file(log, plain_log), f"jittered run {k}: its log the same as the plain run's")
    finally:
        hogs.stop()
    if app:
        log = os.path.join(cwd, "window.log")
        t0 = time.time()
        game_part(app_exe(app), "replay", ["--input", REPLAY, "--log", log, "--window", "--updates", str(UPDATES)], cwd,
                  "replay in the macOS window, in real time", env_extra={"PORT_NOACTIVATE": "1"}, timeout=120)
        print(f"     ({time.time() - t0:.2f} s at 60 updates a second)")
        say(same_file(log, plain_log), "the window's run: its log the same as the headless run's")


def save_checks(exe, out):
    print("\n-- saves (api.md 8), headless --")
    cwd = os.path.join(out, "saves")
    fresh(cwd)
    sd = save_dir(cwd)
    game_part(exe, "save1", headless([], 3), cwd, "save1: written, one deleted, one written twice")
    game_part(exe, "save2", headless([], 3), cwd, "save2, a new run: read back")
    names = sorted(os.listdir(sd)) if os.path.isdir(sd) else []
    a = os.path.join(sd, "a.sav")
    say(os.path.exists(a) and open(a, "rb").read() == pattern(70000, 1), "a.sav on disk: 70,000 bytes, the pattern")
    say(names == ["a.sav", "empty.sav", "order.sav"], f"the save folder holds a.sav, empty.sav, order.sav: {names}")
    say(os.path.exists(os.path.join(sd, "order.sav")) and open(os.path.join(sd, "order.sav"), "rb").read() == b"second\0",
        "order.sav on disk is the second write")

    print("\n-- the size limit (api.md 8) --")
    cwd = os.path.join(out, "limit")
    fresh(cwd)
    sd = save_dir(cwd)
    os.makedirs(sd)
    open(os.path.join(sd, "old.sav"), "wb").write(bytes(1000))
    open(os.path.join(sd, ".carried-over"), "wb").write(bytes(300))
    open(os.path.join(sd, "log.txt"), "wb").write(bytes(500))
    open(os.path.join(sd, "x.sav.new"), "wb").write(bytes(700))
    rc, so, se = game_part(exe, "limit", headless([], 3), cwd, "limit: 2,048, then 131,072, then none, by the table")
    want = [
        "npce_save_write: b.sav not written: 49 bytes would make the saves 2049 bytes, past the limit of 2048",
        "npce_save_write: a.sav not written: 1001 bytes would make the saves 2049 bytes, past the limit of 2048",
        "npce_save_write: d.sav not written: 1 bytes would make the saves 2049 bytes, past the limit of 2048",
        "npce_save_write: d.sav not written: 1 bytes would make the saves 131073 bytes, past the limit of 131072",
    ]
    got = [l.replace("nativepce: ", "", 1) for l in se.splitlines() if "not written" in l]
    say(got == want, "each refusal says why, one line each:" + "".join("\n       " + l for l in got))
    sizes = {n: os.path.getsize(os.path.join(sd, n)) for n in os.listdir(sd)}
    want_sizes = {".carried-over": 300, "log.txt": 500, "x.sav.new": 700, "a.sav": 900, "b.sav": 48, "c.sav": 1100,
                  "big.sav": 129024, "huge.sav": 200000}
    say(sizes == want_sizes, f"the folder after: {sorted(sizes.items())}")
    game_part(exe, "limit2", headless([], 3), cwd, "limit2, a new run: the folder's 331,072 bytes counted at start")

    print("\n-- saves by unusual names, listed (api.md 8, 1.1) --")
    cwd = os.path.join(out, "names")
    fresh(cwd)
    lists = []
    for part, label in (("names", "names: written, one deleted, the list in byte order"),
                        ("names2", "names2, a new run: the same list, each read back"),
                        ("names2", "names2 again, a third run: the same")):
        rc, so, se = game_part(exe, part, headless([], 3), cwd, label)
        lists.append([l for l in so.splitlines() if l.startswith("list ")])
    say(len(lists[0]) == 1 and lists[0] == lists[1] == lists[2], "the list the same in all three runs")
    on_disk = sorted(os.listdir(save_dir(cwd)), key=lambda n: n.encode()) if os.path.isdir(save_dir(cwd)) else []
    listed = ["#hash(1)[2]{3}", "100%.sav", "Upper.sav", "a,b;c=d'e", "n" * 123 + ".sav", "with space.sav", "~tilde&amp",
              "\u00fcmlaut-\u00df.sav"]
    say(on_disk == listed, f"the folder holds the eight, by those names: {on_disk}")

    print("\n-- a write off the game's thread, and in order (api.md 8) --")
    t = remote.target_of_env()
    if t and t["shell"] == "cmd":
        print("not run: Windows has no FIFO to hold a save's write on (a named pipe is no file in a folder)")
        not_run.append("block (Windows: no FIFO)")
    else:
        block_check(exe, out)

    print("\n-- the save folder, headless (api.md 8's table: build/<id>/save, the flag ignored) --")
    cwd = os.path.join(out, "folder")
    fresh(cwd)
    game_part(exe, "folder", headless(["--in-game", "--expect", "0"], 3), cwd, "folder with save_in_game_folder 1")
    say(os.path.exists(os.path.join(save_dir(cwd), "where.sav")), f"where.sav in {os.path.relpath(save_dir(cwd), out)}")


def block_check(exe, out):
    cwd = os.path.join(out, "block")
    fresh(cwd)
    sd = save_dir(cwd)
    os.makedirs(sd)
    fifo = os.path.join(sd, "slow.sav.new")
    os.mkfifo(fifo)
    after = os.path.join(sd, "after.sav")
    game_part(exe, "block", headless(["--fifo", fifo, "--after", after], 100000), cwd,
              "block: slow.sav held on a FIFO until the game has run 60 updates more", timeout=60)
    say(os.path.exists(after) and open(after, "rb").read() == b"after\0", "after.sav written once slow.sav was")
    slow = os.path.join(sd, "slow.sav")
    say(os.path.lexists(slow) and stat.S_ISFIFO(os.lstat(slow).st_mode), "slow.sav in place (the FIFO, renamed)")


def asset_checks(exe, out):
    print("\n-- the game's packaged files (api.md 8), headless --")
    cwd = os.path.join(out, "asset")
    fresh(cwd)
    game_part(exe, "asset", headless([], 3), cwd, "assets from PORT_RESDIR", env_extra={"PORT_RESDIR": ASSETS})
    # the package as tools/npce-build headless makes it (stage 17; docs/native-engine-plan.md stage 15, rough edge 6): the program with its files
    # beside it, run from another folder with no PORT_RESDIR, reads them (api.md 8: from the game's package)
    if remote.target_of_env():
        not_run.append("assets beside the program: a wrapper stands for the program here, so it cannot be moved beside them")
        print("     (not run here: assets beside the program, the program being on another machine)")
        return
    pkg = os.path.join(cwd, "package")
    shutil.copytree(ASSETS, pkg)
    shutil.copy(exe, os.path.join(pkg, os.path.basename(exe)))
    os.makedirs(os.path.join(cwd, "elsewhere"))
    game_part(os.path.join(pkg, os.path.basename(exe)), "asset", headless([], 3), os.path.join(cwd, "elsewhere"),
              "assets beside the program, run from another folder")


def calls_checks(exe, out):
    """feature.c --part calls (after stage 16): the calls no other part held, headless; and npce_sound_mute in its sound.
    The music code plays a square wave on voice 0 from tick 0 (240 a second: tick t at output sample 200 t, 48,000 Hz),
    mutes at tick 120 (sample 24,000) and unmutes at tick 240 (48,000): silent, every sample exactly 0, from 24,000 to
    48,000 less a piece of sound the engine makes at a time (at most 2,048 samples: mute takes effect for the whole
    piece its tick runs in, which api.md does not settle, so only what holds either way is held), and sounding before
    and after"""
    print("\n-- the calls no other part held (api.md 2, 5, 6.1, 6.5, 7, 9), headless --")
    cwd = os.path.join(out, "calls")
    fresh(cwd)
    snd = os.path.join(cwd, "calls.raw")
    game_part(exe, "calls", headless(["--input", CALLS, "--sound", snd], 90), cwd, "the calls part")
    if not os.path.exists(snd):
        say(False, "npce_sound_mute: no sound file written")
        return
    a = array.array("h")
    with open(snd, "rb") as f:
        a.frombytes(f.read())
    n = len(a) // 2
    silent = all(v == 0 for v in a[2 * 24000:2 * (48000 - 2048)])
    peak_before = max(abs(v) for v in a[:2 * (24000 - 2048)]) if n > 24000 else 0
    peak_after = max(abs(v) for v in a[2 * 48000:]) if n > 48000 else 0
    first = next((i for i in range(n) if all(v == 0 for v in a[2 * i:2 * i + 200])), -1)
    last = next((i for i in range(max(first, 0), n) if any(a[2 * i:2 * i + 2])), -1)
    say(n == 72000 and silent and peak_before > 3000 and peak_after > 3000,
        f"npce_sound_mute: {n} samples; muted at tick 120 and unmuted at tick 240: silent from 24,000 to 45,952 "
        f"({'every sample 0' if silent else 'NOT silent'}), the wave before (peak {peak_before}) and after (peak "
        f"{peak_after}); the silence runs from sample {first} to {last} (recorded: each a piece's start)")


def app_exe(app):
    return os.path.join(app, "Contents", "MacOS", os.path.splitext(os.path.basename(app))[0])


def read(path):
    return open(path, "rb").read() if os.path.exists(path) else None


def app_checks(app, out):
    print("\n-- the macOS app: assets from its bundle, and its save folders (api.md 8) --")
    env = {"PORT_NOACTIVATE": "1"}
    place = os.path.join(out, "app", "place")
    fresh(os.path.join(out, "app"))
    os.makedirs(place)
    shutil.copytree(app, os.path.join(place, "feature.app"), symlinks=True)
    exe = app_exe(os.path.join(place, "feature.app"))
    cwd = os.path.join(out, "app", "cwd")
    game_dir = os.path.join(place, f"{GAME_ID}-save")
    if os.path.exists(SYSTEM_DIR):
        shutil.rmtree(SYSTEM_DIR)      # this check's own id: only these runs write there
    try:
        game_part(exe, "asset", ["--updates", "3"], cwd, "assets from the .app's Resources", env)
        game_part(exe, "save1", ["--updates", "3"], cwd, "save1 in the app", env)
        game_part(exe, "save2", ["--updates", "3"], cwd, "save2 in the app, a new run", env)
        say(read(os.path.join(SYSTEM_DIR, "a.sav")) == pattern(70000, 1),
            "a.sav in ~/Library/Application Support/npce-feature")
        game_part(exe, "folder", ["--updates", "3", "--expect", "0"], cwd, "without the flag", env)
        say(read(os.path.join(SYSTEM_DIR, "where.sav")) == b"system", "where.sav in the system's folder")
        game_part(exe, "folder", ["--updates", "3", "--in-game", "--expect", "1", "--carried", "system"], cwd,
                  "with the flag: the game's folder, the system's save carried over", env)
        say(read(os.path.join(game_dir, "where.sav")) == b"game", "where.sav in npce-feature-save beside the .app")
        say(os.path.exists(os.path.join(game_dir, ".carried-over")), ".carried-over left there")
        say(read(os.path.join(SYSTEM_DIR, "where.sav")) == b"system", "the system's where.sav unchanged")
        say(not os.path.exists(os.path.join(place, "feature.app", "Contents", "Resources", "where.sav"))
            and not os.path.exists(os.path.join(place, "feature.app", f"{GAME_ID}-save")), "nothing written inside the .app")
        game_part(exe, "folder", ["--updates", "3", "--in-game", "--expect", "1", "--carried", "game"], cwd,
                  "again: carried over once only (the game's own save read)", env)
        fresh(game_dir)
        os.chmod(place, 0o555)
        try:
            rc, so, se = game_part(exe, "folder", ["--updates", "3", "--in-game", "--expect", "0", "--carried", "system"],
                                   cwd, "with the flag where beside the .app cannot be written", env)
        finally:
            os.chmod(place, 0o755)
        say("cannot write in" in se and "so saves stay in" in se, "the fallback said so: "
            + next((l for l in se.splitlines() if "cannot write" in l), "(no line)"))
        say(read(os.path.join(SYSTEM_DIR, "where.sav")) == b"game" and not os.path.exists(game_dir),
            "where.sav written in the system's folder instead")
        bare = os.path.join(place, "bare")
        os.makedirs(bare)
        shutil.copy(exe, os.path.join(bare, "feature"))
        game_part(os.path.join(bare, "feature"), "folder", ["--updates", "3", "--in-game", "--expect", "1", "--carried", "game"],
                  cwd, "a bare executable with the flag", env)
        say(read(os.path.join(bare, "save", "where.sav")) == b"game", "where.sav in save beside the bare executable")
    finally:
        if os.path.exists(SYSTEM_DIR):
            shutil.rmtree(SYSTEM_DIR)


# ---- faults planted in a copy of the engine ----

def sh(cmd, cwd=None):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=900)
    if p.returncode:
        raise RuntimeError(f"{' '.join(cmd)}: {p.stderr[-2000:]}")
    return p.stdout


def plant_tree(out, name, patches, app=False):
    base = os.path.join(out, "plant", name)
    tree = os.path.join(base, "tree")
    fresh(base)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake", "tools"):
        shutil.copytree(os.path.join(ROOT, d), os.path.join(tree, d), symlinks=True,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build", "toolchains"))
    shutil.copy(os.path.join(ROOT, "CMakeLists.txt"), tree)
    for path, old, new in patches:
        p = os.path.join(tree, path)
        s = open(p).read()
        if s.count(old) != 1:
            raise RuntimeError(f"plant {name}: '{old}' found {s.count(old)} times in {path}")
        open(p, "w").write(s.replace(old, new))
    if app:
        sh(["sh", os.path.join(tree, "tools", "npce-build"), "macos", os.path.join(tree, "tests", "feature")])
        return os.path.join(tree, "tests", "feature", "build", "macos", "feature.app")
    t = remote.target_of_env()
    if t:
        return remote.build(t, tree, base, "feature")
    b = os.path.join(base, "build")
    sh(["cmake", "-S", tree, "-B", b, "-DNPCE_TESTS=ON", "-DCMAKE_BUILD_TYPE=Debug"])
    sh(["cmake", "--build", b, "--target", "feature", "-j8"])
    return os.path.join(b, "tests", "feature")


def prove(a, out, plain_log):
    print("\n-- faults planted (each must fail where it is planted) --")
    global failures
    D = "src/engine/"
    plants = [
        ("replay-late", [(D + "input.c", "        if (replay_next > n)\n            break;",
                          "        if (replay_next >= n)   /* PLANT: a line one update late */\n            break;")],
         "each replayed line taken one update late", lambda e, o: replay_checks(e, o)),
        ("four-controllers", [(D + "input.c", 'sscanf(w, "controller=%u,%x", &n, &b) == 2 && n < CONTROLLERS',
                               'sscanf(w, "controller=%u,%x", &n, &b) == 2 && n < 4 /* PLANT */')],
         "controllers 4 to 7 dropped from the replay", lambda e, o: replay_checks(e, o)),
        ("no-movement", [(D + "input.c", "        in->pointer.dx = in->pointer.x - was.pointer.x;",
                          "        in->pointer.dx = 0;   /* PLANT: no movement across */")],
         "the replayed pointer's movement across lost", lambda e, o: replay_checks(e, o)),
        ("border", [(D + "picture.c", "    col = (int64_t)floor(u / ENG_UNITS(st->pixel_width)) - st->border_left;",
                     "    col = (int64_t)floor(u / ENG_UNITS(st->pixel_width));   /* PLANT: the border ignored */")],
         "npce_window_to_picture ignoring the left border", lambda e, o: replay_checks(e, o)),
        ("short-write", [(D + "files.c", "    ok = fwrite(j->data, 1, j->size, f) == j->size;",
                          "    ok = fwrite(j->data, 1, j->size ? j->size - 1 : 0, f) == (j->size ? j->size - 1 : 0);   /* PLANT */")],
         "a save written a byte short", lambda e, o: save_checks(e, o)),
        ("two-writers", [(D + "files.c", '    writer = host_thread_start(writer_thread, NULL, "npce saves");',
                          '    host_thread_start(writer_thread, NULL, "npce saves 2");   /* PLANT: a second writer */\n'
                          '    writer = host_thread_start(writer_thread, NULL, "npce saves");')],
         "two writer threads, so a later save can be written before an earlier", lambda e, o: save_checks(e, o)),
        ("no-limit", [(D + "files.c", "    if (limit) {\n        const Saved", "    if (0) {   /* PLANT */\n        const Saved")],
         "the size limit not kept", lambda e, o: save_checks(e, o)),
        ("no-scan", [(D + "files.c", "    host_dir_files(host_save_dir(), saved_scan, NULL);\n",
                      "    /* PLANT: the folder's saves not counted */\n")],
         "the saves already in the folder not counted", lambda e, o: save_checks(e, o)),
        ("list-unsorted", [(D + "files.c", "        while (at < nsaved && strcmp(saved[at].name, name) < 0)",
                            "        while (at < nsaved)   /* PLANT: a new name at the end */")],
         "the list in the order written, not by name", lambda e, o: save_checks(e, o)),
        ("list-signed", [(D + "files.c", "        while (at < nsaved && strcmp(saved[at].name, name) < 0)",
                          "        while (at < nsaved && ((signed char)saved[at].name[0] < (signed char)name[0] || /* PLANT */\n"
                          "               ((signed char)saved[at].name[0] == (signed char)name[0] && strcmp(saved[at].name, name) < 0)))")],
         "the names' first bytes compared signed", lambda e, o: save_checks(e, o)),
        ("space-no-clamp", [(D + "files.c", "    return t >= limit ? 0 : (uint32_t)(limit - t);",
                             "    return (uint32_t)(limit - t);   /* PLANT: no 0 when the saves pass the limit */")],
         "the room left wrapping past the limit", lambda e, o: save_checks(e, o)),
        ("list-from-disk", [(D + "files.c", "    if (index < nsaved)\n        n = saved[index].name;",
                             "    nsaved = 0;   /* PLANT: the list read from the folder as it is now */\n"
                             "    host_dir_files(host_save_dir(), saved_scan, NULL);\n"
                             "    if (index < nsaved)\n        n = saved[index].name;")],
         "the list from the folder now, not as asked for", lambda e, o: save_checks(e, o)),
        ("write-waits", [(D + "files.c", "    if (enqueue(name, data, size, 0) != 0)\n        return -1;\n",
                          "    if (enqueue(name, data, size, 0) != 0)\n        return -1;\n"
                          "    host_mutex_lock(lock);   /* PLANT: the game thread waits for the write */\n"
                          "    while (first || busy)\n        host_cond_wait(idle, lock, HOST_WAIT_FOREVER);\n"
                          "    host_mutex_unlock(lock);\n")],
         "npce_save_write waiting for the write", lambda e, o: save_checks(e, o)),
        ("asset-short", [(D + "files.c", "    return (uint32_t)fread(data, 1, size, assets[a.id]);",
                          "    return (uint32_t)fread(data, 1, size > 1 ? size - 1 : size, assets[a.id]);   /* PLANT */")],
         "an asset read a byte short each read", lambda e, o: asset_checks(e, o)),
        ("asset-missing", [(D + "files.c", "    if (!(assets[i] = host_asset_file(path)))\n        return r;\n    r.id = (uint32_t)i;",
                            "    assets[i] = host_asset_file(path);\n    r.id = (uint32_t)i;   /* PLANT: a handle even when missing */\n"
                            "    if (!assets[i])\n        return r;")],
         "a missing asset given a handle", lambda e, o: asset_checks(e, o)),
        ("null-resdir", [("src/host/null/host_null.c", "    if (here[0])\n        return here;\n",
                          "    if (1)\n        return \".\";   /* PLANT: the working folder, not the package */\n")],
         "the headless host reading the working folder, not the program's package", lambda e, o: asset_checks(e, o)),
    ]
    plants += [
        ("key-name", [(D + "input.c", '{ 0x12, "Option" }', '{ 0x12, "Alt" }   /* PLANT */')],
         "npce_key_name(0x12) Alt", lambda e, o: calls_checks(e, o)),
        ("label-absent", [(D + "input.c", '    if (!eng_on("npce_controller_label", ENG_GAME) || c >= CONTROLLERS || !pad_on[c])',
                           '    if (!eng_on("npce_controller_label", ENG_GAME) || c >= CONTROLLERS)   /* PLANT */')],
         "a label given for a controller that is not there", lambda e, o: calls_checks(e, o)),
        ("cores-less", [(D + "jobs.c", "uint32_t npce_cores(void) { return cores; }",
                         "uint32_t npce_cores(void) { return cores - 1; }   /* PLANT */")],
         "npce_cores one short", lambda e, o: calls_checks(e, o)),
        ("full-screen-headless", [("src/engine/loop.c", '    if (eng_on("npce_full_screen", ENG_GAME) && host_full_screen_switch())',
                                   '    if (eng_on("npce_full_screen", ENG_GAME))   /* PLANT: asked where it cannot be */')],
         "full screen asked headless, where there is no window", lambda e, o: calls_checks(e, o)),
        ("jobs-short", [(D + "jobs.c", "        g->count = count;", "        g->count = count ? count - 1 : 0;   /* PLANT */"),
                        (D + "jobs.c", "    for (i = 0; i < count; i++)\n        fn(context, i);",
                         "    for (i = 0; i + 1 < count; i++)   /* PLANT */\n        fn(context, i);")],
         "a group of jobs one short", lambda e, o: calls_checks(e, o)),
        ("zones-not-summed", [("src/engine/loop.c", "        zones[zone_stack[zone_depth].zone].ns += host_ticks_ns() - zone_stack[zone_depth].at;",
                               "        zones[zone_stack[zone_depth].zone].ns = host_ticks_ns() - zone_stack[zone_depth].at;   /* PLANT */")],
         "a zone's time the last span's, not summed", lambda e, o: calls_checks(e, o)),
        ("messages-halved", [(D + "sound.c", "    atomic_store(&queue_head, (h + 4 + size) % queue_size);\n}",
                              "    {\n        static int every_other;   /* PLANT: every second message lost */\n"
                              "        if ((every_other ^= 1) == 0)\n            return;\n    }\n"
                              "    atomic_store(&queue_head, (h + 4 + size) % queue_size);\n}")],
         "every second message to the music code lost", lambda e, o: calls_checks(e, o)),
        ("mute-ignored", [(D + "sound.c", "        if (muted)\n            l = r = 0;\n", "        /* PLANT: mute ignored */\n")],
         "npce_sound_mute ignored", lambda e, o: calls_checks(e, o)),
        ("text-while-off", [(D + "input.c", "    if (!text_on)\n        return;\n", "    /* PLANT: kept while off too */\n")],
         "typed text kept while text input is off", lambda e, o: replay_checks(e, o)),
        ("text-off-ignored", [(D + "input.c", "void eng_input_text_on(int on) { text_on = on; }",
                               "void eng_input_text_on(int on) { text_on |= on; }   /* PLANT: off ignored */")],
         "text input never turned off", lambda e, o: replay_checks(e, o)),
        ("place-border", [(D + "picture.c", "            *fx = ((double)lo + (double)hi) / 2.0 / (double)last_uw;",
                           "            *fx = ((double)lo + (double)hi) / 2.0 / (double)last_uw - (double)(st->border_left * units)"
                           " / (double)last_uw;   /* PLANT: the border left out */")],
         "a picture place's window pixel without the line's border", lambda e, o: place_checks(e, o, None)),
        ("pause-headless", [(D + "loop.c", "        one_update();\n        eng_sound_advance(updates, game.update_hz);",
                             "        if (paused)\n            break;   /* PLANT: a headless run stopped by npce_pause */\n"
                             "        one_update();\n        eng_sound_advance(updates, game.update_hz);")],
         "a headless run stopping at npce_pause, where it must ignore it", lambda e, o: pause_checks(e, o, None)),
    ]
    if a.app:
        plants.append(("app-folder", [("src/host/macos/host_macos.m", '"%s/%s-save"', '"%s/%s-saves" /* PLANT */')],
                       "the macOS game folder named <id>-saves", "app"))
        plants.append(("place-view", [(D + "input.c", "    *x = (float)(vx + fx * vw);", "    *x = (float)(fx * vw);   /* PLANT: the view's offset in the window left out */")],
                       "a picture place's window pixel without the picture's place in the window",
                       ("app", lambda ap, o: place_checks(a.feature, o, ap))))
        # the loop keeps updates from running while paused two ways, each enough alone (it skips them, and the game's
        # clock stands still), so the first plant takes away both
        plants.append(("pause-updates", [(D + "loop.c", "        if (!paused) {\n            if (now > DUE(updates) + MAX_BACKLOG_NS) {",
                                          "        if (1) {   /* PLANT: updates while paused */\n            if (now > DUE(updates) + MAX_BACKLOG_NS) {"),
                                         (D + "loop.c", "    return (paused ? paused_at : host_ticks_ns()) - paused_total;",
                                          "    return host_ticks_ns() - paused_total;   /* PLANT: the clock not stopped */")],
                       "updates running while npce_pause is on", ("app", lambda ap, o: pause_checks(a.feature, o, ap))))
        plants.append(("pause-catch-up", [(D + "loop.c", "        paused_total += host_ticks_ns() - paused_at;\n",
                                           "        ;   /* PLANT: the time paused not taken off the game's clock */\n")],
                       "the time paused caught up after it", ("app", lambda ap, o: pause_checks(a.feature, o, ap))))
    ok = True
    # the game's own plant: real time in its state, with timing varied
    saved = failures
    failures = []
    pdir = os.path.join(out, "plant", "game-time")
    fresh(pdir)
    print("\n[game-time] the game puts npce_seconds() in its state (feature.c --plant-time):")
    log = os.path.join(pdir, "time.log")
    run(a.feature, ["--part", "replay"] + headless(["--input", REPLAY, "--log", log, "--jitter", "--plant-time"], UPDATES), pdir)
    say(same_file(log, plain_log), "its log the same as the plain run's")
    got, failures = failures, saved
    print(("ok   " if got else "FAIL ") + f"[game-time] fails, as it must ({len(got)} checks failed)")
    ok = ok and bool(got)
    t = remote.target_of_env()
    for name, patches, what, fn in plants:
        if a.plants and name not in a.plants.split(","):
            continue
        if name == "write-waits" and t and t["shell"] == "cmd":
            print(f"\n[{name}] {what}: not run (its check, the write held on a FIFO, cannot run on Windows)")
            not_run.append("plant write-waits (Windows: no FIFO)")
            continue
        print(f"\n[{name}] {what}:")
        saved = failures
        failures = []
        try:
            if fn == "app":
                app = plant_tree(out, name, patches, app=True)
                app_checks(app, os.path.join(out, "plant", name, "run"))
            elif isinstance(fn, tuple):
                app = plant_tree(out, name, patches, app=True)
                fn[1](app, os.path.join(out, "plant", name, "run"))
            else:
                exe = plant_tree(out, name, patches)
                fn(exe, os.path.join(out, "plant", name, "run"))
        except RuntimeError as e:
            failures.append(str(e))
            print("FAIL " + str(e)[:300])
        got, failures = failures, saved
        good = bool(got)
        print(("ok   " if good else "FAIL ") + f"[{name}] fails, as it must ({len(got)} checks failed)")
        ok = ok and good
        if not good:
            failures.append(f"plant {name}")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--feature", required=True)
    ap.add_argument("--app")
    ap.add_argument("--out", required=True)
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--plants", default="", help="with --prove: only these plants (names, by commas)")
    a = ap.parse_args()
    a.feature = os.path.abspath(a.feature)
    a.app = os.path.abspath(a.app) if a.app else None
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    plain = replay_checks(a.feature, out)
    timing_checks(a.feature, out, plain, a.app)
    save_checks(a.feature, out)
    asset_checks(a.feature, out)
    place_checks(a.feature, out, a.app)
    pause_checks(a.feature, out, a.app)
    calls_checks(a.feature, out)
    if a.app:
        app_checks(a.app, out)
    clean = not failures
    if a.prove:
        prove(a, out, plain)
    print(f"\n{'ok' if not failures else 'FAIL'}: {len(failures)} failure(s)" + ("" if clean else " in the checks themselves")
          + (f"; not run here: {', '.join(sorted(set(not_run)))}" if not_run else ""))
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
