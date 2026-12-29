#!/usr/bin/env python3
"""music.py: the checks of the sample voices and ADPCM (docs/api.md 6.4) and the music player (6.6), plan stage 7.

    python3 tests/music/music.py --player build/s7/tests/music_check --out build/music [--prove]

All material is this project's own, made here: tones, sweeps and ADPCM codes. The player takes WAV and FLAC only
(decision J): each is held to the PCM it was made from, exactly; FLAC is encoded with this machine's flac. An MP3 (lame)
and an Ogg Vorbis file (ffmpeg) are made only to be refused.

Every run is headless with the sound written as 32-bit floats (NPCE_DEV_SOUND_F32=1), as the mix made them; a check of a
file at its own rate runs the mix at that rate (NPCE_DEV_SOUND_RATE). What each check holds, and why, is in its text and
in docs/checks.md section 4.

--prove builds the engine with one fault planted in a copy of its source, for each fault, and each must fail its check:
a wrong ADPCM step, a loop point one frame late, a decoder returning short (losing a frame), the engine playing ADPCM
by a base of its own rather than npce.h's NPCE_ADPCM_BASE_MHZ, the ADPCM limit counting every sample, a report printed
(and a debug build ended) on the audio thread where it is made; and must still pass: a decoder returning short without
losing anything, and npce.h's constant changed (the engine follows it: one value).

The audio thread's reports (after stage 16): a call past a limit made by the music code on the audio thread itself (a
run with no --headless on the null host, whose audio thread is the engine's own, "npce audio") is reported with the
same line as headless, and a debug build ends with 70, from another thread; tests/music/audio_watch.c, loaded into the
run (macOS), counts every call of the C library's output, allocation, locking and ending made on the audio thread, and
the run with the misuse must count exactly what the same run without it counts: the report adds nothing there.
"""
import argparse, array, hashlib, math, os, re, shutil, struct, subprocess, sys, time, wave
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import remote     # NPCE_REMOTE=target.json: the engine's program run on another machine (tests/remote.py)
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tests", "scenes"))
import adpcm  # noqa: E402
import sound  # noqa: E402  (stage 6's measures)

HZ = 60                 # the check program's updates a second
TICK = 240              # its music code's ticks a second, for the voices
FS = 48000              # the headless rate (api.md 10)

failures = []


