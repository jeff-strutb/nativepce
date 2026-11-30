#!/usr/bin/env python3
"""make_data.py: makes every file of Driftwood's data/ folder, from nothing but this script (Python 3, no packages).

    python3 examples/driftwood/make_data.py

What it writes, each the project's own, made here:
  font.bin      the game's font: 6 x 10 glyphs of its own drawing, in npce/font.h's form (a count, the codes, 20 bytes a
                glyph: 10 rows of two), read by the game and given to npce_font
  title.tiles   the title picture as 8 x 8 tiles in the console's planar form (NPCE_TILES_PLANAR), title.map its map as
                the console's 16-bit words (npce_map_write_pce), title.pal its 16 colours as 0xRRGGBB (npce_palette_write_rgb)
  music.flac    the music, 22,050 frames a second, mono: an intro and a loop that joins exactly (music.txt: the frame the
                loop starts at), encoded by this script's own FLAC encoder (fixed predictors, Rice coding)
  voices.adpcm  the narration and a page-turn chime, ADPCM by the console's rule, each clip from the decoder's start; voices.txt
                gives each clip's first code and its length in codes; they play at the console's rate 12 (about 8,022 a second)
  surf.pcm      the sea, 16-bit mono at 16,000 a second, four seconds that loop without a seam
  jingle.bin    a short tune in the PSG song player's format (npce/songs.h), its pointers from 0x8000
  tale.txt      the story: its pages, their pictures, their narration and their choices
"""
import math, os, random, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'data')

