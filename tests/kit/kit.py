#!/usr/bin/env python3
"""kit.py: the integration kit's checks (docs/native-engine-plan.md, stage 12), headless.

  python3 tests/kit/kit.py [--out DIR] [--prove]

1. The System Card guide against the record. The jump table's entries are cardmap.py's (TABLE, TABLE_COUNT: $E000 to
   $E0F0), each named by the record's own `@card 00:XXXX` tag; the PSG player's and bank 3's commands are the
   record's own dispatch (psg_bios_jump in psg_bios.c, grp_function in graphics.c), and with the card's image (in
   references/, its SHA-1 checked) their numbers are read from the card's own tables at $FE2D and $FE70. Every entry
   and command has exactly one row of docs/system-card.md, with its address or number and its record name, and no row
   names one the record does not have.
2. Every npce_ or NPCE_ name in a row's "Replaced by", and in the conversion guide's hardware table, is declared in
   npce.h or a module's header; a row naming none says Nothing or Ordinary C. tools/npce-find-hardware's names and the
   hardware table's rows are the same set.
3. Every "after" of both guides, extracted from the documents, compiles (C11, warnings as errors) and links against
   the engine and its three modules, built headless.
4. The math after against the record's own math routines (tests/kit/math_check.c), and with the image the card's
   sine and arctangent tables.
5. tools/npce-find-hardware: on the record's C it finds the hardware touches the record makes; on tests/kit/every_entry.c
   it prints the row of every entry and command; on the engine's src and on the afters it finds nothing.
6. tools/npce-check: the stage 6 sound scenes, their ROMs' PSG register writes turned into voice events, compare the
   same as the scene files' own calls at every tick, and play through the engine to the same sound, byte for byte.

--prove plants a fault in each and shows the check fails on it.
"""
import argparse
import hashlib
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CARD = os.path.join(ROOT, "cards", "super-3.0-j")
IMAGE = os.path.join(ROOT, "references", "[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce")
IMAGE_SHA1 = "79f5ff55dd10187c7fd7b8daab0b3ffbd1f56a2c"
CC = os.environ.get("CC", "cc")
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "cards", "tools"))
import npcekit  # noqa: E402
import cardmap  # noqa: E402  (only its constants are used: nothing is run on import)

FINDER = os.path.join(ROOT, "tools", "npce-find-hardware")
CHECKER = os.path.join(ROOT, "tools", "npce-check")
failures = 0


def say(ok, text):
    global failures
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures += 1
    return ok


def load_tool(path, name):
    loader = importlib.machinery.SourceFileLoader(name, path)
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def sh(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                          timeout=kw.pop("timeout", 900), **kw)


def image_note():
    if not os.path.exists(IMAGE):
        return "no card image in references/"
    with open(IMAGE, "rb") as f:
        if hashlib.sha1(f.read()).hexdigest() != IMAGE_SHA1:
            return "the card image's SHA-1 is not the record's"
    return None


# ---------------------------------------------------------------------------------------------------- the record

def record_tags():
    """{(bank, address): name} of every @card tag in the record's assembly"""
    tags = {}
    for n in sorted(os.listdir(os.path.join(CARD, "asm"))):
        if n.endswith(".s"):
            with open(os.path.join(CARD, "asm", n), encoding="utf-8") as f:
                for m in re.finditer(r"^; @card ([0-9A-F]{2}):([0-9A-F]{4}) (\w+)", f.read(), re.M):
                    tags[(int(m.group(1), 16), int(m.group(2), 16))] = m.group(3)
    return tags


def record_entries(tags):
    """[(address, the record's name)]: the jump table cardmap.py roots the card's code at"""
    out = []
    for k in range(cardmap.TABLE_COUNT):
        a = cardmap.TABLE + 3 * k
        out.append((a, tags.get((0, a))))
    return out


def switch_calls(path, function):
    """the routines a dispatch function's switch reaches, in the order the record writes them"""
    with open(path, encoding="utf-8") as f:
        t = f.read()
    m = re.search(r"\b" + function + r"\s*\([^)]*\)\s*\{(.*?)\n\}", t, re.S)
    body = m.group(1)
    return re.findall(r"(?:return\s+|^\s+)(\w+)\((?:a)?\);", body, re.M)