def say(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures.append(text)
    return ok


def due(u, fs):
    return u * fs // HZ


# ---- running the check program ----

def run(player, outdir, name, script, updates, rate=FS, resdir=None, env_extra=None):
    os.makedirs(outdir, exist_ok=True)
    sp = os.path.join(outdir, name + ".script")
    with open(sp, "w") as f:
        f.write(script)
    snd = os.path.join(outdir, name + ".f32")
    env = dict(os.environ, NPCE_DEV_SOUND_F32="1", NPCE_DEV_SOUND_RATE=str(rate))
    if resdir:
        env["PORT_RESDIR"] = resdir
    env.update(env_extra or {})
    t0 = time.monotonic()
    p = subprocess.run([player, "--script", sp, "--headless", "--updates", str(updates), "--sound", snd],
                       env=env, capture_output=True, text=True, timeout=600)
    wall = time.monotonic() - t0
    there = remote.ran_there(p.stderr)
    if there is not None:
        wall = there    # its own time on the machine it ran on, without the transfer
    if p.returncode:
        raise RuntimeError(f"{name}: exit {p.returncode}: {p.stderr.strip()[-800:]}")
    a = array.array("f")
    with open(snd, "rb") as f:
        a.frombytes(f.read())
    reads = [l.split() for l in p.stdout.splitlines() if l.startswith("R ")]
    vreads = [l.split() for l in p.stdout.splitlines() if l.startswith("V ")]
    opens = {int(l.split()[1]): int(l.split()[2]) for l in p.stdout.splitlines() if l.startswith("open ")}
    base = [int(l.split()[1]) for l in p.stdout.splitlines() if l.startswith("adpcm_base ")]
    return dict(l=a[0::2], r=a[1::2], reads=reads, vreads=vreads, opens=opens, stderr=p.stderr, wall=wall, path=snd,
                base=base[0] if base else None)


# ---- material ----

def write_wav(path, rate, chans, frames):
    """frames: lists of ints a channel"""
    with wave.open(path, "wb") as w:
        w.setnchannels(chans)
        w.setsampwidth(2)
        w.setframerate(rate)
        inter = array.array("h", [frames[c][i] for i in range(len(frames[0])) for c in range(chans)])
        w.writeframes(inter.tobytes())


def sweep(n, rate, f0, f1, amp, phase=0.0):
    """a logarithmic sweep f0 to f1 over n frames, as 16-bit values"""
    k = math.log(f1 / f0)
    T = n / rate
    out = []
    for i in range(n):
        t = i / rate
        ph = 2 * math.pi * f0 * T / k * (math.exp(t / T * k) - 1) + phase
        out.append(int(round(amp * 32767 * math.sin(ph))))
    return out


def tone(n, rate, f, amp):
    return [int(round(amp * 32767 * math.sin(2 * math.pi * f * i / rate))) for i in range(n)]


def read_f32(path, chans):
    a = array.array("f")
    with open(path, "rb") as f:
        a.frombytes(f.read())
    if chans == 1:
        return list(a), list(a)
    return list(a[0::2]), list(a[1::2])


def sh(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(" ".join(cmd) + ": " + p.stderr[-500:])
    return p


def make_files(assets):
    """each case: its file, its rate and channels, and its reference frames (floats a channel)"""
    os.makedirs(assets, exist_ok=True)
    cases = []
    # the content: sweeps at -20 dB of full scale, 20 Hz to 10 kHz (the signal ISO/IEC 11172-4 tests a decoder's accuracy
    # with), the right channel a different sweep, so a channel swapped or a frame moved shows
    base = {
        "s48": (48000, 2, int(3.0 * 48000)),
        "m44": (44100, 1, int(2.5 * 44100)),
        "s44": (44100, 2, int(2.5 * 44100)),
    }
    pcm = {}
    for key, (rate, ch, n) in base.items():
        left = sweep(n, rate, 20, 10000, 0.1)
        right = sweep(n, rate, 10000, 20, 0.1, phase=0.5)
        frames = [left] if ch == 1 else [left, right]
        path = os.path.join(assets, key + ".wav")
        write_wav(path, rate, ch, frames)
        pcm[key] = (rate, ch, frames)
    for key, fmt in (("s48", "wav"), ("m44", "wav"), ("s48", "flac"), ("m44", "flac")):
        rate, ch, frames = pcm[key]
        src = os.path.join(assets, key + ".wav")
        name = f"{key}.{fmt}"
        path = os.path.join(assets, name)
        if fmt == "wav":
            ref = [[v / 32768 for v in c] for c in frames]
            how = "the PCM it was made from, exactly"
        elif fmt == "flac":
            sh(["flac", "-s", "-f", "-8", "-o", path, src])
            ref = [[v / 32768 for v in c] for c in frames]
            how = "the PCM it was made from, exactly"
        cases.append(dict(name=name, fmt=fmt, rate=rate, ch=ch, ref=ref, how=how, exact=True))
    # files of other formats, made only to be refused
    src = os.path.join(assets, "s48.wav")
    sh(["lame", "--quiet", "-b", "192", src, os.path.join(assets, "refused.mp3")])
    sh(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", src, "-c:a", "vorbis", "-strict", "-2",
        os.path.join(assets, "refused.ogg")])
    return cases


# ---- the music player: what the output must be ----

def timeline(total, rate, fs, updates, cmds):
    """the stream each output sample carries, by the API's rules as the engine documents them: a call made in update u
    is heard from output sample due(u - 1); a play gives frames from `from`, on to the file's end, then from loop_from
    again if it loops; pause gives silence and holds the place. For each output sample: the file frame or None (fr = fs
    only), and for each update the state npce_track_read gives in it (from the samples before due(u - 1))."""
    out = [None] * due(updates, fs)
    states = {}
    st = dict(id=0, playing=0, paused=0, ended=0, heard=None, frm=0, loop=0, lf=0, c=0, num=0)

    def frame_of(c):
        len1 = total - st["frm"]
        if c < len1:
            return st["frm"] + c
        if st["loop"]:
            return st["lf"] + (c - len1) % (total - st["lf"])
        return total - 1

    def state():
        if not st["id"]:
            return (0, 0, 0, 0, 0, 0)
        if st["ended"]:
            return (st["id"], 0, st["paused"], 1, total - 1, rate)
        return (st["id"], st["playing"], st["paused"], 0, frame_of(st["heard"] or 0), rate)

    for u in range(1, updates + 1):
        states[u] = state()
        for c in cmds.get(u, []):
            if c[0] == "play":
                st.update(id=c[1], playing=1, paused=0, ended=0, heard=None, frm=c[2], loop=c[3], lf=c[4], num=0)
            elif c[0] == "pause":
                st["paused"] = c[1]
            elif c[0] == "stop":
                st.update(id=0, playing=0)
        for i in range(due(u - 1, fs), due(u, fs)):
            if not st["playing"] or st["paused"] or st["ended"]:
                continue
            whole = st["num"] * rate // fs
            if not st["loop"] and whole >= total - st["frm"]:
                st["ended"] = 1
                st["playing"] = 0
                st["heard"] = whole - 1
                continue
            out[i] = frame_of(whole)
            st["heard"] = whole
            st["num"] += 1
    return out, states


def own_decode(res, rate, total):
    """the frames the engine gave in a straight play from frame 0 (its 'whole' run), as a reference of its own"""
    s0 = due(1, rate)
    return [list(res["l"][s0:s0 + total]), list(res["r"][s0:s0 + total])]


def compare_own(case, own, res, out_map, label):
    """a play from a frame, a loop or a pause against the same decoder's straight play: equal exactly, for every
    format (each decoder's seek gives what a decode from the start gives there: decoders.c)"""
    bad, count = None, 0
    for i, f in enumerate(out_map[:len(res["l"])]):
        if f is None:
            continue
        count += 1
        if (res["l"][i], res["r"][i]) != (own[0][f], own[1][f]) and bad is None:
            bad = f"sample {i}, frame {f}: {res['l'][i]!r} for {own[0][f]!r}"
    say(bad is None and count > 0, f"{label}: {count} frames equal the engine's own straight decode exactly"
        + (f" -- {bad}" if bad else ""))


def compare_track(case, res, out_map, states, label, track_id, gain=1.0):
    """the output against the reference, sample for sample where the timeline says a frame is heard, silence
    elsewhere; and every update's npce_track_read against the timeline"""
    ref = case["ref"]
    refl = ref[0]
    refr = ref[0] if case["ch"] == 1 else ref[1]
    n = min(len(out_map), len(res["l"]))
    worst = [0.0, 0.0]
    sq = [0.0, 0.0]
    count = 0
    first_bad = None
    silent_bad = 0
    for i in range(n):
        f = out_map[i]
        if f is None:
            if res["l"][i] != 0.0 or res["r"][i] != 0.0:
                silent_bad += 1
                if first_bad is None:
                    first_bad = f"sample {i}: {res['l'][i]} where silence"
            continue
        if f >= len(refl):
            if first_bad is None:
                first_bad = f"sample {i}: frame {f} past the reference's {len(refl)}"
            continue
        for k, (o, rv) in enumerate(((res["l"][i], refl[f] * gain), (res["r"][i], refr[f] * gain))):
            d = abs(o - rv)
            sq[k] += d * d
            if d > worst[k]:
                worst[k] = d
                if first_bad is None and d > 0:
                    first_bad = f"sample {i}, frame {f}: {o!r} for {rv!r}"
        count += 1
    rms = [math.sqrt(s / max(1, count)) for s in sq]
    ok = max(worst) == 0 and silent_bad == 0 and count > 0
    say(ok, f"{label}: {count} frames heard equal the file's PCM exactly (largest difference {max(worst):.3g}); "
            f"silence elsewhere" + (f" -- {first_bad}" if not ok else ""))
    # the reads
    bad = []
    for r in res["reads"]:
        u = int(r[1])
        got = tuple(int(x) for x in r[2:])
        want = states.get(u)
        if want is None:
            continue
        want = (track_id if want[0] else 0,) + want[1:]
        if got != want:
            bad.append(f"update {u}: read {got}, expected {want}")
    say(not bad, f"{label}: npce_track_read in each of {len(res['reads'])} updates gives the frame being heard "
                 f"(the last given) and the state" + (f" -- {bad[0]} ({len(bad)} differ)" if bad else ""))
    return ok and not bad


def music_checks(a, cases, outdir):
    res_all = {}
    for case in cases:
        rate, total = case["rate"], len(case["ref"][0])
        span = total / rate
        tag = case["name"]
        # 1. the whole file, from frame 0
        updates = int(span * HZ) + 20
        script = f"track 0 {tag}\nU 2 track_play 0 0 0 0\n"
        res = run(a.player, outdir, tag + "-whole", script, updates, rate=rate, resdir=a.assets)
        tid = res["opens"].get(0, 0)
        say(tid > 0, f"{tag}: opened ({case['ch']} channel{'s' if case['ch'] > 1 else ''}, {rate} Hz, {total} frames)")
        omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, 0, 0, 0)]})
        compare_track(case, res, omap, states, f"{tag} whole", tid)
        res_all[tag + "-whole"] = res
        own = own_decode(res, rate, total)
        # 2. from a frame (a seek)
        frm = total // 3 + 7
        updates = int((total - frm) / rate * HZ) + 20
        script = f"track 0 {tag}\nU 2 track_play 0 {frm} 0 0\n"
        res = run(a.player, outdir, tag + "-from", script, updates, rate=rate, resdir=a.assets)
        omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, frm, 0, 0)]})
        compare_track(case, res, omap, states, f"{tag} from frame {frm}", tid)
        compare_own(case, own, res, omap, f"{tag} from frame {frm}")
        res_all[tag + "-from"] = res
        # 3. a loop: from 1,000 to the end, then from loop_from, three joins
        frm, lf = 1000, total // 2 + 3
        n_out = (total - frm) + 3 * (total - lf) + rate // 4
        updates = n_out * HZ // rate + 2
        script = f"track 0 {tag}\nU 2 track_play 0 {frm} 1 {lf}\n"
        res = run(a.player, outdir, tag + "-loop", script, updates, rate=rate, resdir=a.assets)
        omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, frm, 1, lf)]})
        ok = compare_track(case, res, omap, states, f"{tag} loop from {frm}, back to {lf}", tid)
        compare_own(case, own, res, omap, f"{tag} loop from {frm}, back to {lf}")
        joins = [i for i in range(1, len(omap)) if omap[i] == lf and omap[i - 1] == total - 1]
        refl = case["ref"][0]
        if True:
            show = []
            for j in joins:
                show.append(all(res["l"][j + d] == refl[(total + d) if d < 0 else lf + d] for d in (-2, -1, 0, 1)))
            say(len(joins) == 4 and all(show), f"{tag} loop: the {len(joins)} joins at output samples {joins} (the first "
                f"at the file's end, then one a pass, three passes and a quarter second): each "
                f"frame {total - 2}, {total - 1}, then {lf}, {lf + 1}, exactly")
        res_all[tag + "-loop"] = res
        # 4. pause and resume: nothing lost, nothing repeated
        updates = int(span * HZ) + 60
        script = f"track 0 {tag}\nU 2 track_play 0 0 0 0\nU 40 track_pause 1\nU 70 track_pause 0\n"
        res = run(a.player, outdir, tag + "-pause", script, updates, rate=rate, resdir=a.assets)
        omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, 0, 0, 0)], 40: [("pause", 1)],
                                                            70: [("pause", 0)]})
        compare_track(case, res, omap, states, f"{tag} paused at update 40, on at 70", tid)
        compare_own(case, own, res, omap, f"{tag} paused at update 40, on at 70")
        heard = [f for f in omap if f is not None]
        say(heard == list(range(len(heard))), f"{tag} pause: the frames heard run 0 to {len(heard) - 1} with no "
            f"frame missing or twice, {due(69, rate) - due(39, rate)} samples of silence between")
    return res_all


