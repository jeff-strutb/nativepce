#!/usr/bin/env python3
"""docs.py: the documents held to the tree (docs/checks.md, section 11), with no build and no card image.

  python3 tests/docs/docs.py [--prove]

1. Links. Every relative link and image in every tracked Markdown document resolves to a tracked file or folder, and an
   anchor (#...) to a heading of that document, by GitHub's rule for heading anchors.
2. Paths. Every path a document gives in code under a tracked top folder (src/, include/, tests/, tools/, cards/,
   docs/, examples/, cmake/, third_party/) is a tracked file or folder, or the program built from a tracked C file of
   that name (tests/link from tests/link.c). Paths under a build/ folder and the pinned toolchain are made, not tracked.
3. Options. Every option a command in a document's code gives is one that command's own source parses: a game's
   (game, an example, a check program built from tests/) is one loop.c parses, or the check program's own; a script's or
   a tool's is in that file. The README's Running block gives exactly loop.c's options.
4. Names. Every npce_ or NPCE_ name in a document is declared in a header of include/npce (comments aside), or is one
   of the build's own (a library, a CMake option or function, a variable the build or a tool reads, an environment
   variable the engine or a check reads). A name ending in _* stands for any name it begins.
5. Counts and the version. The scenes by kind that README.md and docs/checks.md state equal `scenes.py --list` now;
   the System Card's entries and commands stated anywhere equal the record's jump table (cardmap.py's TABLE_COUNT) and
   its two command tables (as tests/kit/kit.py reads them); the version stated by README.md, docs/contract.md,
   docs/api.md and docs/architecture.svg equals NPCE_VERSION_MAJOR and _MINOR in npce.h.
6. What is no longer true. None of the statements the README once made that are false now (FALSE_NOW, each with why)
   is in README.md.
7. Nothing private. No tracked text file (this one aside, which holds the patterns) holds a home folder's path, this
   machine's user name, a network address or host name, a key file's name, a session id, or any credit of the work to
   an AI or a tool.
8. Pointers from source. A comment or message in a source file that names a document's section (`docs/api.md section
   13`, `api.md 6.4`, `docs/native-engine-plan.md stage 15`) names one that has that numbered heading, and none points
   at a section of the README, whose detail moved to docs/ (a folder's own README.md, named whole, is allowed).

--prove plants a fault for each, in memory, and shows the check fails on it.
"""
import argparse
import glob
import getpass
import importlib.util
import os
import re
import shlex
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TOPS = ("src", "include", "tests", "tools", "cards", "docs", "examples", "cmake", "third_party")
failures = 0


def say(ok, text):
    global failures
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures += 1
    return ok


# ------------------------------------------------------------------------------------------------- the tree

