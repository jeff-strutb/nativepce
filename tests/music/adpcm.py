"""adpcm.py: the ADPCM rule as its documents give it, written here apart from the engine, and the vectors worked by
hand (plan stage 7, hardware-rules A-2).

The rule: Dialogic's "Dialogic ADPCM Algorithm" (application note 00-1366-001, 1988): the decoder's pseudocode (p. 5),
d = ss B2 + ss/2 B1 + ss/4 B0 + ss/8, negated when B3 is set, added to X; the step sizes (Table 2, p. 6, 49 of them,
16 to 1552) and the index's moves (Table 1: -1 for magnitudes 0 to 3, +2, +4, +6, +8 for 4 to 7); at reset, ss = 16
and X at half scale (p. 7); the high four bits of a byte first (p. 3). Its quotients are of whole numbers and X is a
whole 12-bit value, so each is taken whole (truncated): the reading the engine takes (docs/hardware-rules.md section 12, A-2). The MSM5205 has
no overflow protection (OKI 1987 data book, p. 24): the 12 bits wrap. Its converter takes 10 of the 12 bits (p. 21).
The encoder is Dialogic's (p. 4), for the round trip.
"""

STEP = [16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
        190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
        1411, 1552]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]


def decode(codes):
    """the 12-bit values, and the step's index after each code, from a play's start"""
    x, i, xs, idx = 2048, 0, [], []
    for c in codes:
        ss = STEP[i]
        d = ss // 8 + (ss if c & 4 else 0) + (ss // 2 if c & 2 else 0) + (ss // 4 if c & 1 else 0)
        x = (x - d if c & 8 else x + d) & 0xFFF
        i = min(48, max(0, i + MOVE[c & 7]))
        xs.append(x)
        idx.append(i)
    return xs, idx


def encode(signal):
    """Dialogic's encoder (p. 4) for 12-bit values 0-4095 (2048 the middle), its estimate kept by the decoder above"""
    x, i, codes = 2048, 0, []
    for s in signal:
        ss = STEP[i]
        d = s - x
        c = 8 if d < 0 else 0
        d = abs(d)
        if d >= ss:
            c |= 4
            d -= ss
        if d >= ss // 2:
            c |= 2
            d -= ss // 2
        if d >= ss // 4:
            c |= 1
        codes.append(c)
        x, i = step(x, i, c)
    return codes


def step(x, i, c):
    """one code: the new value and index"""
    ss = STEP[i]
    d = ss // 8 + (ss if c & 4 else 0) + (ss // 2 if c & 2 else 0) + (ss // 4 if c & 1 else 0)
    return (x - d if c & 8 else x + d) & 0xFFF, min(48, max(0, i + MOVE[c & 7]))


def pack(codes):
    """two codes a byte, the high four bits first (an odd count padded with code 0)"""
    c = list(codes) + ([0] if len(codes) % 2 else [])
    return bytes((c[k] << 4) | c[k + 1] for k in range(0, len(c), 2))


