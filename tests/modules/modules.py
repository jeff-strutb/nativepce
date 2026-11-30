#!/usr/bin/env python3
"""modules.py: the checks of the optional modules (plan stage 10): the font and the canvas.

    python3 tests/modules/modules.py [--out build/modules] [--prove]

1. The modules build as the engine's libraries, from a configure that reads no card image (CMake's npce_font and
   npce_canvas), and their sources hold nothing of a card's interface (the scan below).
2. The checks of this project's own, which need no card image: the font on a test font, the canvas on shapes, each worked
   by hand (modules_check font-own, canvas-own).
3. The checks against the record, which run the card's own C (cards/super-3.0-j/src/font.c, graphics.c) on a machine of
   their own (record.c) and need the user's card image in references/, its SHA-1 checked: every code of the card's font
   at both sizes, byte for byte, and its tiles texel for texel (font-record); random drawing on both, the whole bitmap
   compared after every call (canvas-record). Without the image they are skipped, and say so.

--prove plants a fault in a copy of a module's source, for each fault, and each check named must fail: a glyph row
shifted, a 12-dot glyph's width wrong, a vertical line's end off by one, a sloped line one dot long, the held planes
not used, a tempo's count from a wrong constant, a tempo heard a period sooner, an envelope's segment a step longer, the
sub track not playing over the main; and a forbidden name planted in a module's source must fail the scan.
"""
import argparse, hashlib, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CARD = os.path.join(ROOT, "cards", "super-3.0-j")
IMAGE = os.environ.get("NPCE_CARD_IMAGE",
                       os.path.join(ROOT, "references", "[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce"))
IMAGE_SHA1 = "79f5ff55dd10187c7fd7b8daab0b3ffbd1f56a2c"
MODULES = {"font": ("src/modules/font.c", "include/npce/font.h"),
           "canvas": ("src/modules/canvas.c", "include/npce/canvas.h"),
           "songs": ("src/modules/songs.c", "include/npce/songs.h")}
CC = os.environ.get("CC", "cc")

failures = []


def say(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures.append(text)
    return ok


def sh(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **kw)


# ---- what a module's source must not hold (principle 12, and the module standard of plan stage 10) ----

FORBIDDEN = [
    (r"(?i)super\s*cd|system\s*card|syscard|turbografx|3\.0|\(j\)|super-3", "a card's name or version"),
    (r"\$[0-9A-Fa-f]{4}\b|0x[C-Fc-f][0-9A-Fa-f]{3}\b", "an address in the card's ROM or the console's map"),
    (r"\brd8\b|\bwr8\b|\bst[012]\s*\(|\btam\b|\btma\b", "the record's memory and port access"),
    (r"\bcpu\.|\bCardExit\b|\bP_[CZINVD]\b|\babi_", "a register file or flag helper"),
    (r"\b_[A-D][LHX]\b|\bCZP\b|\bCRAM\b|\bCard[A-Z][A-Za-z]+", "a zero-page location or the record's RAM names"),
    (r"(?i)\bbank\b|\bmpr\d?\b", "a bank or memory mapping"),
    (r"(?i)\b(mawr|marr|vwr|vrr|psgselect|psg_select)\b", "a register"),
    (r"\b(grp|psg|ex|ad|cd|bm|ma)_[a-z0-9_]+", "a card entry's name"),
]


def without_comments(text):
    """the text with each comment blanked, its lines kept"""
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)


def scan(paths):
    """each module's source and header: none of the forbidden, and it includes only npce/npce.h and its own header.
    A header's comments may name the card's routines and what their callers gave (they are the conversion's
    documentation, plan stage 10); its code may not, and no address may appear anywhere."""
    bad = []
    for name, (src, hdr) in paths.items():
        for path, own in ((src, hdr), (hdr, None)):
            whole = open(path).read()
            for pattern, what in FORBIDDEN:
                text = whole
                if path.endswith(".h") and "address" not in what:
                    text = without_comments(whole)
                for m in re.finditer(pattern, text):
                    line = text.count("\n", 0, m.start()) + 1
                    bad.append("%s:%d: %s (%s)" % (os.path.relpath(path, ROOT), line, m.group(0), what))
            for inc in re.findall(r'#\s*include\s*[<"]([^>"]+)[>"]', whole):
                allowed = {"npce/npce.h"} | ({os.path.relpath(own, os.path.join(ROOT, "include"))} if own else set())
                if inc not in allowed:
                    bad.append("%s: includes %s" % (os.path.relpath(path, ROOT), inc))
    return bad