def record_commands(tags, image):
    """{table: [(number or None, name)]}: psg_bios's and grp_bios's commands"""
    psg = switch_calls(os.path.join(CARD, "src", "psg_bios.c"), "psg_bios_jump")
    grp = switch_calls(os.path.join(CARD, "src", "graphics.c"), "grp_function")
    out = {"psg": [(None, n) for n in psg], "grp": [(None, n) for n in grp]}
    if image:
        for table, base, count, bank, names in (("psg", 0xFE2D, 21, 2, psg), ("grp", 0xFE70, 17, 3, grp)):
            o = base - 0xE000
            words = [image[o + 2 * i] | image[o + 2 * i + 1] << 8 for i in range(count)]
            numbered = [(i, tags.get((bank, w))) for i, w in enumerate(words)]
            out[table] = numbered
            if sorted(n for _, n in numbered) != sorted(names):
                out[table + "-disagree"] = True
    return out


# ---------------------------------------------------------------------------------------------------- 1, 2

def check_rows(guide, entries, commands):
    """[failure]: every record entry and command one row, no row the record lacks"""
    bad = []
    rows = npcekit.card_rows(guide)
    jump = [r for r in rows if r["table"] == "jump"]
    by_addr = {}
    for r in jump:
        try:
            a = int(r["key"].lstrip("$"), 16)
        except ValueError:
            bad.append(f"line {r['line']}: no address: {r['key']}")
            continue
        by_addr.setdefault(a, []).append(r)
    for a, name in entries:
        got = by_addr.get(a, [])
        if len(got) != 1:
            bad.append(f"${a:04X} {name}: {len(got)} rows")
            continue
        want = {name, name[4:] if name and name.startswith("vec_") else name}
        if not want & set(got[0]["names"]):
            bad.append(f"${a:04X}: the row names {got[0]['names']}, not the record's {name}")
    known = {a for a, _ in entries}
    for a, rs in by_addr.items():
        if a not in known:
            bad.append(f"${a:04X}: a row for an entry the record does not have ({rs[0]['names']})")
    for table in ("psg", "grp"):
        rws = [r for r in rows if r["table"] == table]
        names = [n for _, n in commands[table]]
        for number, name in commands[table]:
            got = [r for r in rws if name in r["names"]]
            if len(got) != 1:
                bad.append(f"{table} {name}: {len(got)} rows")
            elif number is not None and got[0]["key"] != str(number):
                bad.append(f"{table} {name}: the row says {got[0]['key']}, the card's table {number}")
        for r in rws:
            if not set(r["names"]) & set(names):
                bad.append(f"{table} line {r['line']}: a row for a command the record does not have ({r['names']})")
    if commands.get("psg-disagree") or commands.get("grp-disagree"):
        bad.append("the record's dispatch and the card's tables name different commands")
    return bad


def check_names(guide, conversion, declared, finder_keys):
    """[failure]: every name a replacement gives is declared; the finder's names and the hardware rows agree"""
    bad = []
    for r in npcekit.card_rows(guide):
        names = npcekit.NPCE_NAME.findall(r["replaced"])
        for n in names:
            if n not in declared:
                bad.append(f"system-card.md:{r['line']}: {n} is declared in no header")
        if not names and not re.match(r"(Nothing|Ordinary C)\b", r["replaced"]):
            bad.append(f"system-card.md:{r['line']}: names no call and says neither Nothing nor Ordinary C")
    hw = npcekit.hardware_rows(conversion)
    for name, r in hw.items():
        names = npcekit.NPCE_NAME.findall(r["engine"])
        for n in names:
            if n not in declared:
                bad.append(f"conversion-guide.md:{r['line']}: {n} is declared in no header")
        if not names and not re.match(r"(Nothing|Ordinary C|The |What )", r["engine"]):
            bad.append(f"conversion-guide.md:{r['line']}: names no call")
    for k in finder_keys:
        if k not in hw:
            bad.append(f"npce-find-hardware prints {k}, which has no row in the hardware table")
    for k in hw:
        if k not in finder_keys:
            bad.append(f"the hardware table's {k} is a name npce-find-hardware never prints")
    return bad


# ---------------------------------------------------------------------------------------------------- 3, 4