def tracked():
    """the tracked files, and those not yet added that git would track (not ignored)"""
    out = subprocess.run(["git", "-C", ROOT, "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                         capture_output=True, check=True).stdout
    return sorted({p for p in out.decode("utf-8").split("\0") if p and os.path.isfile(os.path.join(ROOT, p))})


def folders(files):
    out = set()
    for f in files:
        d = os.path.dirname(f)
        while d:
            out.add(d)
            d = os.path.dirname(d)
    return out


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def text_files(files):
    """{path: text} of every tracked file that is UTF-8 text"""
    out = {}
    for f in files:
        try:
            with open(os.path.join(ROOT, f), "rb") as fh:
                b = fh.read()
        except OSError:
            continue
        if b"\0" in b:
            continue
        try:
            out[f] = b.decode("utf-8")
        except UnicodeDecodeError:
            pass
    return out


# ------------------------------------------------------------------------------------------- Markdown's parts

FENCE = re.compile(r"^(\s*)(```|~~~)(.*)$")


def blocks(text):
    """[(first line number, info, [lines])] of the fenced code blocks"""
    out, cur, info, start = [], None, "", 0
    for no, line in enumerate(text.split("\n"), 1):
        m = FENCE.match(line)
        if m and cur is None:
            cur, info, start = [], m.group(3).strip(), no + 1
        elif m and cur is not None:
            out.append((start, info, cur))
            cur = None
        elif cur is not None:
            cur.append(line)
    return out


def prose(text):
    """the text with fenced blocks blanked (line numbers kept)"""
    out, inside = [], False
    for line in text.split("\n"):
        if FENCE.match(line):
            inside = not inside
            out.append("")
        else:
            out.append("" if inside else line)
    return "\n".join(out)


def spans(text):
    """[(line number, code)] of the inline code spans outside fenced blocks"""
    out = []
    for no, line in enumerate(prose(text).split("\n"), 1):
        for m in re.finditer(r"(`+)(.+?)\1", line):
            out.append((no, m.group(2).strip()))
    return out


def slug(heading):
    h = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    h = h.replace("`", "").strip().lower()
    h = re.sub(r"[^\w\- ]", "", h)
    return h.replace(" ", "-")


def anchors(text):
    out, seen = set(), {}
    for line in prose(text).split("\n"):
        m = re.match(r"^#{1,6}\s+(.*?)\s*#*\s*$", line)
        if m:
            s = slug(m.group(1))
            n = seen.get(s, 0)
            seen[s] = n + 1
            out.add(s if n == 0 else f"{s}-{n}")
    return out


LINK = re.compile(r"!?\[(?:[^\[\]]|\[[^\]]*\])*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")


# ------------------------------------------------------------------------------------------------- 1. links

def check_links(docs, files, dirs):
    bad = []
    for path, text in sorted(docs.items()):
        if not path.endswith(".md"):
            continue
        body = prose(text)
        body = re.sub(r"(`+).+?\1", "", body)
        for no, line in enumerate(body.split("\n"), 1):
            for m in LINK.finditer(line):
                target = m.group(1)
                if re.match(r"^[a-z][a-z0-9+.-]*:", target):
                    continue
                file, _, anchor = target.partition("#")
                rel = os.path.normpath(os.path.join(os.path.dirname(path), file)) if file else path
                rel = rel.replace(os.sep, "/")
                if rel not in files and rel not in dirs and rel not in docs:
                    bad.append(f"{path}:{no}: {target}: no such file")
                    continue
                if anchor:
                    if rel not in docs or not rel.endswith(".md"):
                        bad.append(f"{path}:{no}: {target}: an anchor into a file that is not a document")
                    elif anchor not in anchors(docs[rel]):
                        bad.append(f"{path}:{no}: {target}: no heading #{anchor} in {rel}")
    return bad


# ------------------------------------------------------------------------------------------------- 2. paths

PATH = re.compile(r"(?<![\w./-])((?:%s)/[\w.@*\[\]/+-]*[\w*/])" % "|".join(TOPS))


def made_not_tracked(p):
    return "/build/" in p or p.startswith("build/") or p.startswith("tools/toolchains")


def path_ok(p, files, dirs):
    p = p.rstrip("/")
    if "*" in p:
        rx = re.compile("^" + re.escape(p).replace(r"\*", "[^/]*") + "(/.*)?$")
        return any(rx.match(f) for f in files)
    if p in files or p in dirs:
        return True
    return any(p + ext in files for ext in (".c", ".py"))


def code_texts(text):
    """[(line number, code)]: the inline spans and every line of the fenced shell blocks (a CMake block is a game's
    own project, its paths the game's)"""
    out = list(spans(text))
    for start, info, lines in blocks(text):
        if info in ("", "bash", "sh", "shell", "console"):
            for i, line in enumerate(lines):
                out.append((start + i, line))
    return out


def check_paths(docs, files, dirs):
    bad = []
    for path, text in sorted(docs.items()):
        if not path.endswith(".md"):
            continue
        lines = text.split("\n")
        here = os.path.dirname(path)
        for no, code in code_texts(text):
            if re.search(r"rondoofblood|nativeshvc", lines[no - 1] + (lines[no - 2] if no > 1 else "")):
                continue        # another repository's path
            for m in PATH.finditer(code):
                p = m.group(1)
                if made_not_tracked(p):
                    continue
                if not path_ok(p, files, dirs) and not (here and path_ok(here + "/" + p, files, dirs)):
                    bad.append(f"{path}:{no}: {p}: no such file or folder")
    return bad


# ----------------------------------------------------------------------------------------------- 3. options

def c_options(rel):
    """the options a C program's source compares argv with"""
    return set(re.findall(r'strcmp\(\s*argv\[\w+\]\s*,\s*"(--[\w-]+)"', read(rel)))


GAME_PROGRAMS = {"game", "glowjar", "driftwood"}
CHECK_PROGRAMS = {"scene_player": "tests/scenes/player.c", "music_check": "tests/music/music_check.c",
                  "feature": "tests/feature/feature.c", "link": "tests/link.c", "songs_play": "tests/modules/songs_play.c",
                  "oracle": "tests/oracle/oracle.c"}


def commands(text):
    """[(line number, [words])]: each command a document gives in code, its continuation lines joined"""
    out = []
    for start, info, lines in blocks(text):
        if info and info not in ("bash", "sh", "shell", "console", ""):
            continue
        cur = None
        for i, line in enumerate(lines):
            if cur is not None and re.match(r"^\s+--", line):
                cur[1].extend(line.split()[:1] + [w for w in line.split()[1:] if w.startswith("--")])
                continue
            words = line.split()
            if not words:
                continue
            cur = (start + i, words)
            out.append(cur)
    for no, code in spans(text):
        if " --" in code and "/" in code.split()[0] + (code.split()[1] if len(code.split()) > 1 else ""):
            out.append((no, code.split()))
    return out


def program_of(words):
    """(the program's name or path, the words after it), past environment settings and an interpreter"""
    i = 0
    while i < len(words) and re.match(r"^[A-Z_][A-Z0-9_]*=", words[i]):
        i += 1
    if i < len(words) and words[i] in ("python3", "python", "sh"):
        i += 1
        while i < len(words) and words[i].startswith("-") and not words[i].startswith("--"):
            i += 1
    if i >= len(words):
        return None, []
    return words[i], words[i + 1:]


def check_options(docs, files):
    engine = c_options("src/engine/loop.c")
    bad = []
    for path, text in sorted(docs.items()):
        if not path.endswith(".md"):
            continue
        for no, words in commands(text):
            prog, rest = program_of(words)
            if not prog:
                continue
            opts = []
            for w in rest:
                for part in w.split("&&")[:1]:
                    m = re.match(r"^(--[a-z][\w-]*)", part)
                    if m:
                        opts.append(m.group(1))
            if "&&" in rest:
                rest = rest[:rest.index("&&")]
                opts = [o for o in opts if o in rest]
            if not opts:
                continue
            base = os.path.basename(prog.rstrip("/"))
            base = re.sub(r"\.exe$", "", base)
            if prog in files:
                src = read(prog)
                missing = [o for o in opts if o not in src]
            elif base in GAME_PROGRAMS or ".app/" in prog:
                missing = [o for o in opts if o not in engine]
            elif base in CHECK_PROGRAMS:
                own = c_options(CHECK_PROGRAMS[base]) | set(re.findall(r'"(--[\w-]+)"', read(CHECK_PROGRAMS[base])))
                missing = [o for o in opts if o not in engine | own]
            else:
                continue
            for o in missing:
                bad.append(f"{path}:{no}: {prog} {o}: an option nothing in its source parses")
    # the README's Running block: exactly the engine's options
    readme = docs.get("README.md", "")
    for start, info, lines in blocks(readme):
        if lines and lines[0].startswith("game "):
            given = set(re.findall(r"(--[a-z][\w-]*)", "\n".join(lines)))
            for o in sorted(given - engine):
                bad.append(f"README.md:{start}: Running gives {o}, which loop.c does not parse")
            for o in sorted(engine - given):
                bad.append(f"README.md:{start}: Running leaves out {o}, which loop.c parses")
            break
    else:
        bad.append("README.md: no Running block (a code block starting `game `)")
    return bad


# -------------------------------------------------------------------------------------------------- 4. names

def strip_c_comments(t):
    t = re.sub(r"/\*.*?\*/", " ", t, flags=re.S)
    return re.sub(r"//[^\n]*", " ", t)


NAME = re.compile(r"\b((?:npce|NPCE)_\w*)(\*?)")


def known_names():
    declared = set()
    for h in glob.glob(os.path.join(ROOT, "include", "npce", "*.h")):
        with open(h, encoding="utf-8") as f:
            declared |= {m.group(1) for m in NAME.finditer(strip_c_comments(f.read()))}
    build = set()
    for rel in ["CMakeLists.txt", "examples/CMakeLists.txt", "tests/CMakeLists.txt"] + \
            [os.path.relpath(p, ROOT) for p in glob.glob(os.path.join(ROOT, "cmake", "*"))]:
        build |= {m.group(1) for m in NAME.finditer(read(rel))}
    for rel in [os.path.relpath(p, ROOT) for p in glob.glob(os.path.join(ROOT, "tools", "*")) if os.path.isfile(p)]:
        t = read(rel)
        build |= {m.group(1) for m in NAME.finditer(t)}     # its variables, and the shader tool's npce_ functions
    for pat in ("src/**/*.c", "src/**/*.m", "tests/**/*.c", "tests/**/*.py", "tests/*.py"):
        for p in glob.glob(os.path.join(ROOT, pat), recursive=True):
            with open(p, encoding="utf-8") as f:
                t = f.read()
            build |= set(re.findall(r'getenv\("((?:NPCE|npce)_\w+)"\)', t))
            build |= set(re.findall(r'environ(?:\.get\(|\[)\s*"(NPCE_\w+)"', t))
    return declared, build


def check_names(docs):
    declared, build = known_names()
    every = declared | build
    bad = []
    for path, text in sorted(docs.items()):
        if not (path.endswith(".md") or path.endswith(".svg")) or path.startswith("cards/super-3.0-j/"):
            continue
        for no, line in enumerate(text.split("\n"), 1):
            for m in NAME.finditer(line):
                name, star = m.group(1), m.group(2)
                if star or name.endswith("_") and line[m.end(1):m.end(1) + 1] == "*":
                    ok = any(n.startswith(name) for n in every)
                elif name.endswith("_"):
                    ok = any(n.startswith(name) for n in every)
                else:
                    ok = name in every
                if not ok:
                    bad.append(f"{path}:{no}: {name}{star}: declared in no header of include/npce, and not a name of "
                               f"the build's")
    return bad


# -------------------------------------------------------------------------------------- 5. counts, the version

def scene_counts():
    out = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "scenes", "scenes.py"), "--list"],
                         capture_output=True, text=True, check=True).stdout
    n = {"COMPARE": 0, "DOCUMENT": 0, "WITNESS": 0}
    for line in out.split("\n"):
        w = line.split()
        if w and w[0] in n:
            n[w[0]] += 1
    n["scenes"] = sum(n.values())
    return n


