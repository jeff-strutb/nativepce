"""sound.py: measures of a sound file, for the PSG's scenes (scenes.py, plan stage 6, decision D).

The sound is measured, never compared sample for sample: past the voices' own counts each maker's output is its own
filter and rate (Beetle PCE's its author's filters and resampler, the engine's its own band-limiting), so what is held
is what a document states and can be read from any faithful output: a pitch, a level, a balance, a wave's 32 steps, a
noise rate, a modulation's depth and rate, a direct sample's values.

A file is raw 16-bit little-endian stereo, left first: the oracle's at 44,100 Hz, the engine's at its own rate.
Every function takes the rate. Times are in seconds from the file's start unless named in samples.
"""
import array, cmath, math

PSG_HZ = 315e6 / 88             # the PSG's count: the colour burst, 3,579,545.45 Hz ([MAC-PCE] 2.4; Hudson's 7.16 / 2)


def read(path):
    with open(path, "rb") as f:
        a = array.array("h", f.read())
    return list(a[0::2]), list(a[1::2])


def onset(x, start=0, level=64):
    """the first sample from `start` that differs from the one at `start` by more than `level`"""
    x0 = x[start]
    for i in range(start, len(x)):
        if abs(x[i] - x0) > level:
            return i
    return None


def window(x, a, b):
    a, b = max(0, int(a)), min(len(x), int(b))
    return a, b


def trend(x, a, b):
    """the straight line fitted to the window (least squares): (value at a, slope a sample). Any output may be
    AC-coupled, and Beetle PCE's is, with a slow settling after a change of its offset: the line takes out that
    drift where a flat mean would leave it"""
    n = b - a
    mx = (n - 1) / 2
    seg = x[a:b]
    my = sum(seg) / n
    sxx = sum((i - mx) ** 2 for i in range(n))
    slope = sum((i - mx) * (v - my) for i, v in enumerate(seg)) / sxx if n > 1 else 0
    return my - slope * mx, slope


def crossings(x, a, b, up=True):
    """crossings of the wave's mean over whole cycles, by linear interpolation, in samples: upward, or downward with
    up False. The mean is taken first over the window, then over the whole cycles its crossings bound: over whole
    cycles a periodic wave's mean is exact (a straight line fitted to one is not: it tilts by about 6A / (pi N) over
    N cycles). A crossing counts only after the signal has been a quarter of its largest swing on the other side, so
    ripple cannot count twice. A slow drift of the level (an AC coupling settling) moves upward and downward
    crossings oppositely; pitch() averages the two"""
    a, b = window(x, a, b)
    out = _crossings(x, a, b, sum(x[a:b]) / (b - a), up)
    if len(out) >= 3:
        lo, hi = int(math.ceil(out[0])), int(math.floor(out[-1]))
        out = _crossings(x, a, b, sum(x[lo:hi]) / (hi - lo), up)
    return out


def _crossings(x, a, b, level, up):
    d = [x[i] - level for i in range(a, b)]
    h = 0.25 * max(abs(v) for v in d)
    out, armed = [], False
    sgn = 1 if up else -1
    for i in range(1, len(d)):
        p, q = sgn * d[i - 1], sgn * d[i]
        if p < -h:
            armed = True
        if armed and p < 0 <= q:
            out.append(a + i - 1 + p / (p - q))
            armed = False
    return out