def refused(a, outdir):
    """only WAV and FLAC are played (decision J): an MP3 and an Ogg Vorbis file are refused, id 0, with the reason"""
    res = run(a.player, outdir, "refused", "track 0 refused.mp3\ntrack 1 refused.ogg\ntrack 2 s48.flac\n", 3,
              resdir=a.assets)
    why = res["stderr"].count("not a WAV or FLAC file")
    say(res["opens"].get(0) == 0 and res["opens"].get(1) == 0 and res["opens"].get(2, 0) > 0 and why == 2,
        f"an MP3 and an Ogg Vorbis file refused (ids {res['opens'].get(0)}, {res['opens'].get(1)}; 'not a WAV or FLAC "
        f"file' {why} times), a FLAC opened beside them (id {res['opens'].get(2)})")


def player_more(a, cases, outdir):
    """volume, fade, stop and close, on the WAV at its rate; position and quality brought to 48 kHz"""
    case = next(c for c in cases if c["name"] == "s48.wav")
    total, rate = len(case["ref"][0]), case["rate"]
    updates = 120
    script = "track 0 s48.wav\nU 1 track_volume 128\nU 2 track_play 0 0 0 0\nU 60 track_stop\nU 61 track_close 0\n"
    res = run(a.player, outdir, "volume", script, updates, rate=rate, resdir=a.assets)
    omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, 0, 0, 0)], 60: [("stop",)]})
    # volume 128: each value times 128 / 255 (the mix's float x double, then to float: within 1 part in 2^24)
    refl = case["ref"][0]
    worst = max(abs(res["l"][i] - refl[f] * 128 / 255) for i, f in enumerate(omap) if f is not None)
    say(worst <= 2 ** -24 * 0.1 * 4, f"volume 128: every value the file's times 128/255 (largest difference {worst:.3g})")
    say(all(res["l"][i] == 0 for i in range(due(59, rate), len(res["l"]))), "stop at update 60: silence from output "
        f"sample {due(59, rate)}; closed at 61 with no report")
    # fade: 255 to 0 over 500 ms from update 30: the sample k after its start (k from 0) at 255 (1 - (k + 1) / N)
    script = "track 0 s48.wav\nU 2 track_play 0 0 0 0\nU 30 track_fade 0 500\n"
    res = run(a.player, outdir, "fade", script, 90, rate=rate, resdir=a.assets)
    omap, _ = timeline(total, rate, rate, 90, {2: [("play", 1, 0, 0, 0)]})
    n = 500 * rate // 1000
    s0 = due(29, rate)
    worst = 0.0
    for i in range(s0 - 100, s0 + n + 100):
        k = i - s0
        g = 1.0 if k < 0 else max(0.0, 1 - (k + 1) / n)
        worst = max(worst, abs(res["l"][i] - refl[omap[i]] * g))
    say(worst < 1e-6, f"fade 255 to 0 over 500 ms ({n} samples) from output sample {s0}: each sample's volume "
        f"255 (1 - (k + 1) / {n}) within {worst:.3g}")