def card_counts():
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    sys.path.insert(0, os.path.join(ROOT, "cards", "tools"))
    spec = importlib.util.spec_from_file_location("kit_for_docs", os.path.join(ROOT, "tests", "kit", "kit.py"))
    kit = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(kit)
    psg = len(kit.switch_calls(os.path.join(kit.CARD, "src", "psg_bios.c"), "psg_bios_jump"))
    grp = len(kit.switch_calls(os.path.join(kit.CARD, "src", "graphics.c"), "grp_function"))
    jump = kit.cardmap.TABLE_COUNT
    return {"jump": jump, "psg": psg, "grp": grp, "all": jump + psg + grp}


def version():
    h = read("include/npce/npce.h")
    major = re.search(r"#define NPCE_VERSION_MAJOR (\d+)", h).group(1)
    minor = re.search(r"#define NPCE_VERSION_MINOR (\d+)", h).group(1)
    return f"{major}.{minor}"


def num(s):
    return int(s.replace(",", ""))


def check_counts(docs, scenes, card, ver):
    bad = []
    for path in ("README.md", "docs/checks.md"):
        text = docs.get(path, "")
        for no, line in enumerate(text.split("\n"), 1):
            for m in re.finditer(r"\b(\d[\d,]*) (scenes|COMPARE|DOCUMENT|WITNESS)\b", line):
                # a scene suite's own running record (`all 56 COMPARE held`) is a count of COMPARE scenes as well
                if num(m.group(1)) != scenes[m.group(2)]:
                    bad.append(f"{path}:{no}: {m.group(0)}: scenes.py --list gives {scenes[m.group(2)]} {m.group(2)}")
    rules = [
        (r"\b(\d+) entries and commands\b", "all"),
        (r"\b(\d+) of (?:the card's|its) entries\b", "all"),
        (r"\bjump table's (\d+) entries\b", "jump"),
        (r"\b(\d+) jump table entries\b", "jump"),
        (r"`psg_bios`'s (\d+)\b", "psg"),
        (r"\b(\d+) `psg_bios`", "psg"),
        (r"`grp_bios`'s (\d+)\b", "grp"),
        (r"\b(\d+) `grp_bios`", "grp"),
    ]
    for path, text in sorted(docs.items()):
        if not path.endswith(".md") or path == "docs/native-engine-plan.md":
            continue
        for no, line in enumerate(text.split("\n"), 1):
            for rx, key in rules:
                for m in re.finditer(rx, line):
                    if int(m.group(1)) != card[key]:
                        bad.append(f"{path}:{no}: {m.group(0)}: the record gives {card[key]}")
    for path, rx in (("README.md", r"\bAPI (\d+\.\d+)"), ("docs/contract.md", r"this one is (\d+\.\d+)"),
                     ("docs/api.md", r"^# NativePCE's API, version (\d+\.\d+)"),
                     ("docs/architecture.svg", r"version (\d+\.\d+)")):
        found = re.findall(rx, docs.get(path, ""), re.M)
        if not found:
            bad.append(f"{path}: states no version")
        for v in found:
            if v != ver:
                bad.append(f"{path}: version {v}, where npce.h is {ver}")
    return bad


