#!/usr/bin/env python3
"""compare.py: two captures compared byte for byte, at the console's size (a pixel for a pixel, nothing scaled).

  compare.py A B          exit 0 when they are the same, 1 when they differ, 2 when one cannot be read

Pictures are binary PPMs (P6, 255): the first difference is reported as its pixel (x, y from the top left) with
both colours, and the count of pixels that differ; pictures of different sizes differ by their sizes and are not
compared further. Any other file (a sound capture) is compared as bytes: the first differing offset, and the count.

compare_9bit(A, LEVELS_A, B, LEVELS_B) compares two pictures in the console's own colours: each channel's byte is read
back to its 3-bit step through the levels that picture's maker shows the eight steps at (Beetle PCE's own, 36 a step;
the engine's, n x 255 / 7 rounded), a byte that is no level of its maker's counting as a difference wherever it is.
"""
import sys


def read_ppm(path):
    """(width, height, pixel bytes) of a binary PPM, or None if the file is not one"""
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"P6"):
        return None
    fields, i = [], 2
    while len(fields) < 3:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] not in (b"\n", b""):
                i += 1
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        fields.append(int(data[i:j]))
        i = j
    w, h, maxval = fields
    if maxval != 255:
        raise ValueError(f"{path}: only 8-bit PPMs are read")
    pixels = data[i + 1:]
    if len(pixels) != w * h * 3:
        raise ValueError(f"{path}: {len(pixels)} bytes of pixels for {w} x {h}")
    return w, h, pixels


def compare(a, b):
    """None when the two are the same, byte for byte; else what differs, first difference first"""
    pa, pb = read_ppm(a), read_ppm(b)
    if pa and pb:
        (wa, ha, xa), (wb, hb, xb) = pa, pb
        if (wa, ha) != (wb, hb):
            return f"sizes differ: {wa} x {ha} and {wb} x {hb}"
        if xa == xb:
            return None
        first, count = None, 0
        for k in range(0, len(xa), 3):
            if xa[k:k + 3] != xb[k:k + 3]:
                count += 1
                if first is None:
                    first = k // 3
        x, y = first % wa, first // wa
        ca, cb = xa[first * 3:first * 3 + 3].hex(), xb[first * 3:first * 3 + 3].hex()
        return f"first difference at pixel ({x}, {y}): #{ca} and #{cb}; {count} of {wa * ha} pixels differ"
    if bool(pa) != bool(pb):
        return "one is a picture and the other is not"
    with open(a, "rb") as f:
        xa = f.read()
    with open(b, "rb") as f:
        xb = f.read()
    if xa == xb:
        return None
    n = min(len(xa), len(xb))
    first = next((k for k in range(n) if xa[k] != xb[k]), n)
    count = sum(1 for k in range(n) if xa[k] != xb[k]) + abs(len(xa) - len(xb))
    return f"first difference at byte {first}; sizes {len(xa)} and {len(xb)}; {count} bytes differ"


# the eight levels each maker shows a channel's 3-bit step at (hardware-rules.md C-1: UNSOURCED for the console)
BEETLE_LEVELS = [36 * n for n in range(8)]
ENGINE_LEVELS = [n * 255 // 7 + (n * 255 % 7 >= 4) for n in range(8)]   # src/engine/picture.c shown(): OPEN


def compare_9bit(a, levels_a, b, levels_b):
    """None when the two are the same picture in 9-bit colours; else what differs, first difference first"""
    pa, pb = read_ppm(a), read_ppm(b)
    if not (pa and pb):
        return "not two pictures"
    (wa, ha, xa), (wb, hb, xb) = pa, pb
    if (wa, ha) != (wb, hb):
        return f"sizes differ: {wa} x {ha} and {wb} x {hb}"
    def table(levels, off):
        t = bytearray([off] * 256)          # no level: a sentinel of this picture's own, never equal to the other's
        for n, v in enumerate(levels):
            t[v] = n
        return bytes(t)
    ta, tb = xa.translate(table(levels_a, 0xFE)), xb.translate(table(levels_b, 0xFF))
    if ta == tb:
        return None
    first, count = None, 0
    for k in range(0, len(ta), 3):
        if ta[k:k + 3] != tb[k:k + 3]:
            count += 1
            if first is None:
                first = k // 3
    def nine(t, k):
        r, g, b = t[k * 3:k * 3 + 3]
        return "no level" if max(r, g, b) > 7 else f"grb {g}{r}{b}"
    x, y = first % wa, first // wa
    return (f"first difference at pixel ({x}, {y}): #{xa[first * 3:first * 3 + 3].hex()} ({nine(ta, first)}) and "
            f"#{xb[first * 3:first * 3 + 3].hex()} ({nine(tb, first)}); {count} of {wa * ha} pixels differ in 9-bit colour")


def rows_9bit(path, levels, none=0xFE):
    """(width, height, each row's 9-bit values as bytes, each pixel three channels' steps, `none` where no level)"""
    w, h, px = read_ppm(path)
    t = bytearray([none] * 256)
    for n, v in enumerate(levels):
        t[v] = n
    x = px.translate(bytes(t))
    return w, h, [x[y * w * 3:(y + 1) * w * 3] for y in range(h)]


def row_diff(ra, rb):
    """(pixels that differ, the first's x, the last's x) between two rows of 9-bit values"""
    n, first, last = 0, None, None
    for k in range(0, min(len(ra), len(rb)), 3):
        if ra[k:k + 3] != rb[k:k + 3]:
            n += 1
            first = k // 3 if first is None else first
            last = k // 3
    return n, first, last


def compare_rows_9bit(a, levels_a, b, levels_b, pairs):
    """None when each pair (row of a, row of b[, the columns compared, from 0, or a list of the columns not held]) is the
    same in 9-bit colour; else what differs, first first"""
    wa, ha, ra = rows_9bit(a, levels_a)
    wb, hb, rb = rows_9bit(b, levels_b, 0xFF)       # no level: a sentinel of each picture's own, never equal
    if (wa, ha) != (wb, hb):
        return f"sizes differ: {wa} x {ha} and {wb} x {hb}"
    count, first = 0, None
    for pair in pairs:
        ya, yb = pair[0], pair[1]
        if not (0 <= ya < ha and 0 <= yb < hb):
            continue
        if len(pair) < 3:
            xa, xb = ra[ya], rb[yb]
        elif isinstance(pair[2], int):
            xa, xb = ra[ya][:3 * pair[2]], rb[yb][:3 * pair[2]]
        else:                                       # columns not held on this row: the same on both sides
            xa, xb = bytearray(ra[ya]), bytearray(rb[yb])
            for x in pair[2]:
                if 0 <= x < wa:
                    xa[3 * x:3 * x + 3] = xb[3 * x:3 * x + 3] = b"\0\0\0"
            xa, xb = bytes(xa), bytes(xb)
        if xa == xb:
            continue
        n, x0, _ = row_diff(xa, xb)
        count += n
        first = first if first is not None else (x0, ya, yb)
    if not count:
        return None
    x, ya, yb = first
    return f"first difference at pixel ({x}, {ya}) against ({x}, {yb}); {count} pixels differ in 9-bit colour in the rows held"


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    try:
        why = compare(sys.argv[1], sys.argv[2])
    except (OSError, ValueError) as e:
        print(f"compare: {e}", file=sys.stderr)
        return 2
    if why:
        print(f"DIFFER {sys.argv[1]} {sys.argv[2]}: {why}")
        return 1
    print(f"same   {sys.argv[1]} {sys.argv[2]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