def resample_checks(a, outdir):
    """files whose rate is not the output's, brought to 48 kHz: a tone's pitch and level held, nothing else in it above
    -80 dB, its length and the position as the rates say"""
    assets = a.assets
    for rate, ch, f, amp in ((44100, 2, 1000.0, 0.5), (44100, 1, 15000.0, 0.5), (22050, 1, 5000.0, 0.5),
                             (32000, 2, 440.0, 0.5), (96000, 2, 3000.0, 0.5)):
        n = int(1.5 * rate)
        t = tone(n, rate, f, amp)
        name = f"tone{rate}-{ch}.wav"
        write_wav(os.path.join(assets, name), rate, ch, [t] * ch)
        updates = int(1.5 * HZ) + 20
        script = f"track 0 {name}\nU 2 track_play 0 0 0 0\n"
        res = run(a.player, outdir, f"tone{rate}-{ch}", script, updates, rate=FS, resdir=assets)
        s0 = due(1, FS)
        out_len = sum(1 for v in res["l"][s0:] if v != 0.0)
        want_len = math.ceil(n * FS / rate)
        x = res["l"]
        a0, b0 = s0 + FS // 4, s0 + FS
        # the tone fitted at its own frequency (least squares, with an offset): its amplitude and what is left
        w = 2 * math.pi * f / FS
        sc = ss_ = cc = c_ = s_ = xs = xc = xsum = 0.0
        m = b0 - a0
        for i in range(a0, b0):
            co, si = math.cos(w * (i - s0)), math.sin(w * (i - s0))
            cc += co * co; ss_ += si * si; sc += si * co; c_ += co; s_ += si
            xc += x[i] * co; xs += x[i] * si; xsum += x[i]
        # solve [cc sc c_; sc ss_ s_; c_ s_ m] [A B C] = [xc xs xsum]
        M = [[cc, sc, c_, xc], [sc, ss_, s_, xs], [c_, s_, m, xsum]]
        for col in range(3):
            piv = M[col][col]
            for r in range(3):
                if r != col:
                    fac = M[r][col] / piv
                    M[r] = [M[r][k] - fac * M[col][k] for k in range(4)]
        A, B, C = (M[k][3] / M[k][k] for k in range(3))
        amp_got = math.hypot(A, B)
        res2 = 0.0
        for i in range(a0, b0):
            res2 += (x[i] - (A * math.cos(w * (i - s0)) + B * math.sin(w * (i - s0)) + C)) ** 2
        resid_db = 10 * math.log10(res2 / m / (amp_got ** 2 / 2))
        lvl_db = 20 * math.log10(amp_got / (amp * 32767 / 32768))
        # the frequency, from the phase the tone advances between the window's two halves (each fitted at f): a frequency
        # off by df turns the phase by 2 pi df (half the window); exact at any frequency to Nyquist
        def phase(lo, hi):
            sc = ss2 = cc2 = 0.0
            for i in range(lo, hi):
                co, si = math.cos(w * (i - s0)), math.sin(w * (i - s0))
                cc2 += x[i] * co
                ss2 += x[i] * si
            return math.atan2(cc2, ss2)
        mid = (a0 + b0) // 2
        dph = (phase(mid, b0) - phase(a0, mid) + math.pi) % (2 * math.pi) - math.pi
        p = f + dph / (2 * math.pi * ((b0 - a0) / 2 / FS))
        pitch_ok = abs(p / f - 1) < 1e-7
        say(abs(lvl_db) < 0.01 and resid_db < -80 and pitch_ok,
            f"{rate} Hz, {ch} ch, {f:g} Hz tone to 48 kHz: level {lvl_db:+.5f} dB (within 0.01), the rest "
            f"{resid_db:.1f} dB under it (below -80), pitch {p:.6f} Hz ({(p / f - 1):+.2e}, within 1e-7)")
        say(abs(out_len - want_len) <= 1, f"{rate} Hz to 48 kHz: {out_len} output samples heard for {n} frames "
            f"({want_len} by the rates, within 1)")
        # the position: frame floor(n x fr / fs) of the last sample given
        bad = 0
        for r in res["reads"]:
            u = int(r[1])
            g = due(u - 1, FS) - s0          # samples given before this update's read
            if 0 < g and (g - 1) * rate // FS < n:
                if int(r[6]) != (g - 1) * rate // FS or int(r[7]) != rate:
                    bad += 1
        say(bad == 0, f"{rate} Hz to 48 kHz: npce_track_read's frame is floor(n x {rate} / 48000) of the last sample "
            f"given in every update ({bad} differ)")