# ---- building ----

def build_check(out, sources):
    """modules_check from the record's C (font.c, graphics.c), its machine, and the modules' sources given"""
    os.makedirs(out, exist_ok=True)
    objs = []
    record = [("r" + f, os.path.join(CARD, "src", f + ".c"), ["-w"])
              for f in ("font", "graphics", "psg_bios", "psg_driver", "psg_track", "cd_irq")]
    for name, path, flags in record + [
                              ("record", os.path.join(HERE, "record.c"), ["-Wall", "-Wextra"]),
                              ("stubs", os.path.join(HERE, "record_stubs.c"), ["-Wall"])]:
        o = os.path.join(out, name + ".o")
        r = sh([CC, "-std=c11", "-O1"] + flags + ["-I", os.path.join(CARD, "include"), "-I", HERE, "-c", path, "-o", o])
        if r.returncode:
            print(r.stdout)
            return None
        objs.append(o)
    exe = os.path.join(out, "modules_check")
    r = sh([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", os.path.join(ROOT, "include"), "-I", HERE,
            os.path.join(HERE, "modules_check.c"), os.path.join(HERE, "songs_check.c")] + sources + objs + ["-o", exe])
    if r.returncode:
        print(r.stdout)
        return None
    return exe


def image_ok():
    if not os.path.exists(IMAGE):
        return "no card image at %s" % IMAGE
    with open(IMAGE, "rb") as f:
        sha1 = hashlib.sha1(f.read()).hexdigest()
    if sha1 != IMAGE_SHA1:
        return "the card image's SHA-1 is %s, not %s" % (sha1, IMAGE_SHA1)
    return None


def run_checks(exe, which, image, quiet=False):
    """the named checks; their results: name -> (passed, output)"""
    res = {}
    for name in which:
        args = [exe, name] + ([image] if name.endswith("-record") else [])
        r = sh(args)
        res[name] = (r.returncode == 0, r.stdout)
        if not quiet:
            print(r.stdout.rstrip())
    return res


# ---- the plants ----

PLANTS = [
    ("a glyph's rows shifted one row down", "font",
     "const uint8_t *b = font->bits + ((size_t)g * font->height + row) * 2;",
     "const uint8_t *b = font->bits + ((size_t)g * font->height + (row ? row - 1 : 0)) * 2;   /* PLANT */",
     ["font-own", "font-record"]),
    ("a 12-dot glyph's width taken as 13", "font",
     "& ((1u << 16) - (1u << (16 - font->width))));",
     "& ((1u << 16) - (1u << (15 - font->width))));   /* PLANT */",
     ["font-own", "font-record"]),
    ("a vertical line reaching its far end", "canvas",
     "        order(&y0, &y1);\n        vline(c, x0, y0, y1, colour);",
     "        order(&y0, &y1);\n        vline(c, x0, y0, (uint8_t)(y1 + 1), colour);   /* PLANT */",
     ["canvas-own", "canvas-record"]),
    ("a sloped line one dot long", "canvas",
     "        if (count == major) {",
     "        if (count == (uint8_t)(major + 1)) {   /* PLANT */",
     ["canvas-own", "canvas-record"]),
    ("the held planes never used (every dot read from the bitmap)", "canvas",
     "    if (y != c->held_row || (x & TILE_COLUMN_BITS) != c->held_column) {\n        dot_read(c, x, y, colour);",
     "    if (1) {   /* PLANT */\n        dot_read(c, x, y, colour);",
     ["canvas-own", "canvas-record"]),
    ("a tempo's count from a wrong constant", "songs",
     "p.tempo = (uint8_t)((2 * 18900000000u + den) / (2 * den));",
     "p.tempo = (uint8_t)((2 * 18800000000u + den) / (2 * den));   /* PLANT */",
     ["songs-own", "songs-record"]),
    ("a tempo set heard a period sooner", "songs",
     "        p.timer_count = p.timer_set;\n        if (p.state == 0)\n            step();",
     "        if (p.state == 0)\n            step();\n        p.timer_count = p.timer_set;   /* PLANT */",
     ["songs-own"]),
    ("an envelope's segment a step longer", "songs",
     "    t->segment_left[v] = length == 0 ? 0xFF : length;",
     "    t->segment_left[v] = length == 0 ? 0xFF : (uint8_t)(length + 1);   /* PLANT */",
     ["songs-record"]),
    ("the sub track not playing over the main", "songs",
     "    if (set == MAIN && p.setup != 0 && p.tracks[SUB].state[v] == VOICE_PLAYING)\n        return;",
     "    /* PLANT: the main track writes a voice the sub track plays */",
     ["songs-record"]),
]


