"""npcekit.py: the integration kit's one source, read from the two guides themselves.

docs/system-card.md holds a table for every entry of the System Card (jump, psg, grp) and docs/conversion-guide.md one
for the hardware (hardware), each after an HTML comment `<!-- table:NAME -->`. tools/npce-find-hardware prints their rows,
and tests/kit/kit.py holds them to the card's record and to the engine's headers, so the tool and the guides cannot
disagree. Each guide's compiled examples are the C blocks whose first line is `/* after: NAME */`.
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SYSTEM_CARD = os.path.join(ROOT, "docs", "system-card.md")
CONVERSION = os.path.join(ROOT, "docs", "conversion-guide.md")
HEADERS = [os.path.join(ROOT, "include", "npce", n) for n in ("npce.h", "songs.h", "font.h", "canvas.h")]

TICKED = re.compile(r"`([^`]+)`")
NPCE_NAME = re.compile(r"\b(npce_\w+|NPCE_\w+)\b")


def tables(path):
    """{table name: [(line number, [cells], the row as written)]}: the rows after each `<!-- table:NAME -->`"""
    out, name, seen_rule = {}, None, False
    with open(path, encoding="utf-8") as f:
        for no, line in enumerate(f, 1):
            m = re.match(r"\s*<!-- table:(\w+) -->", line)
            if m:
                name, seen_rule = m.group(1), False
                out[name] = []
                continue
            if name is None:
                continue
            s = line.rstrip("\n")
            if not s.startswith("|"):
                if seen_rule or s.strip():
                    if seen_rule:
                        name = None
                continue
            cells = [c.strip() for c in s.strip().strip("|").split("|")]
            if all(set(c) <= set("-: ") for c in cells):
                seen_rule = True
                continue
            if not seen_rule:
                continue                    # the header row
            out[name].append((no, cells, s))
    return out


def card_rows(path=SYSTEM_CARD):
    """every entry's row: dict(table, key (an address $E009 or a command number), names (the backticked names of its
    second cell), replaced (its fifth cell), cells, line, row)"""
    rows = []
    for table, items in tables(path).items():
        if table not in ("jump", "psg", "grp"):
            continue
        for no, cells, raw in items:
            rows.append(dict(table=table, key=cells[0], names=TICKED.findall(cells[1]), replaced=cells[4] if len(cells) > 4 else "",
                             cells=cells, line=no, row=raw))
    return rows


def hardware_rows(path=CONVERSION):
    """{name: dict(pce, engine, line, row)} of the conversion guide's hardware table"""
    out = {}
    for no, cells, raw in tables(path).get("hardware", []):
        names = TICKED.findall(cells[0])
        if names:
            out[names[0]] = dict(pce=cells[1], engine=cells[2] if len(cells) > 2 else "", line=no, row=raw)
    return out


def afters(path):
    """[(name, code, line)]: each ```c block whose first line is /* after: NAME */"""
    out = []
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    i = 0
    while i < len(lines):
        if lines[i].strip() == "```c" and i + 1 < len(lines):
            m = re.match(r"/\* after: (.+?) \*/\s*$", lines[i + 1].strip())
            j = i + 1
            while j < len(lines) and lines[j].strip() != "```":
                j += 1
            if m:
                out.append((m.group(1), "\n".join(lines[i + 1:j]) + "\n", i + 2))
            i = j + 1
            continue
        i += 1
    return out


def declared(headers=HEADERS):
    """every npce_ and NPCE_ name the headers declare: in their code, comments taken out"""
    names = set()
    for h in headers:
        with open(h, encoding="utf-8") as f:
            t = f.read()
        t = re.sub(r"/\*.*?\*/", " ", t, flags=re.S)
        t = re.sub(r"//[^\n]*", " ", t)
        names.update(NPCE_NAME.findall(t))
    return names