# ------------------------------------------------------------------------------------- 6. what is no longer true

FALSE_NOW = [
    ("What it will provide", "everything listed under it is built"),
    ("The engine is partly built", "every stage of the engine is built; only the other cards' records and stage 16 are not"),
    ("What is here is stages 0 to 10, 12, 15 and 17", "a stage list, and stage 14's documents are here too"),
    ("for review:", "the hardware's rules and the API are built on and in use, not only for review"),
    ("Sample voices, ADPCM and the music player (stage 7)", "a stage's record belongs in the plan"),
    ("Section 4 is not built, nor `npce_overlay_set`", "the drawing pipeline is built"),
    ("`sample_bytes` counts every sample loaded", "since API 1.2 it counts ADPCM samples alone"),
    ("Not run: Direct3D 12", "Direct3D 12 has been built and run"),
    ("Windows, Linux, iOS and Android (their input and file code is copied and unbuilt", "every host is built"),
    ("defined nowhere", "everything the header declares is defined"),
]


def check_false_now(docs):
    readme = docs.get("README.md", "")
    return [f"README.md: says \"{s}\", false now: {why}" for s, why in FALSE_NOW if s in readme]


# --------------------------------------------------------------------------------------------- 7. nothing private

def private_patterns():
    home = os.path.expanduser("~")
    user = getpass.getuser()
    pats = [
        (r"/Users/[A-Za-z][\w.-]*", "a macOS home folder"),
        (r"/home/[a-z][\w.-]*", "a Linux home folder"),
        (r"[A-Za-z]:\\\\?Users\\\\?", "a Windows home folder"),
        (r"\bid_(?:rsa|ed25519|ecdsa|dsa)\b|\.pem\b|\.ppk\b|\.ssh/id_|\bauthorized_keys\b", "a key file"),
        (r"(?<![\w.])(?<!version=\")(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?!\w|\.\d)",
         "a network address"),
        (r"\b[\w-]+\.(?:local|lan|internal|localdomain)\b", "a host name"),
        (r"\blocal_[0-9a-f]{8}-[0-9a-f]{4}", "a session id"),
        (r"(?i)co-authored-by", "an attribution line"),
        (r"(?i)generated (?:with|by) (?:\[?claude|an? ai|chatgpt|copilot)", "an attribution line"),
        (r"\bClaude\b|\bAnthropic\b|\bChatGPT\b|\bOpenAI\b|\bCopilot\b|\bGPT-?\d|\bLLM\b", "a credit to an AI"),
        (r"(?i)\bAI[- ](?:assisted|generated|written)\b|written by (?:an )?AI\b|with help from (?:an )?AI\b",
         "a credit to an AI"),
    ]
    if user and len(user) > 2:
        pats.append((r"\b" + re.escape(user) + r"\b", "this machine's user name"))
    if home and home != "/":
        pats.append((re.escape(home), "this machine's home folder"))
    return [(re.compile(p), why) for p, why in pats]


