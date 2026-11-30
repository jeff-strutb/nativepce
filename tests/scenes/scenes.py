#!/usr/bin/env python3
"""scenes.py: each scene is made twice from one description (docs/native-engine-plan.md, stage 2):

  - a HuCard test ROM (pcetest.s, the steps and data below), assembled with the pinned ca65 and ld65 that
    ./setup.sh stages, and run on the oracle (tests/oracle, Beetle PCE);
  - a scene file in the engine's terms: the npce_ calls of docs/api.md that should draw or play the same thing,
    which the scene player (player.c) feeds to the engine.

  scenes.py --oracle ORACLE --core CORE --out DIR [--only A,B] [--player PLAYER]
  scenes.py ... --prove            the planted scene, against the scene it was planted in: must differ
  scenes.py --list                 every scene, its kind and its rules; then the rules with no scene

Every scene names the rules of docs/hardware-rules.md it exercises. A scene is one of:

  COMPARE   its result does not depend on when within a line or a picture anything happens, and the rules it
            exercises are settled: the engine's picture must equal the oracle's byte for byte.
  DOCUMENT  the rule is SETTLED by a document against Beetle PCE: the scene is held to the document, so the
            oracle is expected to differ, and what it shows is recorded.
  WITNESS   the rule is OPEN (or UNSOURCED): what Beetle PCE shows is recorded, with no verdict.

Each scene's ROM is run on the oracle twice, and the two runs' pictures and sound must be the same. With --player
each scene file is also played by the engine and its picture compared with the oracle's; until stage 3 the engine
draws nothing, so without --player no engine picture is made, and none is claimed.
"""
import argparse, hashlib, os, random, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import compare as cmp

CC65 = os.environ.get("NPCE_CC65", os.path.join(TOP, "tools", "toolchains", "cc65"))
FRAMES = 60                     # the frame shot: the set-up is long done and the picture has been steady for many
SHOT2 = 59                      # a frame before it, which must be the same (the picture is steady)

# ---- the console's side: the VDC's registers, the VCE's ports, where a scene puts things ----

MAWR, VWR, CR, BXR, BYR, MWR, HSR, HDR, VPR, VDW, VCR, DCR, SATB = 0, 2, 5, 7, 8, 9, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x13
VCE_CONTROL, VCE_ADDR_LO, VCE_ADDR_HI = 0x0400, 0x0402, 0x0403
PSG = 0x0800
BAT_AT = 0x0000                 # the map: always at video memory's start (V-2)
BG_TILE0 = 512                  # the first background tile: word 16 x 512 = $2000 (V-1)
SPR_CELL0 = 256                 # the first sprite pattern: word 64 x 256 = $4000 (V-12)
SAT_AT = 0x7F00                 # the sprite table's copy source (V-21)

# The display settings: the System Card 3.0 record's for 32 columns at the slowest pixel clock and 44 at the middle
# (cards/super-3.0-j/asm/video.s, ex_scrmod and set_screen_rows: HSR, HDR, VCE control with bit 2 as the card leaves
# it), and for 30 and 28 rows; at the fastest clock, which the card never sets, 64 columns with the four horizontal
# periods summing to the line (1365 / 2 / 8 = 85 columns), this project's choice.
CLOCKS = {
    0: dict(hsr=0x0202, hdr=0x041F, vce=0x04, width=256, pixel_width=0),
    1: dict(hsr=0x0203, hdr=0x062B, vce=0x05, width=352, pixel_width=1),
    2: dict(hsr=0x0805, hdr=0x063F, vce=0x06, width=512, pixel_width=2),
}
HEIGHTS = {240: dict(vpr=0x0F02, vdw=0x00EF, vcr=0x00F6), 224: dict(vpr=0x1702, vdw=0x00DF, vcr=0x00EE)}

# Where Beetle PCE puts the picture in its capture, with the options tests/oracle fixes: (capture width, height,
# left, top) by pixel clock and height. Measured from the backdrop-border scenes (their reading, 2026-11-29),
# not taken from a document: the display's place within the television's line and picture is timing (V-9, S-4), so
# the margins are Beetle PCE's witness, and in a COMPARE scene only their colour (entry 256) is held.
PLACE = {
    (0, 240): (280, 243, 12, 3),
    (1, 240): (375, 243, 2, 3),
    (2, 240): (560, 243, 0, 3),
    (0, 224): (280, 243, 12, 11),
}

# ---- the engine's side: npce_line_field and npce_planes, as include/npce/npce.h numbers them ----
PLANES_ALL, PLANES_01, PLANES_23 = 0, 1, 2
L_SCROLL_X, L_SCROLL_Y, L_LAYER_ON, L_SPRITES_ON, L_PLANES = 0, 2, 4, 6, 12
L_WIDTH, L_PIXEL_WIDTH, L_GREY, L_BORDER_LEFT, L_BLANK, L_PALETTE = 16, 17, 18, 19, 20, 1024

# Changes by line. A scene's change "from line n" (the engine's npce_line(n, ...)) is made on the console by a raster
# compare of 64 + n - 1 and its handler (pcetest.s): the reading of [MAC-PCE] (the count is 64 at the display's first
# line, V-23) with V-5 and V-6 (a write during a line shows from the next). Which line a write reaches is OPEN (V-23:
# the count one line apart in the documents; where in the line the interrupt falls; C-4: where along a line a colour
# lands), so a COMPARE scene holds only the rows of each strip away from its edges: the rows from n - WITNESS_BEFORE to
# n + WITNESS_AFTER - 1 around each change are WITNESS rows, recorded with no verdict.
WITNESS_BEFORE, WITNESS_AFTER = 2, 2


def grb9_hex(words):
    return b"".join(w.to_bytes(2, "little") for w in words).hex()


