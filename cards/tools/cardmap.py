#!/usr/bin/env python3
"""cardmap.py -- the static code map of the System Card: which bytes of its ROM are code.

Nothing is run. The map is worked out from the card's image alone (262,144 B, no header: 32 banks of
8 KB, bank 0 at $E000):

  Roots. The 81 JMPs of the jump table at $E000 and the five vectors at $FFF6-$FFFF (IRQ2 and BRK,
  IRQ1, timer, NMI, reset). An entry from the table or a vector is entered with MPR7 = bank 0 (the
  CPU reads the vector, and the table's JMP runs, through it), MPR0 = $FF and MPR1 = $F8: the card
  reaches the I/O ports at $0000-$1FFF and its zero page, stack and RAM at $2000-$3FFF with no TAM
  of its own before. The reset is entered with MPR7 alone known.

  Code. From the roots every branch, BSR, JSR and JMP is followed, and JMP (abs) and JMP (abs,X)
  through tables in the ROM. The follower keeps what is known of A, X, Y, the carry, a small stack,
  the values stored at fixed RAM addresses and every MPR, so a jump into a window goes to the bank
  the code mapped there (`LDA #k : TAM`, `LDA $FFF5 : TAM`), and a JSR continues with the MPRs the
  callee leaves. A load from a fixed address in the ROM is the ROM's byte. A RAM address every store
  of the card's gives the same value holds it (a first pass finds them): the program is assumed not
  to write the card's own RAM.

  RAM stubs. A JSR into work RAM runs bytes the card wrote there: what the follower knows of them
  (stored from known values, or copied from the ROM by a block move) is decoded and its effect taken;
  an MPR mask it does not know leaves MPR2-6 unknown. Stubs are reported apart from the ROM's code.

    python3 cards/tools/cardmap.py              the map: code per bank, roots, what could not be placed
    python3 cards/tools/cardmap.py --check      the map against every filed @card routine
    python3 cards/tools/cardmap.py --progress   M1 and M2 by bank: cards/super-3.0-j/docs/progress.svg,
                                                  cards/super-3.0-j/docs/progress-map.svg and the README

M1 is the share of the card's code, every copy counted once, in routines whose C is finished: it runs
no original card code (a call_orig or call_original_at, directly or through a helper of its file,
whose target is code of the card; a jump into the program's code, a constant in work RAM or a vector
read from RAM at run time, is the card's interface by design). M2 is the share in routines that also
have their assembly filed, written in names (no operand a raw `$xxxx` address, and none a symbol
named by its own address, such as CardZpE6), and whose C file compiles.
"""
import argparse
import array
import collections
import csv
import glob
import html
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))   # the repository: references/, tools/toolchains/
CARD = os.path.join(os.path.dirname(HERE), "super-3.0-j")   # cards/super-3.0-j/
sys.path.insert(0, HERE)
import huc  # noqa: E402

IMAGE_NAME = "[BIOS] Super CD-ROM System (Japan) (En) (v3.0).pce"
BANK = 0x2000
ROM_BANKS = 32
TABLE, TABLE_COUNT = 0xE000, 81
VECTORS = ((0xFFF6, "IRQ2/BRK"), (0xFFF8, "IRQ1"), (0xFFFA, "timer"), (0xFFFC, "NMI"), (0xFFFE, "reset"))
IO, WORK = 0xFF, 0xF8
ENTRY = (IO, WORK, None, None, None, None, None, 0x00)
RESET = (None,) * 7 + (0x00,)
STACK_MAX = 8
RET = (("ret", 1), ("ret", 0))  # a routine's stack on entry: the return address JSR pushed, high byte first
RAM_MAX = 16
ALL = "all"                     # a write set: every address (an indirect store)
ENTRY_LOOK = 64                 # instructions a table entry must decode through to a return, cleanly
TABLE_MAX = 128
STUB_MAX = 16                   # bytes of a RAM stub read before its RTS


def hx(v, n=4):
    return "-" if v is None else f"{v:0{n}X}"


def where(off):
    return f"{off // BANK:02X}:{off % BANK:04X}"


# ---------------------------------------------------------------------------------------------- the ROM

class Rom:
    def __init__(self, path):
        buf = open(path, "rb").read()
        self.header = len(buf) % BANK
        if self.header not in (0, 0x200):
            raise SystemExit(f"cardmap: {path}: {len(buf)} B is not whole banks, with or without a 512 B header")
        self.buf = buf[self.header:]
        if len(self.buf) != ROM_BANKS * BANK:
            raise SystemExit(f"cardmap: {path}: {len(self.buf)} B of ROM, not {ROM_BANKS} banks")
        self._dec = {}

    def decode(self, d, pc):
        k = (d, pc)
        v = self._dec.get(k)
        if v is None:
            v = self._dec[k] = huc.decode(self.buf, d, pc)
        return v


# ---------------------------------------------------------------------------------------------- the state

class St:
    """What is known at an instruction: MPRs, A, X, Y, carry, a stack of pushed values, and the values
    stored at fixed RAM addresses (ram: (address, value) pairs, most recent last), and which of those a block
    move copied from the ROM (cp: (address, ROM offset) pairs). None: unknown. A register may hold ("lt", n):
    not known, but below n, or ("ge", n): n or more. lt: (register, n) when the carry says whether that
    register is below n (CMP #n)."""

    __slots__ = ("mpr", "a", "x", "y", "c", "stk", "ram", "cp", "lt")

    def __init__(self, mpr, a=None, x=None, y=None, c=None, stk=(), ram=(), cp=(), lt=None):
        self.mpr, self.a, self.x, self.y, self.c, self.stk, self.ram, self.cp = tuple(mpr), a, x, y, c, stk, ram, cp
        self.lt = lt

    def key(self):
        return (self.mpr, self.a, self.x, self.y, self.c, self.stk, tuple(sorted(self.ram, key=lambda kv: kv[0])),
                tuple(sorted(self.cp)), self.lt)

    def copy(self, **kw):
        s = St(self.mpr, self.a, self.x, self.y, self.c, self.stk, self.ram, self.cp, self.lt)
        for k, v in kw.items():
            setattr(s, k, v)
        return s

    def join(self, o):
        j = lambda p, q: p if p == q else None
        stk = self.stk if self.stk == o.stk else None
        both = set(o.ram)
        ram = tuple(kv for kv in self.ram if kv in both)
        cps = set(o.cp)
        return St(tuple(j(p, q) for p, q in zip(self.mpr, o.mpr)), j(self.a, o.a), j(self.x, o.x), j(self.y, o.y),
                  j(self.c, o.c), stk, ram, tuple(kv for kv in self.cp if kv in cps), j(self.lt, o.lt))

    def read(self, addr):
        for k, v in self.ram:
            if k == addr:
                return v
        return None

    def write(self, addr, v, src=None):
        """Most recent last; past RAM_MAX the oldest is forgotten. src: the ROM offset a block move copied it from."""
        r = [(k, w) for k, w in self.ram if k != addr]
        if v is not None:
            r.append((addr, v))
        self.ram = tuple(r[-RAM_MAX:])
        keep = {k for k, _ in self.ram}
        self.cp = tuple((k, o) for k, o in self.cp if k != addr and k in keep) + (
            ((addr, src),) if src is not None and addr in keep else ())

    def kill(self, writes):
        if writes is ALL:
            self.ram, self.cp = (), ()
        elif writes:
            self.ram = tuple((k, v) for k, v in self.ram if k not in writes)
            self.cp = tuple((k, o) for k, o in self.cp if k not in writes)


def add8(a, b, c):
    if a is None or b is None or c is None:
        return None, None
    s = a + b + c
    return s & 0xFF, s >> 8


def sub8(a, b, c):
    if a is None or b is None or c is None:
        return None, None
    s = a - b - (1 - c)
    return s & 0xFF, 0 if s < 0 else 1


def joinm(p, q):
    return q if p is None else tuple(a if a == b else None for a, b in zip(p, q))


# ------------------------------------------------------------------------------------------- the follower