def prove(out, image_note):
    for what, module, old, new, must_fail in PLANTS:
        tree = os.path.join(out, "plant")
        shutil.rmtree(tree, ignore_errors=True)
        os.makedirs(tree)
        sources = []
        for name, (src, _) in MODULES.items():
            text = open(src).read()
            if name == module:
                if old not in text:
                    say(False, "plant '%s': its place in %s is not there" % (what, src))
                    break
                text = text.replace(old, new)
            p = os.path.join(tree, os.path.basename(src))
            with open(p, "w") as f:
                f.write(text)
            sources.append(p)
        else:
            exe = build_check(os.path.join(tree, "build"), sources)
            if not exe:
                say(False, "plant '%s': the check does not build" % what)
                continue
            for name in must_fail:
                if name.endswith("-record") and image_note:
                    print("skip plant '%s' under %s: %s" % (what, name, image_note))
                    continue
                passed = run_checks(exe, [name], IMAGE, quiet=True)[name][0]
                say(not passed, "plant '%s' fails %s" % (what, name))
    # a forbidden name planted in a module's source must fail the scan
    tree = os.path.join(out, "plant-scan")
    shutil.rmtree(tree, ignore_errors=True)
    os.makedirs(tree)
    planted = {}
    for name, (src, hdr) in MODULES.items():
        s = os.path.join(tree, os.path.basename(src))
        text = open(src).read()
        if name == "canvas":
            text += "\n/* PLANT */ static unsigned char peek(unsigned short a) { return rd8(a); }\n"
        with open(s, "w") as f:
            f.write(text)
        planted[name] = (s, hdr)
    bad = scan(planted)
    say(any("rd8" in b for b in bad), "plant 'rd8 in the canvas's source' fails the scan (%d found)" % len(bad))