class Scene:
    """One scene: the test ROM's steps and data, and the engine's scene file, built side by side"""

    def __init__(self, name, kind, rules, clock=0, height=240, seed=None, note=""):
        self.name, self.kind, self.rules, self.note = name, kind, rules, note
        self.r = random.Random(seed if seed is not None else name)
        self.clock, self.height = clock, height
        self.steps = bytearray()
        self.data = bytearray()
        self.lines = []                 # the engine's scene file
        self.vram = {}                  # what the ROM loads: word address -> bytes (for the plant)
        self.cr = 0x0008                # CR bit 3: the vertical blank status, for the ROM's waits (interrupts masked)
        self.mwr = 0
        self.palette = [0] * 512
        self.bg_on = self.spr_on = False
        self.layer = None
        self.sprites = []
        self.sound = []                 # the engine's PSG calls, made once by the music code
        self.analyse = None             # a WITNESS or DOCUMENT scene's reading of the oracle's picture
        self.entries = {}               # changes by line: engine line n -> (the console's writes, the engine's changes)
        self.shift = False              # a strip held up to a whole-line offset (the vertical scroll's count, V-5)
        self.doc_lines = None           # DOCUMENT by line: the picture lines the document says Beetle PCE differs on
        self.doc_pixel = None           # and what each differing pixel there must be: f(oracle rgb, engine rgb)
        self.twin = None                # an engine-only twin scene and the rows it must equal (api.md's rule, held)
        self.cols = None                # f(engine line): the capture's columns held on it, from 0 (None: all)

    # -- the ROM's steps --
    def vdc(self, reg, v):
        self.steps += bytes([1, reg, v & 255, v >> 8 & 255])

    def poke(self, addr, v):
        self.steps += bytes([4, addr & 255, addr >> 8, v & 255])

    def wait(self, n):
        self.steps += bytes([5, n])

    def fill(self, count, v, target):
        self.steps += bytes([3, count & 255, count >> 8, v & 255, v >> 8, target])

    def stream(self, blob, target):
        if len(self.data) % 2:
            self.data += b"\0"
        off = len(self.data)
        self.data += blob
        bank, at = 1 + off // 0x2000, off % 0x2000
        words = len(blob) // 2
        self.steps += bytes([2, bank, at & 255, at >> 8, words & 255, words >> 8, target])

    def vram_write(self, word_addr, blob):
        self.vram[word_addr] = bytes(blob)

    # -- the description, in the console's terms, each with its engine call --
    def random_palette(self):
        self.palette = [self.r.getrandbits(9) for _ in range(512)]

    def bg_tiles(self, count, zero=0.0, data=None):
        """count random tiles in the console's planar format (V-1) at BG_TILE0, a share `zero` of texels 0"""
        if data is None:
            data = bytearray()
            for _ in range(count):
                tex = [[0 if self.r.random() < zero else self.r.randrange(1, 16) for _ in range(8)] for _ in range(8)]
                data += planar8(tex)
        self.bg_count = count
        self.vram_write(BG_TILE0 * 16, data)
        self.lines.append(f"tiles 1 8 {BG_TILE0 + count} {BG_TILE0} {count} {bytes(data).hex()}")
        return data

    def bg_map(self, w, h, entries=None, palettes=range(16), wcode=None):
        """a map w x h tiles (V-2, V-3) of the scene's tiles, random palettes from `palettes`"""
        if entries is None:
            entries = [(BG_TILE0 + self.r.randrange(self.bg_count)) | self.r.choice(list(palettes)) << 12
                       for _ in range(w * h)]
        codes = {32: 0, 64: 1, 128: 2}
        wc = codes[w] if wcode is None else wcode
        self.mwr = (self.mwr & ~0x70) | wc << 4 | (1 if h == 64 else 0) << 6
        self.vram_write(BAT_AT, b"".join(e.to_bytes(2, "little") for e in entries))
        self.lines.append(f"map 1 {w} {h} {grb9_hex(entries)}")
        self.map_size = (w, h)
        return entries

    def bg(self, scroll=(0, 0), planes=PLANES_ALL):
        self.bg_on = True
        self.scroll = scroll
        self.layer = (scroll, planes)

    def spr_cells(self, count, zero=0.3, cells=None):
        """count random 16 x 16 cells in the console's planar format (V-12) at SPR_CELL0"""
        if cells is None:
            cells = bytearray()
            for _ in range(count):
                tex = [[0 if self.r.random() < zero else self.r.randrange(1, 16) for _ in range(16)] for _ in range(16)]
                cells += planar16(tex)
        self.vram_write(SPR_CELL0 * 64, cells)
        self.lines.append(f"tiles 2 16 {SPR_CELL0 + count} {SPR_CELL0} {count} {bytes(cells).hex()}")
        self.cell_count = count

    def sprite(self, x, y, w=16, h=16, cell=SPR_CELL0, pal=0, front=1, hf=0, vf=0, hcode=None, plane_bit=0):
        """one entry of the sprite table (V-10) in the console's coordinates (V-11: (32, 64) the picture's top left)"""
        self.spr_on = True
        hc = {16: 0, 32: 1, 64: 3}[h] if hcode is None else hcode
        attr = pal | front << 7 | (1 if w == 32 else 0) << 8 | hf << 11 | hc << 12 | vf << 15
        self.sprites.append((y & 0x3FF, x & 0x3FF, (cell & 0x3FF) << 1 | plane_bit, attr))
        eh = {0: 16, 1: 32, 2: 64, 3: 64}[hc]          # V-10 SETTLED: the third height shows 64
        self.lines.append(f"sprite 0 {x - 32} {y - 64} {w} {eh} 2 {cell} {pal} {front} {hf} {vf} {self.spr_planes}")

    spr_planes = PLANES_ALL

    def line_cells(self):
        """sprite cells on each display line, as the console counts them (V-18: a 32-wide sprite two)"""
        n = [0] * self.height
        for (y, x, p, a) in self.sprites:
            h = {0: 16, 1: 32, 2: 64, 3: 64}[a >> 12 & 3]
            for line in range(y - 64, y - 64 + h):
                if 0 <= line < self.height:
                    n[line] += 2 if a & 0x100 else 1
        return n

    def random_sprites(self, count, sizes, front=None, edge=False, flips=False, cell_bits=False, limit=16):
        """count sprites of random sizes and places, no display line past `limit` cells (V-18 untouched)"""
        placed = 0
        width = CLOCKS[self.clock]["width"]
        while placed < count:
            w, h = self.r.choice(sizes)
            if edge:
                x = self.r.choice([self.r.randrange(32 - w + 1, 33), self.r.randrange(32 + width - w, 32 + width + 1),
                                   self.r.randrange(1024 - w, 1024)])
                y = self.r.choice([self.r.randrange(64 - h + 1, 65), self.r.randrange(64 + self.height - h, 64 + self.height + 1),
                                   self.r.randrange(32, 64 + self.height)])
            else:
                x, y = self.r.randrange(32 - 8, 32 + width - w + 8), self.r.randrange(64 - 8, 64 + self.height - h + 8)
            cols, rows = w // 16, h // 16
            step = {(1, 1): 1, (2, 1): 2, (1, 2): 4, (2, 2): 4, (1, 4): 8, (2, 4): 8}[(cols, rows)]
            base = SPR_CELL0 + self.r.randrange(0, self.cell_count - 8, step)
            cell = base | (self.r.randrange(step) if cell_bits else 0)
            trial = list(self.sprites)
            self.sprites.append((y, x, 0, (0x100 if w == 32 else 0) | {16: 0, 32: 1, 64: 3}[h] << 12))
            if max(self.line_cells()) > limit:
                self.sprites = trial
                continue
            self.sprites = trial
            self.sprite(x, y, w, h, cell, pal=self.r.randrange(16), front=self.r.getrandbits(1) if front is None else front,
                        hf=self.r.getrandbits(1) if flips else 0, vf=self.r.getrandbits(1) if flips else 0)
            placed += 1

    def psg(self, reg, v):
        self.poke(PSG + reg, v)

    # -- changes by line --
    def at(self, n, console, engine):
        """a change from picture line n: the console's writes, made in the raster handler at the compare 64 + n - 1
        (('vdc', r, v), ('vce', v): the colour encoder's control, ('pal', e, c)); the engine's npce_line changes
        ((field, value), or (field, value, column, line) for npce_line_from at a line and column of its own)"""
        c, e = self.entries.setdefault(n, ([], []))
        c += console
        e += engine

    def boundaries(self):
        return sorted(self.entries)

    def witness_lines(self):
        """the picture lines around each change that are not held"""
        out = set()
        for n in self.entries:
            for e in self.entries[n][1]:
                if len(e) == 4:         # npce_line_from at a line of its own: around that line too
                    out.update(range(e[3] - WITNESS_BEFORE, e[3] + WITNESS_AFTER))
            out.update(range(n - WITNESS_BEFORE, n + WITNESS_AFTER))
        return sorted(y for y in out if 0 <= y < self.height)

    def cr_start(self):
        """CR as the picture starts: bit 3 the vertical blank (the ROM's waits, and with changes by line its interrupt),
        bit 2 the raster compare's interrupt where the scene has changes by line"""
        return self.cr | (0x04 if self.entries else 0) | (0x80 if self.bg_on else 0) | (0x40 if self.spr_on else 0)

    def line_table(self, clk, scroll, cr0):
        """lines.inc: at the vertical blank every value a change touches put back as the picture starts, then each
        change's writes, at the raster compare 64 + n - 1 (pcetest.s)"""
        start = {BXR: scroll[0], BYR: scroll[1], CR: cr0, MWR: self.mwr, HSR: clk["hsr"], HDR: clk["hdr"]}
        def op(w):
            if w[0] == "vdc":
                return bytes([1, w[1], w[2] & 255, w[2] >> 8 & 255])
            if w[0] == "vce":
                return bytes([4, VCE_CONTROL & 255, VCE_CONTROL >> 8, w[1]])
            return bytes([7, w[1] & 255, w[1] >> 8, w[2] & 255, w[2] >> 8])
        def rcr(n):
            return bytes([(64 + n - 1) & 255, (64 + n - 1) >> 8])
        if not self.entries:
            return bytes([0xFF, 0, 0])
        lines = self.boundaries()
        back, seen = b"", set()
        for n in lines:
            for w in self.entries[n][0]:
                key = (w[0], w[1] if w[0] != "vce" else 0)
                if key in seen:
                    continue
                seen.add(key)
                if w[0] == "vdc":
                    back += op(("vdc", w[1], start[w[1]]))
                elif w[0] == "vce":
                    back += op(("vce", (clk["vce"] | (0x80 if getattr(self, "grey", 0) else 0)) ^ getattr(self, "vce_xor", 0)))
                else:
                    back += op(("pal", w[1], self.palette[w[1]]))
        out = back + b"\xFF" + rcr(lines[0])
        for k, n in enumerate(lines):
            out += b"".join(op(w) for w in self.entries[n][0]) + b"\xFF"
            out += rcr(lines[k + 1]) if k + 1 < len(lines) else bytes([0, 0])
        return out

    # -- the ROM and the scene file --
    def build(self, outdir, plant=False):
        """steps.inc, data.bin, the ROM, and NAME.scene in outdir; returns (rom, scene)"""
        own_steps, own_data = bytes(self.steps), bytes(self.data)
        try:
            return self._build(outdir, plant, own_steps)
        finally:
            self.steps, self.data = bytearray(own_steps), bytearray(own_data)   # a scene builds the same every time

    def _build(self, outdir, plant, s):
        clk, ht = CLOCKS[self.clock], HEIGHTS[self.height]
        self.steps = bytearray()
        # the set-up: display off (both off: burst, so video memory is free, V-16), then the settings
        self.vdc(CR, 0x0008)
        self.vdc(MWR, self.mwr)
        self.vdc(HSR, clk["hsr"]); self.vdc(HDR, clk["hdr"])
        self.vdc(VPR, ht["vpr"]); self.vdc(VDW, ht["vdw"]); self.vdc(VCR, ht["vcr"])
        self.poke(VCE_CONTROL, (clk["vce"] | (0x80 if getattr(self, "grey", 0) else 0)) ^ getattr(self, "vce_xor", 0))
        self.wait(2)                    # MWR's access settings are taken at a vertical blank (V-7)
        self.vdc(MAWR, 0); self.fill(0x8000, 0, 0)                          # all of video memory 0
        self.poke(VCE_ADDR_LO, 0); self.poke(VCE_ADDR_HI, 0); self.fill(512, 0, 1)   # every colour 0
        vram = dict(self.vram)
        if self.sprites:
            vram[SAT_AT] = b"".join(v.to_bytes(2, "little") for e in self.sprites for v in e)
        if plant:
            # one texel of the tile at the picture's top left: plane 0 of its first row, leftmost texel
            first = vram[BAT_AT][0] | vram[BAT_AT][1] << 8
            at = (first & 0xFFF) * 16 - BG_TILE0 * 16
            tiles = bytearray(vram[BG_TILE0 * 16])
            tiles[at * 2] ^= 0x80
            vram[BG_TILE0 * 16] = bytes(tiles)
        for addr in sorted(vram):
            self.vdc(MAWR, addr)
            self.stream(vram[addr], 0)
        self.poke(VCE_ADDR_LO, 0); self.poke(VCE_ADDR_HI, 0)
        self.stream(b"".join(c.to_bytes(2, "little") for c in self.palette), 1)
        scroll = getattr(self, "scroll", (0, 0))
        self.vdc(BXR, scroll[0]); self.vdc(BYR, scroll[1])
        self.vdc(DCR, 0x0010)           # the sprite table copied at every vertical blank (V-21, SETTLED bit 4)
        self.vdc(SATB, SAT_AT)
        self.steps += s                 # the scene's own steps (sound)
        cr0 = self.cr_start()
        self.vdc(CR, cr0)
        if self.entries:
            self.steps += b"\7"        # the line table from the next picture on
        self.steps += b"\0"
        os.makedirs(outdir, exist_ok=True)
        with open(os.path.join(outdir, "steps.inc"), "w") as f:
            for k in range(0, len(self.steps), 16):
                f.write("    .byte " + ", ".join(f"${b:02X}" for b in self.steps[k:k + 16]) + "\n")
        with open(os.path.join(outdir, "lines.inc"), "w") as f:
            table = self.line_table(clk, scroll, cr0)
            for k in range(0, len(table), 16):
                f.write("    .byte " + ", ".join(f"${b:02X}" for b in table[k:k + 16]) + "\n")
        data = bytes(self.data) + b"\xFF" * (-len(self.data) % 0x2000)
        with open(os.path.join(outdir, "data.bin"), "wb") as f:
            f.write(data)
        rom = os.path.join(outdir, self.name + ".pce")
        obj = os.path.join(outdir, "pcetest.o")
        run([os.path.join(CC65, "ca65"), "-I", outdir, "--bin-include-dir", outdir, "-o", obj, os.path.join(HERE, "pcetest.s")])
        run([os.path.join(CC65, "ld65"), "-C", os.path.join(HERE, "pcetest.cfg"), "-o", rom, obj])
        if len(self.steps) + len(self.line_table(clk, scroll, cr0)) > 0x2000 - 0x400:
            raise RuntimeError(f"{self.name}: {len(self.steps)} bytes of steps do not fit in bank 0")
        # the engine's scene file
        w, h, left, top = PLACE.get((self.clock, self.height), (clk["width"], self.height, 0, 0))
        out = [f"# {self.name}: {self.kind} {' '.join(self.rules)}",
               f"screen {clk['width']} {self.height} {clk['pixel_width']} {getattr(self, 'grey', 0)} "
               f"{0 if (self.bg_on or self.spr_on) else 1} {left} {w - clk['width'] - left} {top} {h - self.height - top}",
               "limits 16 1",
               f"palette 0 {grb9_hex(self.palette)}"]
        out += self.lines
        if self.layer:
            (sx, sy), planes = self.layer
            out.append(f"layer 0 1 1 1 {sx} {sy} 0 {planes}")
        out.append(f"sprites_show 0 {int(self.spr_on)}")
        for n in self.boundaries():
            for e in self.entries[n][1]:
                if len(e) == 2:
                    out.append(f"line {n} {e[0]} {e[1]}")
                else:
                    out.append(f"line_from {e[3]} {e[2]} {e[0]} {e[1]}")
        out += self.sound
        scene = os.path.join(outdir, self.name + ".scene")
        with open(scene, "w") as f:
            f.write("\n".join(out) + "\n")
        return rom, scene