# ---------------------------------------------------------------------------------------------------------- the font
# Each glyph is 6 dots wide (5 drawn and a gap) and 10 tall: rows 0-6 above the baseline, 7-9 below it for descenders.
GLYPHS = {
    'A': '.###. #...# #...# ##### #...# #...# #...#', 'B': '####. #...# #...# ####. #...# #...# ####.',
    'C': '.###. #...# #.... #.... #.... #...# .###.', 'D': '####. #...# #...# #...# #...# #...# ####.',
    'E': '##### #.... #.... ####. #.... #.... #####', 'F': '##### #.... #.... ####. #.... #.... #....',
    'G': '.###. #...# #.... #.### #...# #...# .####', 'H': '#...# #...# #...# ##### #...# #...# #...#',
    'I': '.###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.', 'J': '..### ...#. ...#. ...#. #..#. #..#. .##..',
    'K': '#...# #..#. #.#.. ##... #.#.. #..#. #...#', 'L': '#.... #.... #.... #.... #.... #.... #####',
    'M': '#...# ##.## #.#.# #.#.# #...# #...# #...#', 'N': '#...# ##..# #.#.# #..## #...# #...# #...#',
    'O': '.###. #...# #...# #...# #...# #...# .###.', 'P': '####. #...# #...# ####. #.... #.... #....',
    'Q': '.###. #...# #...# #...# #.#.# #..#. .##.#', 'R': '####. #...# #...# ####. #.#.. #..#. #...#',
    'S': '.###. #...# #.... .###. ....# #...# .###.', 'T': '##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..',
    'U': '#...# #...# #...# #...# #...# #...# .###.', 'V': '#...# #...# #...# #...# #...# .#.#. ..#..',
    'W': '#...# #...# #...# #.#.# #.#.# #.#.# .#.#.', 'X': '#...# #...# .#.#. ..#.. .#.#. #...# #...#',
    'Y': '#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..', 'Z': '##### ....# ...#. ..#.. .#... #.... #####',
    'a': '..... ..... .###. ....# .#### #...# .####', 'b': '#.... #.... ####. #...# #...# #...# ####.',
    'c': '..... ..... .###. #.... #.... #...# .###.', 'd': '....# ....# .#### #...# #...# #...# .####',
    'e': '..... ..... .###. #...# ##### #.... .###.', 'f': '..##. .#..# .#... ###.. .#... .#... .#...',
    'g': '..... ..... .#### #...# #...# #...# .#### ....# #...# .###.',
    'h': '#.... #.... ####. #...# #...# #...# #...#', 'i': '..#.. ..... .##.. ..#.. ..#.. ..#.. .###.',
    'j': '...#. ..... ..##. ...#. ...#. ...#. ...#. ...#. #..#. .##..',
    'k': '#.... #.... #..#. #.#.. ##... #.#.. #..#.', 'l': '.##.. ..#.. ..#.. ..#.. ..#.. ..#.. .###.',
    'm': '..... ..... ##.#. #.#.# #.#.# #.#.# #.#.#', 'n': '..... ..... ####. #...# #...# #...# #...#',
    'o': '..... ..... .###. #...# #...# #...# .###.',
    'p': '..... ..... ####. #...# #...# #...# ####. #.... #.... #....',
    'q': '..... ..... .#### #...# #...# #...# .#### ....# ....# ....#',
    'r': '..... ..... #.##. ##..# #.... #.... #....', 's': '..... ..... .#### #.... .###. ....# ####.',
    't': '.#... .#... ###.. .#... .#... .#..# ..##.', 'u': '..... ..... #...# #...# #...# #..## .##.#',
    'v': '..... ..... #...# #...# #...# .#.#. ..#..', 'w': '..... ..... #...# #...# #.#.# #.#.# .#.#.',
    'x': '..... ..... #...# .#.#. ..#.. .#.#. #...#',
    'y': '..... ..... #...# #...# #...# #...# .#### ....# #...# .###.',
    'z': '..... ..... ##### ...#. ..#.. .#... #####',
    '0': '.###. #...# #..## #.#.# ##..# #...# .###.', '1': '..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.',
    '2': '.###. #...# ....# ...#. ..#.. .#... #####', '3': '####. ....# ....# .###. ....# ....# ####.',
    '4': '...#. ..##. .#.#. #..#. ##### ...#. ...#.', '5': '##### #.... ####. ....# ....# #...# .###.',
    '6': '..##. .#... #.... ####. #...# #...# .###.', '7': '##### ....# ...#. ..#.. .#... .#... .#...',
    '8': '.###. #...# #...# .###. #...# #...# .###.', '9': '.###. #...# #...# .#### ....# ...#. .##..',
    '.': '..... ..... ..... ..... ..... .##.. .##..', ',': '..... ..... ..... ..... ..... .##.. .##.. ..#.. .#...',
    '!': '..#.. ..#.. ..#.. ..#.. ..#.. ..... ..#..', '?': '.###. #...# ....# ...#. ..#.. ..... ..#..',
    "'": '..#.. ..#.. .#... ..... ..... ..... .....', '"': '.#.#. .#.#. ..... ..... ..... ..... .....',
    '-': '..... ..... ..... .###. ..... ..... .....', ':': '..... .##.. .##.. ..... .##.. .##.. .....',
    ';': '..... .##.. .##.. ..... .##.. .##.. ..#.. .#...', '(': '...#. ..#.. .#... .#... .#... ..#.. ...#.',
    ')': '.#... ..#.. ...#. ...#. ...#. ..#.. .#...', '/': '....# ....# ...#. ..#.. .#... #.... #....',
    '>': '.#... ..#.. ...#. ....# ...#. ..#.. .#...', ' ': '..... ..... ..... ..... ..... ..... .....',
}

def make_font():
    codes = sorted(ord(c) for c in GLYPHS)
    out = bytearray(struct.pack('<H', len(codes)))
    for c in codes:
        out += struct.pack('<H', c)
    for c in codes:
        rows = GLYPHS[chr(c)].split()
        glyph = bytearray(20)                       # 10 rows of two bytes: npce/font.h's height x 2
        for y, row in enumerate(rows):
            bits = sum(0x80 >> x for x, d in enumerate(row) if d == '#')
            glyph[y * 2] = bits
        out += glyph
    return bytes(out)

# ---------------------------------------------------------------------------------------------------------- the title
W, H = 256, 208
TITLE_RGB = [0x000000, 0x0B1030, 0x152050, 0x203070, 0x2E5890, 0x4A86B0, 0xF2EAC0, 0xC8C0A0,
             0x101418, 0x283038, 0x404A50, 0xE8E0D0, 0xB02828, 0xFFD860, 0x7090B0, 0x1E3A5A]