# ---- worked by hand from the rule above (not computed by it): each a play from its start, its codes, then for each
# code the 12-bit value X and the 10 bits the converter takes (X >> 2), with the step's index after it.
# The arithmetic for each line is in the comment beside it.
HAND = [
    # every code value from the start state (X 2048, ss 16: ss/8 = 2, ss/4 = 4, ss/2 = 8)
    ("code 0 from the start", [0x0], [(2050, 512, 0)]),     # +2; index -1 kept at 0
    ("code 1 from the start", [0x1], [(2054, 513, 0)]),     # +2+4
    ("code 2 from the start", [0x2], [(2058, 514, 0)]),     # +2+8
    ("code 3 from the start", [0x3], [(2062, 515, 0)]),     # +2+8+4
    ("code 4 from the start", [0x4], [(2066, 516, 2)]),     # +2+16; index +2
    ("code 5 from the start", [0x5], [(2070, 517, 4)]),     # +2+16+4; +4
    ("code 6 from the start", [0x6], [(2074, 518, 6)]),     # +2+16+8; +6
    ("code 7 from the start", [0x7], [(2078, 519, 8)]),     # +2+16+8+4; +8
    ("code 8 from the start", [0x8], [(2046, 511, 0)]),     # -2
    ("code 9 from the start", [0x9], [(2042, 510, 0)]),     # -6
    ("code A from the start", [0xA], [(2038, 509, 0)]),     # -10
    ("code B from the start", [0xB], [(2034, 508, 0)]),     # -14
    ("code C from the start", [0xC], [(2030, 507, 2)]),     # -18
    ("code D from the start", [0xD], [(2026, 506, 4)]),     # -22
    ("code E from the start", [0xE], [(2022, 505, 6)]),     # -26
    ("code F from the start", [0xF], [(2018, 504, 8)]),     # -30
    # the index to its top end and held there, and the 12 bits wrapping upward; then back down
    ("code 7 to the top, the wrap", [7] * 9 + [0] * 3, [
        (2078, 519, 8),      # ss 16: 16+8+4+2 = 30
        (2141, 535, 16),     # ss(8) 34: 34+17+8+4 = 63
        (2277, 569, 24),     # ss(16) 73: 73+36+18+9 = 136
        (2570, 642, 32),     # ss(24) 157: 157+78+39+19 = 293
        (3201, 800, 40),     # ss(32) 337: 337+168+84+42 = 631
        (462, 115, 48),      # ss(40) 724: 724+362+181+90 = 1357; 4558 wraps to 462
        (3372, 843, 48),     # ss(48) 1552: 1552+776+388+194 = 2910; index 56 kept at 48
        (2186, 546, 48),     # +2910 = 6282, wraps to 2186
        (1000, 250, 48),     # +2910 = 5096, wraps to 1000
        (1194, 298, 47),     # code 0, ss(48) 1552: +194
        (1370, 342, 46),     # ss(47) 1411: +176
        (1530, 382, 45),     # ss(46) 1282: +160
    ]),
    # the index at its bottom end: code 0 at index 0 keeps it at 0, so the code 4 after takes it to 2 and the 7 sees 19
    ("the index kept at 0", [4, 0, 0, 0, 0, 4, 7], [
        (2066, 516, 2),      # ss 16: +18
        (2068, 517, 1),      # ss(2) 19: +2
        (2070, 517, 0),      # ss(1) 17: +2
        (2072, 518, 0),      # ss 16: +2; index -1 kept at 0
        (2074, 518, 0),      # +2; kept at 0
        (2092, 523, 2),      # +18
        (2126, 531, 10),     # ss(2) 19: 19+9+4+2 = 34
    ]),
    # downward, the 12 bits wrapping below 0
    ("code F to the top, the wrap below 0", [0xF] * 9, [
        (2018, 504, 8),      # -30
        (1955, 488, 16),     # -63
        (1819, 454, 24),     # -136
        (1526, 381, 32),     # -293
        (895, 223, 40),      # -631
        (3634, 908, 48),     # -1357: -462 wraps to 3634
        (724, 181, 48),      # -2910
        (1910, 477, 48),     # -2910: -2186 wraps to 1910
        (3096, 774, 48),     # -2910: -1000 wraps to 3096
    ]),
    # a byte's high four bits first: 0x7F is 7 then F
    ("byte 7F: 7, then F", [7, 0xF], [
        (2078, 519, 8),      # +30
        (2015, 503, 16),     # ss(8) 34: -(34+17+8+4) = -63; F's magnitude 7 moves the index +8
    ]),
]


def check_hand():
    """the hand-worked values against the rule as written above: a disagreement is an error in one or the other"""
    bad = []
    for name, codes, want in HAND:
        xs, idx = decode(codes)
        for k, (x, ten, i) in enumerate(want):
            if (xs[k], xs[k] >> 2, idx[k]) != (x, ten, i):
                bad.append(f"{name}, code {k}: by hand {(x, ten, i)}, by the rule {(xs[k], xs[k] >> 2, idx[k])}")
    return bad