def planar8(tex):
    """an 8 x 8 tile's texels (rows of 0-15) in the console's planar format (V-1): 16 little-endian words"""
    out = bytearray()
    for pair in (0, 1):
        for row in tex:
            lo = sum((t >> (2 * pair) & 1) << (7 - x) for x, t in enumerate(row))
            hi = sum((t >> (2 * pair + 1) & 1) << (7 - x) for x, t in enumerate(row))
            out += bytes([lo, hi])
    return bytes(out)


def planar16(tex):
    """a 16 x 16 cell's texels in the console's planar format (V-12): 16 rows of plane 0, then 1, 2 and 3"""
    out = bytearray()
    for plane in range(4):
        for row in tex:
            v = sum((t >> plane & 1) << (15 - x) for x, t in enumerate(row))
            out += v.to_bytes(2, "little")
    return bytes(out)


def run(cmd, env=None):
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=120, env=env)
    if r.returncode:
        raise RuntimeError(f"{' '.join(cmd)}: {r.stdout}{r.stderr}")
    return r.stdout


# ---- reading the oracle's picture, for WITNESS and DOCUMENT scenes ----

def level(n):
    """the 8-bit level Beetle PCE gives a colour's 3-bit value n (hardware-rules.md C-1: its own, 36 a step)"""
    return 36 * n


def rgb(grb9):
    return bytes([level(grb9 >> 3 & 7), level(grb9 >> 6 & 7), level(grb9 & 7)])


def pixel(ppm, x, y):
    w, h, px = ppm
    return px[(y * w + x) * 3:(y * w + x) * 3 + 3]


def entry_of(scene, c):
    """the palette entries whose colour is c, as a short text"""
    found = [i for i in range(512) if rgb(scene.palette[i]) == c]
    return ",".join(str(i) for i in found[:4]) if found else f"none (#{c.hex()})"


# ---- the scenes ----

def base(name, kind, rules, **k):
    s = Scene(name, kind, rules, **k)
    s.random_palette()
    return s