def check_private(texts):
    pats = private_patterns()
    bad = []
    for path, text in sorted(texts.items()):
        if path == "tests/docs/docs.py":
            continue            # this file holds the patterns themselves
        for no, line in enumerate(text.split("\n"), 1):
            for rx, why in pats:
                m = rx.search(line)
                if m:
                    bad.append(f"{path}:{no}: {why}: {m.group(0)}")
    return bad


# ------------------------------------------------------------------------------------- 8. pointers from source

SOURCE_EXT = (".c", ".h", ".m", ".py", ".glsl", ".frag", ".vert", ".sh", ".cmake", ".s", ".inc")
DOC_NAMES = ("api", "system-card", "conversion-guide", "hardware-rules", "checks", "nativepce", "cards",
             "native-engine-plan", "pce-decomp-learnings", "contract")
DOC_REF = re.compile(r"\b(?:docs/)?(%s)\.md(?:,|'s)? (?:(section|stage) )?(\d+(?:\.\d+)?)(?![\d.]*\d)" % "|".join(DOC_NAMES))
README_REF = re.compile(r"\bREADME(?:\.md)?(?:'s\b|, |: | \(|\))")


def is_source(path):
    return path.endswith(SOURCE_EXT) or path.startswith("tools/") or os.path.basename(path) == "CMakeLists.txt"