def slow_decoder(a, outdir, cases):
    """the audio thread never waits on the decoder: the engine built with its decoder made slow (40 ms before each
    piece of 4,096 frames: 102,400 frames a second at most) and the headless wait for it taken out, so the mix runs as
    fast as the machine and the decoder falls behind. The mix must finish far sooner than the decoder could have given
    it all (it did not wait), give silence where it had nothing, report the shortfall, and lose and repeat nothing."""
    tree = plant_tree(a, "slow", [
        ("src/engine/music.c", "            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);",
         "            host_sleep_ms(40);\n            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);"),
        ("src/engine/sound.c", "        eng_music_headless_fill();", "        (void)0;"),
    ])
    case = next(c for c in cases if c["name"] == "s48.wav")
    total, rate = len(case["ref"][0]), case["rate"]
    updates = int(total / rate * HZ) + 30
    script = "track 0 s48.wav\nU 2 track_play 0 0 0 0\n"
    res = run(tree, outdir, "slow", script, updates, rate=rate, resdir=a.assets)
    least = (total // 4096) * 0.040
    refl, refr = case["ref"]
    both_zero = sum(1 for i in range(total) if refl[i] == 0.0 and refr[i] == 0.0)
    # walk the output: a sample is the next frame of the file, or silence (both sides 0.0) for want of it; the file has
    # no frame silent on both sides (counted: both_zero), so the two cannot be taken for each other
    f = 0
    starved = 0
    wrong = None
    for i in range(due(1, rate), len(res["l"])):
        o = (res["l"][i], res["r"][i])
        if f < total and o == (refl[f], refr[f]):
            f += 1
        elif o == (0.0, 0.0):
            starved += 1
        elif wrong is None:
            wrong = f"output sample {i}: neither frame {f} nor silence"
    m = re.findall(r"in all, (\d+) output samples of silence waiting for the decoder to start a play, and (\d+) "
                   r"where it fell behind, in (\d+) gaps", res["stderr"])
    wait_n, short_n, gaps = (int(v) for v in m[-1]) if m else (0, 0, 0)
    reported = wait_n + short_n
    say(res["wall"] < least / 4, f"slow decoder: the run took {res['wall']:.3f} s where the decoder needs at least "
        f"{least:.2f} s for the file (the mix did not wait)")
    say(both_zero == 0 and wrong is None, f"slow decoder: every output sample is the file's next frame or silence "
        f"({f} frames heard before the run ended; the run below shows the music going on after a gap)"
        + (f" -- {wrong}" if wrong else ""))
    say(reported > 0 and reported == starved, f"slow decoder: the engine reported the shortfall: {wait_n} samples of "
        f"silence waiting for the decoder to start the play and {short_n} where it fell behind ({gaps} gaps), "
        f"together the {starved} silent samples in the output after the play was asked for")
    # a decoder that stalls once (30 ms before its third piece, at frame 8,192), in a looped play of 60 s (the mix gives
    # about 5 million samples a second here, so 60 s takes it some 0.5 s, past the stall): the music
    # must stop there for want of frames and go on from the same frame when they come, losing and repeating nothing
    tree1 = plant_tree(a, "stall", [
        ("src/engine/music.c", "            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);",
         "            { static int k; if (++k == 3) host_sleep_ms(30); }\n"
         "            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);"),
        ("src/engine/sound.c", "        eng_music_headless_fill();", "        (void)0;"),
    ])
    upd = 60 * HZ
    res = run(tree1, outdir, "stall", "track 0 s48.wav\nU 2 track_play 0 0 1 0\n", upd, rate=rate, resdir=a.assets)
    f = 0
    starved = 0
    gaps_seen = 0
    wrong = None
    prev_silent = False
    for i in range(due(1, rate), len(res["l"])):
        o = (res["l"][i], res["r"][i])
        if o == (refl[f % total], refr[f % total]):
            f += 1
            prev_silent = False
        elif o == (0.0, 0.0):
            starved += 1
            if f and not prev_silent:
                gaps_seen += 1
            prev_silent = True
        elif wrong is None:
            wrong = f"output sample {i}: neither frame {f % total} nor silence"
    m = re.findall(r"in all, (\d+) output samples of silence waiting for the decoder to start a play, and (\d+) "
                   r"where it fell behind, in (\d+) gaps", res["stderr"])
    wait_n, short_n, gaps = (int(v) for v in m[-1]) if m else (0, 0, 0)
    say(wrong is None and gaps_seen >= 1 and short_n > 0 and f > 8192 and wait_n + short_n == starved,
        f"decoder stalled 30 ms once: {gaps_seen} gap(s) heard, {starved} samples of silence, reported {wait_n} + "
        f"{short_n} ({gaps} gaps); around them the file's frames 0 to {f - 1} in order (looped), none lost or repeated"
        + (f" -- {wrong}" if wrong else ""))
    # and the same build with the headless wait (the game thread's, not the mix's): no shortfall, every frame
    tree2 = plant_tree(a, "slow-wait", [
        ("src/engine/music.c", "            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);",
         "            host_sleep_ms(40);\n            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);"),
    ])
    res = run(tree2, outdir, "slow-wait", script, updates, rate=rate, resdir=a.assets)
    omap, states = timeline(total, rate, rate, updates, {2: [("play", 1, 0, 0, 0)]})
    say(res["wall"] >= least, f"slow decoder, headless wait kept: the run took {res['wall']:.2f} s (the game thread "
        f"waited, at least {least:.2f})")
    compare_track(case, res, omap, states, "slow decoder, headless wait kept", res["opens"].get(0, 0))


# ---- sample voices and ADPCM ----

def vhex(b):
    return bytes(b).hex()


def value_at(res, i):
    return res["l"][i] * 6.0         # a voice's full swing is 1/6 of full scale


def adpcm_checks(a, outdir):
    hand_bad = adpcm.check_hand()
    say(not hand_bad, f"ADPCM: the {len(adpcm.HAND)} hand-worked plays ({sum(len(h[2]) for h in adpcm.HAND)} codes) agree "
        f"with the rule as written in adpcm.py" + (f" -- {hand_bad[0]}" if hand_bad else ""))
    # each hand-worked play, at 480 codes a second (100 output samples a code at 48 kHz, ticks every 200): code j of a
    # play at tick T is the output at 200 T + 100 j + 50, held since 100 j and settled (the step's 16 samples)
    lines = [f"music {TICK}"]
    plays = []
    tick = 0
    for k, (name, codes, want) in enumerate(adpcm.HAND):
        lines.append(f"sample {k + 1} 0 {vhex(adpcm.pack(codes))}")
        lines.append(f"T {tick} voice_play 0 {k + 1} 0 {len(codes)} 480000 0 0")
        plays.append((tick, name, codes, want))
        tick += (len(codes) + 2) // 2 + 2
    # a play from its start after one that left the value elsewhere (the last hand play ends at 3096)
    lines.append(f"T {tick} voice_play 0 1 0 1 480000 0 0")
    plays.append((tick, "code 0 again after a play left 3096", [0], [(2050, 512, 0)]))
    tick += 4
    # a loop restarts the chip's state: 7F looped, 519, 503 again and again
    k7f = len(adpcm.HAND)
    lines.append(f"T {tick} voice_play 0 {k7f} 0 2 480000 0 2")
    lines.append(f"T {tick + 3} voice_stop 0")
    plays.append((tick, "7F looped: each pass from the start", [7, 15] * 3, [(2078, 519, 8), (2015, 503, 16)] * 3))
    tick += 6
    res = run(a.player, outdir, "adpcm-hand", "\n".join(lines) + "\n", tick * HZ // TICK + 3)
    bad = []
    nvals = 0
    for t0, name, codes, want in plays:
        s0 = t0 * FS // TICK
        for j, (x, ten, _) in enumerate(want):
            v = value_at(res, s0 + 100 * j + 50) * 512 + 512
            nvals += 1
            if abs(v - ten) > 0.01:
                bad.append(f"{name}, code {j}: the output gives {v:.4f}, by hand {ten}")
        after = res["l"][s0 + 100 * len(want) + 50]
        if abs(after) > 1e-9:
            bad.append(f"{name}: not silent after its length ({after})")
    say(not bad, f"ADPCM through the engine: {nvals} values heard as the hand-worked 10 bits (each within 0.01 of a "
        f"step, read where it has settled), each play from 2,048 and index 0, silent after its length"
        + (f" -- {bad[0]} ({len(bad)} differ)" if bad else ""))

    # a round trip: a sine, encoded by Dialogic's encoder, decoded by the engine
    sig = [int(round(2048 + 700 * math.sin(2 * math.pi * i / 40) + 300 * math.sin(2 * math.pi * i / 173)))
           for i in range(1200)]
    codes = adpcm.encode(sig)
    xs, _ = adpcm.decode(codes)
    err = math.sqrt(sum((x - s) ** 2 for x, s in zip(xs, sig)) / len(sig))
    sigp = math.sqrt(sum((s - 2048) ** 2 for s in sig) / len(sig))
    lines = [f"music {TICK}", f"sample 1 0 {vhex(adpcm.pack(codes))}", "T 0 voice_play 0 1 0 0 480000 0 0"]
    res = run(a.player, outdir, "adpcm-trip", "\n".join(lines) + "\n", len(codes) * 100 * HZ // FS + 5)
    bad = [j for j in range(len(codes)) if abs(value_at(res, 100 * j + 50) * 512 + 512 - (xs[j] >> 2)) > 0.01]
    say(not bad, f"ADPCM round trip: a sine of 40 and 173 codes encoded by Dialogic's encoder ({len(codes)} codes), "
        f"all heard as the rule decodes them; the decode within {err:.1f} of the signal's {sigp:.0f} RMS "
        f"({20 * math.log10(sigp / err):.1f} dB)" + (f" -- code {bad[0]} differs" if bad else ""))

    # the sixteen rates against NPCE_ADPCM_BASE_MHZ (npce.h, 1.2) as the program was built with it, which a game times a
    # play by: a 64-code triangle (32 code 3, 32 code B, index 0 throughout: +-14 a code), looped, at each n;
    # its period is 64 codes. Measured as the span of its upward crossings of its mean over whole cycles, 2 s in the
    # middle of 2.5 s: an upward crossing falls on one edge of the staircase each cycle, read to within +-0.3 of a
    # sample (the spread of its cycles), so the span resolves 2 x 0.3 / 96,000 = 6.3e-6: held within 1e-5. (Its downward
    # crossings fall on a step held at the mean level, hopping between two edges, so they are not used.)
    tri = adpcm.pack([3] * 32 + [0xB] * 32)
    lines = [f"music {TICK}", f"sample 1 0 {vhex(tri)}"]
    seg = 600            # ticks a rate: 2.5 s
    for n in range(16):
        lines.append(f"T {n * seg} voice_play 0 1 0 0 0 {n} 2")
    lines.append(f"T {16 * seg} voice_stop 0")
    res = run(a.player, outdir, "adpcm-rates", "\n".join(lines) + "\n", 16 * seg * HZ // TICK + 5)
    x = list(res["l"])
    worst = 0
    rows = []
    if res["base"] is None:
        raise RuntimeError("adpcm-rates: music_check printed no adpcm_base")
    base = Fraction(res["base"], 1000)
    for n in range(16):
        s0 = n * seg * FS // TICK
        want = float(base / (16 - n))
        c = sound.crossings(x, s0 + FS // 4, s0 + FS // 4 + 2 * FS, True)
        got = 64 * FS * (len(c) - 1) / (c[-1] - c[0])
        e = got / want - 1
        worst = max(worst, abs(e))
        rows.append(f"n={n}: {got:.3f} Hz ({e:+.1e})")
    say(worst < 1e-5, f"ADPCM's sixteen rates, measured (64 codes a cycle), each within 1e-5 of NPCE_ADPCM_BASE_MHZ "
        f"({float(base):,} Hz, as the game was built) / (16 - n): " + "; ".join(rows))
    say(worst < 1e-5, "ADPCM loop with no gap: each pass of the 64 codes is one period of the triangle, so a gap of one "
        "code at the joins would read 1.6% low at every rate")

    # the three ends, and what npce_voice_read gives: a ramp of 40 codes (code 1: +6 each, index 0), from code 5 for 20
    ramp = adpcm.pack([1] * 40)
    lines = [f"music {TICK}", f"sample 1 0 {vhex(ramp)}"]
    ends = (("stop", 0, 0), ("on", 1, 40), ("loop", 2, 80))
    for k, (name, e, t0) in enumerate(ends):
        lines.append(f"T {t0} voice_play 0 1 5 20 480000 0 {e}")
        for t in range(t0 + 1, t0 + 30, 3):
            lines.append(f"T {t} voice_read 0")
    lines.append("T 110 voice_stop 0")
    lines.append("T 111 voice_read 0")
    res = run(a.player, outdir, "adpcm-ends", "\n".join(lines) + "\n", 130 * HZ // TICK + 5)
    vals = [((2048 + 6 * (j + 1)) >> 2) for j in range(40)]
    bad = []
    for name, e, t0 in ends:
        s0 = t0 * FS // TICK
        if e == 0:
            seq = vals[:20] + [None] * 4
        elif e == 1:
            seq = vals[:35] + [None] * 3        # plays on, its state carried, to the sample's end (code 39)
        else:
            seq = vals[:20] * 3                 # each pass from its start, no gap
        for j, want in enumerate(seq):
            v = value_at(res, s0 + 100 * j + 50)
            if want is None:
                if abs(v) > 1e-9:
                    bad.append(f"{name}: code {j} not silent")
            elif abs(v * 512 + 512 - want) > 0.01:
                bad.append(f"{name}: code {j} {v * 512 + 512:.3f} for {want}")
    say(not bad, "ADPCM's three ends: stop at the length (20 codes then silence), play on (35 codes, to the sample's "
        "end, the state carried), loop (20, 20, 20, each from the start, no gap)" + (f" -- {bad[0]}" if bad else ""))
    # the reads: a call at a tick sees the codes begun strictly before it (100 samples a code, 200 a tick)
    bad = []
    for r in res["vreads"]:
        t, playing, ended, half, left = int(r[1]), int(r[3]), int(r[4]), int(r[5]), int(r[6])
        name, e, t0 = max((x for x in ends if x[2] <= t), key=lambda x: x[2])
        if t > 110:
            want = (0, 0 if e != 1 else 1, 0, 0)
        else:
            begun = 2 * (t - t0) - 1 + 1          # codes begun before the tick: the first at the call, one every 100
            pos = 5 + begun - 1                   # the code heard
            if e == 0:
                want = (1, 0, int(2 * (25 - pos) < 20), 25 - pos) if pos < 25 else (0, 1, 0, 0)
            elif e == 1:
                if pos >= 40:
                    want = (0, 1, 0, 0)
                else:
                    left = max(0, 25 - pos)
                    want = (1, int(pos >= 25), int(2 * left < 20), left)
            else:
                pos = 5 + (begun - 1) % 20
                want = (1, 0, int(2 * (25 - pos) < 20), 25 - pos)
        got = (playing, ended, half, left)
        if got != want:
            bad.append(f"tick {t} ({name}): read {got}, expected {want}")
    say(not bad and len(res["vreads"]) == 31, f"npce_voice_read at {len(res['vreads'])} ticks: playing, ended, half "
        f"(under half the length left) and what is left, as worked out" + (f" -- {bad[0]} ({len(bad)} differ)" if bad else ""))

    # 16-bit and step samples, volume and fade
    pcm = struct.pack("<4h", 16384, -8192, 32767, -32768)
    steps = bytes([0, 31, 16, 7])
    const = struct.pack("<h", 16384) * 4000
    lines = [f"music {TICK}", f"sample 1 2 {pcm.hex()}", f"sample 2 1 {steps.hex()}", f"sample 3 2 {const.hex()}",
             "T 0 voice_play 0 1 0 0 480000 0 0", "T 4 voice_play 0 2 0 0 480000 0 0",
             "T 8 voice_volume 1 128 64", "T 8 voice_play 1 1 0 0 480000 0 0",
             "T 12 voice_play 2 3 0 0 480000 0 2", "T 20 voice_fade 2 0 100"]
    res = run(a.player, outdir, "voices", "\n".join(lines) + "\n", 40 * HZ // TICK + 5)
    bad = []
    for j, v in enumerate((16384, -8192, 32767, -32768)):
        if abs(value_at(res, 100 * j + 50) - v / 32768) > 1e-6:
            bad.append(f"PCM16 value {j}")
        g = res["l"][8 * 200 + 100 * j + 50] * 6, res["r"][8 * 200 + 100 * j + 50] * 6
        if abs(g[0] - v / 32768 * 128 / 255) > 1e-6 or abs(g[1] - v / 32768 * 64 / 255) > 1e-6:
            bad.append(f"volume 128, 64: value {j} gives {g}")
    for j, s in enumerate(steps):
        if abs(value_at(res, 4 * 200 + 100 * j + 50) - (s - 15.5) / 15.5) > 1e-6:
            bad.append(f"step value {j}")
    say(not bad, "sample voices: 16-bit values as v / 32768 and steps as (s - 15.5) / 15.5 of a voice's swing, volume "
        "128 left and 64 right as 128/255 and 64/255" + (f" -- {bad[0]}" if bad else ""))
    # the fade: 255 to 0 over 100 ms (4,800 samples) from tick 20 (sample 4,000); a step of the gain at each output
    # sample from 4,001, each band-limited: at sample 4,000 + k the gain is 1 - (k - 0.5) / 4800 (half the step at its
    # own sample, the steps before whole), so 0.5/6 times that
    s0 = 20 * 200
    worst = 0.0
    for k in range(20, 4800 - 20):
        want = 0.5 / 6 * (1 - (k - 0.5) / 4800)
        worst = max(worst, abs(res["l"][s0 + k] - want))
    tail = max(abs(v) for v in res["l"][s0 + 4800 + 20: s0 + 4800 + 400])
    say(worst < 1e-6 and tail < 1e-9, f"voice fade 255 to 0 in 100 ms: even, each sample within {worst:.2g} of the "
        f"line, silent after ({tail:.2g})")

    limit_checks(a, outdir)


def limit_checks(a, outdir):
    """the limits: one sample voice, and the console's 64 KB of ADPCM memory, which counts ADPCM samples alone (1.2; a
    debug build ends the run at a refused call, so a run that loads everything ends with exit 0 and says nothing)"""
    tri = adpcm.pack([3] * 32 + [0xB] * 32)
    pcm = "00" * 200000                      # 200,000 bytes of 16-bit samples, past 64 KB alone
    steps = "00" * 70000                     # 70,000 steps, the same
    for name, lines, expect in (
        ("limit-voices", [f"music {TICK}", "limits 0 1 0", f"sample 1 0 {vhex(tri)}",
                          "T 0 voice_play 1 1 0 0 0 15 0"], "sample voice 1 (the limit 1"),
        ("limit-adpcm-room", ["limits 0 0 65536", f"sample 1 2 {pcm}", f"sample 2 0 {'00' * 65536}", f"sample 3 1 {steps}"],
         None),
        ("limit-adpcm", ["limits 0 0 65536", f"sample 1 2 {pcm}", f"sample 2 0 {'00' * 65536}", f"sample 3 1 {steps}",
                         f"sample 4 0 {'00' * 1}"],
         "npce_sample_load: 1 bytes of ADPCM would make the ADPCM samples 65537 bytes, past the limit of 65536")):
        sp = os.path.join(outdir, name + ".script")
        os.makedirs(outdir, exist_ok=True)
        with open(sp, "w") as f:
            f.write("\n".join(lines) + "\n")
        p = subprocess.run([a.player, "--script", sp, "--headless", "--updates", "5"], capture_output=True, text=True,
                           timeout=60)
        if expect is None:
            say(p.returncode == 0 and "npce_sample_load" not in p.stderr,
                f"{name}: 200,000 bytes of 16-bit samples, 64 KB of ADPCM and 70,000 steps all loaded under a limit of "
                f"65,536 (exit {p.returncode}" + (f"; {p.stderr.strip()[-200:]}" if p.stderr.strip() else "") + ")")
        else:
            got = next((l.replace("nativepce: ", "", 1) for l in p.stderr.splitlines() if "npce_sample_load" in l
                        or "sample voice" in l), "(no line)")
            say(p.returncode != 0 and expect in p.stderr, f"{name}: refused and reported: {got}")


# ---- the audio thread's reports ----

def audio_thread_checks(a, outdir):
    """a misuse on the audio thread itself: reported with the same line, a debug build ending with 70 from another
    thread, and nothing of the C library's output, allocation, locking or ending added on the audio thread (the
    watcher's counts against a run without the misuse)"""
    if sys.platform != "darwin" or remote.target_of_env():
        print("     not run: the watcher is loaded with DYLD_INSERT_LIBRARIES (macOS), here")
        return
    os.makedirs(outdir, exist_ok=True)
    lib = os.path.join(outdir, "audio_watch.dylib")
    sh(["cc", "-dynamiclib", "-O1", "-Wall", "-Wextra", "-Werror", "-o", lib, os.path.join(HERE, "audio_watch.c")])
    tri = adpcm.pack([3] * 32 + [0xB] * 32)
    # the music code's first tick plays sample voice 0 (clean), or 1 past the limit of one voice (misuse); the line is
    # the one the format gives, and the one the headless check (limit-voices) reads
    line = "nativepce: npce_voice_play: sample voice 1 (the limit 1; the engine holds 1024)"
    runs = {}
    for name, v in (("clean", 0), ("misuse", 1)):
        sp = os.path.join(outdir, name + ".script")
        with open(sp, "w") as f:
            f.write(f"music {TICK}\nlimits 0 1 0\nsample 1 0 {vhex(tri)}\nT 0 voice_play {v} 1 0 0 0 15 0\n")
        wf = os.path.join(outdir, name + ".watch")
        if os.path.exists(wf):
            os.remove(wf)
        p = subprocess.run([a.player, "--script", sp, "--updates", "30"], cwd=outdir, capture_output=True, text=True,
                           timeout=120, env=dict(os.environ, AUDIO_WATCH=wf, DYLD_INSERT_LIBRARIES=lib))
        seen = {}
        ender = "(no record)"
        if os.path.exists(wf):
            for l in open(wf).read().splitlines():
                f_ = l.split()
                if f_[0] == "audio":
                    seen[f_[1]] = int(f_[2])
                elif f_[0] == "exit":
                    ender = " ".join(f_[1:])
        runs[name] = (p, seen, ender)
    p, seen, ender = runs["clean"]
    clean = {k: n for k, n in seen.items() if k != "nanosleep"}
    say(p.returncode == 0 and "nativepce: npce_voice_play" not in p.stderr and seen.get("nanosleep", 0) > 0,
        f"the run without a misuse: exit {p.returncode}, nothing reported, the audio thread ran "
        f"({seen.get('nanosleep', 0)} sleeps between its pieces); on it: "
        + (", ".join(f"{k} {n}" for k, n in sorted(clean.items())) or "nothing watched"))
    p, seen, ender = runs["misuse"]
    lines = [l for l in p.stderr.splitlines() if l.startswith("nativepce: npce_voice_play")]
    say(lines == [line], f"a voice past the limit played by the music code on the audio thread: reported as headless: "
        f"{lines}")
    say(p.returncode == 70 and not ender.startswith("npce audio") and ender != "(no record)",
        f"the debug build ends with {p.returncode}, from the thread '{ender.rsplit(' ', 1)[0]}', not the audio thread")
    # (without a misuse the audio thread makes its thread-local block at its first touch of its role, and lets it go
    # at its end, on macOS: a calloc and a free, sound.c's silent_thread; the run that ends with 70 never reaches the
    # thread's end)
    added = {k: n for k, n in seen.items() if k != "nanosleep"}
    more = {k: n for k, n in added.items() if n > clean.get(k, 0)}
    say(not more, "on the audio thread the run with the misuse calls nothing the run without it does not: "
        + (", ".join(f"{k} {n}" for k, n in sorted(added.items())) or "nothing watched")
        + f" (without it: {', '.join(f'{k} {n}' for k, n in sorted(clean.items())) or 'nothing'})"
        + (f"; MORE: {more}" if more else ""))


# ---- faults planted in a copy of the engine ----

def plant_tree(a, name, patches):
    """the engine's source copied, each patch made (each must apply exactly once), and music_check built from it"""
    base = os.path.join(a.out, "plant", name)
    tree = os.path.join(base, "tree")
    if os.path.exists(base):
        shutil.rmtree(base)
    os.makedirs(tree)
    for d in ("src", "include", "third_party", "tests", "cmake"):
        if os.path.exists(os.path.join(ROOT, d)):
            shutil.copytree(os.path.join(ROOT, d), os.path.join(tree, d),
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    shutil.copy(os.path.join(ROOT, "CMakeLists.txt"), tree)
    for path, old, new in patches:
        p = os.path.join(tree, path)
        s = open(p).read()
        if s.count(old) != 1:
            raise RuntimeError(f"plant {name}: '{old}' found {s.count(old)} times in {path}")
        open(p, "w").write(s.replace(old, new))
    t = remote.target_of_env()
    if t:
        return remote.build(t, tree, base, "music_check")
    b = os.path.join(base, "build")
    sh(["cmake", "-S", tree, "-B", b, "-DNPCE_TESTS=ON", "-DCMAKE_BUILD_TYPE=Debug"])
    sh(["cmake", "--build", b, "--target", "music_check", "-j8"])
    return os.path.join(b, "tests", "music_check")


def prove(a, cases, outdir):
    print("\n-- faults planted (each must fail where it is planted) --")
    global failures
    plants = [
        ("adpcm-step", [("src/engine/sound.c", "143, 157, 173", "143, 158, 173")], "a wrong ADPCM step (index 24, 157 as 158)",
         lambda pa: adpcm_checks(pa, os.path.join(outdir, "p-adpcm"))),
        ("loop-late", [("src/engine/music.c", "return x->dec[other] && eng_dec_seek(x->dec[other], loop_from);",
                        "return x->dec[other] && eng_dec_seek(x->dec[other], loop_from + 1);")],
         "a loop point one frame late", lambda pa: music_checks(pa, cases, os.path.join(outdir, "p-loop"))),
        ("short", [("src/engine/decoders.c", "    return (uint32_t)got;\n}",
                    "    return got > 1 ? (uint32_t)got - 1 : (uint32_t)got;   /* PLANT: a frame lost each read */\n}")],
         "a decoder returning short, losing the last frame of each read",
         lambda pa: music_checks(pa, cases, os.path.join(outdir, "p-short"))),
        ("split", [("src/engine/decoders.c", "    float *in = lr;\n    uint32_t i;\n",
                    "    float *in = lr;\n    uint32_t i;\n    if (n > 1)\n        n /= 2;   /* PLANT: short reads, nothing lost */\n")],
         "a decoder returning short, losing nothing (must PASS)",
         lambda pa: music_checks(pa, cases, os.path.join(outdir, "p-split"))),
        ("own-base", [("src/engine/sound.c", "        den = NPCE_ADPCM_BASE_MHZ;",
                       "        den = 32000000u;   /* PLANT: a base of the engine's own, 32,000 Hz */")],
         "the engine playing ADPCM by a base of its own, not npce.h's",
         lambda pa: adpcm_checks(pa, os.path.join(outdir, "p-own-base"))),
        ("header-base", [("include/npce/npce.h", "#define NPCE_ADPCM_BASE_MHZ 32087500u",
                          "#define NPCE_ADPCM_BASE_MHZ 32000000u   /* PLANT: the constant changed */")],
         "npce.h's constant changed: the engine plays by it and the check measures against it (must PASS)",
         lambda pa: adpcm_checks(pa, os.path.join(outdir, "p-header-base"))),
        ("limit-all", [("src/engine/sound.c", "    if (f == NPCE_SAMPLE_ADPCM && lim && (uint64_t)used_bytes + size > lim) {",
                        "    if (lim && (uint64_t)used_bytes + size > lim) {   /* PLANT: every sample counted */"),
                       ("src/engine/sound.c", "    if (f == NPCE_SAMPLE_ADPCM)\n        used_bytes += size;",
                        "    used_bytes += size;   /* PLANT */")],
         "the ADPCM limit counting every sample", lambda pa: limit_checks(pa, os.path.join(outdir, "p-limit-all"))),
        ("audio-print", [("src/engine/report.c", "    va_start(ap, fmt);\n    queued(call, fmt, ap);\n    va_end(ap);",
                          "    char text[TEXT];   /* PLANT: printed where it is made, the audio thread */\n"
                          "    va_start(ap, fmt);\n    line(text, call, fmt, ap);\n    va_end(ap);\n    say(text);")],
         "an audio-thread report printed, and a debug build ended, where it is made",
         lambda pa: audio_thread_checks(pa, os.path.join(outdir, "p-audio-print"))),
    ]
    ok = True
    for name, patches, what, fn in plants:
        exe = plant_tree(a, name, patches)
        saved = failures
        failures = []
        pa = argparse.Namespace(**vars(a))
        pa.player = exe
        print(f"\n[{name}] {what}:")
        try:
            fn(pa)
        except RuntimeError as e:
            failures.append(str(e))
            print("FAIL " + str(e)[:300])
        got = failures
        failures = saved
        if name in ("split", "header-base"):
            good = not got
            print(("ok   " if good else "FAIL ") + f"[{name}] passes, as it must ({len(got)} failures)")
        else:
            good = bool(got)
            print(("ok   " if good else "FAIL ") + f"[{name}] fails, as it must ({len(got)} checks failed)")
        ok = ok and good
        if not good:
            failures.append(f"plant {name}")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--player", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    a.player = os.path.abspath(a.player)
    a.out = os.path.abspath(a.out)
    a.assets = os.path.join(a.out, "assets")
    outdir = os.path.join(a.out, "runs")
    only = set(a.only.split(",")) if a.only else None
    print("-- material --")
    cases = make_files(a.assets)
    for c in cases:
        print(f"     {c['name']}: {c['rate']} Hz, {c['ch']} ch, reference {len(c['ref'][0])} frames ({c['how']})")
    if not only or "adpcm" in only:
        print("\n-- sample voices and ADPCM --")
        adpcm_checks(a, os.path.join(outdir, "adpcm"))
    if not only or "player" in only:
        print("\n-- the music player, each file at its own rate --")
        first = music_checks(a, cases, os.path.join(outdir, "player"))
        player_more(a, cases, os.path.join(outdir, "more"))
        refused(a, os.path.join(outdir, "refused"))
        print("\n-- the same runs again: the same sound files --")
        second = music_checks(a, cases, os.path.join(outdir, "player-again"))
        same = [k for k in first if open(first[k]["path"], "rb").read() == open(second[k]["path"], "rb").read()]
        say(len(same) == len(first), f"{len(same)} of {len(first)} runs gave the same sound file byte for byte twice")
    if not only or "resample" in only:
        print("\n-- files of other rates, brought to 48 kHz --")
        resample_checks(a, os.path.join(outdir, "resample"))
    if not only or "slow" in only:
        print("\n-- the audio thread and a slow decoder --")
        slow_decoder(a, os.path.join(outdir, "slow"), cases)
    if not only or "reports" in only:
        print("\n-- the audio thread's reports --")
        audio_thread_checks(a, os.path.join(outdir, "reports"))
    if a.prove:
        prove(a, cases, os.path.join(outdir, "prove"))
    print(f"\n{len(failures)} failed" + (": " + "; ".join(failures[:10]) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