def title_pixel(x, y):
    """The title: a night sea, a moon, a lighthouse on a rock, its beam; an index into TITLE_RGB (0 the backdrop)."""
    horizon = 132
    lx, ltop = 186, 58
    # the lighthouse: a tapering tower with red bands and a lit lamp room
    half = 7 + (y - ltop) * 5 // 70
    if ltop <= y < ltop + 70 and abs(x - lx) <= half:
        band = ((y - ltop) // 12) % 2
        return 12 if band and y > ltop + 12 else 11
    if ltop - 12 <= y < ltop and abs(x - lx) <= 6:
        return 13 if y > ltop - 9 else 9
    if ltop - 16 <= y < ltop - 12 and abs(x - lx) <= 4 - (ltop - 12 - y):
        return 9
    # the beam, a wedge to the left of the lamp
    if x < lx - 6 and y < ltop + 20:
        d = (lx - x)
        if abs((y - (ltop - 6)) - d * 0.08) < 1.5 + d * 0.045:
            return 7 if (x + y) % 3 else 6
    # the rock under it
    rock = ltop + 70 + int(6 * math.sin(x * 0.11)) - max(0, abs(x - lx) - 26) // 2
    if y >= rock and y < horizon + 12 and abs(x - lx) < 60:
        return 8 if (x * 3 + y) % 7 else 9
    # the moon, with a darker sea of its own
    if (x - 52) ** 2 + (y - 30) ** 2 <= 15 ** 2:
        return 6 if (x - 47) ** 2 + (y - 26) ** 2 > 4 * 4 else 7
    if y < horizon:
        # the sky: bands darkest at the top, with stars
        if ((x * 73856093) ^ (y * 19349663)) % 151 == 0:
            return 11
        return [1, 1, 2, 2, 3][min(4, y * 5 // horizon)] if (x + y) % 2 or y % 26 else 2
    # the sea: bands of blue, the moon's path in it
    if abs(x - 52) < 10 + (y - horizon) // 3 and (x + y * 3) % 5 == 0:
        return 6
    if (y - horizon) % 6 == 0 and (x + y) % 9 < 5:
        return 14
    return 15 if y < horizon + 30 else 4 if (y // 3 + x // 9) % 7 == 0 else 15

def planar_tile(texels):
    """An 8 x 8 tile as the console's 16 words: rows' planes 0 and 1, then planes 2 and 3; the leftmost texel in bit 7."""
    words = []
    for pair in ((0, 1), (2, 3)):
        for r in range(8):
            lo = hi = 0
            for c in range(8):
                v = texels[r * 8 + c]
                lo |= ((v >> pair[0]) & 1) << (7 - c)
                hi |= ((v >> pair[1]) & 1) << (7 - c)
            words.append(lo | hi << 8)
    return struct.pack('<16H', *words)

def make_title():
    img = [[title_pixel(x, y) for x in range(W)] for y in range(H)]
    tiles, index, words = [], {}, []
    for ty in range(H // 8):
        for tx in range(W // 8):
            t = tuple(img[ty * 8 + r][tx * 8 + c] for r in range(8) for c in range(8))
            if t not in index:
                index[t] = len(tiles)
                tiles.append(t)
            words.append(index[t] | 1 << 12)        # palette 1
    data = b''.join(planar_tile(t) for t in tiles)
    return data, struct.pack('<%dH' % len(words), *words), b''.join(struct.pack('<I', c) for c in TITLE_RGB), len(tiles)

# ---------------------------------------------------------------------------------------------------------- FLAC
def crc8(data):
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c

CRC16 = []
for i in range(256):
    c = i << 8
    for _ in range(8):
        c = ((c << 1) ^ 0x8005) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    CRC16.append(c)

def crc16(data):
    c = 0
    for b in data:
        c = ((c << 8) & 0xFFFF) ^ CRC16[(c >> 8) ^ b]
    return c

class Bits:
    def __init__(self):
        self.out, self.acc, self.n = bytearray(), 0, 0
    def put(self, value, bits):
        self.acc = (self.acc << bits) | (value & ((1 << bits) - 1))
        self.n += bits
        while self.n >= 8:
            self.n -= 8
            self.out.append((self.acc >> self.n) & 0xFF)
        self.acc &= (1 << self.n) - 1
    def unary(self, q):                 # q zeros, then a one
        while q >= 24:
            self.put(0, 24)
            q -= 24
        self.put(1, q + 1)
    def align(self):
        if self.n:
            self.put(0, 8 - self.n)

def utf8_number(n):
    if n < 0x80:
        return bytes([n])
    out, bits = [], n
    for length in range(2, 7):
        if n < 1 << (5 * length + 1):
            break
    for _ in range(length - 1):
        out.insert(0, 0x80 | (bits & 0x3F))
        bits >>= 6
    out.insert(0, ((0xFF << (8 - length)) & 0xFF) | bits)
    return bytes(out)

FIXED = [lambda s, i: 0, lambda s, i: s[i - 1], lambda s, i: 2 * s[i - 1] - s[i - 2],
         lambda s, i: 3 * s[i - 1] - 3 * s[i - 2] + s[i - 3]]

def flac_frame(number, block):
    """One frame of one channel, 16 bits: the fixed predictor and Rice parameter that make it smallest."""
    best = None
    for order in range(4):
        if len(block) <= order:
            break
        res = [block[i] - FIXED[order](block, i) for i in range(order, len(block))]
        mean = sum(abs(r) for r in res) / max(1, len(res))
        k = max(0, min(14, int(math.log2(mean)) if mean >= 1 else 0))
        size = sum((((r << 1) ^ (r >> 63)) >> k) + 1 + k for r in res)
        if best is None or size < best[0]:
            best = (size, order, k, res)
    _, order, k, res = best
    b = Bits()
    b.put(0x3FFE, 14); b.put(0, 1); b.put(0, 1)               # sync, reserved, fixed block size
    b.put(0b0111, 4); b.put(0b0000, 4)                         # size: 16 bits at the end; the rate from STREAMINFO
    b.put(0b0000, 4); b.put(0b100, 3); b.put(0, 1)             # one channel; 16 bits; reserved
    for byte in utf8_number(number):
        b.put(byte, 8)
    b.put(len(block) - 1, 16)
    b.put(crc8(bytes(b.out)), 8)
    b.put(0, 1); b.put(0b001000 | order, 6); b.put(0, 1)       # a FIXED subframe, no wasted bits
    for i in range(order):
        b.put(block[i], 16)
    b.put(0, 2); b.put(0, 4); b.put(k, 4)                      # Rice, partition order 0, its parameter
    for r in res:
        u = (r << 1) ^ (r >> 63)
        b.unary(u >> k)
        if k:
            b.put(u & ((1 << k) - 1), k)
    b.align()
    b.put(crc16(bytes(b.out)), 16)
    return bytes(b.out)

def flac(samples, rate, block=4096):
    info = struct.pack('>HH', block, block) + b'\0\0\0' + b'\0\0\0'
    info += struct.pack('>Q', (rate << 44) | (0 << 41) | (15 << 36) | len(samples))
    info += b'\0' * 16
    out = bytearray(b'fLaC') + bytes([0x80]) + struct.pack('>I', len(info))[1:] + info
    for n, i in enumerate(range(0, len(samples), block)):
        out += flac_frame(n, samples[i:i + block])
    return bytes(out)

# ---------------------------------------------------------------------------------------------------------- the music
RATE = 22050
BAR = 2.0                                            # seconds: four beats at 120
INTRO_BARS, LOOP_BARS = 2, 8

def note_hz(n):
    return 440.0 * 2 ** ((n - 69) / 12)

# the loop's chords (MIDI notes) and its melody (start beat, note, beats), a bar each
CHORDS = [(50, 57, 62, 66), (47, 54, 59, 62), (43, 50, 55, 59), (45, 52, 57, 61)] * 2
MELODY = [
    [(0, 74, 1.5), (1.5, 73, 0.5), (2, 71, 2)], [(0, 69, 1), (1, 71, 1), (2, 66, 2)],
    [(0, 67, 1.5), (1.5, 69, 0.5), (2, 71, 1), (3, 74, 1)], [(0, 73, 3), (3, 76, 1)],
    [(0, 78, 1.5), (1.5, 76, 0.5), (2, 74, 2)], [(0, 71, 1), (1, 73, 1), (2, 74, 2)],
    [(0, 76, 1), (1, 74, 1), (2, 71, 1), (3, 67, 1)], [(0, 69, 3), (3, 73, 1)],
]

def events():
    """Every note as (start seconds, kind, note, seconds). The intro's last bar is the loop's last bar, note for note, so
    what follows the intro and what follows the loop's end are the same: the loop joins exactly (see make_music)."""
    ev = []
    def bar(start, b, melody=True):
        for n in CHORDS[b]:
            ev.append((start, 'pad', n, BAR))
        if melody:
            for beat, n, beats in MELODY[b]:
                ev.append((start + beat * 0.5, 'bell', n, beats * 0.5))
    for n in CHORDS[0]:                               # the intro's first bar: the first chord alone, rising
        ev.append((0.0, 'swell', n, BAR))
    bar(BAR, LOOP_BARS - 1)
    for rep in range(2):                              # the loop twice; the file keeps the second (make_music)
        for b in range(LOOP_BARS):
            bar(INTRO_BARS * BAR + (rep * LOOP_BARS + b) * BAR, b)
    return ev

def voice(kind, hz, seconds, t):
    """A note's value at t seconds after its start; 0 once it has died away (each dies within 0.5 s of its end)."""
    if kind == 'bell':
        if t > seconds + 0.5:
            return 0.0
        env = math.exp(-t * 3.0) * (1.0 if t < seconds else math.exp(-(t - seconds) * 12.0))
        return env * (math.sin(2 * math.pi * hz * t) + 0.3 * math.sin(2 * math.pi * hz * 2.01 * t)) * 0.22
    if t > seconds + 0.4:
        return 0.0
    attack = min(1.0, t / (1.6 if kind == 'swell' else 0.08))
    release = 1.0 if t < seconds else max(0.0, 1.0 - (t - seconds) / 0.4)
    ph = 2 * math.pi * hz * t
    return attack * release * (math.sin(ph) + 0.25 * math.sin(2 * ph) + 0.12 * math.sin(3 * ph)) * 0.055

def make_music():
    intro = int(INTRO_BARS * BAR * RATE)
    loop = int(LOOP_BARS * BAR * RATE)
    total = intro + 2 * loop + RATE
    mix = [0.0] * total
    for start, kind, n, seconds in events():
        s0, hz = int(round(start * RATE)), note_hz(n)
        for i in range(int((seconds + 0.5) * RATE)):
            if s0 + i < total:
                mix[s0 + i] += voice(kind, hz, seconds, i / RATE)
    # the file: the intro, then the loop's second pass. What follows the end of the file's loop (the end of the second
    # pass) is the start of the second pass, as after the first pass: the same last bar went before both, and nothing
    # rings longer than a bar. So the samples at the join are the ones the music would have had played straight on.
    kept = mix[:intro] + mix[intro + loop:intro + 2 * loop]
    pcm = [max(-32768, min(32767, int(round(v * 32767)))) for v in kept]
    return flac(pcm, RATE), intro, loop, pcm

# ---------------------------------------------------------------------------------------------------------- ADPCM
STEP = [16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
        190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
        1411, 1552]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]

def adpcm_step(x, i, code):
    """The console's rule (docs/hardware-rules.md A-2), as the engine decodes it."""
    ss = STEP[i]
    d = ss >> 3
    if code & 4: d += ss
    if code & 2: d += ss >> 1
    if code & 1: d += ss >> 2
    if code & 8: d = -d
    return (x + d) & 0xFFF, max(0, min(48, i + MOVE[code & 7]))

def adpcm(samples):
    """Codes for values -1 to 1, each chosen as the one whose decoded value is nearest; from the decoder's start."""
    x, i, codes = 2048, 0, []
    for s in samples:
        target = 2048 + s * 1900
        best = min(range(16), key=lambda c: abs(adpcm_step(x, i, c)[0] - target))
        x, i = adpcm_step(x, i, best)
        codes.append(best)
    if len(codes) % 2:
        codes.append(0)
    return bytes(codes[k] << 4 | codes[k + 1] for k in range(0, len(codes), 2)), len(codes)

ADPCM_RATE = 32087.5 / (16 - 12)
VOWELS = {'a': (730, 1090), 'e': (530, 1840), 'i': (300, 2200), 'o': (570, 840), 'u': (320, 900)}

def murmur(syllables, seed, pitch):
    """A voice that speaks no language: each syllable a breath of noise, then a vowel from a pulse through two resonances."""
    rnd = random.Random(seed)
    out = []
    state = [0.0] * 4
    for k, vowel in enumerate(syllables):
        if vowel == ' ':                        # a pause between phrases
            out.extend([0.0] * int(0.18 * ADPCM_RATE))
            continue
        f1, f2 = VOWELS[vowel]
        length = rnd.uniform(0.13, 0.22)
        n = int(length * ADPCM_RATE)
        f0 = pitch * (1.1 - 0.25 * k / len(syllables)) * rnd.uniform(0.94, 1.06)
        phase = 0.0
        coeffs = []
        for f, bw in ((f1, 90), (f2, 120)):
            r = math.exp(-math.pi * bw / ADPCM_RATE)
            coeffs.append((2 * r * math.cos(2 * math.pi * f / ADPCM_RATE), -r * r, 1 - r))
        for j in range(n):
            t = j / n
            env = min(1.0, t * 12) * min(1.0, (1 - t) * 6)
            phase += f0 / ADPCM_RATE
            pulse = 1.0 if phase >= 1 else 0.0
            phase -= int(phase)
            src = pulse * 2.0 + (rnd.uniform(-1, 1) * (1.0 if t < 0.15 else 0.05))
            v = 0.0
            for m, (a1, a2, g) in enumerate(coeffs):
                y = g * src + a1 * state[2 * m] + a2 * state[2 * m + 1]
                state[2 * m + 1], state[2 * m] = state[2 * m], y
                v += y
            out.append(max(-1.0, min(1.0, v * env * 0.6)))
        out.extend([0.0] * int(rnd.uniform(0.03, 0.08) * ADPCM_RATE))
    peak = max(abs(v) for v in out)
    return [v * 0.9 / peak for v in out]

def chime():
    n = int(0.45 * ADPCM_RATE)
    return [0.5 * math.exp(-j / ADPCM_RATE * 7) * (math.sin(2 * math.pi * 988 * j / ADPCM_RATE) +
                                                     0.6 * math.sin(2 * math.pi * 1319 * j / ADPCM_RATE)) for j in range(n)]

# ---------------------------------------------------------------------------------------------------------- the sea
def make_surf():
    rate, seconds = 16000, 4
    n = rate * seconds
    rnd = random.Random(7)
    noise = [rnd.uniform(-1, 1) for _ in range(n)]
    # a low pass run round the loop twice, so its state at the start is the one the end leaves: the loop has no seam
    y = 0.0
    out = [0.0] * n
    for rep in range(2):
        for i in range(n):
            y += 0.07 * (noise[i] - y)
            out[i] = y
    pcm = bytearray()
    for i in range(n):
        swell = 0.35 + 0.65 * math.sin(math.pi * i / n) ** 2      # one wave each loop, periodic
        pcm += struct.pack('<h', int(max(-32768, min(32767, out[i] * swell * 52000))))
    return bytes(pcm)

# ---------------------------------------------------------------------------------------------------------- the jingle
def make_jingle():
    """The song player's format (npce/songs.h): the song list at 0x8000, a header, two voices' tracks."""
    def notes(seq):
        out = bytearray()
        for octave, name, length in seq:
            if name is None:
                out += bytes([0x00, length])
            else:
                out += bytes([0xD0 + octave, (name + 1) << 4, length])
        return out
    C, D, E, Fs, G, A, B = 0, 2, 4, 6, 7, 9, 11
    lead = bytes([0xD0, 0x00, 0xDB, 120, 0xDD, 0xFF, 0xDC, 0x1F, 0xE5, 1, 0xE6, 0]) + notes(
        [(5, D, 24), (5, Fs, 24), (5, A, 24), (6, D, 72), (5, A, 24), (6, D, 120)]) + b'\xFF'
    bass = bytes([0xD0, 0x00, 0xDD, 0xFF, 0xDC, 0x1C, 0xE5, 0, 0xE6, 0]) + notes(
        [(3, D, 72), (3, A, 72), (3, D, 144)]) + b'\xFF'
    header_at = 0x8002
    lead_at = header_at + 5
    bass_at = lead_at + len(lead)
    data = struct.pack('<H', header_at) + bytes([0x03]) + struct.pack('<HH', lead_at, bass_at) + lead + bass
    return data

# ---------------------------------------------------------------------------------------------------------- the tale
TALE = """# Driftwood's story. A page: P its number, its picture, its narration's clip; T its text; then its two choices,
# each a line of C, the page it leads to and what it says (an ending has one choice, back to the start).
P 0 0 0
T The tide brought a green bottle to the foot of the lighthouse, and left it there in the wet sand.
C 1 Open it.
C 2 Give it back to the sea.
P 1 1 1
T Inside was a letter: "Whoever finds this, light the lamp at dusk. My boat is lost in the fog."
C 3 Light the lamp now.
C 4 Wait for dusk, and listen.
P 2 2 2
T The bottle rolled back into the waves. That night, a small boat's bell rang out in the fog.
C 3 Light the lamp.
C 4 Ring the tower's bell in reply.
P 3 3 3
T The beam swept the water. A little boat turned toward the light and came safely in. The end.
C 0 Begin again.
P 4 4 4
T Bell answered bell across the dark, until a lantern came bobbing to the jetty. The end.
C 0 Begin again.
"""

NARRATION = ['aoeiaouea io', 'eiaoueaoiae', 'oauieoaieua', 'aeiouaoeiua', 'ueaoiaeuoie']

def main():
    os.makedirs(OUT, exist_ok=True)
    def write(name, data):
        with open(os.path.join(OUT, name), 'wb') as f:
            f.write(data)
        print('%-13s %8d bytes' % (name, len(data)))
    write('font.bin', make_font())
    tiles, tmap, pal, count = make_title()
    write('title.tiles', tiles)
    write('title.map', tmap)
    write('title.pal', pal)
    print('  (%d distinct title tiles)' % count)
    music, intro, loop, pcm = make_music()
    write('music.flac', music)
    write('music.txt', ('%d %d\n' % (intro, loop)).encode())
    clips, table, at = bytearray(), [], 0
    for k, syllables in enumerate(NARRATION):
        data, codes = adpcm(murmur(syllables, 100 + k, 150 + 12 * k))
        table.append('narration%d %d %d' % (k, at, codes))
        clips += data
        at += codes
    data, codes = adpcm(chime())
    table.append('chime %d %d' % (at, codes))
    clips += data
    assert len(clips) <= 65536, 'the ADPCM must fit the console\'s 64 KB'
    write('voices.adpcm', bytes(clips))
    write('voices.txt', ('\n'.join(table) + '\n').encode())
    write('surf.pcm', make_surf())
    write('jingle.bin', make_jingle())
    write('tale.txt', TALE.encode())
    if '--wav' in sys.argv:        # the music as a WAV beside the data, for listening and for checking the encoder
        with open(os.path.join(HERE, 'build', 'music-check.wav'), 'wb') as f:
            body = struct.pack('<%dh' % len(pcm), *pcm)
            f.write(b'RIFF' + struct.pack('<I', 36 + len(body)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, RATE, RATE * 2, 2, 16) +
                    b'data' + struct.pack('<I', len(body)) + body)

if __name__ == '__main__':
    main()