class Map:
    """The code found in the card's ROM, from its roots."""

    def __init__(self, rom):
        self.rom = rom
        self.gstores = collections.defaultdict(set)   # fixed RAM address -> the values stored there (None: unknown)
        self.gconst = {}                              # fixed RAM address -> its one value, from a first pass
        self.reads = collections.defaultdict(set)    # ROM offset -> {(ROM offset of an instruction, how)}: what refers to it
        self.gwords = collections.defaultdict(set)    # RAM address -> {(word, MPRs)}: a known word the card stored there
        self.starts = {}            # ROM offset of an instruction start -> set of run addresses
        self.entries = {}           # (ROM offset, run address) -> how it was first entered
        self.bad = []               # (entry, place, why) where following met what code cannot be
        self.unplaced = collections.Counter()   # why a target could not be placed
        self.unplaced_at = collections.defaultdict(set)   # why -> {(ROM offset of the instruction, run, target)}
        self.fns = {}               # (ROM offset, run, entry MPRs) -> exit
        self.entry = {}             # the same key -> the state it was followed from: every caller's, joined
        self.seeds = {}             # the same key -> the state an earlier round followed it from
        self.bodies = {}            # entry key -> {(instruction start, run): length}
        self.graph = collections.defaultdict(set)   # entry key -> the entry keys it calls or tail-jumps to
        self.rootkeys = set()
        self.roots = []             # (name, run, entry key)
        self.badkeys = set()
        self.caller = None
        self.curkey = None
        self.consumed = set()       # entry keys that pull their caller's return address
        self.returns = set()        # entry keys with a return to their caller (the return address on the stack)
        self.inline = set()         # entry keys that jump through a table of words right after their call
        self.busy = set()
        self.stubs = collections.defaultdict(set)   # RAM run address -> {(ROM offset of the call, what is known of it)}
        self.vectors = collections.defaultdict(set)  # RAM pointer jumped through, value not known -> {ROM offset of the jump}
        self.indexed = set()        # bases of the loads LDA abs,X and abs,Y the code makes: the columns of its tables
        self.jumped = collections.defaultdict(set)   # ROM offset of a JMP (ind) or (abs,X) -> the targets placed for it

    # where a byte is

    def place(self, pc, mpr):
        """The ROM offset of the byte at pc under these MPRs, or None, with why."""
        pb = mpr[pc >> 13]
        if pb is None:
            return None, "window unmapped"
        if pb < ROM_BANKS:
            return pb * BANK + (pc & (BANK - 1)), None
        if pb == WORK:
            return None, "work RAM"
        if pb == IO:
            return None, "I/O"
        return None, f"bank {pb:02X}, not the card's ROM"

    def word(self, addr, mpr):
        lo, _ = self.place(addr, mpr)
        hi, _ = self.place((addr + 1) & 0xFFFF, mpr)
        if lo is None or hi is None:
            return None
        return self.rom.buf[lo] | self.rom.buf[hi] << 8

    def miss(self, why, d, pc, target):
        self.unplaced[why] += 1
        self.unplaced_at[why].add((d, pc, target))

    # following

    def root(self, run, mpr, name):
        d, why = self.place(run, mpr)
        if d is None:
            self.miss(why, None, None, run)
            return
        key = (d, run, tuple(mpr))
        self.roots.append((name, run, key))
        self.caller = None
        self.call(d, run, St(mpr), name)

    def call(self, d, pc, st, how):
        """Follow a routine entered at ROM offset d, run address pc, with state st: (exit MPRs, writes, exit RAM)."""
        key = (d, pc, st.mpr)
        self.entries.setdefault((d, pc), how)
        if self.caller is None:
            self.rootkeys.add(key)
        else:
            self.graph[self.caller].add(key)
        seed = self.seeds.get(key)
        if seed is not None:
            st = seed.join(st)
        old = self.entry.get(key)
        if old is not None:
            j = old.join(st)
            if j.key() == old.key() and key in self.fns:
                return self.fns[key]            # followed already from a state that holds this one
            st = j
        self.entry[key] = st
        if key in self.busy:
            return None, ALL, ()
        self.busy.add(key)
        outer, self.caller = self.caller, key
        ex = self.body(d, pc, st)
        self.caller = outer
        self.busy.discard(key)
        self.fns[key] = ex
        return ex

    def body(self, d0, pc0, st0):
        rom, buf = self.rom, self.rom.buf
        seen = {}
        work = [(d0, pc0, st0)]
        exits = None
        exram = None                # the fixed-address values every return leaves
        writes = set()
        key0 = (d0, pc0, st0.mpr)
        mine = self.bodies.setdefault(key0, {})
        while work:
            d, pc, st = work.pop()
            k = (d, pc, st.mpr)             # paths that mapped different banks are followed apart
            old = seen.get(k)
            if old is not None:
                j = old.join(st)
                if j.key() == old.key():
                    continue
                st = j
            seen[k] = st
            w0 = pc >> 13
            if st.mpr[w0] is None:                  # the instruction is read from d's bank: its window maps it
                st = st.copy(mpr=st.mpr[:w0] + (d // BANK,) + st.mpr[w0 + 1:])
            if d + 7 > len(buf):
                self.badkeys.add(key0); self.bad.append((key0, d, "runs off the ROM"))
                continue
            n, name, mode, ops, target = rom.decode(d, pc)
            if name is None:
                self.badkeys.add(key0); self.bad.append((key0, d, "undefined opcode"))
                continue
            if name == "brk":
                self.badkeys.add(key0); self.bad.append((key0, d, "BRK"))
                continue
            if (pc & (BANK - 1)) + n > BANK:
                # the bytes past the window's end are the next window's: fine when they are the next ROM bytes
                kk = BANK - (pc & (BANK - 1))
                nd, _ = self.place((pc + kk) & 0xFFFF, st.mpr)
                if nd != d + kk:
                    self.badkeys.add(key0); self.bad.append((key0, d, "instruction crosses a window"))
                    continue
            pn = (pc + n) & 0xFFFF
            self.starts.setdefault(d, set()).add(pc)
            mine[(d, pc)] = n
            self.curkey = key0
            if mode in ("abs", "abx", "aby", "ind", "iax", "blk", "tab", "tax"):
                for o in ((ops[0],) if mode != "blk" else ops[:2]) if mode not in ("tab", "tax") else (ops[1],):
                    ro, _ = self.place(o, st.mpr)
                    if ro is not None:
                        self.reads[ro].add((d, f"{name} {mode}"))
            s = self.effect(name, mode, ops, st)
            if pn >> 13 == w0 and s.mpr[w0] in (None, d // BANK):
                nxt_d = d + n
            else:                                   # into the next window, or this window mapped to another bank
                nxt_d, _ = self.place(pn, s.mpr)
            if self.stored is not None and writes is not ALL:
                writes |= self.stored
            fall = name not in huc.ENDS
            if name == "rts":
                pushed = self.rts_targets(st, pc)
                if pushed:                          # an address pushed and returned to: a jump, not a return
                    self.curkey = key0
                    for t, how in pushed:
                        td, why = self.place(t, s.mpr)
                        if td is None:
                            self.miss(why, d, pc, t)
                        else:
                            self.call(td, t, St(s.mpr), how)
                    continue
            if name == "rts" and st.stk == () and key0 in self.consumed:
                continue                            # its caller's return address pulled: it returns past its caller
            if name in ("rts", "rti"):
                self.returns.add(key0)
                exits = joinm(exits, s.mpr)
                exram = set(s.ram) if exram is None else exram & set(s.ram)
                continue
            if (mode == "rel" or mode == "zrel") and name != "bsr":
                taken = self.branch(name, st)
                # the carry clear: the compared register below n; set: n or more
                ts = self.below(s) if name == "bcc" else self.atleast(s) if name == "bcs" else s
                if name == "bcs":
                    s = self.below(s)
                elif name == "bcc":
                    s = self.atleast(s)
                if taken is not False:
                    td, why = (d + target - pc, None) if self.same(target, w0, ts, d) else self.place(target, ts.mpr)
                    if td is None:
                        self.miss(why, d, pc, target)
                    else:
                        work.append((td, target, ts))
                if taken is True:
                    fall = False
            if name == "jmp" and mode == "abs":
                if self.same(target, w0, s, d):
                    work.append((d + target - pc, target, s))
                else:                               # a tail jump into another window: a routine of its own
                    td, why = self.place(target, s.mpr)
                    if td is None and why == "work RAM":
                        s2, w = self.stub(target, s, d)
                        writes = ALL if (w is ALL or writes is ALL) else writes | w
                        exits = joinm(exits, s2.mpr)
                    elif td is None:
                        self.miss(why, d, pc, target)
                    else:
                        ex, w, er = self.call(td, target, s.copy(), "jmp")
                        if ex is not None:
                            exits = joinm(exits, ex)
                            exram = set(er) if exram is None else exram & set(er)
                        if writes is not ALL:
                            writes = ALL if w is ALL else writes | w
            if name == "jsr" or name == "bsr":
                td, why = self.place(target, s.mpr)
                if td is None and why == "work RAM":
                    s, w = self.stub(target, s, d)
                    writes = ALL if (w is ALL or writes is ALL) else writes | w
                elif td is None:
                    self.miss(why, d, pc, target)
                    s = s.copy(a=None, x=None, y=None, c=None, ram=())
                    writes = ALL
                else:
                    ex, w, er = self.call(td, target, s.copy(stk=RET), "jsr")
                    ck = (td, target, s.mpr)
                    if ck in self.consumed and ck not in self.returns:
                        fall = False            # the callee pulls its return address: it does not come back
                    if ck in self.inline:
                        for t in self.words((pc + 3) & 0xFFFF, 0, None, s.mpr):
                            td2, _ = self.place(t, s.mpr)
                            self.call(td2, t, St(s.mpr), "inline table")
                    ex = ex if ex is not None else s.mpr
                    s = s.copy(mpr=ex, a=None, x=None, y=None, c=None, lt=None)
                    s.kill(w)
                    for k_, v_ in sorted(er or (), key=lambda kv: kv[0]):
                        if w is ALL or k_ in w:
                            s.write(k_, v_)         # what the callee leaves at an address it writes
                    if writes is not ALL:
                        writes = ALL if w is ALL else writes | w
            if name == "jmp" and mode in ("ind", "iax"):
                self.curkey = key0
                for t in self.table(ops[0], mode, s, d, pc):
                    td, why = self.place(t, s.mpr)
                    if td is None:
                        self.miss(why, d, pc, t)
                    else:
                        self.jumped[d].add(t)
                        self.call(td, t, s.copy(a=None, x=None, y=None, c=None), "table")
            if fall:
                if nxt_d is None:
                    self.badkeys.add(key0); self.bad.append((key0, d, "falls into a window that is not the card's ROM"))
                else:
                    work.append((nxt_d, pn, s))
        if exram is not None and writes is not ALL:
            exram = {kv for kv in exram if kv[0] in writes}
        return exits, writes, tuple(exram or ())

    @staticmethod
    def below(s):
        """On the path where the carry is clear after CMP #n (or CPX, CPY) of a register not known: it is below n."""
        if s.lt is None or s.c is not None:
            return s
        reg, n = s.lt
        return s.copy(**{reg: ("lt", n)}) if getattr(s, reg) is None else s

    @staticmethod
    def atleast(s):
        """On the path where the carry is set after CMP #n (or CPX, CPY) of a register not known: it is n or more."""
        if s.lt is None or s.c is not None:
            return s
        reg, n = s.lt
        return s.copy(**{reg: ("ge", n)}) if getattr(s, reg) is None else s

    @staticmethod
    def same(target, w0, s, d):
        """A target in the window the code runs in, still mapped to the code's bank."""
        return target >> 13 == w0 and s.mpr[w0] in (None, d // BANK)

    def stub(self, t, st, at):
        """A JSR or JMP into work RAM: the bytes the card left there, as far as they are known, decoded and run to
        their RTS. (state after, writes)."""
        s = st.copy()
        known = [st.read((t + k) & 0xFFFF) for k in range(STUB_MAX)]
        known = [v if isinstance(v, int) else None for v in known]
        text, writes, i = [], set(), 0
        while i < STUB_MAX:
            op = known[i]
            if op is None:
                text.append("?")
                s = s.copy(a=None, x=None, y=None, c=None, mpr=s.mpr[:2] + (None,) * 5 + s.mpr[7:], ram=())
                writes = ALL
                break
            n = huc.length(op)
            name, mode = huc.OPS.get(op, (None, None))
            if name is None or i + n > STUB_MAX:
                text.append(f".db ${op:02X}")
                break
            if None in known[i + 1:i + n]:
                text.append(f"{name} ?")
                if name == "tam":
                    s = s.copy(mpr=s.mpr[:2] + (None,) * 5 + s.mpr[7:])
                elif name == "tma":
                    s = s.copy(a=None)
                else:
                    s = s.copy(a=None, x=None, y=None, c=None, ram=())
                    writes = ALL
                i += n
                continue
            _, name, mode, ops, _ = huc.decode(bytes(known[i:i + n]) + b"\0" * 8, 0, (t + i) & 0xFFFF)
            text.append(huc.text(name, mode, ops))
            if name == "rts":
                break
            s = self.effect(name, mode, ops, s)
            if self.stored is not None and writes is not ALL:
                writes |= self.stored
            if name in huc.ENDS or mode in ("rel", "zrel") or name in ("jsr", "bsr"):
                s = s.copy(a=None, x=None, y=None, c=None, mpr=s.mpr[:2] + (None,) * 5 + s.mpr[7:], ram=())
                writes = ALL
                break
            i += n
        cp = dict(st.cp)
        src = tuple(sorted({cp[(t + k) & 0xFFFF] for k in range(STUB_MAX) if (t + k) & 0xFFFF in cp}))
        self.stubs[t].add((at, " : ".join(text), src))
        return s, writes

    def rts_targets(self, st, pc):
        """What an RTS goes to when the code pushed it: the top two bytes of the stack a known address (high pushed
        first), or a word of a table (each entry of it, read as a jump table), plus one; and a known address pushed
        beneath it, where those return to. [(run, how)]; [] for a plain return."""
        stk = st.stk
        if not stk or len(stk) < 2:
            return []
        lo, hi = stk[-1], stk[-2]
        out = []
        if isinstance(lo, int) and isinstance(hi, int):
            out.append(((hi << 8 | lo) + 1 & 0xFFFF, "pushed address"))
        elif isinstance(lo, tuple) and isinstance(hi, tuple) and lo[0] == "tbl" and hi == ("tbl", lo[1] + 1):
            for w in self.words(lo[1], 0, None, st.mpr, plus=1):
                out.append((w, "pushed from a table"))
        else:
            return []
        if len(stk) >= 4 and isinstance(stk[-3], int) and isinstance(stk[-4], int):
            out.append(((stk[-4] << 8 | stk[-3]) + 1 & 0xFFFF, "pushed return address"))
        return out

    def branch(self, name, st):
        """True: always taken; False: never; None: either."""
        if name == "bcs" and st.c is not None:
            return st.c == 1
        if name == "bcc" and st.c is not None:
            return st.c == 0
        if name == "bra":
            return True
        return None

    def table(self, addr, mode, st, d, pc):
        """The targets of JMP (abs,X) or JMP (abs): the words of the table, from the start (abs,X with X
        unknown) or the one X points at, while each is code; a pointer in RAM only when its value is known."""
        if mode == "ind":
            lo, hi = st.read(addr), st.read(addr + 1)
            if isinstance(lo, tuple) and isinstance(hi, tuple) and hi[1] == lo[1] + 1:
                return self.columns(lo[1], st.mpr)                  # a pointer loaded from a table of words
            if isinstance(lo, int) and isinstance(hi, int):
                return [hi << 8 | lo]
            if self.place(addr, st.mpr)[0] is None:
                lo, hi = self.gconst.get(addr), self.gconst.get(addr + 1)
                if lo is not None and hi is not None:
                    return [hi << 8 | lo]
                self.vectors[addr].add(d)
                self.unplaced["pointer in RAM, value not known"] += 1
                return []
            w = self.word(addr, st.mpr)
            return [] if w is None else [w]
        lo, hi = st.read(addr), st.read((addr + 1) & 0xFFFF)
        if lo == ("ret", 0) and hi == ("ret", 1):
            self.inline.add(self.curkey)            # the table is the bytes after the call: the caller reads it
            return []
        if self.place(addr, st.mpr)[0] is None:
            self.vectors[addr].add(d)
            self.unplaced["table in RAM"] += 1
            return []
        if isinstance(st.x, tuple) and st.x[0] == "lt":
            return self.bounded(addr, st.x[1], st.mpr)
        x = st.x if isinstance(st.x, int) else None
        return self.words(addr, x or 0, x, st.mpr)

    def columns(self, low, mpr):
        """The words of a table whose low and high bytes the code loaded with an index it does not know, from the
        columns low and low + 1. An entry is as wide as the run of columns the code loads with an index around them
        (a list of a key byte and a word is three wide); with a key column before the word, an entry whose key has
        bit 7 set is the list's end, as the loop that looks through it tests. Two wide: the words, as words() reads
        them."""
        first, last = low, low + 1
        while first - 1 in self.indexed:
            first -= 1
        while last + 1 in self.indexed:
            last += 1
        width = last - first + 1
        if width <= 2:
            return self.words(low, 0, None, mpr)
        out = []
        for k in range(TABLE_MAX):
            at = first + k * width
            if first < low:
                key, _ = self.place(at & 0xFFFF, mpr)
                if key is None or self.rom.buf[key] & 0x80:
                    break
            w = self.word((low + k * width) & 0xFFFF, mpr)
            if w is None or w < 0x4000:
                break
            td, _ = self.place(w, mpr)
            if td is None or not self.clean(td, w, mpr):
                break
            if w not in out:
                out.append(w)
        return out

    def bounded(self, addr, n, mpr):
        """The words of a table the code indexes with X below n (an even X: a word each): every one of them."""
        out = []
        for k in range(0, n, 2):
            w = self.word((addr + k) & 0xFFFF, mpr)
            if w is not None and w not in out:
                out.append(w)
        return out

    def words(self, addr, first, one, mpr, plus=0):
        """The words of a table of code addresses from entry first: one entry when the index is known, else
        every entry while it is code (decodes cleanly to a return within ENTRY_LOOK instructions); the words
        $0000 and $FFFF are empty slots, passed over."""
        out = []
        for k in range(first, first + 2 * TABLE_MAX, 2):
            if any(addr < t <= addr + k + 1 for t in out):
                break                               # the table has reached one of its own targets: that is code
            w = self.word((addr + k) & 0xFFFF, mpr)
            if w is None:
                break
            if w in (0x0000, 0xFFFF) and one is None:
                continue                            # an empty slot: the table goes on past it
            w = (w + plus) & 0xFFFF
            if w < 0x4000:                          # I/O and RAM: not the card's code
                break
            td, why = self.place(w, mpr)
            if td is None:
                if one is not None:
                    break
                continue                            # an address in a window not known here: not a table's end
            if not self.clean(td, w, mpr):
                break
            out.append(w)
            if one is not None:
                break
        return out

    def clean(self, d, pc, mpr):
        """The bytes at d decode, straight on from pc, to a return or jump with no undefined opcode or BRK, or to a
        JSR into a routine already known to jump through the words after its call."""
        buf = self.rom.buf
        for _ in range(ENTRY_LOOK):
            if d + 7 > len(buf):
                return False
            n, name, mode, ops, target = self.rom.decode(d, pc)
            if name is None or name == "brk":
                return False
            if name in huc.ENDS:
                return True
            if name == "jsr" and self.inline:
                td, _ = self.place(target, mpr)
                if td is not None and any(k[0] == td and k[1] == target for k in self.inline):
                    return True
            d, pc = d + n, (pc + n) & 0xFFFF
        return False

    STORES = {"sta": "a", "stx": "x", "sty": "y", "stz": None}
    RMW = ("inc", "dec", "asl", "lsr", "rol", "ror", "tsb", "trb")

    def effect(self, name, mode, ops, st):
        """The state after one instruction. self.stored: the fixed addresses it writes (None: none).
        Assumed, and stated here: a store through a pointer ((zp),Y and the like) does not write a fixed
        address whose value is being tracked; indexed stores and block moves are counted over their range."""
        s = st.copy()
        ra = st.a                                   # A as stored: may be a table reference
        a, x, y, c = (v if isinstance(v, int) else None for v in (st.a, st.x, st.y, st.c))
        self.stored = None
        fixed = None
        if mode in ("zp", "abs"):
            fixed = (0x2000 | ops[0]) if mode == "zp" else ops[0]
        if name in self.STORES or (name in self.RMW and mode != "acc") or name.startswith(("rmb", "smb")):
            if fixed is not None:
                self.stored = {fixed}
                ram = self.place(fixed, st.mpr)[1] == "work RAM" or mode == "zp"
                if name in self.STORES:
                    reg = self.STORES[name]
                    v = 0 if reg is None else {"a": ra, "x": x, "y": y}[reg]
                    s.write(fixed, v)
                    if ram:
                        self.gstores[fixed].add(v if isinstance(v, int) else None)
                        if isinstance(v, int):              # the other byte of a word known: a word stored
                            lo, hi = st.read(fixed - 1), st.read(fixed + 1)
                            if isinstance(lo, int):
                                self.gwords[fixed - 1].add((lo | v << 8, st.mpr))
                            if isinstance(hi, int):
                                self.gwords[fixed].add((v | hi << 8, st.mpr))
                else:
                    s.write(fixed, None)
                    if ram:
                        self.gstores[fixed].add(None)
            elif mode in ("abx", "aby", "zpx", "zpy"):
                base = (0x2000 | ops[0]) if mode in ("zpx", "zpy") else ops[0]
                self.stored = set(range(base, base + 0x100))
                s.kill(self.stored)
                for q in self.stored:
                    self.gstores[q].add(None)
            elif mode in ("izp", "izx", "izy"):
                pass
        elif name in ("tii", "tdd", "tin", "tia", "tai"):
            src_, dst, ln = ops
            ln = ln or 0x10000
            lo = dst - ln + 1 if name == "tdd" else dst
            self.stored = (set(range(lo, dst + ln)) if name not in ("tia", "tin", "tdd") else
                           {dst, dst + 1} if name != "tdd" else set(range(lo, dst + 1)))
            s.kill(self.stored)
            for q in self.stored:
                self.gstores[q].add(None)
            if name == "tii" and ln <= RAM_MAX and self.place(dst, st.mpr)[1] == "work RAM":
                for k in range(ln):               # bytes copied from the ROM to RAM: known, and where from
                    o, _ = self.place((src_ + k) & 0xFFFF, st.mpr)
                    if o is not None:
                        s.write((dst + k) & 0xFFFF, self.rom.buf[o], src=o)
        imm = ops[0] if mode == "imm" else None
        src = imm if mode == "imm" else (st.read(fixed) if fixed is not None else None)
        if fixed is not None and mode == "abs" and name not in self.STORES:
            o, _ = self.place(fixed, st.mpr)
            if o is not None:
                src = self.rom.buf[o]               # a load from the ROM: its byte
        if src is None and fixed is not None and fixed in self.gconst:
            src = self.gconst[fixed]
        if name == "lda" and mode in ("abx", "aby"):
            self.indexed.add(ops[0])
            s.a = ("tbl", ops[0])                    # a byte of a table: what a pointer loaded from it points at
            return s
        src = src if isinstance(src, int) else None
        return self.rest(name, mode, ops, st, s, a, x, y, c, src)

    CARRY = ("adc", "sbc", "cmp", "cpx", "cpy", "asl", "lsr", "rol", "ror", "clc", "sec", "plp", "rti", "sax")
    WRITES = {"a": ("lda", "pla", "txa", "tya", "sax", "say", "adc", "sbc", "and", "ora", "eor", "inc", "dec", "asl",
                    "lsr", "rol", "ror", "cla", "tma"),
              "x": ("ldx", "plx", "tax", "sax", "sxy", "inx", "dex", "clx", "tsx"),
              "y": ("ldy", "ply", "tay", "say", "sxy", "iny", "dey", "cly")}

    def rest(self, name, mode, ops, st, s, a, x, y, c, src):
        s = self.rest2(name, mode, ops, st, s, a, x, y, c, src)
        reg = {"cmp": "a", "cpx": "x", "cpy": "y"}.get(name)
        if reg and mode == "imm" and {"a": a, "x": x, "y": y}[reg] is None:
            s.lt = (reg, ops[0])
        elif st.lt is not None and (name in self.CARRY or name in self.WRITES[st.lt[0]]):
            s.lt = None
        if name == "asl" and mode == "acc" and isinstance(st.a, tuple) and st.a[0] == "lt":
            s.a = ("lt", 2 * st.a[1] - 1)                   # doubled: an index of words
        if (name == "sbc" and mode == "imm" and st.c == 1 and isinstance(st.a, tuple) and st.a[0] == "ge"
                and st.a[1] >= ops[0]):
            s.a = ("lt", 0x100 - ops[0])                    # n or more, less m (m <= n, no borrow): below $100 - m
        if name in ("tax", "tay") and isinstance(st.a, tuple) and st.a[0] == "lt":
            setattr(s, name[2], st.a)
        return s

    def rest2(self, name, mode, ops, st, s, a, x, y, c, src):
        if name == "lda":
            s.a = src
        elif name == "ldx":
            s.x = src
        elif name == "ldy":
            s.y = src
        elif name == "cla":
            s.a = 0
        elif name == "clx":
            s.x = 0
        elif name == "cly":
            s.y = 0
        elif name == "clc":
            s.c = 0
        elif name == "sec":
            s.c = 1
        elif name == "adc":
            s.a, s.c = add8(a, src, c)
        elif name == "sbc":
            s.a, s.c = sub8(a, src, c)
        elif name in ("inc", "dec") and mode == "acc":
            s.a = None if a is None else (a + (1 if name == "inc" else -1)) & 0xFF
        elif name in ("inx", "dex"):
            s.x = None if x is None else (x + (1 if name == "inx" else -1)) & 0xFF
        elif name in ("iny", "dey"):
            s.y = None if y is None else (y + (1 if name == "iny" else -1)) & 0xFF
        elif name == "tax":
            s.x = a
        elif name == "txa":
            s.a = x
        elif name == "tay":
            s.y = a
        elif name == "tya":
            s.a = y
        elif name == "sax":
            s.a, s.x = x, a
        elif name == "say":
            s.a, s.y = y, a
        elif name == "sxy":
            s.x, s.y = y, x
        elif name in ("pha", "phx", "phy"):
            v = {"pha": st.a, "phx": st.x, "phy": st.y}[name]  # as held: a table reference, a pulled return address
            s.stk = None if st.stk is None or len(st.stk) >= STACK_MAX else st.stk + (v,)
        elif name in ("pla", "plx", "ply"):
            if not st.stk:                      # unknown, or below this routine's frame
                v, s.stk = None, None
            else:
                v, s.stk = st.stk[-1], st.stk[:-1]
                if isinstance(v, tuple) and v[0] == "ret":
                    self.consumed.add(self.curkey)  # it pulls its caller's return address
            setattr(s, name[2], v)
        elif name in ("php", "plp"):
            if name == "php":
                s.stk = None if st.stk is None or len(st.stk) >= STACK_MAX else st.stk + (None,)
            else:
                s.stk, s.c = (st.stk[:-1] if st.stk else None), None
        elif name == "tam":
            mpr = list(st.mpr)
            for i in range(8):
                if ops[0] >> i & 1:
                    mpr[i] = a
            s.mpr = tuple(mpr)
        elif name == "tma":
            s.a = None
            for i in range(8):
                if ops[0] >> i & 1:
                    s.a = st.mpr[i]
        elif name in ("cmp", "cpx", "cpy"):
            reg = {"cmp": a, "cpx": x, "cpy": y}[name]
            s.c = None if reg is None or src is None else int(reg >= src)
        elif name in ("asl", "lsr", "rol", "ror") and mode == "acc":
            s.a, s.c = None, None
        elif name in ("ora", "and", "eor") and src is not None and a is not None:
            s.a = a | src if name == "ora" else a & src if name == "and" else a ^ src
        elif name in ("ora", "and", "eor", "bit", "tst", "tsb", "trb"):
            if name in ("ora", "and", "eor"):
                s.a = None
        elif name in ("asl", "lsr", "rol", "ror", "inc", "dec", "sta", "stx", "sty", "stz",
                      "st0", "st1", "st2", "nop", "cli", "sei", "cld", "sed", "clv", "csl", "csh", "set"):
            if name in ("asl", "lsr", "rol", "ror"):
                s.c = None
        elif name in ("tii", "tdd", "tin", "tia", "tai"):
            pass
        elif name in ("tsx",):
            s.x = None
        elif name in ("txs",):
            s.stk = None
        elif name.startswith(("rmb", "smb", "bbr", "bbs")) or mode in ("rel", "zrel") or name in (
                "jmp", "jsr", "rts", "rti", "bra", "bsr"):
            pass
        else:
            s.a = s.x = s.y = s.c = None
        return s

    # what was kept

    def kept(self):
        """The entries reachable from the roots: {instruction start: {run}} of their bodies."""
        keep, work = set(), list(self.rootkeys)
        while work:
            k = work.pop()
            if k in keep:
                continue
            keep.add(k)
            work += [c for c in self.graph.get(k, ()) if c not in keep]
        out = {}
        for k in keep:
            for (d, pc) in self.bodies.get(k, ()):
                out.setdefault(d, set()).add(pc)
        self.keep = keep
        return out


def roots(m):
    buf = m.rom.buf
    for k in range(TABLE_COUNT):
        run = TABLE + 3 * k
        o = run - 0xE000
        if buf[o] != 0x4C:
            raise SystemExit(f"cardmap: the jump table's entry {k} at ${run:04X} is not a JMP")
        m.root(run, ENTRY, f"jump table ${run:04X}")
    for addr, name in VECTORS:
        o = addr - 0xE000
        run = buf[o] | buf[o + 1] << 8
        m.root(run, RESET if name == "reset" else ENTRY, f"vector {name} (${addr:04X})")


def stored_vectors(m):
    """A code address the card stores, as a word, at a RAM pointer it jumps through with no value known there is
    an entry: followed with the MPRs the code that stored it had. Until no new one appears."""
    done = set()
    while True:
        new = [(p, w, mpr) for p in sorted(m.vectors) for w, mpr in sorted(m.gwords.get(p, ()), key=str)
               if (p, w, mpr) not in done]
        if not new:
            return
        for p, w, mpr in new:
            done.add((p, w, mpr))
            if w >= 0x4000 and m.place(w, mpr)[0] is not None:
                m.root(w, mpr, f"stored at ${p:04X}, jumped through")


def rounds(rom, consts):
    """Follow from the roots until every routine has been followed from the join of every state it is entered
    with: a later call from a state the first did not hold follows it again, and each round starts from the
    states the last one ended with, until a round adds none."""
    seeds = {}
    for _ in range(64):
        m = Map(rom)
        m.gconst = consts
        m.seeds = seeds
        roots(m)
        stored_vectors(m)
        if {k: s.key() for k, s in m.entry.items()} == {k: s.key() for k, s in seeds.items()}:
            return m
        seeds = m.entry
    raise SystemExit("cardmap: the entry states did not settle in 64 rounds")


def follow(rom):
    """Two passes: the second knows the RAM addresses the first found one value stored at."""
    m = rounds(rom, {})
    consts = {a: next(iter(v)) for a, v in m.gstores.items() if len(v) == 1 and None not in v}
    m2 = rounds(rom, consts)
    m2.kstarts = m2.kept()
    m2.code = set()
    for d, runs in m2.kstarts.items():
        m2.code.update(range(d, d + rom.decode(d, min(runs))[0]))
    return m2


# --------------------------------------------------------------------------------------------- filed

TAG = re.compile(r"@card\s+([0-9A-Fa-f]{2}):([0-9A-Fa-f]{4})\s+(\w+)")
ASM_TAG = re.compile(r"^; @card ([0-9A-Fa-f]{2}):([0-9A-Fa-f]{4}) (\w+)\s*$", re.M)


def offset_of(bank, run):
    return bank * BANK + (run & (BANK - 1))


def filed(cc65):
    """Every routine block of cards/super-3.0-j/asm/*.s: [{off, bank, run, name, file, text, len}], its length from the
    assembler (every block assembled together at its run address, as image.py places them)."""
    out = []
    for path in sorted(glob.glob(os.path.join(CARD, "asm", "*.s"))):
        t = open(path, encoding="ascii").read()
        ms = list(ASM_TAG.finditer(t))
        for i, m in enumerate(ms):
            bank, run = int(m.group(1), 16), int(m.group(2), 16)
            out.append({"off": offset_of(bank, run), "bank": bank, "run": run, "name": m.group(3),
                        "file": os.path.relpath(path, ROOT),
                        "text": t[m.start(): ms[i + 1].start() if i + 1 < len(ms) else len(t)]})
    out.sort(key=lambda f: f["off"])
    src = ['.setcpu "huc6280"', '.segment "CODE"', '.include "ram.inc"']
    for i, f in enumerate(out):
        src += [".reloc", f".org ${f['run']:04X}", f"block{i}_start:", f["text"], f"block{i}_end:",
                f'.out .sprintf("block %d %d", {i}, block{i}_end - block{i}_start)']
    with tempfile.TemporaryDirectory() as tmp:
        s = os.path.join(tmp, "lengths.s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write("\n".join(src) + "\n")
        r = subprocess.run([os.path.join(cc65, "ca65"), "-I", os.path.join(CARD, "asm", "include"), "-o",
                            os.path.join(tmp, "lengths.o"), s], capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise SystemExit("cardmap: the filed assembly does not assemble:\n" + r.stderr)
    for line in r.stdout.split("\n"):
        p = line.split()
        if len(p) == 3 and p[0] == "block":
            out[int(p[1])]["len"] = int(p[2])
    return out


def check(rom, m, fl):
    """Each filed routine against the map: (rows, counts). A row: the routine, its bytes in found code, whether
    its first byte is an entry or an instruction start at its run address, and the runs of its bytes that are
    not found code."""
    code = m.code
    rows, res = [], collections.Counter()
    for f in fl:
        d, n = f["off"], f["len"]
        inside = sum(1 for x in range(d, d + n) if x in code)
        if (d, f["run"]) in m.entries and any(k[0] == d and k[1] == f["run"] for k in m.keep):
            how = "entry"
        elif f["run"] in m.kstarts.get(d, ()):
            how = "instruction"
        elif d in m.kstarts:
            how = "instruction at another run address"
        else:
            how = "not reached"
        gaps, x = [], d
        while x < d + n:
            if x in code:
                x += 1
                continue
            y = x
            while y < d + n and y not in code:
                y += 1
            gaps.append((x, y - x))
            x = y
        state = "all in found code" if inside == n else "partly in found code" if inside else "not in found code"
        res[state] += 1
        res["starts: " + how] += 1
        rows.append((f, inside, how, gaps))
    return rows, res


# ------------------------------------------------------------------------------------------- progress

CALLS_ORIGINAL = ("call_orig", "call_original_at")
FUNC = re.compile(r"^[A-Za-z_][^\n;{}()=]*?\b(\w+)\s*\(([^)]*)\)\s*\{", re.M)
CALL = re.compile(r"\b(\w+)\s*\(")
DEFINE = re.compile(r"\b([A-Z_][A-Z0-9_]*)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\b|#define\s+([A-Za-z_]\w*)\s+(0x[0-9A-Fa-f]+|\d+)\b")


def blank_comments(t):
    """The text with comments turned to spaces (newlines kept), so braces and calls in them do not count."""
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: re.sub(r"[^\n]", " ", m.group(0)), t, flags=re.S)


def args_of(t, i):
    """The arguments of the call whose '(' is at t[i]: ([text], index after ')')."""
    depth, cur, out = 0, [], []
    j = i
    while j < len(t):
        ch = t[j]
        if ch == "(":
            depth += 1
            if depth == 1:
                j += 1
                continue
        elif ch == ")":
            depth -= 1
            if depth == 0:
                out.append("".join(cur).strip())
                return [a for a in out if a], j + 1
        elif ch == "," and depth == 1:
            out.append("".join(cur).strip())
            cur = []
            j += 1
            continue
        cur.append(ch)
        j += 1
    return out, j


def functions(t):
    """{name: (params, body text, start)} of every function defined in a comment-blanked C text."""
    out = {}
    for m in FUNC.finditer(t):
        name = m.group(1)
        if name in ("if", "for", "while", "switch", "return", "sizeof"):
            continue
        params = [p.strip().split()[-1].lstrip("*") for p in m.group(2).split(",") if p.strip() and p.strip() != "void"]
        i, depth = m.end() - 1, 0
        for j in range(i, len(t)):
            if t[j] == "{":
                depth += 1
            elif t[j] == "}":
                depth -= 1
                if depth == 0:
                    out[name] = (params, t[i:j + 1], m.start())
                    break
    return out


class CFile:
    """One C file: its constants, its functions, and what each function hands to original code."""

    def __init__(self, path, headers):
        raw = open(path, encoding="utf-8").read()
        self.path, self.raw = path, raw
        self.t = blank_comments(raw)
        self.consts = dict(headers)
        for m in DEFINE.finditer(self.t):
            k, v = (m.group(1), m.group(2)) if m.group(1) else (m.group(3), m.group(4))
            self.consts[k] = int(v, 0)
        self.fns = functions(self.t)
        self.memo = {}

    def value(self, expr, params, bound):
        """An argument's value: ("const", n), ("param", i), or ("runtime", text)."""
        e = expr.strip()
        while True:
            m = re.fullmatch(r"\(\s*u?int\d+_t\s*\)\s*(.*)", e, re.S)
            if not m:
                break
            e = m.group(1).strip()
        if re.fullmatch(r"0x[0-9A-Fa-f]+|\d+", e):
            return ("const", int(e, 0))
        if e in params:
            i = params.index(e)
            return bound[i] if bound is not None and i < len(bound) else ("param", i)
        if e in self.consts:
            return ("const", self.consts[e])
        return ("runtime", e)

    def original_calls(self, name, bound=None, depth=0):
        """[(call text, value of its target)] of the calls into original code that the function makes, directly or
        through another function of this file that is not a filed routine."""
        params, body, _ = self.fns[name]
        out = []
        for m in CALL.finditer(body):
            callee = m.group(1)
            if callee in CALLS_ORIGINAL:
                a, _ = args_of(body, m.end() - 1)
                if a:
                    out.append((f"{callee}({', '.join(a)})", self.value(a[-1], params, bound),
                                self.value(a[0], params, bound) if callee == "call_original_at" else None))
            elif callee in self.fns and callee != name and callee not in self.routines and depth < 8:
                a, _ = args_of(body, m.end() - 1)
                vals = [self.value(x, params, bound) for x in a]
                out += self.original_calls(callee, vals, depth + 1)
        return out


def c_routines():
    """{(bank, run): {name, file, calls}} of every @card routine in cards/super-3.0-j/src, with the calls into original code
    its C makes."""
    headers = {}
    for h in glob.glob(os.path.join(CARD, "include", "*.h")):
        t = blank_comments(open(h, encoding="utf-8").read())
        for m in re.finditer(r"#define\s+([A-Za-z_]\w*)\s+(0x[0-9A-Fa-f]+|\d+)\b", t):
            headers[m.group(1)] = int(m.group(2), 0)
    out = {}
    for path in sorted(glob.glob(os.path.join(CARD, "src", "*.c"))):
        cf = CFile(path, headers)
        tags = [(m, int(m.group(1), 16), int(m.group(2), 16), m.group(3)) for m in TAG.finditer(cf.raw)]
        cf.routines = {t[3] for t in tags}
        for m, bank, run, name in tags:
            if name not in cf.fns:
                raise SystemExit(f"cardmap: {path}: no function {name} after its @card tag")
            out[(bank, run)] = {"name": name, "file": path, "calls": cf.original_calls(name)}
    return out


def card_code(m, value, at=None, bank=0):
    """Whether a call's target is the card's own code: a constant the map finds code at (any bank), or one it does
    not place outside work RAM; or a value read at run time by a call_original_at whose jump (at, in the routine's
    bank) the map follows to code of the card's, from a table in the ROM. Any other value read at run time is the
    program's vector; a constant in work RAM the program's code."""
    kind, v = value
    if kind != "const":
        if at is not None and at[0] == "const" and m.jumped.get(offset_of(bank, at[1])):
            ts = ", ".join(f"${t:04X}" for t in sorted(m.jumped[offset_of(bank, at[1])]))
            return True, f"the jump at ${at[1]:04X}, which the map follows to the card's code at {ts}"
        return False, "a vector read at run time: the program's"
    if any(v in runs for runs in m.kstarts.values()):
        return True, f"${v:04X}: the card's code"
    if 0x2000 <= v < 0x4000:
        return False, f"${v:04X}: work RAM, the program's"
    return True, f"${v:04X}: not placed; counted as the card's"


def compile_c(paths):
    """{path: compiles}: each C file of cards/super-3.0-j/src on its own, nothing linked or run. The flags are the repo's
    C check's, with the card's own include directory."""
    cc = os.environ.get("CC", "cc")
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra",
             "-Werror=implicit-function-declaration", "-Werror=return-type", "-Werror=int-conversion",
             "-Werror=incompatible-pointer-types", "-Werror=uninitialized", "-Werror=sometimes-uninitialized",
             "-I", os.path.join(CARD, "include")]
    out = {}
    from concurrent.futures import ThreadPoolExecutor
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        def one(p):
            r = subprocess.run([cc] + flags + ["-c", p, "-o", os.path.join(tmp, os.path.basename(p) + ".o")],
                               capture_output=True, text=True, timeout=300)
            return p, r.returncode == 0, r.stderr
        for p, ok, err in pool.map(one, paths):
            out[p] = ok
            if not ok:
                print(f"  does not compile: {os.path.relpath(p, ROOT)}\n{err.rstrip()}")
    return out


RAW_OPERAND = re.compile(r"(?<![#\w])(?<![A-Za-z_0-9][+-])(?:[az]:)?\$[0-9A-Fa-f]{2,4}")  # Name+$10 is a named base
INSTRUCTION = re.compile(r"^\s+([a-z]{2,4}\d?)\b(.*)$")


def placeholders():
    """Symbols of cards/super-3.0-j/config/symbols.csv named by nothing but their own address: CardZpE6."""
    out = set()
    path = os.path.join(CARD, "config", "symbols.csv")
    for row in csv.reader(l for l in open(path, encoding="ascii") if not l.startswith("#")):
        if len(row) > 2 and row[0] != "addr":
            a = row[0].strip().lstrip("$").upper()
            if len(a) >= 2 and re.search(r"(?<![0-9A-F])" + a + "$", row[2].upper().replace("_", "")):
                out.add(row[2])
    return out


def unnamed(fl):
    """Each filed routine's offset -> the operands of its assembly that are not names: a raw address (an operand
    that is a number and not an immediate) or a placeholder symbol. [] when its assembly is all names."""
    ph = placeholders()
    word = re.compile(r"[A-Za-z_]\w*")
    out = {}
    for f in fl:
        bad = []
        for line in f["text"].split("\n"):
            code_ = line.split(";")[0]
            im = INSTRUCTION.match(code_)
            if not im:
                continue
            op = im.group(2)
            if im.group(1) in ("tii", "tdd", "tin", "tia", "tai"):
                op = ",".join(op.split(",")[:2])    # the third operand is a length, not an address
            bad += RAW_OPERAND.findall(op)
            bad += [w for w in word.findall(op) if w in ph]
        out[f["off"]] = bad
    return out


def needs_origin(rom, d, run, n):
    """True when a body's behaviour depends on where it runs: a JSR or BSR (the return address pushed is its run
    address's), or an absolute operand or block move operand pointing inside itself."""
    off = 0
    while off < n:
        ln, name, mode, ops, target = rom.decode(d + off, run + off)
        if name in ("jsr", "bsr"):
            return True
        if mode in ("abs", "abx", "aby", "ind", "iax") and run <= ops[0] < run + n:
            return True
        if mode == "blk" and any(run <= o < run + n for o in ops[:2]):
            return True
        off += ln
    return False


def progress(rom, m, fl):
    """M1 and M2 by bank, every copy counted once: ({bank: (code bytes, M1 bytes, M2 bytes)}, [bank], routines,
    details). Code: what the map found, and every filed routine. Routines with the same bytes (at the same run
    address, when their code depends on it) are one: each byte of a later copy counts as the first's, done when
    any copy is done."""
    buf = rom.buf
    pieces = {f["off"]: f["len"] for f in fl}
    byoff = {f["off"]: f for f in fl}
    runs_at = {f["off"]: f["run"] for f in fl}
    cr = c_routines()
    compiles = compile_c(sorted({r["file"] for r in cr.values()}))
    names_ = unnamed(fl)
    finished, built, why = {}, {}, {}
    for (bank, run), r in cr.items():
        d = offset_of(bank, run)
        verdicts = [(text, card_code(m, v, at, bank)) for text, v, at in r["calls"]]
        finished[d] = not any(v[0] for _, v in verdicts)
        built[d] = compiles[r["file"]]
        why[d] = verdicts
    code = set(m.code)
    for d, n in pieces.items():
        code.update(range(d, d + n))
    bodies = dict(pieces)
    for key in m.keep:
        ln = {dd: n for (dd, _), n in m.bodies.get(key, {}).items()}
        e = key[0]
        while e in ln:
            e += ln[e]
        if e > key[0]:
            bodies[key[0]] = max(bodies.get(key[0], 0), e - key[0])
        runs_at.setdefault(key[0], key[1])
    groups = collections.defaultdict(list)
    for d, n in bodies.items():
        r = runs_at.get(d)
        at = r if r is not None and needs_origin(rom, d, r, n) else None
        groups[(buf[d:d + n], at)].append(d)
    own = set()
    for (k, _), ds in groups.items():
        own.update(range(min(ds), min(ds) + len(k)))
    canon = {}
    for (k, _), ds in groups.items():
        first = min(ds)
        for d in ds:
            if d != first:
                for j in range(len(k)):
                    if d + j not in own:
                        canon.setdefault(d + j, first + j)

    def root(x):
        seen = set()
        while x in canon and x not in seen:
            seen.add(x)
            x = canon[x]
        return x
    done1, done2 = set(), set()
    for d, n in pieces.items():
        if finished.get(d):
            for x in range(d, d + n):
                done1.add(x)
                if built.get(d) and not names_.get(d):
                    done2.add(x)
    for done in (done1, done2):
        for x in [x for x in done if x in canon]:
            done.add(root(x))
    owner = {}
    for d in sorted(bodies):
        if d not in pieces:
            for x in range(d, d + bodies[d]):
                owner.setdefault(x, d)
    for d, n in pieces.items():
        for x in range(d, d + n):
            owner[x] = d
    rows = collections.OrderedDict()
    boxes = collections.Counter()
    copies = 0
    for x in sorted(code):
        if x in canon:
            copies += 1
            continue
        bank = x // BANK
        row = rows.setdefault(bank, [0, 0, 0])
        row[0] += 1
        row[1] += x in done1
        row[2] += x in done2
        o = owner.get(x)
        st_ = "M2" if x in done2 else "M1" if x in done1 else "filed" if o in pieces else "to do"
        boxes[(bank, o, st_)] += 1
    routines = [(bank, o, byoff[o]["name"] if o in byoff else "", runs_at.get(o), st_, n)
                for (bank, o, st_), n in boxes.items()]
    details = {"finished": finished, "built": built, "why": why, "names": names_, "copies": copies,
               "compiles": compiles}
    return {b: tuple(v) for b, v in rows.items()}, sorted(rows), routines, details


# ------------------------------------------------------------------------------------------- pictures

def bank_label(b, windows):
    w = sorted(windows.get(b, ()))
    return f"Bank {b:02X}" + (f" (${w[0] << 13:04X})" if len(w) == 1 else f" ({len(w)} windows)" if w else "")


def svg(rows, order, total, labels, title):
    """The progress picture: one bar for the whole card, then one per bank."""
    W, L, H, G = 760, 190, 16, 6
    y0 = 70
    h = y0 + (len(order) + 1) * (H + G) + 40
    ink, sub, track, c2, c1 = "#24292f", "#57606a", "#e6e9ed", "#1f6feb", "#8cb4f5"
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{h}" viewBox="0 0 {W} {h}" '
         f'font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif">',
         f'<rect width="{W}" height="{h}" fill="#ffffff"/>']
    t = total
    pct = lambda a, b: 100.0 * a / b if b else 0.0
    o.append(f'<text x="16" y="28" font-size="17" font-weight="600" fill="{ink}">{html.escape(title)}: '
             f'M1 {pct(t[1], t[0]):.1f}%  M2 {pct(t[2], t[0]):.1f}%</text>')
    o.append(f'<text x="16" y="48" font-size="12" fill="{sub}">{t[0]:,} B of distinct code found, every copy '
             f'counted once. Dark: M2. Light: M1 only. Grey: to do.</text>')

    def bar(y, name, r, bold=False):
        x, w = L, W - L - 90
        o.append(f'<text x="{L - 8}" y="{y + 12}" font-size="12" text-anchor="end" fill="{ink}"'
                 + (' font-weight="600"' if bold else '') + f'>{html.escape(name)}</text>')
        o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{H}" rx="3" fill="{track}"/>')
        w1, w2 = w * r[1] / r[0], w * r[2] / r[0]
        if w1:
            o.append(f'<rect x="{x}" y="{y}" width="{w1:.1f}" height="{H}" rx="3" fill="{c1}"/>')
        if w2:
            o.append(f'<rect x="{x}" y="{y}" width="{w2:.1f}" height="{H}" rx="3" fill="{c2}"/>')
        o.append(f'<text x="{x + w + 8}" y="{y + 12}" font-size="11" fill="{sub}">{pct(r[1], r[0]):.0f}% of '
                 f'{r[0] / 1024:,.1f} KB</text>')

    bar(y0, "Whole card", t, True)
    for i, n in enumerate(order):
        bar(y0 + (i + 1) * (H + G) + 6, labels[n], rows[n])
    o.append("</svg>")
    return "\n".join(o) + "\n"


def squarify(items, x, y, w, h):
    """Squarified treemap: [(weight, payload)] largest first -> (x, y, w, h, payload) filling the rectangle."""
    items = [it for it in items if it[0] > 0]
    total = sum(it[0] for it in items)
    if not items or w <= 0 or h <= 0:
        return
    scale = w * h / total
    i = 0
    while i < len(items):
        vertical = w < h
        side = w if vertical else h
        row, rs, worst, j = [], 0.0, None, i
        while j < len(items):
            nrs = rs + items[j][0] * scale
            thick = nrs / side
            wr = max(max(items[k][0] * scale / thick / thick, thick * thick / (items[k][0] * scale))
                     for k in range(i, j + 1))
            if worst is not None and wr > worst:
                break
            worst, rs = wr, nrs
            row.append(items[j])
            j += 1
        thick = rs / side
        off = 0.0
        for wt, payload in row:
            length = wt * scale / thick
            yield (x + off, y, length, thick, payload) if vertical else (x, y + off, thick, length, payload)
            off += length
        if vertical:
            y += thick
            h -= thick
        else:
            x += thick
            w -= thick
        i = j


MAP_COLOUR = {"M2": "#1f6feb", "M1": "#8cb4f5", "filed": "#e3b341", "to do": "#d0d7de"}
MAP_ORDER = ("M2", "M1", "filed", "to do")


def map_svg(routines, title, labels):
    """The code map picture: one box per routine (and status), sized by its code bytes, grouped by bank.
    routines: [(bank, key, name, run, status, bytes)]; a routine with bytes of two statuses has two boxes."""
    W, H, T = 1200, 760, 52
    ink, sub = "#24292f", "#57606a"
    groups = collections.defaultdict(list)
    for r in routines:
        groups[r[0]].append(r)
    total = sum(r[5] for r in routines)
    by = collections.Counter()
    for r in routines:
        by[r[4]] += r[5]
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H + T}" viewBox="0 0 {W} {H + T}" '
         f'font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif">',
         f'<rect width="{W}" height="{H + T}" fill="#ffffff"/>',
         f'<text x="8" y="22" font-size="16" font-weight="600" fill="{ink}">{html.escape(title)}: '
         f'M1 {100 * (by["M1"] + by["M2"]) / total:.1f}%  M2 {100 * by["M2"] / total:.1f}%, every routine, '
         f'sized by its code bytes</text>']
    lx = 8
    for k in MAP_ORDER:
        txt = {"M2": "M2 (counts in M1 too)", "M1": "M1, not yet M2", "filed": "assembly filed, C not finished",
               "to do": "to do"}[k]
        o.append(f'<rect x="{lx}" y="32" width="12" height="12" fill="{MAP_COLOUR[k]}"/>')
        o.append(f'<text x="{lx + 16}" y="42" font-size="12" fill="{sub}">{txt}</text>')
        lx += 30 + 7 * len(txt)
    gitems = sorted(((sum(r[5] for r in rs), (k, rs)) for k, rs in groups.items()), key=lambda it: -it[0])
    for gx, gy, gw, gh, (gname, rs) in squarify(gitems, 0, T, W, H):
        pad = 1.5
        label = gw > 60 and gh > 24
        top = 14 if label else 0
        o.append(f'<rect x="{gx:.1f}" y="{gy:.1f}" width="{gw:.1f}" height="{gh:.1f}" fill="#f6f8fa" stroke="#ffffff"/>')
        if label:
            o.append(f'<text x="{gx + 3:.1f}" y="{gy + 11:.1f}" font-size="10" fill="{ink}">'
                     f'{html.escape(labels[gname])}</text>')
        # a routine's boxes lie together, M2 first
        items = sorted(((r[5], r) for r in rs), key=lambda it: (-sum(q[5] for q in rs if q[1] == it[1][1]),
                                                                 str(it[1][1]), MAP_ORDER.index(it[1][4])))
        for x, y, w, h, r in squarify(items, gx + pad, gy + pad + top, max(gw - 2 * pad, .1), max(gh - 2 * pad - top, .1)):
            place = where(r[1]) if r[1] is not None else "loose code"
            run = f" at {r[3]:04X}" if r[3] is not None else ""
            tip = f"{r[2] or '(not filed)'}  {place}{run}  {r[5]} B  {r[4]}  [{labels[gname]}]"
            o.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{max(w - .5, .3):.1f}" height="{max(h - .5, .3):.1f}" '
                     f'fill="{MAP_COLOUR[r[4]]}"><title>{html.escape(tip)}</title></rect>')
    o.append("</svg>")
    return "\n".join(o) + "\n"


