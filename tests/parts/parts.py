#!/usr/bin/env python3
"""The parts of the engine that need no picture, each held by a program of its own (docs/checks.md section 17):

    python3 tests/parts/parts.py --tests build/checks/tests --out build/parts

- net       40 packets of 1 to 1,200 bytes to this machine itself and back whole, with where they came from; one too large
            refused; and the same with --net-lag, each later and up to 20 ms more, at the updates' own rate
- pace      the updates each picture shows (src/engine/pace.h), on made-up displays with late pictures and long stalls
- pad_sony  the reports of Sony's controllers (src/host/common/pad_sony.c), each kind, button, stick and trigger
- mix       a game's own sound (npce_music.mix): every sample of a saw, both sides, and silence while muted"""
import argparse, array, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--tests", required=True)
    a.add_argument("--out", required=True)
    a = a.parse_args()
    tests, out = os.path.abspath(a.tests), os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    sound = os.path.join(out, "mix.raw")
    bad = []

    def run(name, args):
        exe = os.path.join(tests, name)
        exe += "" if os.path.exists(exe) else ".exe"
        p = subprocess.run([exe] + args, capture_output=True, text=True, timeout=60)
        return p.returncode, (p.stdout + p.stderr).strip()

    def say(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what)

    def net():
        # both use one port: one after the other
        return [run("net", ["--headless", "--updates", "120"]), run("net", ["--headless", "--real-time", "--updates", "120", "--net-lag", "50,20"])]

    with ThreadPoolExecutor() as pool:
        nets, pace, pad = pool.submit(net), pool.submit(run, "pace", []), pool.submit(run, "pad_sony", [])
        mixed = pool.submit(run, "mix", ["--headless", "--updates", "120", "--sound", sound])
        for (code, text), what in zip(nets.result(), ("as they come", "with --net-lag 50,20")):
            say(code == 0 and "40 packets went and came" in text and "1201 bytes" in text, f"net, {what}: {text.splitlines()[-1] if text else code}")
        say(pace.result()[0] == 0 and "pace: ok" in pace.result()[1], "pace" + ("" if pace.result()[0] == 0 else ": " + pace.result()[1]))
        say(pad.result()[0] == 0 and "as worked out" in pad.result()[1], "pad_sony" + ("" if pad.result()[0] == 0 else ": " + pad.result()[1]))
        code, text = mixed.result()
    s = array.array("h", open(sound, "rb").read()) if code == 0 and os.path.exists(sound) else array.array("h")
    wrong, silent = [], 0
    for k in range(len(s) // 2):
        v = k % 256 / 256 - 0.5
        if s[2 * k] == s[2 * k + 1] == 0 and 45152 < k < 73000:
            silent += 1
        elif abs(s[2 * k] - v * 32767) > 1.01 or abs(s[2 * k + 1] + v / 2 * 32767) > 1.01:
            wrong.append(k)
    # muted for 30 updates, by whole pieces of at most 2,048 frames
    say(code == 0 and len(s) == 2 * 96000 and not wrong and abs(silent - 24000) <= 2048,
        f"mix: {len(s) // 2} frames, {len(wrong)} not the saw's{' (the first ' + str(wrong[0]) + ')' if wrong else ''}, {silent} silent while muted {text}")
    if os.path.exists(sound):
        os.remove(sound)
    print(f"\n{len(bad)} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