def regular(c, share=0.01):
    """of crossings c, which cycles are regular: within `share` of the median cycle"""
    iv = [q - p for p, q in zip(c, c[1:])]
    med = sorted(iv)[len(iv) // 2]
    return iv, [abs(v - med) <= share * med for v in iv]


def pitch_detail(x, fs, a, b):
    """the fundamental: the mean of the regular cycles (regular), each way, the two averaged; and how many cycles
    were left out. A sum of consecutive cycles is the span of their crossings, so a crossing's own error (a band-limited
    edge interpolated linearly: about 0.04 of a sample) counts only at a run's ends, and what drift the line leaves
    moves upward and downward crossings oppositely, so it cancels in the average"""
    f, out = [], 0
    for up in (True, False):
        c = crossings(x, a, b, up)
        if len(c) < 3:
            return None, 0
        iv, ok = regular(c)
        n = sum(ok)
        f.append(n * fs / sum(v for v, k in zip(iv, ok) if k))
        out += len(iv) - n
    return (f[0] + f[1]) / 2, out


def pitch(x, fs, a, b):
    return pitch_detail(x, fs, a, b)[0]


def regular_span(x, a, b):
    """the longest run of regular cycles in the window, as (from, to) in samples, whole cycles"""
    c = crossings(x, a, b)
    iv, ok = regular(c)
    best, start = (0, 0, 0), None
    for i, k in enumerate(ok + [False]):
        if k and start is None:
            start = i
        elif not k and start is not None:
            if i - start > best[0]:
                best = (i - start, start, i)
            start = None
    return c[best[1]], c[best[2]]


def detrended(x, a, b):
    a, b = window(x, a, b)
    c0, sl = trend(x, a, b)
    return [x[i] - (c0 + sl * (i - a)) for i in range(a, b)]


def rms(x, a, b):
    """a sine-like wave's level over whole cycles (first to last upward crossing), about a line fitted through each
    whole cycle's mean: a periodic wave's mean is the same in every whole cycle, so the line follows only a drift of
    the level (an AC coupling settling) and takes nothing of the wave"""
    c = crossings(x, a, b)
    if len(c) < 3:
        return rms_plain(x, a, b)
    pts = []
    for p, q in zip(c, c[1:]):
        lo, hi = int(math.ceil(p)), int(math.floor(q))
        if hi > lo:
            pts.append(((lo + hi) / 2, sum(x[lo:hi]) / (hi - lo)))
    n = len(pts)
    mt, mv = sum(t for t, _ in pts) / n, sum(v for _, v in pts) / n
    stt = sum((t - mt) ** 2 for t, _ in pts)
    sl = sum((t - mt) * (v - mv) for t, v in pts) / stt if n > 1 and stt else 0
    a, b = int(math.ceil(c[0])), int(math.floor(c[-1]))
    return math.sqrt(sum((x[i] - (mv + sl * (i - mt))) ** 2 for i in range(a, b)) / (b - a))


def rms_plain(x, a, b):
    """the level about the window's fitted line, over the whole window: for what is not a periodic wave (silence,
    noise), where the line takes out an AC coupling's slow drift and biases nothing"""
    seg = detrended(x, a, b)
    return math.sqrt(sum(v * v for v in seg) / len(seg))


def db(a, b):
    return 20 * math.log10(a / b) if a > 0 and b > 0 else float("-inf")


def harmonics(x, fs, a, b, f0, count):
    """the complex amplitudes c_m (x ~ mean + Re sum c_m e^(i 2 pi m f0 t), t = n / fs) of harmonics 1..count, over
    the most whole cycles of f0 the window holds (to the nearest sample)"""
    a = int(math.ceil(a))
    b = a + int(round(int((int(b) - a) * f0 / fs) * fs / f0))
    n = b - a
    seg = x[a:b]
    mean = sum(seg) / n
    out = []
    for m in range(1, count + 1):
        w = -2j * math.pi * m * f0 / fs
        acc = 0j
        rot = cmath.exp(w * a)
        step = cmath.exp(w)
        for v in seg:
            acc += (v - mean) * rot
            rot *= step
        out.append(2 * acc / n)
    return out


def wave_steps(x, fs, a, b, f0, wave):
    """the 32 steps recovered from the output in order, at the fundamental f0 (the document's: a wave of any shape
    crosses its mean more than once a cycle, so its pitch is not read from it here): the 16 harmonics fitted, each undone of its step's hold
    (sinc(m / 32) and a half step's delay) and of a delay found from the output, then the steps' DFT inverted. The
    result is fitted to the known wave by scale, offset and rotation; returns (rotation, the largest error in steps,
    the steps recovered as the wave's values, rounded)"""
    c = harmonics(x, fs, a, b, f0, 16)
    best = None

    def steps_at(phi):
        X = [0j] * 32
        for m in range(1, 17):
            s = math.sin(math.pi * m / 32) / (math.pi * m / 32)
            v = 32 * (c[m - 1] / 2) * cmath.exp(2j * math.pi * m * phi) * cmath.exp(1j * math.pi * m / 32) / s
            if m == 16:
                X[16] = complex(v.real, 0)
            else:
                X[m] = v
                X[32 - m] = v.conjugate()
        return [sum(X[m] * cmath.exp(2j * math.pi * m * k / 32) for m in range(32)).real / 32 for k in range(32)]

    def fit(s):
        out = None
        for j in range(32):
            w = [wave[(k + j) % 32] for k in range(32)]
            mw, ms = sum(w) / 32, sum(s) / 32
            sww = sum((p - mw) ** 2 for p in w)
            a_ = sum((p - mw) * (q - ms) for p, q in zip(w, s)) / sww
            b_ = ms - a_ * mw
            err = max(abs((q - b_) / a_ - p) for p, q in zip(w, s)) if a_ > 0 else 99
            if out is None or err < out[0]:
                out = (err, j, [round((q - b_) / a_) for q in s])
        return out

    grid = 128
    for g in range(grid):
        phi = g / grid / 32
        r = fit(steps_at(phi))
        if best is None or r[0] < best[0]:
            best = (r[0], r[1], r[2], phi)
    for g in range(-16, 17):
        phi = best[3] + g / grid / 32 / 16
        r = fit(steps_at(phi))
        if r[0] < best[0]:
            best = (r[0], r[1], r[2], phi)
    return best[1], best[0], best[2]


def edges(x, a, b, threshold):
    """times (in samples) of the output's jumps: runs of first differences past `threshold`, each at its centroid"""
    a, b = window(x, a, b)
    out, run = [], []
    for i in range(a, b - 1):
        d = x[i + 1] - x[i]
        if abs(d) > threshold:
            if run and (d > 0) != (run[-1][1] > 0):
                out.append(run)
                run = []
            run.append((i + 0.5, d))
        elif run:
            out.append(run)
            run = []
    if run:
        out.append(run)
    return [sum(t * abs(d) for t, d in r) / sum(abs(d) for _, d in r) for r in out]


def rate_of(times, fs):
    """the rate of a sequence of values whose changes fall only at whole multiples of 1 / rate: started from the
    shortest intervals, then every interval counted in whole values and the total fitted"""
    iv = [q - p for p, q in zip(times, times[1:])]
    if len(iv) < 8:
        return None, 0
    shortest = sorted(iv)[: max(4, len(iv) // 10)]
    low = shortest[len(shortest) // 2]
    near = sorted(v for v in iv if v < 1.5 * low)
    r = fs / near[len(near) // 2]
    worst = 0
    for _ in range(3):
        k = [round(v * r / fs) for v in iv]
        r = fs * sum(k) / sum(iv)
        worst = max(abs(v * r / fs - n) for v, n in zip(iv, k))
    return r, worst


def cycles(x, fs, a, b):
    """each cycle's length in seconds, with its start, from successive upward crossings"""
    c = crossings(x, a, b)
    return [((q - p) / fs, p / fs) for p, q in zip(c, c[1:])]


def two_levels(values):
    """two clusters' medians (low, high) and the split between them"""
    v = sorted(values)
    lo, hi = v[0], v[-1]
    for _ in range(20):
        mid = (lo + hi) / 2
        a = [p for p in v if p < mid]
        b = [p for p in v if p >= mid]
        if not a or not b:
            break
        lo, hi = a[len(a) // 2], b[len(b) // 2]
    return lo, hi, (lo + hi) / 2


def modulation(x, fs, a, b, period_of):
    """a carrier modulated between two periods: its two periods in counts (each cluster's median cycle, in PSG
    counts a step: cycle x PSG_HZ / 32), and the modulation's frequency, from the times its cycles change cluster
    (a line fitted to them, one change each half cycle of the modulator)"""
    cy = cycles(x, fs, a, b)
    per = [period_of(d) for d, _ in cy]
    lo, hi, mid = two_levels(per)
    # pure cycles: within a quarter of the gap of their cluster's median
    gap = hi - lo
    cls = []
    for p, (d, t) in zip(per, cy):
        if abs(p - lo) < gap / 4:
            cls.append((0, t))
        elif abs(p - hi) < gap / 4:
            cls.append((1, t))
    changes = [t for (k0, t0), (k1, t) in zip(cls, cls[1:]) if k0 != k1]
    pure_lo = sorted(p for p in per if abs(p - lo) < gap / 4)
    pure_hi = sorted(p for p in per if abs(p - hi) < gap / 4)
    f_mod = None
    if len(changes) >= 3:
        n = len(changes)
        xs = list(range(n))
        mx, my = sum(xs) / n, sum(changes) / n
        slope = sum((i - mx) * (t - my) for i, t in zip(xs, changes)) / sum((i - mx) ** 2 for i in xs)
        f_mod = 1 / (2 * slope)
    return (pure_lo[len(pure_lo) // 2] if pure_lo else None, pure_hi[len(pure_hi) // 2] if pure_hi else None,
            f_mod, len(changes))


def ac_restore(x, fs, a, b, tau, base=None):
    """the window with a first-order AC coupling of time constant tau (seconds) undone (tau None: as it is): any
    output may be AC-coupled, so a direct sample's values are read through one found from the output itself. `base`
    is the coupled output's settled level before anything changes (the window's first sample if None): an error in
    it is integrated, so it is a quiet stretch's mean, not one sample"""
    a, b = window(x, a, b)
    seg = x[a:b]
    if tau is None:
        return seg
    if base is None:
        base = seg[0]
    out, acc = [], 0.0
    k = 1 / (tau * fs)
    for v in seg:
        acc += (v - base) * k
        out.append(v + acc)
    return out


def fundamental(x, fs, a, b, f0):
    """the amplitude of the fundamental at f0 over the most whole cycles the window holds: a tone's level that a slow
    drift of the level (an AC coupling settling) barely touches"""
    return abs(harmonics(x, fs, a, b, f0, 1)[0])


def direct_values(x, fs, a, b, sample, before):
    """a direct sample's values, read from the output by its jumps. Its rate from its big jumps (those past half
    the largest first difference: a band-limited jump's side lobes are about a fifth of its peak, so only the main
    lobes of big jumps count), each a whole number of values apart; the grid of value boundaries placed by their
    times, and its first boundary found by the known sample (each place tried, the best fit kept). Then each jump,
    from the middle of one value's time to the middle of the next: an output may be AC-coupled, and Beetle PCE's is,
    in two stages (about 9 ms and about 0.1 s, read from its output: its level sags within a value and still settles
    after the sample ends), so values are not read as levels but as the change from the one before, one value's time
    apart, through a first-order coupling found from the output itself (the time constant that best fits; None for
    none); the slower stage moves the level by about 0.5% of its distance from rest in that time. The jumps are
    scaled to steps by a fit, and the values are `before` plus the jumps rounded and added up. Returns (rate, the big
    jumps' worst distance from a whole number of values, the time constant found, the largest error of a jump in
    steps, the values recovered)"""
    lo, hi = window(x, a, b)
    dmax = max(abs(x[i + 1] - x[i]) for i in range(lo, hi - 1))
    t = edges(x, lo, hi, 0.5 * dmax)
    r, worst = rate_of(t, fs)
    if not r:
        return None
    T = fs / r
    ang = sum(cmath.exp(2j * math.pi * (v / T)) for v in t)
    phase = (cmath.phase(ang) / (2 * math.pi)) % 1 * T          # the boundaries' place, mod T
    first = t[0] - ((t[0] - phase) % T)                         # the boundary at or before the first big jump
    want = [q - p for p, q in zip([before] + sample, sample)]   # the jumps, in steps

    def jumps(seg, k0):
        out = []
        for k in range(len(sample)):
            b0 = first + (k - k0) * T - lo                      # the boundary into value k
            p, q = b0 - 0.5 * T, b0 + 0.5 * T
            i, j = int(p), int(q)
            if i < 0 or j + 1 >= len(seg):
                return None
            out.append(seg[j] + (seg[j + 1] - seg[j]) * (q - j) - (seg[i] + (seg[i + 1] - seg[i]) * (p - i)))
        return out

    def fit(d):
        sc = sum(p * q for p, q in zip(want, d)) / sum(p * p for p in want)
        if sc <= 0:
            return 99, None
        return max(abs(q / sc - p) for p, q in zip(want, d)), [round(q / sc) for q in d]

    best = None
    for k0 in range(len(sample)):                               # the first big jump at the sample's value k0
        d = jumps(x[lo:hi], k0)
        if d is None:
            continue
        err, rec = fit(d)
        if best is None or err < best[0]:
            best = (err, k0, rec, None)
    k0 = best[1]
    for tau in [0.0005 * 1.25 ** k for k in range(40)]:
        d = jumps(ac_restore(x, fs, lo, hi, tau), k0)
        if d is None:
            continue
        err, rec = fit(d)
        if err < best[0]:
            best = (err, k0, rec, tau)
    err, _, rec, tau = best
    vals, v = [], before
    for j in rec:
        v += j
        vals.append(v)
    return r, worst, tau, err, vals