def scenes():
    out = []

    s = base("tiles-map", "COMPARE", ["V-1", "V-2", "C-1", "C-2", "C-3"])
    s.bg_tiles(256, zero=0.2); s.bg_map(32, 32); s.bg()
    out.append(s)

    for (w, h) in [(32, 32), (64, 32), (128, 32), (32, 64), (64, 64), (128, 64)]:
        s = base(f"map-{w}x{h}", "COMPARE", ["V-3", "V-4"], note="scrolled across both of the map's edges")
        s.bg_tiles(128, zero=0.2); s.bg_map(w, h)
        s.bg(scroll=((w * 8 - 100) & 0x3FF, (h * 8 - 90) & 0x1FF))
        out.append(s)

    s = base("map-width-code-3", "COMPARE", ["V-3"], note="the fourth width setting, 128 again")
    s.bg_tiles(128, zero=0.2); s.bg_map(128, 32, wcode=3); s.bg(scroll=(1024 - 100, 0))
    out.append(s)

    s = base("scroll-max", "COMPARE", ["V-4"], note="the scroll at its 10 and 9 bits' ends, on a 32 x 32 map")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg(scroll=(1023, 511))
    out.append(s)

    s = base("colour-0", "COMPARE", ["C-3", "C-2"], note="every palette's colour 0 set and unlike entry 0")
    s.bg_tiles(128, zero=0.7); s.bg_map(32, 32); s.bg(scroll=(13, 7))
    for p in range(1, 32):
        s.palette[16 * p] = (s.palette[0] + 37 * p) & 0x1FF
    s.spr_cells(32, zero=0.6)
    s.random_sprites(24, [(16, 16), (32, 32)])
    out.append(s)

    for clock, height in [(0, 240), (1, 240), (2, 240), (0, 224)]:
        s = base(f"backdrop-border-c{clock}-{height}", "COMPARE", ["C-3", "V-8", "V-9"],
                 clock=clock, height=height, note="the layer on, every texel 0: the backdrop, in the border")
        s.palette[0], s.palette[256] = 0o070, 0o707      # green backdrop, magenta-ish border (GRB: g 7, r 0, b 7)
        s.bg_tiles(1, data=bytes(32)); s.bg_map(32, 32, entries=[BG_TILE0] * 1024); s.bg()
        s.analyse = analyse_placement
        out.append(s)

    s = base("blank", "COMPARE", ["V-16"], note="both off for the whole picture: the border colour throughout")
    s.bg_tiles(64, zero=0.2); s.bg_map(32, 32)
    out.append(s)

    s = base("sprite-sizes", "COMPARE", ["V-10", "V-11", "V-12", "V-13"], note="each of the six sizes, and the third height")
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(64)
    x = 40
    for (w, h) in [(16, 16), (32, 16), (16, 32), (32, 32), (16, 64), (32, 64)]:
        s.sprite(x, 90, w, h, SPR_CELL0 + 8, pal=x % 16)
        x += w + 4
    s.sprite(60, 190, 32, 64, SPR_CELL0 + 16, pal=3, hcode=2)   # V-10 SETTLED: the third height shows 64
    s.sprite(120, 190, 16, 64, SPR_CELL0 + 24, pal=4, hcode=2)
    s.random_sprites(10, [(16, 16), (32, 16), (16, 32), (32, 32), (16, 64), (32, 64)])
    out.append(s)

    s = base("sprite-cells", "COMPARE", ["V-13"], note="large sprites whose pattern numbers have the size's bits set")
    s.bg_tiles(64, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(64)
    s.random_sprites(20, [(32, 16), (16, 32), (32, 32), (16, 64), (32, 64)], cell_bits=True)
    out.append(s)

    s = base("sprite-flips", "COMPARE", ["V-14"], note="every flip on every size")
    s.bg_tiles(64, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(64)
    s.random_sprites(28, [(16, 16), (32, 16), (16, 32), (32, 32), (16, 64), (32, 64)], flips=True)
    out.append(s)

    s = base("sprite-priority-layer", "COMPARE", ["V-15"], note="in front and behind, over a layer half its texels 0")
    s.bg_tiles(128, zero=0.5); s.bg_map(32, 32); s.bg(scroll=(5, 3))
    s.spr_cells(64, zero=0.2)
    s.random_sprites(30, [(16, 16), (32, 32), (32, 64)])
    out.append(s)

    s = base("sprite-priority-sprites", "COMPARE", ["V-15"],
             note="overlapping sprites, the lower-numbered behind the layer over later ones in front")
    s.bg_tiles(128, zero=0.5); s.bg_map(32, 32); s.bg()
    s.spr_cells(64, zero=0.2)
    for k in range(8):                      # pairs: a behind sprite first, an in-front one under it
        x, y = 40 + 50 * (k % 4), 80 + 70 * (k // 4)
        s.sprite(x, y, 32, 32, SPR_CELL0 + 4 * k, pal=k, front=0)
        s.sprite(x + 8, y + 8, 32, 32, SPR_CELL0 + 32 + 4 * k, pal=8 + k, front=1)
    s.random_sprites(12, [(16, 16), (32, 32)])
    out.append(s)

    s = base("sprite-edges", "COMPARE", ["V-11"], note="sprites across each edge of the picture and at 1,023: nothing wraps")
    s.bg_tiles(64, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(64)
    s.random_sprites(36, [(16, 16), (32, 32), (32, 64)], edge=True)
    out.append(s)

    for clock in (0, 1, 2):
        s = base(f"width-c{clock}", "COMPARE", ["V-8", "C-5", "V-1", "V-15"], clock=clock,
                 note=f"{CLOCKS[clock]['width']} pixels at pixel clock {clock}")
        s.bg_tiles(128, zero=0.3); s.bg_map(64, 32); s.bg(scroll=(17, 9))
        s.spr_cells(64)
        s.random_sprites(30, [(16, 16), (32, 32), (32, 64)])
        out.append(s)

    s = base("height-224", "COMPARE", ["V-9"], height=224, note="a picture of 224 lines")
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(32)
    s.random_sprites(16, [(16, 16), (32, 32)])
    out.append(s)

    for cm, planes in ((0, PLANES_01), (1, PLANES_23)):
        s = base(f"four-colour-{'01' if cm == 0 else '23'}", "COMPARE", ["V-7"],
                 note="video memory read at its slowest setting: one plane pair of each tile")
        s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg(planes=planes)
        s.mwr |= 0x03 | cm << 7
        out.append(s)

    # -- changes by line (stage 4). Each note says what the scene should show. "Held" is the rows away from each
    # change (WITNESS_BEFORE, WITNESS_AFTER); the rows around it are recorded. Reading Beetle PCE's source before any
    # run (vdc.cpp IncRCR, HDS_Start, the HDS phases): its raster interrupt comes at the start of the line its count
    # names (64 at the display's first line), and the scrolls and CR are taken at each line's start, so a write in the
    # handler at 64 + n - 1 shows from line n; a colour shows at once (C-4), from a column of line n - 1. --
    s = base("line-scroll-x", "COMPARE", ["V-5", "V-23"],
             note="the horizontal scroll from five lines, across the map's edge: held rows match; Beetle PCE expected to "
                  "take each from line n, the rows around it as the engine's")
    s.bg_tiles(128, zero=0.3); s.bg_map(64, 32); s.bg(scroll=(17, 9))
    s.spr_cells(32); s.random_sprites(12, [(16, 16), (32, 32)])
    for n, v in ((40, 300), (81, 1000), (122, 5), (163, 513), (204, 0)):
        s.at(n, [("vdc", BXR, v)], [(L_SCROLL_X, v)])
    out.append(s)

    s = base("line-scroll-y", "COMPARE", ["V-5", "V-23"],
             note="the vertical scroll from four lines (V-5's value + 1): each strip held up to a whole-line offset, "
                  "expected 0; the engine held to its twin, the same rows by npce_layer's scroll v + 1 - n")
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 64); s.bg(scroll=(0, 20))
    for n, v in ((50, 300), (101, 7), (152, 511), (203, 100)):
        s.at(n, [("vdc", BYR, v)], [(L_SCROLL_Y, v)])
    s.shift = True
    t = base("line-scroll-y", "COMPARE", ["V-5"])        # its twin: the same tiles, map and palette (one seed)
    t.bg_tiles(128, zero=0.3); t.bg_map(32, 64); t.bg(scroll=(0, 7 + 1 - 101))
    s.twin = (t, [(PLACE[(0, 240)][3] + y,) * 2 for y in range(101 + WITNESS_AFTER, 152 - WITNESS_BEFORE)],
              "lines 103 to 149, from npce_line(101, NPCE_LINE_SCROLL_Y, 7)", "engine")
    out.append(s)

    s = base("line-palette", "COMPARE", ["C-4", "C-2", "C-3", "V-23"],
             note="the backdrop, the border, a layer entry and a sprite entry from three lines: held rows match; "
                  "Beetle PCE expected to show each from a column of line n - 1")
    s.bg_tiles(128, zero=0.4); s.bg_map(32, 32); s.bg(scroll=(3, 5))
    s.spr_cells(32); s.random_sprites(16, [(16, 16), (32, 32)])
    s.at(60, [("pal", 0, 0o157), ("pal", 256, 0o612)], [(L_PALETTE + 0, 0o157), (L_PALETTE + 256, 0o612)])
    s.at(120, [("pal", 16 * 3 + 5, 0o444), ("pal", 256 + 16 * 2 + 7, 0o033)],
         [(L_PALETTE + 16 * 3 + 5, 0o444), (L_PALETTE + 256 + 16 * 2 + 7, 0o033)])
    s.at(180, [("pal", 0, 0o700), ("pal", 256, 0o007), ("pal", 1, 0o070)],
         [(L_PALETTE + 0, 0o700), (L_PALETTE + 256, 0o007), (L_PALETTE + 1, 0o070)])
    out.append(s)

    s = base("line-palette-column", "COMPARE", ["C-4", "V-23"],
             note="the backdrop from column 128 of line 100, the border from column 262 of line 150 (npce_line_from): "
                  "held rows match; the engine's split at those columns checked; Beetle PCE's column recorded (C-4 OPEN), "
                  "expected on line 100 and 150 themselves (V-23 as [MAC-PCE])")
    s.palette[0], s.palette[256] = 0o070, 0o707
    s.bg_tiles(1, data=bytes(32)); s.bg_map(32, 32, entries=[BG_TILE0] * 1024); s.bg()
    s.at(101, [("pal", 0, 0o222)], [(L_PALETTE + 0, 0o222, 128, 100)])
    s.at(151, [("pal", 256, 0o555)], [(L_PALETTE + 256, 0o555, 262, 150)])
    s.columns = [(100, 128, 0o070, 0o222), (150, 262, 0o707, 0o555)]
    out.append(s)

    s = base("line-sprites-on", "COMPARE", ["V-16", "V-23"],
             note="the sprites off from line 70 to 149, the layer on: held rows match")
    s.bg_tiles(128, zero=0.4); s.bg_map(32, 32); s.bg(scroll=(9, 2))
    s.spr_cells(32); s.random_sprites(24, [(16, 16), (32, 32), (32, 64)])
    s.at(70, [("vdc", CR, 0x8C)], [(L_SPRITES_ON, 0)])
    s.at(150, [("vdc", CR, 0xCC)], [(L_SPRITES_ON, 1)])
    out.append(s)

    s = base("line-width", "COMPARE", ["V-8", "V-11", "V-23"],
             note="192 pixels from line 80 to 159 (the display width 23, its end 12, so the line keeps its length), "
                  "the sprites kept to it: held rows match, the border from 192 on")
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg(scroll=(4, 4))
    s.spr_cells(32); s.random_sprites(20, [(16, 16), (32, 32)])
    s.at(80, [("vdc", HDR, 0x0C17)], [(L_WIDTH, 192)])
    s.at(160, [("vdc", HDR, 0x041F)], [(L_WIDTH, 256)])
    out.append(s)

    s = base("line-border-left", "COMPARE", ["V-8", "V-9", "V-23"],
             note="the display start 4 (its end 2) from line 80 to 159: the picture 16 pixels to the right there "
                  "([HU-VDC]: the start in 8-pixel units), the border left of it: held rows match")
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg(scroll=(4, 4))
    s.spr_cells(32); s.random_sprites(20, [(16, 16), (32, 32)])
    s.at(80, [("vdc", HSR, 0x0402), ("vdc", HDR, 0x021F)], [(L_BORDER_LEFT, PLACE[(0, 240)][2] + 16)])
    s.at(160, [("vdc", HSR, 0x0202), ("vdc", HDR, 0x041F)], [(L_BORDER_LEFT, PLACE[(0, 240)][2])])
    out.append(s)

    for c in (1, 2):
        k = CLOCKS[c]
        s = base(f"line-pixel-width-c{c}", "COMPARE", ["C-5", "C-7", "V-8", "V-23"],
                 note=f"pixel clock {c} ({k['width']} pixels) from line 80 to 159, clock 0 elsewhere: a capture of "
                      f"{'1120' if c == 1 else '560'} x 243, each line's pixels repeated {'4, 3' if c == 1 else '2, 1'} "
                      f"times by its clock; each strip held up to a whole-line offset (Beetle PCE's lines, from a clock "
                      f"changed within a line, one television line higher: C-7 OPEN)" +
                      ("; on clock 1's lines the capture's last column, which Beetle PCE leaves unwritten (373 pixels x 3 "
                       "of 1120), is not held" if c == 1 else ""))
        s.shift = True
        if c == 1:
            s.cols = lambda y: 1119 if 80 <= y < 160 else None
        s.bg_tiles(128, zero=0.3); s.bg_map(64, 32); s.bg(scroll=(5, 3))
        s.spr_cells(32); s.random_sprites(16, [(16, 16), (32, 32)])
        s.at(80, [("vce", k["vce"]), ("vdc", HSR, k["hsr"]), ("vdc", HDR, k["hdr"])],
             [(L_PIXEL_WIDTH, c), (L_WIDTH, k["width"]), (L_BORDER_LEFT, PLACE[(c, 240)][2])])
        k0 = CLOCKS[0]
        s.at(160, [("vce", k0["vce"]), ("vdc", HSR, k0["hsr"]), ("vdc", HDR, k0["hdr"])],
             [(L_PIXEL_WIDTH, 0), (L_WIDTH, 256), (L_BORDER_LEFT, PLACE[(0, 240)][2])])
        out.append(s)

    # -- DOCUMENT: held to the document, Beetle PCE expected to differ --
    s = base("layer-off-sprites", "DOCUMENT", ["V-6"],
             note="the layer off, the sprites on: the backdrop shows under them (SETTLED; Beetle PCE: the border)")
    s.palette[0], s.palette[256] = 0o070, 0o707
    s.bg_tiles(64, zero=0.2); s.bg_map(32, 32)
    s.spr_cells(32)
    for k in range(6):                      # in the middle, away from the top left the reading looks at
        s.sprite(100 + 40 * (k % 3), 140 + 40 * (k // 3), 32, 32, SPR_CELL0 + 4 * k, pal=k)
    s.analyse = analyse_under_sprites
    out.append(s)

    s = base("line-layer-off", "DOCUMENT", ["V-6", "V-23"],
             note="the layer off from line 100 to 159, the sprites on: the backdrop under them (SETTLED), Beetle PCE "
                  "expected to show the border there; the rest held")
    s.palette[0], s.palette[256] = 0o070, 0o707
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(32)
    for k in range(6):
        s.sprite(60 + 50 * (k % 3), 150 + 40 * (k // 3), 32, 32, SPR_CELL0 + 4 * k, pal=k)
    s.at(100, [("vdc", CR, 0x4C)], [(L_LAYER_ON, 0)])
    s.at(160, [("vdc", CR, 0xCC)], [(L_LAYER_ON, 1)])
    s.doc_lines = list(range(100 + WITNESS_AFTER, 160 - WITNESS_BEFORE))
    s.doc_pixel = lambda o, e, b=steps9(0o707), k=steps9(0o070): o == b and e == k
    out.append(s)

    s = base("four-colour-by-line", "DOCUMENT", ["V-7", "V-23"],
             note="planes 2-3 from line 100 to 169, 0-1 elsewhere ([HU-VDC]: the choice from the next line); Beetle PCE "
                  "takes it once a picture (vdc.cpp MWR_cache, at the vertical sync), so expected to show planes 0-1 "
                  "throughout: its lines there equal to the engine's twin with planes 0-1")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg(planes=PLANES_01)
    s.mwr |= 0x03
    s.at(100, [("vdc", MWR, s.mwr | 0x80)], [(L_PLANES, PLANES_23)])
    s.at(170, [("vdc", MWR, s.mwr)], [(L_PLANES, PLANES_01)])
    s.doc_lines = list(range(100 + WITNESS_AFTER, 170 - WITNESS_BEFORE))
    s.doc_pixel = lambda o, e: True
    t = base("four-colour-by-line", "DOCUMENT", ["V-7"])
    t.bg_tiles(128, zero=0.2); t.bg_map(32, 32); t.bg(planes=PLANES_01)
    s.twin = (t, [(PLACE[(0, 240)][3] + y,) * 2 for y in s.doc_lines], "lines 102 to 167 with planes 0-1", "oracle")
    out.append(s)

    # -- WITNESS: OPEN or UNSOURCED, recorded with no verdict --
    for sm in (1, 2, 3):
        s = base(f"two-plane-sm{sm}", "WITNESS", ["V-17"],
                 note=f"the sprite reading setting {sm}: which setting gives two-plane sprites is OPEN")
        s.palette[0] = 0
        s.spr_cells(16, zero=0.0, cells=b"".join(planar16([[6] * 16] * 16) for _ in range(16)))   # planes 1 and 2: 2 by planes 0-1, 1 by 2-3
        s.mwr |= sm << 2
        s.sprite(64, 100, 16, 16, SPR_CELL0, pal=1, plane_bit=0)
        s.sprite(128, 100, 16, 16, SPR_CELL0 + 1, pal=1, plane_bit=1)
        s.analyse = analyse_two_plane
        out.append(s)

    s = base("line-limit", "WITNESS", ["V-18", "V-19"],
             note="24 sprites of 16 on the same lines: how many Beetle PCE shows (the console's count OPEN in its numbers)")
    s.palette[0] = 0
    s.spr_cells(1, cells=planar16([[1] * 16] * 16))
    for k in range(24):
        s.sprite(32 + 10 * k, 120, 16, 16, SPR_CELL0, pal=k % 15 + 1)
    for p in range(16):
        s.palette[256 + 16 * p + 1] = 0o700 | (p + 1) % 8 << 3 | 1
    s.analyse = analyse_line_limit
    out.append(s)

    s = base("grey", "WITNESS", ["C-8"], note="the colour burst off: the greys are UNSOURCED")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg()
    s.grey = 1
    s.analyse = analyse_grey
    out.append(s)

    s = base("vce-bit-2-set", "WITNESS", ["C-9"], seed="vce-bit-2", note="vce-bit-2's picture with bit 2 set, as the card")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg()
    out.append(s)
    s = base("vce-bit-2", "WITNESS", ["C-9"], note="the colour encoder's bit 2 cleared (the card sets it): OPEN what it does")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg()
    s.vce_xor = 0x04
    s.analyse = analyse_against("vce-bit-2-set")
    out.append(s)

    s = base("line-blank", "WITNESS", ["V-16", "V-23"],
             note="the layer and the sprites off from line 100 to 139: the backdrop or the border there is OPEN; Beetle "
                  "PCE expected (vdc.cpp: both off fills 0) to show the backdrop")
    s.palette[0], s.palette[256] = 0o070, 0o707
    s.bg_tiles(128, zero=0.3); s.bg_map(32, 32); s.bg()
    s.spr_cells(32); s.random_sprites(12, [(16, 16), (32, 32)])
    s.at(100, [("vdc", CR, 0x0C)], [(L_BLANK, 1)])
    s.at(140, [("vdc", CR, 0xCC)], [(L_BLANK, 0)])
    s.analyse = analyse_lines_colour(range(102, 138), "the picture's columns")
    out.append(s)

    s = base("line-grey", "WITNESS", ["C-8", "V-23"],
             note="the colour burst off from line 100 to 139: the greys are UNSOURCED; recorded whether Beetle PCE takes "
                  "it by line")
    s.bg_tiles(128, zero=0.2); s.bg_map(32, 32); s.bg()
    s.at(100, [("vce", CLOCKS[0]["vce"] | 0x80)], [(L_GREY, 1)])
    s.at(140, [("vce", CLOCKS[0]["vce"])], [(L_GREY, 0)])
    s.analyse = analyse_grey_lines
    out.append(s)

    s = base("psg-tone", "WITNESS", ["P-1", "P-2", "P-3", "P-5"],
             note="voice 1 playing a 32-step wave at period 256, every volume at its top: what the PSG's standard holds "
                  "it to is decision D, open")
    wave = [round(15.5 + 15.5 * __import__("math").sin(2 * 3.141592653589793 * k / 32)) for k in range(32)]
    s.psg(0, 0); s.psg(1, 0xFF)                     # voice 1 selected; the PSG's balance at its top
    s.psg(2, 0x00); s.psg(3, 0x01)                  # period 256 (P-2)
    s.psg(4, 0x40); s.psg(4, 0x00)                  # off and direct, then off: the step counter at the first (P-3)
    for v in wave:
        s.psg(6, v)
    s.psg(5, 0xFF)                                  # the voice's balance at its top (P-5)
    s.psg(4, 0x9F)                                  # on, level 31
    s.sound = ["psg_balance 15 15", f"psg_wave 0 {bytes(wave).hex()}", "psg_period 0 256",
               "psg_volume 0 31 15 15", "psg_mode 0 1"]
    s.analyse = analyse_sound
    out.append(s)
    return out


PLANT = "tiles-map"             # --prove plants one texel in this scene's ROM
LINE_PLANT = "line-scroll-x"    # and with --player a fault by line in this scene's file: its first change's value + 3


# ---- the readings of WITNESS and DOCUMENT scenes ----

def bbox(ppm, c):
    w, h, px = ppm
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            if px[(y * w + x) * 3:(y * w + x) * 3 + 3] == c:
                xs.append(x); ys.append(y)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def analyse_placement(s, ppm, ctx):
    w, h, px = ppm
    back, border = rgb(s.palette[0]), rgb(s.palette[256])
    b = bbox(ppm, back)
    others = sum(1 for k in range(0, len(px), 3) if px[k:k + 3] not in (back, border))
    if not b:
        return "no backdrop seen"
    x0, y0, x1, y1 = b
    inside = all(pixel(ppm, x, y) == back for y in range(y0, y1 + 1) for x in range(x0, x1 + 1))
    return (f"capture {w} x {h}; backdrop {x1 - x0 + 1} x {y1 - y0 + 1} at ({x0}, {y0}), solid {inside}; "
            f"border elsewhere; {others} pixels of neither")


def analyse_under_sprites(s, ppm, ctx):
    back, border = rgb(s.palette[0]), rgb(s.palette[256])
    clk = CLOCKS[s.clock]
    w, h, left, top = PLACE.get((s.clock, s.height), (clk["width"], s.height, 0, 0))
    c = pixel(ppm, left + 2, top + 2)
    what = "the backdrop (entry 0), as the document" if c == back else \
        "the border (entry 256), against the document" if c == border else f"#{c.hex()}"
    return f"the picture's top left, where no sprite is: {what}"


def analyse_two_plane(s, ppm, ctx):
    clk = CLOCKS[s.clock]
    w, h, left, top = PLACE.get((s.clock, s.height), (clk["width"], s.height, 0, 0))
    res = []
    for x, bit in ((64, 0), (128, 1)):
        c = pixel(ppm, left + x - 32 + 4, top + 100 - 64 + 4)
        res.append(f"pattern bit 0 = {bit}: texel 6 shows entry {entry_of(s, c)}")
    res.append("(entry 278: all four planes; 274: planes 0-1; 273: planes 2-3)")
    return "; ".join(res)


def analyse_line_limit(s, ppm, ctx):
    clk = CLOCKS[s.clock]
    w, h, left, top = PLACE.get((s.clock, s.height), (clk["width"], s.height, 0, 0))
    shown = [k for k in range(24) if pixel(ppm, left + 10 * k + 7, top + 120 - 64 + 4) == rgb(s.palette[256 + 16 * (k % 15 + 1) + 1])]
    return f"{len(shown)} of 24 sprites seen on the line, the first {len(shown)}: {shown == list(range(len(shown)))}"


def analyse_grey(s, ppm, ctx):
    w, h, px = ppm
    grey = all(px[k] == px[k + 1] == px[k + 2] for k in range(0, len(px), 3))
    levels = sorted({px[k] for k in range(0, len(px), 3)})
    return f"every pixel grey: {grey}; {len(levels)} levels seen, from {levels[0]} to {levels[-1]}"


def analyse_against(other):
    def f(s, ppm, ctx):
        o = ctx.get(other)
        if not o:
            return f"(run with {other})"
        why = cmp.compare(ctx["path"], o)
        return f"against {other}: {'the same picture' if not why else why}"
    return f


def steps9(grb9):
    """a 9-bit colour as compare.rows_9bit gives a pixel: its red, green and blue steps"""
    return bytes([grb9 >> 3 & 7, grb9 >> 6 & 7, grb9 & 7])


def analyse_lines_colour(lines, what):
    def f(s, ppm, ctx):
        clk = CLOCKS[s.clock]
        w, h, left, top = PLACE.get((s.clock, s.height), (clk["width"], s.height, 0, 0))
        back, border = rgb(s.palette[0]), rgb(s.palette[256])
        n = {"backdrop": 0, "border": 0, "other": 0}
        for y in lines:
            for x in range(left, left + clk["width"]):
                c = pixel(ppm, x, top + y)
                n["backdrop" if c == back else "border" if c == border else "other"] += 1
        return (f"lines {min(lines)} to {max(lines)}, {what}: {n['backdrop']} pixels the backdrop (entry 0), "
                f"{n['border']} the border (entry 256), {n['other']} neither")
    return f


def analyse_grey_lines(s, ppm, ctx):
    w, h, px = ppm
    top = PLACE[(0, 240)][3]
    def grey(y):
        return all(px[k] == px[k + 1] == px[k + 2] for k in range(y * w * 3, (y + 1) * w * 3, 3))
    g = [y - top for y in range(h) if top <= y < top + s.height and grey(y)]
    runs = []
    for y in g:
        if runs and runs[-1][1] == y - 1:
            runs[-1][1] = y
        else:
            runs.append([y, y])
    return "picture lines all grey: " + (", ".join(f"{a}-{b}" for a, b in runs) or "none")


def analyse_sound(s, ppm, ctx):
    """the tone's period, from the autocorrelation of the last half second of the left channel"""
    import array
    with open(ctx["sound"], "rb") as f:
        a = array.array("h", f.read())
    left, right = a[0::2], a[1::2]
    last = left[-22050:]
    mean = sum(last) / len(last)
    x = [v - mean for v in last]
    n = len(x) - 400
    corr = [sum(x[i] * x[i + lag] for i in range(0, n, 2)) for lag in range(400)]
    lag = max(range(40, 400), key=lambda k: corr[k])        # 110 Hz to 1,100 Hz
    d = [abs(p - q) for p, q in zip(left, right)]
    big = [i for i in range(len(d)) if d[i] > 4]
    diff = (f"by more than 4 only from sample {big[0]} to {big[-1]} ({(big[-1] - big[0]) * 1000 / 44100:.0f} ms from the "
            f"tone's start), then by at most {max(d[big[-1] + 1:])}") if big else f"by at most {max(d)}"
    return (f"{len(left)} stereo samples at 44,100 Hz; the last half second from {min(last)} to {max(last)}, mean "
            f"{mean:.1f}; period {lag} samples, {44100 / lag:.1f} Hz (P-2: 111,861 / 256 = 437.0 Hz); "
            f"left and right differ {diff}")


# ---- running ----

def rules_with_scenes(all_):
    seen = set()
    for s in all_:
        seen.update(s.rules)
    return seen


NO_SCENE = {
    "V-19": "overflow is a status read by a game, not a picture; line-limit records Beetle PCE's line count only",
    "V-20": "collision is a status read by a game; its timing is OPEN",
    "V-21": "retired (api.md 12); the ROMs set its auto-repeat so every picture has the table",
    "V-22": "retired: video memory and its copies",
    "V-24": "retired: a picture shorter than the frame",
    "C-6": "pixel shape: not in a capture at the console's size",
    "C-10": "retired: smears from writing colours during the display",
    "C-11": "retired: composite blending",
    "S-1..S-5": "SuperGrafx: needs the core in its SuperGrafx mode (a ROM named .sgx); stage 5",
    "P-4, P-6..P-10": "the PSG beyond one tone: decision D is open (stage 6)",
    "A-1..A-8": "ADPCM: needs the CD unit, which in Beetle PCE needs a System Card image and a disc image (stage 7)",
    "I-1..I-6": "input: not a picture (stage 8)",
    "B-1..B-3": "backup memory (stage 8)",
    "T-1": "the timer: the music code's tick (stage 6)",
}


def judge_lines(s, oracle, shot):
    """A scene with changes by line, on the engine: (what fails, or None; the reading). The rows held are the margins'
    and the picture lines away from each change; with `shift`, each strip's rows up to a whole-line offset d of -2 to
    2 (the oracle's row y against the engine's y - d), d recorded; the WITNESS rows around each change are recorded
    as they are; DOCUMENT lines are checked pixel by pixel by the document's rule"""
    w, h, ro = cmp.rows_9bit(oracle, cmp.BEETLE_LEVELS)
    _, _, re_ = cmp.rows_9bit(shot, cmp.ENGINE_LEVELS, 0xFF)
    clk = CLOCKS[s.clock]
    _, _, left, top = PLACE.get((s.clock, s.height), (clk["width"], s.height, 0, 0))
    wit = set(s.witness_lines())
    doc = set(s.doc_lines or [])
    held_lines = [y for y in range(s.height) if y not in wit and y not in doc]
    margins = [r for r in range(h) if not top <= r < top + s.height]
    fails, notes = [], []
    def check(pairs, what):
        why = cmp.compare_rows_9bit(oracle, cmp.BEETLE_LEVELS, shot, cmp.ENGINE_LEVELS, pairs)
        if why:
            fails.append(f"{what}: {why}")
        return why is None
    check([(r, r) for r in margins], "the margins")
    def pair(ya, yb):
        n = s.cols(yb - top) if s.cols else None
        return (ya, yb) if n is None else (ya, yb, n)
    if not s.shift:
        check([pair(top + y, top + y) for y in held_lines], "the rows held")
    else:
        edges = [0] + s.boundaries() + [s.height]
        ds = []
        for a_, b_ in zip(edges, edges[1:]):
            ys = [y for y in held_lines if a_ <= y < b_]
            if not ys:
                continue
            found = None
            for d in (0, -1, 1, -2, 2) if a_ else (0,):
                pairs = [pair(top + y, top + y - d) for y in ys]
                if cmp.compare_rows_9bit(oracle, cmp.BEETLE_LEVELS, shot, cmp.ENGINE_LEVELS, pairs) is None:
                    found = d
                    break
            if found is None:
                check([pair(top + y, top + y) for y in ys], f"the strip from line {a_}, at no offset of -2 to 2")
                ds.append(f"{a_}: none")
            else:
                ds.append(f"{a_}: {found:+d}")
        notes.append("each strip's offset (the oracle's line y shows the engine's y - d): " + ", ".join(ds))
    if doc:
        bad = 0
        for y in sorted(doc):
            a_, b_ = ro[top + y], re_[top + y]
            for k in range(0, len(a_), 3):
                if a_[k:k + 3] != b_[k:k + 3] and not s.doc_pixel(a_[k:k + 3], b_[k:k + 3]):
                    bad += 1
        n = sum(cmp.row_diff(ro[top + y], re_[top + y])[0] for y in doc)
        notes.append(f"lines {min(doc)} to {max(doc)}, the document's: {n} pixels differ from the oracle, "
                     f"{bad} of them not as the document says")
        if bad:
            fails.append(f"{bad} pixels of the document's lines differ otherwise than the document says")
        if not n:
            notes.append("the oracle agrees with the document there: look at it")
    # a change from a column of a line (npce_line_from): the engine's line the old colour left of it and the new from it;
    # the column the oracle's colour changed at, recorded
    for line, col, old, new in getattr(s, "columns", []):
        e, o = re_[top + line], ro[top + line]
        wrong = sum(1 for x in range(w) if e[3 * x:3 * x + 3] == (steps9(new) if x < left + col else steps9(old)))
        if wrong:
            fails.append(f"line {line}: {wrong} pixels of the engine's not as npce_line_from's column {col} gives")
        xs = [x for x in range(w) if o[3 * x:3 * x + 3] == steps9(new)]
        notes.append(f"line {line}, the engine's split at column {col}: {'as given' if not wrong else 'NOT as given'}; "
                     f"the oracle's new colour on it " + (f"from x {xs[0]} (column {xs[0] - left})" if xs else "nowhere"))
    # what the oracle shows at each change, against the engine's lines as the scene gives them
    for n in s.boundaries():
        seen = []
        for y in range(n - WITNESS_BEFORE, n + WITNESS_AFTER):
            if not 0 <= y < s.height:
                continue
            d, x0, x1 = cmp.row_diff(ro[top + y], re_[top + y])
            seen.append(f"{y} same" if not d else f"{y} {d}px at x {x0}-{x1}")
        notes.append(f"at {n}: " + ", ".join(seen))
    return ("; ".join(fails) or None), "; ".join(notes)


def run_twin(a, s, od, shot, oracle, size):
    """the scene's twin (the same picture by other calls) on the engine, whose rows given must equal exactly the
    scene's own engine rows (`against` "engine": the API's own rule, held on the engine) or the oracle's ("oracle":
    what the document says Beetle PCE shows)"""
    twin, pairs, what, against = s.twin
    td = os.path.join(od, "twin")
    _, scene = twin.build(td)
    tshot = os.path.join(td, "000000.ppm")
    if os.path.exists(tshot):
        os.remove(tshot)
    env = dict(os.environ, RR_SIZE=size, SCENE_ASPECT="-1")
    run([a.player, "--headless", "--updates", "1", "--scene", scene, "--shots", td], env=env)
    if not os.path.exists(tshot):
        return "the twin made no picture"
    if against == "engine":
        why = cmp.compare_rows_9bit(shot, cmp.ENGINE_LEVELS, tshot, cmp.ENGINE_LEVELS, pairs)
        return f"FAIL the engine against its twin ({what}): {why}" if why else f"the engine equals its twin ({what})"
    why = cmp.compare_rows_9bit(oracle, cmp.BEETLE_LEVELS, tshot, cmp.ENGINE_LEVELS, pairs)
    return f"FAIL the oracle against the engine's twin ({what}): {why}" if why else \
        f"the oracle equals the engine's twin ({what})"


def run_oracle(a, rom, od, tag):
    d = os.path.join(od, tag)
    os.makedirs(d, exist_ok=True)
    sound = os.path.join(d, "sound.raw")
    run([a.oracle, "--core", a.core, "--rom", rom, "--frames", str(FRAMES), "--shot", f"{SHOT2},{FRAMES}",
         "--out", d, "--sound", sound])
    return os.path.join(d, f"frame_{FRAMES}.ppm"), os.path.join(d, f"frame_{SHOT2}.ppm"), sound


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--oracle")
    ap.add_argument("--core")
    ap.add_argument("--player")
    ap.add_argument("--out")
    ap.add_argument("--only", default="")
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    all_ = scenes()
    if a.list:
        for s in all_:
            print(f"{s.kind:8} {s.name:24} {' '.join(s.rules):24} {s.note}")
        print("\nrules with no scene yet:")
        for k, why in NO_SCENE.items():
            print(f"  {k:14} {why}")
        return 0
    if not (a.oracle and a.core and a.out):
        ap.error("--oracle, --core and --out are needed")
    only = set(filter(None, a.only.split(",")))
    if a.prove:
        s = next(x for x in all_ if x.name == PLANT)
        od = os.path.join(a.out, "prove")
        rom, _ = s.build(os.path.join(od, "clean"))
        clean, _, _ = run_oracle(a, rom, od, "clean-run")
        rom, _ = s.build(os.path.join(od, "planted"), plant=True)
        planted, _, _ = run_oracle(a, rom, od, "planted-run")
        why = cmp.compare(clean, planted)
        print(f"{'FAIL' if why else 'same'} {PLANT}, one texel planted in its ROM: {why or 'no difference found'}")
        ok = bool(why)
        if a.player:
            # the same texel planted in the engine's input, its scene file, played and held to the clean ROM's picture
            _, scene = s.build(os.path.join(od, "engine"))
            with open(scene) as f:
                text = f.read().split("\n")
            k = next(i for i, l in enumerate(text) if l.startswith("tiles 1 "))
            m = next(l for l in text if l.startswith("map 1 "))
            first = int(m.split()[4][0:4][2:4] + m.split()[4][0:4][0:2], 16)        # the top left map word
            f_ = text[k].split()
            data = bytearray(bytes.fromhex(f_[6]))
            data[((first & 0xFFF) - BG_TILE0) * 32] ^= 0x80                            # plane 0, first row, leftmost texel
            f_[6] = data.hex()
            text[k] = " ".join(f_)
            planted_scene = os.path.join(od, "engine", PLANT + "-planted.scene")
            with open(planted_scene, "w") as f:
                f.write("\n".join(text))
            w, h, _ = cmp.read_ppm(clean)
            env = dict(os.environ, RR_SIZE=f"{w}x{h}", SCENE_ASPECT="-1")
            for tag, sc in (("clean", scene), ("planted", planted_scene)):
                sd = os.path.join(od, "engine", tag)
                os.makedirs(sd, exist_ok=True)
                shot = os.path.join(sd, "000000.ppm")
                if os.path.exists(shot):
                    os.remove(shot)
                run([a.player, "--headless", "--updates", "1", "--scene", sc, "--shots", sd], env=env)
                why = cmp.compare_9bit(clean, cmp.BEETLE_LEVELS, shot, cmp.ENGINE_LEVELS) if os.path.exists(shot) else "no picture"
                if tag == "clean":
                    print(f"{'FAIL' if why else 'same'} {PLANT}, its scene file on the engine: {why or 'matches the oracle'}")
                    ok = ok and not why
                else:
                    print(f"{'FAIL' if why else 'same'} {PLANT}, one texel planted in its scene file: {why or 'no difference found'}")
                    ok = ok and bool(why)
            # a fault by line on the engine's side: one change's value moved by 3 pixels in the scene file
            s = next(x for x in all_ if x.name == LINE_PLANT)
            ld = os.path.join(od, "line")
            rom, scene = s.build(ld)
            oracle, _, _ = run_oracle(a, rom, ld, "run")
            with open(scene) as f:
                text = f.read().split("\n")
            k = next(i for i, l in enumerate(text) if l.startswith("line "))
            f_ = text[k].split()
            f_[3] = str(int(f_[3]) + 3)
            planted_line = " ".join(f_)
            text[k] = planted_line
            planted_scene = os.path.join(ld, LINE_PLANT + "-planted.scene")
            with open(planted_scene, "w") as f:
                f.write("\n".join(text))
            w, h, _ = cmp.read_ppm(oracle)
            env = dict(os.environ, RR_SIZE=f"{w}x{h}", SCENE_ASPECT="-1")
            for tag, sc in (("clean", scene), ("planted", planted_scene)):
                sd = os.path.join(ld, tag)
                os.makedirs(sd, exist_ok=True)
                shot = os.path.join(sd, "000000.ppm")
                if os.path.exists(shot):
                    os.remove(shot)
                run([a.player, "--headless", "--updates", "1", "--scene", sc, "--shots", sd], env=env)
                why = judge_lines(s, oracle, shot)[0] if os.path.exists(shot) else "no picture"
                if tag == "clean":
                    print(f"{'FAIL' if why else 'same'} {LINE_PLANT}, its scene file on the engine: {why or 'holds'}")
                    ok = ok and not why
                else:
                    print(f"{'FAIL' if why else 'same'} {LINE_PLANT}, '{planted_line}' planted in its scene file: "
                          f"{why or 'no difference found'}")
                    ok = ok and bool(why)
        print("(prove: the planted scene must fail" + (", and the clean one on the engine match)" if a.player else ")"))
        return 0 if ok else 1
    bad = 0
    ctx = {}
    for s in all_:
        if only and s.name not in only:
            continue
        od = os.path.join(a.out, s.name)
        rom, scene = s.build(od)
        p1, p1b, snd1 = run_oracle(a, rom, od, "run1")
        p2, _, snd2 = run_oracle(a, rom, od, "run2")
        same = cmp.compare(p1, p2) or cmp.compare(snd1, snd2)
        steady = cmp.compare(p1, p1b)
        ctx[s.name] = p1
        ppm = cmp.read_ppm(p1)
        status = []
        if same:
            bad += 1
            status.append(f"two runs differ: {same}")
        if steady:
            status.append(f"frames {SHOT2} and {FRAMES} differ: {steady}")
        reading = ""
        if s.analyse:
            reading = s.analyse(s, ppm, dict(ctx, path=p1, sound=snd1))
        engine = "engine not run (no --player)" if not a.player else "engine not run (WITNESS)"
        if a.player and s.kind != "WITNESS":
            w, h = ppm[0], ppm[1]
            env = dict(os.environ, RR_SIZE=f"{w}x{h}", SCENE_ASPECT="-1")
            shot = os.path.join(od, "000000.ppm")
            if os.path.exists(shot):
                os.remove(shot)                 # a shot from an earlier run is no picture of this one
            run([a.player, "--headless", "--updates", "1", "--scene", scene, "--shots", od], env=env)
            shot = os.path.join(od, "000000.ppm")
            if not os.path.exists(shot):
                engine = "the engine made no picture"
                if s.kind == "COMPARE":
                    bad += 1
            else:
                # in the console's 9-bit colours: the two makers' levels for a 3-bit step differ by choice, not by rule
                # (hardware-rules.md C-1, UNSOURCED; the engine's is OPEN for the maintainer)
                why = cmp.compare_9bit(p1, cmp.BEETLE_LEVELS, shot, cmp.ENGINE_LEVELS)
                if s.entries:
                    why, lread = judge_lines(s, p1, shot)
                    reading = lread + ("; " + reading if reading else "")
                    if s.twin:
                        t = run_twin(a, s, od, shot, p1, f"{w}x{h}")
                        reading += "; " + t
                        if t.startswith("FAIL") or t.startswith("the twin made"):
                            why = (why + "; " if why else "") + t
                if s.entries and s.kind == "DOCUMENT":
                    engine = f"FAIL: {why}" if why else "holds the rows held and the document's lines as it says"
                    bad += 1 if why else 0
                elif s.kind == "COMPARE":
                    engine = f"FAIL against the oracle: {why}" if why else "matches the oracle"
                    bad += 1 if why else 0
                else:
                    engine = f"differs from the oracle, as the document says: {why}" if why else \
                        "matches the oracle, where the document says the oracle differs: look at it"
        digest = hashlib.sha256(ppm[2]).hexdigest()[:12]
        print(f"{s.kind:8} {s.name:24} {ppm[0]}x{ppm[1]} {digest} runs {'same' if not same else 'DIFFER'}; "
              f"{engine}{'; ' + reading if reading else ''}{'; ' + '; '.join(status) if status else ''}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