def songs_heard(exe, out):
    """songs_play's song through the engine, headless at 48,000 Hz, twice: the same file both times; its pitch, its two
    notes' levels and its timing as the song and the formulas give them, by stage 6's measures (tests/scenes/sound.py)"""
    sys.path.insert(0, os.path.join(ROOT, "tests", "scenes"))
    import sound
    files = []
    for n in (1, 2):
        f = os.path.join(out, "songs_play%d.raw" % n)
        r = sh([exe, "--headless", "--updates", "90", "--sound", f])
        if not say(r.returncode == 0 and os.path.exists(f), "songs_play runs (%d)" % n):
            return
        files.append(open(f, "rb").read())
    say(files[0] == files[1], "the song's sound file the same twice (%d bytes, sha256 %s)" %
        (len(files[0]), hashlib.sha256(files[0]).hexdigest()[:12]))
    left, right = sound.read(os.path.join(out, "songs_play1.raw"))
    fs = 48000
    count = 1024 / (315e6 / 44)                  # a timer count, s (hardware-rules T-1)
    peak = max(abs(v) for v in left[:20000])
    first = next(i for i, v in enumerate(left) if abs(v) > peak / 4)     # the second note's peak is half the first's
    last = max(i for i, v in enumerate(left) if abs(v) > peak / 4)
    want_pitch = 315e6 / 88 / (32 * 254)         # A4: period round(3,580,000 / (32 x 440)) = 254
    p1 = sound.pitch(left, fs, first + int(0.05 * fs), first + int(0.45 * fs))
    p2 = sound.pitch(left, fs, first + int(0.55 * fs), first + int(0.95 * fs))
    say(abs(p1 / want_pitch - 1) < 1e-5 and abs(p2 / want_pitch - 1) < 1e-5,
        "pitch: %.6f and %.6f Hz, period 254's %.6f (within 1e-5)" % (p1, p2, want_pitch))
    level = sound.db(sound.rms(left, first + int(0.55 * fs), first + int(0.95 * fs)),
                     sound.rms(left, first + int(0.05 * fs), first + int(0.45 * fs)))
    say(abs(level + 6.0) < 0.01, "level: the second note %.4f dB from the first, volume -4 being 4 x 1.5 = 6 dB" % level)
    say(left == right, "balance full: both sides the same")
    # the steps: two of one count (the timer held 0), then a count of 36 (tempo 120); the note sounds from the first
    # step to the 193rd, 1 + 191 x 37 counts on
    length = (last - first) / fs
    want = 7068 * count
    say(abs(length - want) * fs < 3, "the song sounds %.6f s, steps 1 to 193: %.6f s (within 3 samples)" % (length, want))
    width = 48
    peaks = [max(abs(v) for v in left[i:i + width]) for i in range(first, first + int(0.6 * fs), width)]
    change = next(j for j, p in enumerate(peaks) if j > 100 and p < 0.75 * peak) * width / fs
    say(abs(change - 3516 * count) < 0.0011, "the second note from %.3f s, step 97: %.6f s (within 1 ms)" %
        (change, 3516 * count))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "modules"))
    ap.add_argument("--prove", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    # 1. the libraries, configured and built as a game would link them; no image is read by any of it
    lib = os.path.join(a.out, "lib")
    r = sh(["cmake", "-S", ROOT, "-B", lib, "-DNPCE_HOST=null", "-DNPCE_TESTS=ON"])
    if say(r.returncode == 0, "configure (headless)"):
        r = sh(["cmake", "--build", lib, "--target", "npce", "npce_font", "npce_canvas", "npce_songs", "songs_play", "-j8"])
        say(r.returncode == 0, "the engine and npce_font, npce_canvas and npce_songs build")
        if r.returncode:
            print(r.stdout[-3000:])
        cache = open(os.path.join(lib, "CMakeCache.txt")).read()
        say("references" not in cache and ".pce" not in cache, "the configure names no card image")
    paths = {k: (os.path.join(ROOT, s), os.path.join(ROOT, h)) for k, (s, h) in MODULES.items()}
    bad = scan(paths)
    for b in bad:
        print("     " + b)
    say(not bad, "the modules' sources hold no card name or version, address, register, zero-page location, bank, "
                 "entry name or record access, and include only npce/npce.h and their own header")

    # the song heard through the engine
    songs_heard(os.path.join(lib, "tests", "songs_play"), a.out)

    # 2 and 3. the checks
    exe = build_check(os.path.join(a.out, "check"), [os.path.join(ROOT, s) for s, _ in MODULES.values()])
    if not say(exe is not None, "modules_check builds"):
        return 1
    note = image_ok()
    names = ["font-own", "canvas-own", "songs-own"] + ([] if note else ["font-record", "canvas-record", "songs-record"])
    for name, (passed, _) in run_checks(exe, names, IMAGE).items():
        say(passed, name)
    if note:
        print("skip font-record, canvas-record, songs-record: %s (they run the card's own C against its own ROM)" % note)
    if a.prove:
        prove(a.out, note)
    print("%s: %d failed" % ("FAIL" if failures else "ok", len(failures)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