def build_libs(out):
    lib = os.path.join(out, "lib")
    r = sh(["cmake", "-S", ROOT, "-B", lib, "-DNPCE_HOST=null", "-DNPCE_TESTS=ON", "-DCMAKE_BUILD_TYPE=Release"])
    if r.returncode:
        print(r.stdout[-3000:])
        return None
    r = sh(["cmake", "--build", lib, "--target", "npce", "npce_songs", "npce_font", "npce_canvas", "scene_player", "-j8"])
    if r.returncode:
        print(r.stdout[-3000:])
        return None
    return lib


def find_lib(lib, name):
    for d, _, names in os.walk(lib):
        if "lib" + name + ".a" in names:
            return os.path.join(d, "lib" + name + ".a")
    return None


def compile_after(name, code, out, lib):
    """None when it compiles and links, else the compiler's words"""
    safe = re.sub(r"\W+", "-", name).strip("-")
    os.makedirs(out, exist_ok=True)
    src = os.path.join(out, safe + ".c")
    with open(src, "w") as f:
        f.write(code)
    objs = [src]
    if not re.search(r"\bint\s+main\s*\(", code):
        stub = os.path.join(out, "main-stub.c")
        with open(stub, "w") as f:
            f.write("int main(void) { return 0; }\n")
        objs.append(stub)
    libs = [find_lib(lib, n) for n in ("npce_songs", "npce_font", "npce_canvas", "npce")]
    if None in libs:
        return "the engine's libraries were not found"
    exe = os.path.join(out, safe)
    r = sh([CC, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I", os.path.join(ROOT, "include")] + objs + libs +
           ["-lpthread", "-lm", "-o", exe])
    return None if r.returncode == 0 else r.stdout


def all_afters(docs):
    return [(os.path.basename(d), n, c, line) for d in docs for n, c, line in npcekit.afters(d)]


def check_afters(afters, out, lib):
    os.makedirs(out, exist_ok=True)
    bad = []
    for doc, name, code, line in afters:
        err = compile_after(f"{doc}-{name}", code, out, lib)
        if err:
            bad.append(f"{doc}:{line} after: {name}: " + err.strip().split("\n")[0][:200])
    return bad


def check_math(math_code, out, image):
    """(ok, the check's output)"""
    os.makedirs(out, exist_ok=True)
    src = os.path.join(out, "math-after.c")
    with open(src, "w") as f:
        f.write(math_code)
    objs = []
    for path, flags in ((os.path.join(CARD, "src", "math.c"), ["-w"]), (os.path.join(CARD, "src", "system.c"), ["-w"]),
                        (os.path.join(HERE, "math_check.c"), ["-Wall", "-Wextra"]), (src, ["-Wall", "-Wextra"])):
        o = os.path.join(out, os.path.basename(path) + ".o")
        r = sh([CC, "-std=c11", "-O1"] + flags + ["-I", os.path.join(CARD, "include"), "-c", path, "-o", o])
        if r.returncode:
            return False, r.stdout
        objs.append(o)
    exe = os.path.join(out, "math_check")
    r = sh([CC] + objs + ["-lm", "-o", exe])
    if r.returncode:
        return False, r.stdout
    r = sh([exe] + ([IMAGE] if image else []))
    return r.returncode == 0, r.stdout


# ---------------------------------------------------------------------------------------------------- 5

def finder(paths):
    r = sh([sys.executable, FINDER] + paths)
    return r.stdout


def finder_totals(text):
    out = {}
    tail = text.split("\ntotals:\n", 1)[-1]
    for line in tail.split("\n"):
        m = re.match(r"\s+(\d+)\s+(.+)$", line)
        if m and m.group(2) != "nothing found":
            out[m.group(2)] = int(m.group(1))
    return out


RECORD_TOUCHES = ["vdc-select", "vdc-data", "vdc-00", "vdc-05", "vdc-06", "vdc-07", "vdc-08", "vdc-09", "vdc-13",
                  "vce-control", "vce-address", "vce-data", "psg-select", "psg-main-balance", "psg-frequency",
                  "psg-control", "psg-balance", "psg-wave", "psg-noise", "psg-lfo", "timer", "pad", "irq", "cd",
                  "backup", "card-ram", "mpr", "cpu-state", "register-file"]


def check_finder_every(path, guide_rows):
    """[failure]: the finder printed each entry's and command's row"""
    text = finder([path])
    printed = set(re.findall(r"^    docs/system-card\.md:(\d+): ", text, re.M))
    bad = []
    for r in guide_rows:
        if str(r["line"]) not in printed:
            bad.append(f"{r['table']} {r['key']} {r['names'][:1]}: its row was not printed")
    return bad


# ---------------------------------------------------------------------------------------------------- 6

def sound_scene_writes():
    """[(name, the ROM's PSG writes as `tick reg value` lines, the scene file's sound lines)] of the stage 6 scenes
    that make no timer-driven direct play (op 09: not register writes the scene description keeps)"""
    sys.path.insert(0, os.path.join(ROOT, "tests", "scenes"))
    import scenes  # noqa: E402
    original = scenes.Scene.psg

    def recording(self, reg, v):
        self.__dict__.setdefault("kit_writes", []).append(
            (self.snd["frame"] * scenes.TICKS_PER_FRAME if self.snd else 0, reg, v & 255))
        return original(self, reg, v)

    scenes.Scene.psg = recording
    try:
        made = scenes.sound_scenes()
    finally:
        scenes.Scene.psg = original
    out = []
    for s in made:
        if s.snd.get("samples"):
            continue
        writes = [f"music {scenes.MUSIC_HZ}"] + [f"{t} {r} {v}" for t, r, v in getattr(s, "kit_writes", [])]
        out.append((s.name, writes, [f"music {scenes.MUSIC_HZ}"] + s.sound))
    return out


def check_npce_check(out, player, plant=None):
    """[failure]; plant: (scene name, a function changing its writes)"""
    os.makedirs(out, exist_ok=True)
    bad, n = [], 0
    for name, writes, sound in sound_scene_writes():
        if plant and name != plant[0]:
            continue
        if plant:
            writes = plant[1](writes)
        wf, ef, sf = (os.path.join(out, name + x) for x in (".writes", ".events", ".scene"))
        with open(wf, "w") as f:
            f.write("\n".join(writes) + "\n")
        with open(sf, "w") as f:
            f.write("\n".join(sound) + "\n")
        r = subprocess.run([sys.executable, CHECKER, "writes", wf], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           text=True, timeout=300)
        if r.returncode:
            bad.append(f"{name}: npce-check writes failed: {r.stderr[-300:]}")
            continue
        with open(ef, "w") as f:
            f.write(r.stdout)
        if r.stderr.strip():
            bad.append(f"{name}: writes left out: {r.stderr.strip()}")
        r = sh([sys.executable, CHECKER, "compare", sf, ef])
        if r.returncode:
            bad.append(f"{name}: {r.stdout.strip()}")
            continue
        if player:
            raws = []
            for src in (sf, ef):
                raw = src + ".raw"
                r = sh([sys.executable, CHECKER, "play", src, raw, "--player", player])
                if r.returncode:
                    bad.append(f"{name}: npce-check play failed: {r.stdout[-300:]}")
                    break
                raws.append(open(raw, "rb").read())
            if len(raws) == 2 and (raws[0] != raws[1] or not raws[0]):
                bad.append(f"{name}: the events from the writes play a different sound from the scene's own")
        n += 1
    if not plant:
        say(n > 0, f"npce-check: {n} sound scenes taken through writes, compare and play")
    return bad


# ---------------------------------------------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "kit"))
    ap.add_argument("--prove", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    note = image_note()
    image = None if note else open(IMAGE, "rb").read()
    if note:
        print(f"note: {note}: the commands' numbers and the card's math tables are not read")

    tags = record_tags()
    entries = record_entries(tags)
    commands = record_commands(tags, image)
    print(f"the record: {len(entries)} jump table entries, {len(commands['psg'])} psg_bios commands, "
          f"{len(commands['grp'])} grp_bios commands" + ("" if image else " (numbers unread)"))
    say(all(n for _, n in entries), "every jump table entry has a record name")
    for bad in [check_rows(npcekit.SYSTEM_CARD, entries, commands)]:
        for b in bad:
            print("     " + b)
        say(not bad, f"docs/system-card.md has one row for each of the record's "
                     f"{len(entries) + len(commands['psg']) + len(commands['grp'])} entries and commands, and no other")

    declared = npcekit.declared()
    finder_mod = load_tool(FINDER, "npce_find_hardware")
    bad = check_names(npcekit.SYSTEM_CARD, npcekit.CONVERSION, declared, finder_mod.KEYS)
    for b in bad:
        print("     " + b)
    say(not bad, "every call the guides name is declared in npce.h or a module's header; the finder's names are the "
                 "hardware table's rows")

    lib = build_libs(a.out)
    if not say(lib is not None, "the engine and npce_songs, npce_font, npce_canvas build headless"):
        return 1
    afters = all_afters([npcekit.SYSTEM_CARD, npcekit.CONVERSION])
    bad = check_afters(afters, os.path.join(a.out, "afters"), lib)
    for b in bad:
        print("     " + b)
    say(not bad and len(afters) >= 13, f"{len(afters)} afters ({', '.join(n for _, n, _, _ in afters)}) compile and link")

    math_code = next((c for d, n, c, _ in afters if n == "math"), None)
    ok, text = check_math(math_code or "", os.path.join(a.out, "math"), image)
    print("\n".join("     " + x for x in text.strip().split("\n")))
    say(ok, "the math after does what the record's math routines do")

    rec = finder_totals(finder([os.path.join(CARD, "src")]))
    missing = [k for k in RECORD_TOUCHES if not rec.get(k)]
    say(not missing, f"npce-find-hardware finds the record's hardware touches ({sum(rec.values())} lines, "
                     f"{len(rec)} kinds)" + (f"; missing {missing}" if missing else ""))
    rows = npcekit.card_rows()
    bad = check_finder_every(os.path.join(HERE, "every_entry.c"), rows)
    for b in bad:
        print("     " + b)
    say(not bad, f"npce-find-hardware on every_entry.c prints the row of each of the {len(rows)} entries and commands")
    src_hits = finder_totals(finder([os.path.join(ROOT, "src")]))
    say(not src_hits, f"npce-find-hardware finds nothing in the engine's src{'' if not src_hits else ': ' + str(src_hits)}")
    after_hits = finder_totals(finder([os.path.join(a.out, "afters")]))
    say(not after_hits, f"npce-find-hardware finds nothing in the afters{'' if not after_hits else ': ' + str(after_hits)}")

    player = os.path.join(lib, "tests", "scene_player")
    bad = check_npce_check(os.path.join(a.out, "check"), player)
    for b in bad:
        print("     " + b)
    say(not bad, "npce-check: each scene's ROM writes, turned into events, compare the same as its calls at every "
                 "tick and play the same sound")

    if a.prove:
        prove(a.out, entries, commands, declared, finder_mod, lib, afters, image, player)
    print(f"\n{'all passed' if not failures else str(failures) + ' failed'}")
    return 1 if failures else 0


def prove(out, entries, commands, declared, finder_mod, lib, afters, image, player):
    print("\n-- prove: each plant must fail --")
    d = os.path.join(out, "prove")
    os.makedirs(d, exist_ok=True)
    text = open(npcekit.SYSTEM_CARD, encoding="utf-8").read()

    def guide_with(changed):
        p = os.path.join(d, "system-card.md")
        with open(p, "w", encoding="utf-8") as f:
            f.write(changed)
        return p

    # a row left out
    p = guide_with(re.sub(r"^\| \$E02A \|.*\n", "", text, count=1, flags=re.M))
    say(bool(check_rows(p, entries, commands)), "plant: cd_pcmrd's row removed: the rows check fails")
    # a row for an entry the record does not have
    p = guide_with(text.replace("| $E0F0 |", "| $E0F3 | `ex_made_up` | Nothing | Nothing | Nothing | Nothing |\n| $E0F0 |", 1))
    say(bool(check_rows(p, entries, commands)), "plant: a row for $E0F3: the rows check fails")
    # a command's row left out
    p = guide_with(re.sub(r"^\| 13 \| `grp_set_mode` \|.*\n", "", text, count=1, flags=re.M))
    say(bool(check_rows(p, entries, commands)), "plant: grp_set_mode's row removed: the rows check fails")
    # a replacement that is declared nowhere
    p = guide_with(text.replace("| `npce_track_pause` |", "| `npce_track_halt` |", 1))
    say(bool(check_names(p, npcekit.CONVERSION, declared, finder_mod.KEYS)),
        "plant: cd_pause replaced by npce_track_halt: the names check fails")
    # a hardware row the finder never prints
    conv = open(npcekit.CONVERSION, encoding="utf-8").read().replace("| `irq` |", "| `irq-made-up` |", 1)
    cp = os.path.join(d, "conversion-guide.md")
    with open(cp, "w", encoding="utf-8") as f:
        f.write(conv)
    say(bool(check_names(npcekit.SYSTEM_CARD, cp, declared, finder_mod.KEYS)),
        "plant: the irq row renamed: the names check fails")
    # an after calling what the engine does not have, and one with a type error
    name, code = afters[0][1], afters[0][2]
    planted = code + "\nvoid planted(void) { npce_track_halt(); }\n"
    say(compile_after("planted-call", planted, os.path.join(d, "afters"), lib) is not None,
        f"plant: '{name}' calling npce_track_halt: it does not compile")
    planted = code.replace("#include \"npce/npce.h\"", "#include \"npce/npce.h\"\nvoid npce_not_in_the_engine(void);\n"
                           "void planted(void) { npce_not_in_the_engine(); }", 1)
    say(compile_after("planted-link", planted, os.path.join(d, "afters"), lib) is not None,
        f"plant: '{name}' calling a declared function no library defines: it does not link")
    # the math: a table entry one off, a divide by 0 answered as C does not
    math_code = next(c for _, n, c, _ in afters if n == "math")
    ok, _ = check_math(math_code.replace("0, 4, 9, 13, 18,", "0, 4, 9, 14, 18,", 1), os.path.join(d, "math1"), image)
    say(not ok, "plant: the sine of 3 degrees one too large: the math check fails")
    ok, _ = check_math(math_code.replace("*quotient = b ? (uint8_t)(a / b) : 0xFF;", "*quotient = b ? (uint8_t)(a / b) : 0;", 1),
                       os.path.join(d, "math2"), image)
    say(not ok, "plant: ma_div8u's divide by 0 giving 0: the math check fails")
    # the finder: a hardware touch in a copy of the engine's src, and a call left out of every_entry.c
    src = os.path.join(d, "src")
    if os.path.exists(src):
        shutil.rmtree(src)
    shutil.copytree(os.path.join(ROOT, "src", "engine"), src)
    with open(os.path.join(src, "sound.c"), "a") as f:
        f.write("\nstatic void planted(void) { wr8(0x0804, 0x9F); }\n")
    say(bool(finder_totals(finder([src]))), "plant: a PSG control write in a copy of the engine's sound.c: the finder finds it")
    every = open(os.path.join(HERE, "every_entry.c")).read()
    ep = os.path.join(d, "every_entry.c")
    with open(ep, "w") as f:
        f.write(re.sub(r"^.*\bpsg_mvoff\(\);\n", "", every, count=1, flags=re.M))
    say(bool(check_finder_every(ep, npcekit.card_rows())), "plant: psg_mvoff's call removed: the every-entry check fails")
    # npce-check: a period write one count off in one scene, and a wave's last write lost in another
    def period_off(writes):
        out, done = [], False
        for w in writes:
            t = w.split()
            if not done and len(t) == 3 and t[1] == "2":
                w, done = f"{t[0]} 2 {(int(t[2]) + 1) & 255}", True
            out.append(w)
        return out

    def wave_short(writes):
        out, n = [], 0
        for w in writes:
            t = w.split()
            if len(t) == 3 and t[1] == "6":
                n += 1
                if n == 32:
                    continue
            out.append(w)
        return out

    say(bool(check_npce_check(os.path.join(d, "check1"), player, ("psg-pitch", period_off))),
        "plant: psg-pitch's first period write one count off: npce-check fails")
    say(bool(check_npce_check(os.path.join(d, "check2"), player, ("psg-level", wave_short))),
        "plant: psg-level's wave one write short: npce-check fails")


if __name__ == "__main__":
    sys.exit(main())