def numbered(text, number, stage):
    """the document has a heading numbered `number` (`## 8.`, `### 8.1`), or, for the plan's stages, `**15.`"""
    if stage:
        return re.search(r"^\*\*%s\. " % re.escape(number), text, re.M) is not None
    return re.search(r"^#{1,6} %s[. ]" % re.escape(number), text, re.M) is not None


def check_pointers(texts):
    bad = []
    for path, text in sorted(texts.items()):
        if not is_source(path) or path == "tests/docs/docs.py" or path.startswith("third_party/"):
            continue
        for no, line in enumerate(text.split("\n"), 1):
            for m in DOC_REF.finditer(line):
                name, kind, number = m.groups()
                doc = texts.get(f"docs/{name}.md")
                if doc is None:
                    bad.append(f"{path}:{no}: {m.group(0)}: no such document")
                elif not numbered(doc, number, kind == "stage" or (name == "native-engine-plan" and kind != "section")):
                    bad.append(f"{path}:{no}: {m.group(0)}: docs/{name}.md has no {kind or 'section'} {number}")
            for m in README_REF.finditer(line):
                # a folder's own README.md that lists what the file shows is a document that exists; a README
                # section named from source is not: what the README held moved to docs/ (stage 14)
                own = os.path.join(os.path.dirname(path), "README.md")
                if m.group(0).startswith("README.md ") or (m.group(0) == "README.md)" and own in texts):
                    continue
                if "README.md lists" in line and own in texts:
                    continue
                if line[m.end():].startswith('"<!--'):
                    continue            # a tool's own variable for the README it writes a block into
                bad.append(f"{path}:{no}: points at the README (\"{line.strip()[:80]}\"): name the document and "
                           f"section that holds it")
    return bad


# ------------------------------------------------------------------------------------------------------- run