DOCS = os.path.join(CARD, "docs")
README = os.path.join(CARD, "README.md")
PICTURE = os.path.join(DOCS, "progress.svg")
MAP_PICTURE = os.path.join(DOCS, "progress-map.svg")
TITLE = "System Card 3.0"


def replace_block(path, start, end, lines):
    t = open(path, encoding="utf-8").read()
    a, b = t.find(start), t.find(end)
    if a < 0 or b < 0:
        return False
    t = t[:a] + "\n".join([start] + lines + [end]) + t[b + len(end):]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(t)
    return True


def write_progress(rows, order, routines, labels):
    total = tuple(sum(rows[n][i] for n in order) for i in range(3))
    os.makedirs(DOCS, exist_ok=True)
    with open(PICTURE, "w", encoding="utf-8", newline="\n") as f:
        f.write(svg(rows, order, total, labels, TITLE))
    with open(MAP_PICTURE, "w", encoding="utf-8", newline="\n") as f:
        f.write(map_svg(routines, TITLE, labels))
    pct = lambda a: 100.0 * a / total[0]
    line = (f"**M1 {pct(total[1]):.1f}%, M2 {pct(total[2]):.1f}%** of {total[0]:,} B of distinct code found by "
            f"the card's static code map (every copy counted once). Generated by `cards/tools/cardmap.py --progress`.")
    key = ("Every box is one routine, sized by its code bytes and grouped by ROM bank: dark blue M2, light blue "
           "M1 only, amber assembly filed but C not finished, grey not filed yet. Hover a box for its name and place.")

    def block(base):
        rel = lambda p: os.path.relpath(p, base).replace(os.sep, "/")
        return [f"![Progress by ROM bank]({rel(PICTURE)})", "", line, "",
                f"![Every routine of the card by ROM bank, coloured by status]({rel(MAP_PICTURE)})", "", key]
    if not replace_block(README, "<!-- progress:start -->", "<!-- progress:end -->", block(CARD)):
        raise SystemExit("cardmap: cards/super-3.0-j/README.md has no progress markers")
    # the repo the card sits in may show the card's progress too, between its own markers
    outer = os.path.join(ROOT, "README.md")
    if os.path.exists(outer):
        replace_block(outer, "<!-- card-progress:start -->", "<!-- card-progress:end -->",
                      ["### System Card", ""] + block(ROOT))
    return total