def run_all(texts, files, dirs, scenes, card, ver, quiet=False):
    docs = {p: t for p, t in texts.items() if p.endswith(".md") or p.endswith(".svg")}
    results = {
        "links": check_links(docs, files, dirs),
        "paths": check_paths(docs, files, dirs),
        "options": check_options(docs, files),
        "names": check_names(docs),
        "counts": check_counts(docs, scenes, card, ver),
        "false-now": check_false_now(docs),
        "private": check_private(texts),
        "pointers": check_pointers(texts),
    }
    if not quiet:
        for k, bad in results.items():
            for b in bad[:40]:
                print("     " + b)
            if len(bad) > 40:
                print(f"     ... and {len(bad) - 40} more")
            say(not bad, f"{k}: {len(bad)} problem(s)")
    return results


def plant(texts, path, old, new):
    t = dict(texts)
    if old is None:
        t[path] = t[path] + new
    else:
        assert old in t[path], f"plant: {old!r} not in {path}"
        t[path] = t[path].replace(old, new, 1)
    return t


def prove(texts, files, dirs, scenes, card, ver):
    home = os.path.expanduser("~")
    ip = ".".join(["192", "168", "1", "25"])
    plants = [
        ("links", "a link to no file", "README.md", None, "\nSee [the guide](docs/no-such-guide.md).\n"),
        ("links", "an anchor to no heading", "README.md", None, "\nSee [the cards](docs/system-card.md#9-no-such-section).\n"),
        ("paths", "a path that does not exist", "README.md", None, "\nRun `tools/npce-no-such-tool`.\n"),
        ("options", "a game option nothing parses", "README.md", "--inspect FILE", "--inspect FILE\n     --turbo"),
        ("options", "a script option nothing parses", "docs/checks.md", "python3 tests/kit/kit.py --prove",
         "python3 tests/kit/kit.py --prove --fast"),
        ("names", "an undeclared npce_ name", "README.md", None, "\nCall `npce_no_such_call()`.\n"),
        ("counts", "a wrong count of scenes", "README.md", f"{scenes['COMPARE']} COMPARE", f"{scenes['COMPARE'] + 1} COMPARE"),
        ("counts", "a wrong count of the card's entries", "README.md", f"{card['all']} entries and commands",
         f"{card['all'] - 1} entries and commands"),
        ("counts", "a wrong version", "docs/contract.md", f"this one is {ver}", "this one is 9.9"),
        ("false-now", "an old false statement", "README.md", None, "\n## What it will provide\n"),
        ("private", "a home folder's path", "docs/nativepce.md", None, "\nBuilt in " + home + "/src.\n"),
        ("private", "a network address", "docs/checks.md", None, "\nThe Windows machine is at " + ip + ".\n"),
        ("private", "an attribution line", "docs/cards.md", None, "\nCo-Authored-By: someone\n"),
        ("pointers", "a source comment naming a section a document lacks", "src/engine/sound.c", None,
         "/* see docs/system-card.md section 9.4 */\n"),
        ("pointers", "a source comment pointing at a README section", "include/npce/songs.h", None,
         "/* the differences: README, the PSG song player */\n"),
    ]
    for check, what, path, old, new in plants:
        r = run_all(plant(texts, path, old, new), files, dirs, scenes, card, ver, quiet=True)
        say(bool(r[check]), f"--prove: {what} fails {check} ({len(r[check])})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--prove", action="store_true")
    a = ap.parse_args()
    files = tracked()
    dirs = folders(files)
    texts = text_files(files)
    scenes = scene_counts()
    card = card_counts()
    ver = version()
    print(f"note: scenes.py --list: {scenes['scenes']} scenes, {scenes['COMPARE']} COMPARE, {scenes['DOCUMENT']} "
          f"DOCUMENT, {scenes['WITNESS']} WITNESS; the record: {card['jump']} jump table entries, {card['psg']} "
          f"psg_bios and {card['grp']} grp_bios commands ({card['all']}); npce.h {ver}")
    run_all(texts, files, dirs, scenes, card, ver)
    if a.prove:
        prove(texts, files, dirs, scenes, card, ver)
    print("all met" if not failures else f"{failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