# ------------------------------------------------------------------------------------------- report

def report(rom, m):
    code = m.code
    print(f"image: {len(rom.buf):,} B of ROM, {'a 512 B header skipped' if rom.header else 'no header'}")
    distinct = list(dict.fromkeys((name, run, key[0]) for name, run, key in m.roots))
    states = collections.Counter((name, run, key[0]) for name, run, key in set(m.roots))
    print(f"roots: {len(distinct)} ({TABLE_COUNT} jump table entries, {len(VECTORS)} vectors, "
          f"{len(distinct) - TABLE_COUNT - len(VECTORS)} code addresses the card stores in a RAM vector it jumps through)")
    for name, run, d in distinct[TABLE_COUNT:]:
        k = states[(name, run, d)]
        print(f"  {name}: ${run:04X} in bank {d // BANK:02X}" + (f", entered with {k} different MPR sets" if k > 1 else ""))
    windows = collections.defaultdict(set)
    for d, runs in m.kstarts.items():
        for pc in runs:
            windows[d // BANK].add(pc >> 13)
    per = collections.Counter(x // BANK for x in code)
    print(f"code bytes found: {len(code):,}")
    for b in range(ROM_BANKS):
        w = " ".join(f"${k << 13:04X}" for k in sorted(windows.get(b, ())))
        print(f"  bank {b:02X}: {per[b]:6,} B" + (f"  run at {w}" if w else ""))
    print("no code found in banks:", " ".join(f"{b:02X}" for b in range(ROM_BANKS) if not per[b]))
    # an instruction start that lies inside another found instruction: two decodes of the same bytes disagree
    lens = {d: rom.decode(d, min(runs))[0] for d, runs in m.kstarts.items()}
    inside = sorted(d for d in m.kstarts if any(d - j in lens and lens[d - j] > j for j in range(1, 7)))
    print(f"instruction starts inside another found instruction: {len(inside)}")
    for d in inside:
        print(f"  {where(d)} (runs at {' '.join(f'${pc:04X}' for pc in sorted(m.kstarts[d]))})")
    kept_bad = sorted({(key, d, why) for key, d, why in m.bad if key in m.keep}, key=lambda t: t[1])
    print(f"met what code cannot be, on kept paths: {len(kept_bad)} "
          f"{dict(collections.Counter(w for _, _, w in kept_bad))}; on any path: {len(set(m.bad))}")
    for key, d, why in kept_bad:
        print(f"  {where(d)} ({why}), on the path from {where(key[0])} at ${key[1]:04X}"
              f" MPRs {' '.join(hx(p, 2) for p in key[2])}")
    print("targets not placed:", dict(m.unplaced))
    for why, sites in sorted(m.unplaced_at.items()):
        for d, pc, t in sorted(sites, key=lambda s: (s[0] or 0, s[2])):
            print(f"  {why}: ${t:04X}" + (f" from {where(d)} (${pc:04X})" if d is not None else ""))
    for addr, sites in sorted(m.vectors.items()):
        print(f"  jump through RAM ${addr:04X}, value not known, from " + ", ".join(where(d) for d in sorted(sites)))
    print("RAM stubs run:")
    for t, calls in sorted(m.stubs.items()):
        for at, text, src in sorted(calls):
            print(f"  ${t:04X} from {where(at)}: {text}" + (
                f"  [bytes copied from ROM {', '.join(where(s) for s in src)}]" if src else ""))
    return windows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(ROOT, "references", IMAGE_NAME))
    ap.add_argument("--cc65", default=os.path.join(ROOT, "tools", "toolchains", "cc65"),
                    help="the folder with ca65")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--progress", action="store_true")
    a = ap.parse_args()
    rom = Rom(a.image)
    m = follow(rom)
    windows = report(rom, m)
    if a.check or a.progress:
        fl = filed(a.cc65)
        rows, res = check(rom, m, fl)
        print(f"filed routines: {len(fl)}, {sum(f['len'] for f in fl):,} B")
        for k, v in sorted(res.items()):
            print(f"  {v:5}  {k}")
        for f, inside, how, gaps in rows:
            if gaps or how != "entry":
                g = ", ".join(f"{where(x)}+{n}" for x, n in gaps)
                print(f"  {f['name']} {f['bank']:02X}:{f['run']:04X} ({f['len']} B): {inside} B in found code, "
                      f"starts: {how}" + (f"; not found: {g}" if g else ""))
    if a.progress:
        rows, order, routines, det = progress(rom, m, fl)
        for b, *_ in routines:
            windows.setdefault(b, set())
        labels = {b: bank_label(b, windows) for b in order}
        total = write_progress(rows, order, routines, labels)
        for d, verdicts in sorted(det["why"].items()):
            for text, (card, why) in verdicts:
                print(f"  {where(d)} calls original code: {text}: {why}")
        print(f"  not compiled: {[os.path.basename(p) for p, ok in det['compiles'].items() if not ok]}")
        un = {d: b for d, b in det["names"].items() if b}
        print(f"  filed routines with operands not yet names: {len(un)}")
        print(f"  bytes counted once as copies of others: {det['copies']:,}")
        for b in order:
            r = rows[b]
            print(f"  {labels[b]:24} {r[0]:8,} B  M1 {100 * r[1] / r[0]:5.1f}%  M2 {100 * r[2] / r[0]:5.1f}%")
        print(f"  {'whole card':24} {total[0]:8,} B  M1 {100 * total[1] / total[0]:5.1f}%  "
              f"M2 {100 * total[2] / total[0]:5.1f}%")
    return 0


if __name__ == "__main__":
    import threading
    sys.setrecursionlimit(200000)
    threading.stack_size(1 << 28)           # the follower recurses once per call: deep call chains need the room
    rc = []
    th = threading.Thread(target=lambda: rc.append(main()))
    th.start()
    th.join()
    sys.exit(rc[0] if rc else 1)
