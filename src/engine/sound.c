/* sound.c: the engine's sound on the audio thread (docs/api.md 6.1 to 6.3 and 6.5, plan stage 6, decision D).
 *
 * The PSG's voices are worked out at their own counts with exact phase and given to the device at the device's
 * rate. Nothing here is a chip: no register, port, divider or clock runs. Each voice's output is a value held
 * between changes (its wave's steps, noise, direct values), times a gain a side, and each change's time is worked
 * out arithmetically from the voice's period, rate or sample rate, in the console's units where its rules state
 * one (a period is counted in the PSG's 3.58 MHz counts, 315/88 MHz: that clock is only the unit, nothing ticks).
 *
 * Time. One integer unit, tu = 1 / (fs x 39,375,000) s, fs the output's rate: a PSG count (11 / 39,375,000 s) is
 * 11 fs tu and an output sample 39,375,000 tu, both whole. A tick (1 / hz s) and a direct sample's value (1 / rate
 * s) are kept as exact quotient and remainder, so no time is rounded twice or accumulated.
 *
 * To the device's rate. Every change of a voice (a value d at time t, in samples) is the change it makes to the
 * output after one fixed low-pass filter: a Kaiser-windowed sinc, 32 taps, its cut-off centred at fs / 2 with a
 * transition of fs / 6 (to 20 kHz passed, from 28 kHz stopped, at 48 kHz; beta 8.1, at least 82 dB down). Its
 * step response S is a table of 257 phases a sample, interpolated linearly; d x (S - the plain step) is added to
 * the 32 samples around t and d to the held level from the first sample after t. So the output at sample n is the
 * voices' exact output filtered and taken at time n / fs; nothing below 20 kHz holds an alias above -82 dB.
 * A voice whose fundamental is past the filter's stopband (f0 >= 7 fs / 12: period 3 or less at 48 kHz) has every
 * harmonic stopped, so its filtered output is its wave's mean, which is what it is given (its steps still count,
 * for npce_psg_read and modulation).
 *
 * The level (P-5, Hudson's manual 2.3): a gain of 10^(-A / 20), A = 1.5 (31 - level) + 3 (15 - balance) +
 * 3 (15 - the PSG's balance) dB; a side silent when any of the three is 0 or (15 - level / 2) + (15 - balance) +
 * (15 - the PSG's balance) > 15. A voice at full swings +-1/6 of the output's full scale.
 *
 * Provisional readings, where the documents are silent (docs/hardware-rules.md section 12, docs/api.md section 13): a period changed while a step plays
 * takes effect from the next step; the output is centred, a step s being (s - 15.5) / 15.5 (P-7 OPEN); noise is a
 * 17-bit shift register x^17 + x^14 + 1 (P-8's register UNSOURCED), its rate changed from its next value; a voice
 * turned off keeps its step, and turned on (or given its wave) starts that step afresh at the period it has then;
 * leaving direct mode starts the wave at its first step (P-3); a direct value or a play replaces a play.
 *
 * Sample voices (api.md 6.4, stage 7) are values held between changes as the PSG's direct samples are: each value
 * (an ADPCM code decoded, a step, a 16-bit value) starts at its exact time, a value every 1 / rate s from the play's
 * call, and enters the output through the same band-limited step. ADPCM is decoded by the chip's rule (A-2): Dialogic's
 * decoder (its note 00-1366-001, p. 5 to 7) in whole numbers, d = ss B2 + ss/2 B1 + ss/4 B0 + ss/8 with each quotient
 * truncated (ss and X are whole numbers there), negated by B3, added to the 12-bit value, which wraps (the MSM5205 has
 * no overflow protection: OKI's 1987 data book, p. 24); the step's index moved by -1, -1, -1, -1, 2, 4, 6, 8 and kept
 * to 0-48; each play from 2,048 and index 0. The output is the 10 bits the chip's converter takes (X >> 2), centred on
 * half scale: (X / 4 - 512) / 512 of a voice's swing (provisional). A sample voice's swing is a PSG voice's, 1/6 of full
 * scale, times its volume / 255 each side (provisional: A-7's curve is OPEN). The music player's output (music.c) and
 * the game's own (npce_music.mix) are added to the same samples.
 *
 * Nothing on this thread waits on the game: samples are published once made, and messages cross in a one-way
 * queue. Headless, the same is run in order on the game thread, so a run repeats exactly. */
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "host.h"
#include "inspect.h"

#define HEADLESS_RATE 48000
#define MAX_VOICES 1024
#define MAX_SAMPLES 4096
#define TAPS 32
#define HALF 16                     /* taps before and after */
#define PHASES 256
#define RING 8192                   /* output samples held ahead (a power of 2) */
#define CHUNK 2048                  /* samples made at a time, well inside the ring */
#define Q 39375000LL                /* tu a sample */
#define BURST_NUM 39375000LL        /* the PSG's count: 11 / 39,375,000 s (315/88 MHz) */
#define MAX_SVOICES 1024
/* ADPCM's base rate: n plays at NPCE_ADPCM_BASE_MHZ (npce.h, the one value, which a game reads too) / (16 - n) */

typedef struct {
    const uint8_t *data;
    uint32_t size;                  /* bytes */
    uint32_t count;                 /* values (ADPCM: codes, two a byte) */
    uint8_t format;
    uint32_t id;                    /* its npce_sample */
} Sample;

/* a sample voice (api.md 6.4) */
typedef struct {
    const Sample *s;
    uint8_t used, playing, ended, end;
    uint32_t start, stop_at, pos;   /* the codes (values) start to stop_at, the one heard now */
    uint32_t rate_mhz;              /* as the play gave them (an inspection's) */
    uint8_t adpcm_rate;
    int ax, ai;                     /* ADPCM: the 12-bit value and the step's index */
    int64_t t_next, q;              /* the next value's time; a value's whole tu */
    uint64_t r, rem, den;
    double w, gl, gr;               /* the value held now, the gains */
    double vol_l, vol_r;            /* 0-255 */
    /* a fade: a step at each output sample's time */
    double from_l, from_r;
    uint8_t to;
    uint64_t fade_k, fade_n;
    int64_t fade_t;
} SVoice;

typedef struct {
    uint8_t mode, wave[32];
    uint16_t period;                /* as given, 0-4095; 0 is 4096 */
    uint8_t level, bal_l, bal_r;
    uint8_t noise, nrate;
    /* the wave's steps */
    uint8_t idx, running;
    int64_t t_step;                 /* the next step's start, when running */
    /* noise */
    uint32_t lfsr;
    uint8_t nbit;
    int64_t t_noise;
    /* direct */
    double direct;                  /* the direct value, centred */
    uint8_t direct5;                /* and as the voice's 0-31 */
    const Sample *play;
    uint32_t ppos;
    int64_t t_play, play_q;         /* the next value's time; a value's whole tu */
    uint64_t play_rem, play_r, play_den;
    /* out */
    double w, gl, gr;               /* the value held now (centred), the gains */
    uint8_t used;
} Voice;

static const Sample *_Atomic samples[MAX_SAMPLES];
static uint32_t nsamples = 1, used_bytes;   /* used_bytes: the ADPCM samples' (npce_sound_limits) */
static uint32_t ahead_from, ahead_used;     /* the first sample the steps ahead loaded, or 0; and used_bytes before it */
static _Atomic uint32_t limit_voices, limit_bytes, limit_svoices;
static SVoice svoice[MAX_SVOICES];
static int nsvoices;

static Voice voice[MAX_VOICES];
static int nvoices;                 /* voices touched: 0 to nvoices - 1 */
static uint8_t gbal_l, gbal_r, lfo_depth, lfo_rate, lfo_hold;
static int muted;
static double gain_units[91];       /* by 1.5 dB units of attenuation */

/* time */
static int64_t fs;                  /* the output's rate */
static int64_t count_tu;            /* tu a PSG count: 11 fs */
static int64_t now;                 /* the synthesis's time (tu since the epoch) */
static uint64_t epoch;              /* the output sample at tu 0 */
static uint64_t out_at;             /* the next output sample to give */
static double ringl[RING], ringr[RING], diffl[RING], diffr[RING], levl, levr;
static float table[(PHASES + 1) * TAPS];

/* the music code */
static npce_music music;
static int64_t tick_t;              /* the next tick's time */
static uint64_t tick_rem, tick_r, tick_q;
static _Atomic uint64_t ticks_done;

/* the one-way queue */
static uint8_t *queue;
static uint32_t queue_size;
static atomic_uint queue_head, queue_tail;

static _Atomic uint64_t cost_ns, cost_frames;
static _Atomic int ready;
static FILE *sound_file;
static int sound_f32;


/* ---- an inspection (inspect.c): the sound's state, copied on the thread that owns it ----
   Asked on the game thread; in a window the audio thread copies at its next piece (a few kilobytes, no lock, no wait,
   nothing changed) and says so; headless, where the sound runs in order on the game thread, the copy is made at once,
   at the update the picture is. The game thread writes the copy. */
enum { SNAP_IDLE, SNAP_ASKED, SNAP_TAKEN };
static atomic_int snap_state;
static int sound_on_game_thread;    /* headless: the mix runs on the game thread, in order */
static struct {
    Voice voice[MAX_VOICES];
    SVoice svoice[MAX_SVOICES];
    int nvoices, nsvoices, muted;
    uint8_t gbal_l, gbal_r, lfo_depth, lfo_rate, lfo_hold;
    uint64_t at, ticks;
    uint32_t queued;
} snap;

static void snap_take(void)
{
    snap.nvoices = nvoices;
    snap.nsvoices = nsvoices;
    memcpy(snap.voice, voice, (size_t)nvoices * sizeof *voice);
    memcpy(snap.svoice, svoice, (size_t)nsvoices * sizeof *svoice);
    snap.muted = muted;
    snap.gbal_l = gbal_l;
    snap.gbal_r = gbal_r;
    snap.lfo_depth = lfo_depth;
    snap.lfo_rate = lfo_rate;
    snap.lfo_hold = lfo_hold;
    snap.at = out_at;
    snap.ticks = atomic_load(&ticks_done);
    snap.queued = queue ? (atomic_load(&queue_head) + queue_size - atomic_load(&queue_tail)) % queue_size : 0;
    eng_music_inspect_take();
    atomic_store_explicit(&snap_state, SNAP_TAKEN, memory_order_release);
}

/* ---- the filter ---- */

static double bessel_i0(double x)
{
    double s = 1, t = 1;
    int k;
    for (k = 1; k < 40; k++) {
        t *= (x / (2 * k)) * (x / (2 * k));
        s += t;
    }
    return s;
}

/* the kernel at x samples from its centre: sinc cut at fs / 2, the Kaiser window (beta 8.1) over +-HALF */
#define BETA 8.1
static double kernel(double x, double i0b)
{
    double u = x / HALF, s = x == 0 ? 1.0 : sin(M_PI * x) / (M_PI * x);
    return fabs(u) >= 1 ? 0 : s * bessel_i0(BETA * sqrt(1 - u * u)) / i0b;
}

/* table[p][m]: for a change at f = p / PHASES of a sample past sample n0, its share at sample n0 + m - (HALF - 1),
   less the plain step's (which reaches samples n0 + 1 on, and is added there whole) */
static void table_make(void)
{
    enum { SUB = 4 };               /* Simpson's rule, SUB intervals a 1 / PHASES */
    static double cum[TAPS * PHASES + 1];
    double total, h = 1.0 / (PHASES * SUB), i0b = bessel_i0(BETA);
    int i, p, m;
    /* S at x = -HALF + i / PHASES, by integrating the kernel from -HALF */
    cum[0] = 0;
    for (i = 0; i < TAPS * PHASES; i++) {
        double a = -HALF + (double)i / PHASES, s = 0;
        int k;
        for (k = 0; k < SUB; k++) {
            double x0 = a + k * h;
            s += (kernel(x0, i0b) + 4 * kernel(x0 + h / 2, i0b) + kernel(x0 + h, i0b)) * h / 6;
        }
        cum[i + 1] = cum[i] + s;
    }
    total = cum[TAPS * PHASES];
    for (p = 0; p <= PHASES; p++)
        for (m = 0; m < TAPS; m++) {
            /* the sample at offset o = m - (HALF - 1) from n0, x = o - f */
            int o = m - (HALF - 1), at = (o + HALF) * PHASES - p;     /* (x + HALF) x PHASES */
            double S = at <= 0 ? 0 : at >= TAPS * PHASES ? 1 : cum[at] / total;
            table[p * TAPS + m] = (float)(S - (o >= 1 ? 1 : 0));
        }
}

/* a change of dl, dr at time t (tu) */
static void change(int64_t t, double dl, double dr)
{
    int64_t whole = t / Q, frac = t % Q, pf = frac * PHASES;
    int p = (int)(pf / Q), m;
    float a = (float)((double)(pf % Q) / (double)Q);
    const float *t0 = &table[p * TAPS], *t1 = &table[(p + 1) * TAPS];
    uint64_t n0 = epoch + (uint64_t)whole;
    if (dl == 0 && dr == 0)
        return;
    for (m = 0; m < TAPS; m++) {
        uint64_t at = n0 + (uint64_t)m - (HALF - 1);
        unsigned j = (unsigned)(at & (RING - 1));
        double wgt = t0[m] + (t1[m] - t0[m]) * a;
        if (n0 + (uint64_t)m < (uint64_t)(HALF - 1) || at < out_at)
            continue;               /* a sample before the first, or already given (only at the start) */
        ringl[j] += dl * wgt;
        ringr[j] += dr * wgt;
    }
    diffl[(n0 + 1) & (RING - 1)] += dl;
    diffr[(n0 + 1) & (RING - 1)] += dr;
}

/* ---- a voice's rules ---- */

static double centred(uint8_t s) { return ((double)s - 15.5) / 15.5; }

static double wave_mean(const Voice *x)
{
    int k, s = 0;
    for (k = 0; k < 32; k++)
        s += x->wave[k];
    return ((double)s / 32 - 15.5) / 15.5;
}

static int lfo_on(void) { return lfo_depth && voice[1].mode == NPCE_PSG_WAVE; }

/* voice 1's step value at time t, from its state not yet run past t (voice 0 is run first) */
static uint8_t step_at(const Voice *x, int64_t t, int64_t every)
{
    int64_t n;
    if (!x->running || t < x->t_step)
        return x->wave[x->idx];
    n = 1 + (t - x->t_step) / every;
    return x->wave[(x->idx + n) & 31];
}

/* a step's length for voice v starting at time t, as its settings say now */
static int64_t step_tu(int v, int64_t t)
{
    const Voice *x = &voice[v];
    int64_t p = x->period ? x->period : 4096;
    if (v == 1 && lfo_depth)
        return p * (lfo_rate ? lfo_rate : 256) * count_tu;
    if (v == 0 && lfo_on()) {
        int shift = (lfo_depth - 1) * 2;
        uint8_t s = lfo_hold ? voice[1].wave[0] : step_at(&voice[1], t, step_tu(1, t));
        int64_t q = ((int64_t)x->period + (((int64_t)s - 16) * (1 << shift))) & 0xFFF;
        return (q ? q : 4096) * count_tu;
    }
    return p * count_tu;
}

/* the fundamental past the stopband: 32 steps of `every` shorter than 12 / 7 samples */
static int past_stop(int64_t every) { return every * 32 * 7 <= 12 * Q; }

static double wave_value(const Voice *x, int64_t every)
{
    if (x->noise)
        return x->nbit ? 1.0 : -1.0;
    return past_stop(every) ? wave_mean(x) : centred(x->wave[x->idx]);
}

/* what the voice puts out now (its value, before its gain) */
static double value_now(int v, int64_t t)
{
    Voice *x = &voice[v];
    switch (x->mode) {
    case NPCE_PSG_WAVE:
        return wave_value(x, step_tu(v, t));
    case NPCE_PSG_DIRECT:
        return x->direct;
    default:
        return 0;
    }
}

static void set_value(int v, int64_t t, double w)
{
    Voice *x = &voice[v];
    if (w != x->w)
        change(t, x->gl * (w - x->w), x->gr * (w - x->w));
    x->w = w;
}

static void gains(int v, int64_t t)
{
    Voice *x = &voice[v];
    double gl = 0, gr = 0;
    int top = x->level >> 1;
    if (x->level && x->bal_l && gbal_l && (15 - top) + (15 - x->bal_l) + (15 - gbal_l) <= 15)
        gl = gain_units[(31 - x->level) + 2 * (15 - x->bal_l) + 2 * (15 - gbal_l)];
    if (x->level && x->bal_r && gbal_r && (15 - top) + (15 - x->bal_r) + (15 - gbal_r) <= 15)
        gr = gain_units[(31 - x->level) + 2 * (15 - x->bal_r) + 2 * (15 - gbal_r)];
    if (gl != x->gl || gr != x->gr)
        change(t, (gl - x->gl) * x->w, (gr - x->gr) * x->w);
    x->gl = gl;
    x->gr = gr;
}

static int64_t noise_tu(const Voice *x) { return (x->nrate == 31 ? 32 : 64 * (31 - (int64_t)x->nrate)) * count_tu; }

static void noise_step(Voice *x)
{
    uint32_t b = (x->lfsr ^ (x->lfsr >> 3)) & 1;      /* x^17 + x^14 + 1 */
    x->lfsr = (x->lfsr >> 1) | (b << 16);
    x->nbit = (uint8_t)(x->lfsr & 1);
}

/* a value of a sample being played, centred, and as 0-31 */
static double sample_value(const Sample *s, uint32_t i, uint8_t *five)
{
    if (s->format == NPCE_SAMPLE_PCM16) {
        int16_t v = (int16_t)(s->data[2 * i] | s->data[2 * i + 1] << 8);
        *five = (uint8_t)((v + 32768) >> 11);
        return v / 32768.0;
    }
    *five = s->data[i];
    return centred(s->data[i]);
}

/* the voice run from now to t (events before t) */
static void run_voice(int v, int64_t t)
{
    Voice *x = &voice[v];
    for (;;) {
        int64_t next = t, ev;
        int which = 0;
        if (x->mode == NPCE_PSG_WAVE && x->running && x->t_step < next) {
            next = x->t_step;
            which = 1;
        }
        if (x->noise && x->t_noise < next) {
            next = x->t_noise;
            which = 2;
        }
        if (x->mode == NPCE_PSG_DIRECT && x->play && x->t_play < next) {
            next = x->t_play;
            which = 3;
        }
        if (!which)
            return;
        ev = next;
        if (which == 1) {
            int64_t every = step_tu(v, ev);
            if (past_stop(every) && !x->noise && !(v == 0 && lfo_on())) {
                /* no output change: the steps to t counted at once */
                int64_t n = (t - 1 - ev) / every + 1;
                if (n < 1)
                    n = 1;
                x->idx = (uint8_t)((x->idx + n) & 31);
                x->t_step = ev + n * every;
                set_value(v, ev, wave_mean(x));
                continue;
            }
            x->idx = (x->idx + 1) & 31;
            x->t_step = ev + every;
            if (!x->noise)
                set_value(v, ev, past_stop(every) ? wave_mean(x) : centred(x->wave[x->idx]));
        } else if (which == 2) {
            noise_step(x);
            x->t_noise = ev + noise_tu(x);
            if (x->mode == NPCE_PSG_WAVE)
                set_value(v, ev, x->nbit ? 1.0 : -1.0);
        } else {
            x->ppos++;
            if (x->ppos >= x->play->count) {
                x->play = NULL;                 /* the last value holds */
                continue;
            }
            x->direct = sample_value(x->play, x->ppos, &x->direct5);
            x->t_play += x->play_q;
            x->play_rem += x->play_r;
            if (x->play_rem >= x->play_den) {
                x->play_rem -= x->play_den;
                x->t_play++;
            }
            set_value(v, ev, x->direct);
        }
    }
}

/* ---- sample voices (api.md 6.4) ---- */

/* Dialogic's step sizes (its Table 2) and index moves (Table 1), A-2 */
static const uint16_t adpcm_step[49] = {
    16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209,
    230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552 };
static const int8_t adpcm_move[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

/* one code, from the value x and index i: the new value */
static int adpcm_code(int *x, int *i, unsigned code)
{
    int ss = adpcm_step[*i], d = ss >> 3;
    if (code & 4)
        d += ss;
    if (code & 2)
        d += ss >> 1;
    if (code & 1)
        d += ss >> 2;
    if (code & 8)
        d = -d;
    *x = (*x + d) & 0xFFF;          /* the 12 bits wrap */
    *i += adpcm_move[code & 7];
    *i = *i < 0 ? 0 : *i > 48 ? 48 : *i;
    return *x;
}

/* the value of code (value) sv->pos, centred, as the voice puts it out; ADPCM decodes it, in order */
static double sv_value(SVoice *x)
{
    const Sample *s = x->s;
    uint32_t i = x->pos;
    if (s->format == NPCE_SAMPLE_ADPCM) {
        unsigned b = s->data[i >> 1], code = (i & 1) ? (b & 15) : (b >> 4);     /* the high four bits first */
        adpcm_code(&x->ax, &x->ai, code);
        return ((double)(x->ax >> 2) - 512.0) / 512.0;                       /* the converter's 10 bits */
    }
    if (s->format == NPCE_SAMPLE_PCM16)
        return (int16_t)(s->data[2 * i] | s->data[2 * i + 1] << 8) / 32768.0;
    return centred(s->data[i]);
}

static void sv_set(SVoice *x, int64_t t, double w)
{
    if (w != x->w)
        change(t, x->gl * (w - x->w), x->gr * (w - x->w));
    x->w = w;
}

static void sv_gains(SVoice *x, int64_t t)
{
    double gl = x->vol_l / 255.0 / 6.0, gr = x->vol_r / 255.0 / 6.0;
    if (gl != x->gl || gr != x->gr)
        change(t, (gl - x->gl) * x->w, (gr - x->gr) * x->w);
    x->gl = gl;
    x->gr = gr;
}

/* from the play's start again: the chip's state as a play starts it (A-2) */
static void sv_restart(SVoice *x)
{
    x->pos = x->start;
    x->ax = 2048;
    x->ai = 0;
}

static void run_svoice(SVoice *x, int64_t t)
{
    for (;;) {
        int code = x->playing && x->t_next < t, fade = x->fade_n && x->fade_t < t;
        if (code && (!fade || x->t_next <= x->fade_t)) {
            int64_t ev = x->t_next;
            x->t_next += x->q;
            x->rem += x->r;
            if (x->rem >= x->den) {
                x->rem -= x->den;
                x->t_next++;
            }
            x->pos++;
            if (x->pos == x->stop_at && x->end != NPCE_END_ON) {
                if (x->end == NPCE_END_LOOP)
                    sv_restart(x);      /* again from the start, with no gap */
                else {
                    x->playing = 0;     /* its length: stopped */
                    x->ended = 1;
                    sv_set(x, ev, 0);
                    continue;
                }
            } else if (x->pos == x->stop_at)
                x->ended = 1;           /* its length, played on past */
            if (x->pos >= x->s->count) {
                x->playing = 0;         /* the sample's end */
                sv_set(x, ev, 0);
                continue;
            }
            sv_set(x, ev, sv_value(x));
        } else if (fade) {
            int64_t ev = x->fade_t;
            x->fade_k++;
            x->vol_l = x->from_l + ((double)x->to - x->from_l) * (double)x->fade_k / (double)x->fade_n;
            x->vol_r = x->from_r + ((double)x->to - x->from_r) * (double)x->fade_k / (double)x->fade_n;
            if (x->fade_k == x->fade_n) {
                x->vol_l = x->vol_r = x->to;
                x->fade_n = 0;
            }
            x->fade_t += Q;
            sv_gains(x, ev);
        } else
            return;
    }
}

static void run_to(int64_t t)
{
    int v;
    for (v = 0; v < nvoices; v++)              /* voice 0 first: it reads voice 1's step before voice 1 runs on */
        if (voice[v].used)
            run_voice(v, t);
    for (v = 0; v < nsvoices; v++)
        if (svoice[v].used)
            run_svoice(&svoice[v], t);
    now = t;
}

/* every time moved back by a whole number of samples, PSG counts and ticks' tu, past a few hours */
static void rebase(void)
{
    const int64_t secs = 11000, shift = secs * fs * Q;    /* 11 s: whole samples (11 fs) and counts (39,375,000) */
    int v;
    if (now < shift)
        return;
    for (v = 0; v < nvoices; v++) {
        voice[v].t_step -= shift;
        voice[v].t_noise -= shift;
        voice[v].t_play -= shift;
    }
    for (v = 0; v < nsvoices; v++) {
        svoice[v].t_next -= shift;
        svoice[v].fade_t -= shift;
    }
    tick_t -= shift;
    now -= shift;
    epoch += (uint64_t)(secs * fs);
}

/* the music code when it is due, and the voices, to n more output samples; then those samples */
static double trk[CHUNK * 2];

static void make(float *lr, int16_t *pcm, float *f32, int n)
{
    uint64_t want = out_at + (uint64_t)n + HALF + 1;        /* the samples needed final: changes before this */
    int64_t until = (int64_t)(want - epoch) * Q;
    int k;
    while (now < until) {
        int64_t t = until;
        if (music.tick && music.hz && tick_t < t)
            t = tick_t;
        run_to(t);
        if (music.tick && music.hz && now == tick_t) {
            music.tick();
            atomic_fetch_add(&ticks_done, 1);
            tick_t += (int64_t)tick_q;
            tick_rem += tick_r;
            if (tick_rem >= music.hz) {
                tick_rem -= music.hz;
                tick_t++;
            }
        }
        rebase();
        until = (int64_t)(want - epoch) * Q;
    }
    memset(trk, 0, sizeof trk[0] * 2 * (size_t)n);
    eng_music_mix(trk, n);                                  /* the music player's track */
    if (music.mix) {                                        /* the game's own sound */
        static float own[CHUNK * 2];
        memset(own, 0, sizeof own[0] * 2 * (size_t)n);
        music.mix(own, (uint32_t)n, (uint32_t)fs);
        for (k = 0; k < 2 * n; k++)
            trk[k] += own[k];
    }
    if (atomic_load_explicit(&snap_state, memory_order_acquire) == SNAP_ASKED)
        snap_take();                                        /* an inspection's copy, on this thread (inspect.c) */
    for (k = 0; k < n; k++) {
        unsigned j = (unsigned)(out_at & (RING - 1));
        double l, r;
        levl += diffl[j];
        levr += diffr[j];
        l = levl + ringl[j] + trk[2 * k];
        r = levr + ringr[j] + trk[2 * k + 1];
        ringl[j] = ringr[j] = diffl[j] = diffr[j] = 0;
        out_at++;
        if (muted)
            l = r = 0;
        l = l < -1 ? -1 : l > 1 ? 1 : l;
        r = r < -1 ? -1 : r > 1 ? 1 : r;
        if (lr) {
            lr[2 * k] = (float)l;
            lr[2 * k + 1] = (float)r;
        }
        if (pcm) {
            pcm[2 * k] = (int16_t)lrint(l * 32767);
            pcm[2 * k + 1] = (int16_t)lrint(r * 32767);
        }
        if (f32) {
            f32[2 * k] = (float)l;
            f32[2 * k + 1] = (float)r;
        }
    }
}

static void sound_init(int rate)
{
    int k;
    fs = rate;
    count_tu = 11 * fs;
    tick_q = (uint64_t)(fs * Q) / music.hz;
    tick_r = (uint64_t)(fs * Q) % music.hz;
    for (k = 0; k <= 90; k++)
        gain_units[k] = pow(10.0, -1.5 * k / 20.0) / 6.0;
    for (k = 0; k < MAX_VOICES; k++)
        voice[k].lfsr = 1;
    for (k = 0; k < MAX_SVOICES; k++)
        svoice[k].vol_l = svoice[k].vol_r = 255;
    table_make();
    eng_music_start((uint32_t)rate);
    atomic_store(&ready, 1);
}

/* ---- on the host's audio thread ---- */

static void audio_cb(float *lr, int frames, void *user)
{
    uint64_t t0 = host_ticks_ns();
    int done = 0;
    (void)user;
    eng_role = ENG_AUDIO;
    if (!atomic_load(&ready)) {
        memset(lr, 0, (size_t)frames * 2 * sizeof *lr);
        return;
    }
    while (done < frames) {
        int n = frames - done > CHUNK ? CHUNK : frames - done;
        make(lr + 2 * done, NULL, NULL, n);
        done += n;
    }
    atomic_fetch_add(&cost_ns, host_ticks_ns() - t0);
    atomic_fetch_add(&cost_frames, (uint64_t)frames);
}

/* the audio thread's time per second of sound, since last asked */
double eng_sound_cost_ms(void)
{
    uint64_t ns = atomic_exchange(&cost_ns, 0), n = atomic_exchange(&cost_frames, 0);
    return n && fs ? (double)ns / 1e6 * (double)fs / (double)n : 0;
}

/* ---- for the loop ---- */
static int have_device, stop_flag;
static host_thread *silent;

/* with no device the music still runs at its own rate */
static void silent_thread(void *arg)
{
    uint64_t start = host_ticks_ns();
    (void)arg;
    eng_role = ENG_AUDIO;
    while (!stop_flag) {
        uint64_t due = (host_ticks_ns() - start) * (uint64_t)fs / 1000000000u;
        while (out_at < due) {
            int n = due - out_at > CHUNK ? CHUNK : (int)(due - out_at);
            make(NULL, NULL, NULL, n);
        }
        host_sleep_ms(4);
    }
}

/* the one-way queue, made before the game's init: init is the game thread's, and may send (api.md 2, 6.1); what it sends
   waits for the music code's first tick */
void eng_sound_queue(const npce_music *m)
{
    if (m->queue_bytes && !queue) {
        queue_size = m->queue_bytes + 1;
        queue = (uint8_t *)malloc(queue_size);
        if (!queue)
            exit(70);
    }
}

void eng_sound_start(const npce_music *m, int headless, const char *sound_path)
{
    int rate;
    music = *m;
    if (!music.hz)
        music.tick = NULL;
    if (!music.tick)
        music.hz = 1;               /* (no ticks: only the tick's arithmetic is set) */
    eng_sound_queue(m);
    if (sound_path && !(sound_file = fopen(sound_path, "wb")))
        fprintf(stderr, "nativepce: cannot write %s\n", sound_path);
    if (headless) {
        /* for the checks: NPCE_DEV_SOUND_RATE the headless rate (48,000 Hz otherwise, api.md 10); NPCE_DEV_SOUND_F32=1
           the --sound file as 32-bit floats, as the mix made them, before the 16 bits */
        const char *dr = getenv("NPCE_DEV_SOUND_RATE");
        int r = dr ? atoi(dr) : HEADLESS_RATE;
        sound_f32 = getenv("NPCE_DEV_SOUND_F32") && atoi(getenv("NPCE_DEV_SOUND_F32"));
        sound_init(r >= 8000 && r <= 384000 ? r : HEADLESS_RATE);
        sound_on_game_thread = 1;
        return;
    }
    rate = host_audio_open(0, audio_cb, NULL);      /* the device's own rate */
    have_device = rate > 0;
    sound_init(have_device ? rate : HEADLESS_RATE);
    if (!have_device)
        silent = host_thread_start(silent_thread, NULL, "npce audio");
    if (getenv("NPCE_SOUND_INFO"))
        fprintf(stderr, "nativepce: sound at %d Hz, %s\n", (int)fs, have_device ? "to the audio device" : "no audio device");
}

void eng_sound_stop(void)
{
    eng_music_stop();                   /* (its thread runs from before the game's init) */
    if (have_device)
        host_audio_close();
    if (silent) {
        stop_flag = 1;
        host_thread_join(silent);
    }
    if (sound_file)
        fclose(sound_file);
    if (getenv("NPCE_SOUND_INFO"))
        fprintf(stderr, "nativepce: %llu ticks of the music code, %llu samples at %d Hz\n",
                (unsigned long long)atomic_load(&ticks_done), (unsigned long long)out_at, (int)fs);
}

/* headless: the sound up to `updates` updates, in order on the game thread */
void eng_sound_advance(uint64_t updates, uint32_t update_hz)
{
    int role = eng_role;
    uint64_t due = updates * (uint64_t)fs / update_hz;
    static int16_t pcm[CHUNK * 2];
    static float f32[CHUNK * 2];
    eng_role = ENG_AUDIO;
    while (out_at < due) {
        int n = due - out_at > CHUNK ? CHUNK : (int)(due - out_at);
        eng_music_headless_fill();                          /* the decoder ahead of this piece (the game thread waits) */
        make(NULL, sound_f32 ? NULL : pcm, sound_f32 ? f32 : NULL, n);
        if (sound_file)
            fwrite(sound_f32 ? (const void *)f32 : (const void *)pcm, sound_f32 ? 8 : 4, (size_t)n, sound_file);
    }
    eng_role = role;
}

/* ---- calls: game thread ---- */

npce_sample npce_sample_load(const void *data, uint32_t size, npce_sample_format f)
{
    static const char call[] = "npce_sample_load";
    npce_sample r = { 0 };
    Sample *s;
    const Sample *was;
    uint8_t *copy;
    uint32_t i, lim = atomic_load(&limit_bytes);
    if (!eng_on(call, ENG_GAME))
        return r;
    if (f != NPCE_SAMPLE_ADPCM && f != NPCE_SAMPLE_STEPS && f != NPCE_SAMPLE_PCM16) {
        eng_report(call, "format %d", (int)f);
        return r;
    }
    if (!data || !size || (f == NPCE_SAMPLE_PCM16 && size % 2) || nsamples == MAX_SAMPLES) {
        eng_report(call, "%u bytes, format %d", size, (int)f);
        return r;
    }
    /* the limit is the console's ADPCM memory (A-1): ADPCM samples alone count against it */
    if (f == NPCE_SAMPLE_ADPCM && lim && (uint64_t)used_bytes + size > lim) {
        eng_report(call, "%u bytes of ADPCM would make the ADPCM samples %llu bytes, past the limit of %u", size,
                   (unsigned long long)used_bytes + size, lim);
        return r;
    }
    if (f == NPCE_SAMPLE_STEPS)
        for (i = 0; i < size; i++)
            if (((const uint8_t *)data)[i] > 31) {
                eng_report(call, "step %u is %u: steps are 0-31", i, ((const uint8_t *)data)[i]);
                return r;
            }
    if (eng_ahead && !ahead_from) {
        ahead_from = nsamples;
        ahead_used = used_bytes;
    } else if (!eng_ahead) {
        ahead_from = 0;         /* draw's own, past them: none go back */
        /* what a step ahead loaded here and was put back: the same again is that one */
        if ((was = atomic_load(&samples[nsamples])) && was->format == f && was->size == size && !memcmp(was->data, data, size)) {
            if (f == NPCE_SAMPLE_ADPCM)
                used_bytes += size;
            r.id = nsamples++;
            return r;
        }
    }
    s = (Sample *)malloc(sizeof *s);
    copy = (uint8_t *)malloc(size);
    if (!s || !copy)
        exit(70);
    memcpy(copy, data, size);
    s->data = copy;
    s->size = size;
    s->count = f == NPCE_SAMPLE_PCM16 ? size / 2 : f == NPCE_SAMPLE_ADPCM ? 2 * size : size;
    s->format = (uint8_t)f;
    s->id = nsamples;
    if (f == NPCE_SAMPLE_ADPCM)
        used_bytes += size;
    atomic_store(&samples[nsamples], s);
    r.id = nsamples++;
    return r;
}

/* the samples the steps ahead loaded are the last: their ids go back. Never freed, as the audio thread takes no lock. And the
   music player's tracks they opened */
void eng_sound_undo(void)
{
    if (ahead_from) {
        nsamples = ahead_from;
        used_bytes = ahead_used;
        ahead_from = 0;
    }
    eng_music_undo();
}

void npce_sound_limits_set(const npce_sound_limits *l)
{
    if (eng_on("npce_sound_limits_set", ENG_GAME) && l && !eng_ahead) {
        atomic_store(&limit_voices, l->psg_voices);
        atomic_store(&limit_svoices, l->sample_voices);
        atomic_store(&limit_bytes, l->sample_bytes);
    }
}

void npce_music_send(const void *message, uint32_t size)
{
    static const char call[] = "npce_music_send";
    uint32_t h, t, room, i;
    if (!eng_on(call, ENG_GAME) || eng_ahead)       /* the real update sends it */
        return;
    if (!queue) {
        eng_report(call, "no queue: music.queue_bytes is 0");
        return;
    }
    h = atomic_load(&queue_head);
    t = atomic_load(&queue_tail);
    room = (t + queue_size - h - 1) % queue_size;
    if (size + 4 > room) {
        eng_report(call, "%u bytes do not fit the queue's %u", size, room);
        return;
    }
    for (i = 0; i < 4; i++)
        queue[(h + i) % queue_size] = (uint8_t)(size >> (8 * i));
    for (i = 0; i < size; i++)
        queue[(h + 4 + i) % queue_size] = ((const uint8_t *)message)[i];
    atomic_store(&queue_head, (h + 4 + size) % queue_size);
}

/* ---- calls: audio thread ---- */

uint32_t npce_music_receive(void *buffer, uint32_t max)
{
    static const char call[] = "npce_music_receive";
    uint32_t h, t, size = 0, i;
    if (!eng_on_audio(call) || !queue)
        return 0;
    h = atomic_load(&queue_head);
    t = atomic_load(&queue_tail);
    if (h == t)
        return 0;
    for (i = 0; i < 4; i++)
        size |= (uint32_t)queue[(t + i) % queue_size] << (8 * i);
    if (size > max) {
        eng_report_audio(call, "a message of %u bytes for a buffer of %u", size, max);
        atomic_store(&queue_tail, (t + 4 + size) % queue_size);
        return 0;
    }
    for (i = 0; i < size; i++)
        ((uint8_t *)buffer)[i] = queue[(t + 4 + i) % queue_size];
    atomic_store(&queue_tail, (t + 4 + size) % queue_size);
    return size;
}

static int voice_ok(const char *call, uint32_t v)
{
    uint32_t lim = atomic_load(&limit_voices);
    if (!eng_on_audio(call))
        return 0;
    if (v >= MAX_VOICES || (lim && v >= lim)) {
        eng_report_audio(call, "voice %u (the limit %u; the engine holds %d)", v, lim, MAX_VOICES);
        return 0;
    }
    if (!voice[v].used) {
        voice[v].used = 1;
        voice[v].t_noise = now;
        if ((int)v >= nvoices)
            nvoices = (int)v + 1;
    }
    return 1;
}

void npce_psg_mode(uint32_t v, npce_psg_kind mode)
{
    static const char call[] = "npce_psg_mode";
    Voice *x;
    if (!voice_ok(call, v))
        return;
    if (mode != NPCE_PSG_OFF && mode != NPCE_PSG_WAVE && mode != NPCE_PSG_DIRECT) {
        eng_report_audio(call, "mode %d", (int)mode);
        return;
    }
    x = &voice[v];
    if (x->mode == mode)
        return;
    x->running = 0;                                         /* the step held where it is (provisional) */
    if (x->mode == NPCE_PSG_DIRECT) {                       /* out of direct mode: from the first step (P-3) */
        x->idx = 0;
        x->play = NULL;
    }
    x->mode = (uint8_t)mode;
    if (mode == NPCE_PSG_WAVE && !(v == 1 && lfo_hold)) {   /* the step afresh, at the period now (provisional) */
        x->t_step = now + step_tu((int)v, now);
        x->running = 1;
    }
    set_value((int)v, now, value_now((int)v, now));
}

void npce_psg_wave(uint32_t v, const uint8_t steps[32])
{
    static const char call[] = "npce_psg_wave";
    Voice *x;
    int k;
    if (!voice_ok(call, v))
        return;
    if (!steps) {
        eng_report_audio(call, "no steps");
        return;
    }
    for (k = 0; k < 32; k++)
        if (steps[k] > 31) {
            eng_report_audio(call, "step %d is %u: steps are 0-31", k, steps[k]);
            return;
        }
    x = &voice[v];
    memcpy(x->wave, steps, 32);
    x->idx = 0;                                             /* from the first step (P-3) */
    if (x->running)
        x->t_step = now + step_tu((int)v, now);
    set_value((int)v, now, value_now((int)v, now));
}

void npce_psg_period(uint32_t v, uint16_t period)
{
    static const char call[] = "npce_psg_period";
    if (!voice_ok(call, v))
        return;
    if (period > 4095) {
        eng_report_audio(call, "period %u: 0-4095", period);
        return;
    }
    voice[v].period = period;                               /* from the next step (provisional) */
}

void npce_psg_volume(uint32_t v, uint8_t level, uint8_t left, uint8_t right)
{
    static const char call[] = "npce_psg_volume";
    if (!voice_ok(call, v))
        return;
    if (level > 31 || left > 15 || right > 15) {
        eng_report_audio(call, "level %u, left %u, right %u: 0-31 and 0-15", level, left, right);
        return;
    }
    voice[v].level = level;
    voice[v].bal_l = left;
    voice[v].bal_r = right;
    gains((int)v, now);
}

void npce_psg_direct(uint32_t v, uint8_t step)
{
    static const char call[] = "npce_psg_direct";
    Voice *x;
    if (!voice_ok(call, v))
        return;
    if (step > 31) {
        eng_report_audio(call, "step %u: 0-31", step);
        return;
    }
    x = &voice[v];
    x->play = NULL;
    x->direct = centred(step);
    x->direct5 = step;
    if (x->mode == NPCE_PSG_DIRECT)
        set_value((int)v, now, x->direct);
}

void npce_psg_play(uint32_t v, npce_sample s, uint32_t rate_mhz)
{
    static const char call[] = "npce_psg_play";
    const Sample *smp = s.id && s.id < MAX_SAMPLES ? atomic_load(&samples[s.id]) : NULL;
    uint64_t whole;
    Voice *x;
    if (!voice_ok(call, v))
        return;
    if (!smp || !rate_mhz || smp->format == NPCE_SAMPLE_ADPCM) {
        eng_report_audio(call, "sample %u at %u mHz%s", s.id, rate_mhz,
                         smp && smp->format == NPCE_SAMPLE_ADPCM ? ": an ADPCM sample is a sample voice's (npce_voice_play)" : "");
        return;
    }
    x = &voice[v];
    whole = 1000u * (uint64_t)fs * (uint64_t)Q;             /* tu a value, times rate_mhz */
    x->play = smp;
    x->ppos = 0;
    x->play_q = (int64_t)(whole / rate_mhz);
    x->play_r = whole % rate_mhz;
    x->play_den = rate_mhz;
    x->play_rem = 0;
    x->t_play = now + x->play_q;
    x->direct = sample_value(smp, 0, &x->direct5);
    if (x->mode == NPCE_PSG_DIRECT)
        set_value((int)v, now, x->direct);
}

void npce_psg_noise(uint32_t v, uint8_t on, uint8_t rate)
{
    static const char call[] = "npce_psg_noise";
    Voice *x;
    if (!voice_ok(call, v))
        return;
    if (rate > 31) {
        eng_report_audio(call, "rate %u: 0-31", rate);
        return;
    }
    x = &voice[v];
    x->nrate = rate;                                        /* while on: from its next value (provisional) */
    if (on && !x->noise) {
        x->t_noise = now + noise_tu(x);
        x->nbit = (uint8_t)(x->lfsr & 1);
    }
    x->noise = on != 0;
    set_value((int)v, now, value_now((int)v, now));
}

void npce_psg_lfo(uint8_t depth, uint8_t rate, uint8_t hold)
{
    static const char call[] = "npce_psg_lfo";
    Voice *one;
    if (!voice_ok(call, 0) || !voice_ok(call, 1))
        return;
    if (depth > 3) {
        eng_report_audio(call, "depth %u: 0-3", depth);
        return;
    }
    one = &voice[1];
    lfo_depth = depth;
    lfo_rate = rate;
    if (hold && !lfo_hold) {                                /* voice 1 back to its first step, and held */
        one->idx = 0;
        one->running = 0;
    } else if (!hold && lfo_hold && one->mode == NPCE_PSG_WAVE) {
        one->t_step = now + step_tu(1, now);
        one->running = 1;
    }
    lfo_hold = hold != 0;
    set_value(1, now, value_now(1, now));
    set_value(0, now, value_now(0, now));
}

void npce_psg_balance(uint8_t left, uint8_t right)
{
    static const char call[] = "npce_psg_balance";
    int v;
    if (!eng_on_audio(call))
        return;
    if (left > 15 || right > 15) {
        eng_report_audio(call, "left %u, right %u: 0-15", left, right);
        return;
    }
    gbal_l = left;
    gbal_r = right;
    for (v = 0; v < nvoices; v++)
        if (voice[v].used)
            gains(v, now);
}

npce_psg_state npce_psg_read(uint32_t v)
{
    npce_psg_state st = { 0, 0 };
    const Voice *x;
    if (!voice_ok("npce_psg_read", v))
        return st;
    x = &voice[v];
    st.step = x->idx;
    if (x->mode == NPCE_PSG_WAVE)
        st.output = x->noise ? (uint8_t)(x->nbit ? 31 : 0) : x->wave[x->idx];
    else if (x->mode == NPCE_PSG_DIRECT)
        st.output = x->direct5;
    return st;
}

void npce_sound_mute(int on)
{
    if (eng_on_audio("npce_sound_mute"))
        muted = on != 0;
}

/* ---- sample voices: audio thread (api.md 6.4) ---- */

static SVoice *svoice_of(const char *call, uint32_t v)
{
    uint32_t lim = atomic_load(&limit_svoices);
    if (!eng_on_audio(call))
        return NULL;
    if (v >= MAX_SVOICES || (lim && v >= lim)) {
        eng_report_audio(call, "sample voice %u (the limit %u; the engine holds %d)", v, lim, MAX_SVOICES);
        return NULL;
    }
    if (!svoice[v].used) {
        svoice[v].used = 1;
        if ((int)v >= nsvoices)
            nsvoices = (int)v + 1;
    }
    return &svoice[v];
}

void npce_voice_play(uint32_t v, const npce_voice *p)
{
    static const char call[] = "npce_voice_play";
    SVoice *x = svoice_of(call, v);
    const Sample *smp;
    uint64_t whole, num, den;
    uint32_t stop_at;
    if (!x)
        return;
    smp = p && p->sample.id && p->sample.id < MAX_SAMPLES ? atomic_load(&samples[p->sample.id]) : NULL;
    if (!smp) {
        eng_report_audio(call, "sample %u is not loaded", p ? p->sample.id : 0);
        return;
    }
    stop_at = p->length ? p->start + p->length : smp->count;
    if (p->start >= smp->count || stop_at > smp->count || stop_at < p->start) {
        eng_report_audio(call, "start %u, length %u: the sample has %u", p->start, p->length, smp->count);
        return;
    }
    if (p->end > NPCE_END_LOOP || (!p->rate_mhz && (smp->format != NPCE_SAMPLE_ADPCM || p->adpcm_rate > 15))) {
        eng_report_audio(call, "end %u, rate_mhz %u, adpcm_rate %u", p->end, p->rate_mhz, p->adpcm_rate);
        return;
    }
    whole = 1000u * (uint64_t)fs * (uint64_t)Q;             /* tu a value, times its rate in mHz */
    if (p->rate_mhz) {
        num = whole;
        den = p->rate_mhz;
    } else {                                                /* the console's n: the base / (16 - n) (A-3) */
        num = whole * (uint64_t)(16 - p->adpcm_rate);
        den = NPCE_ADPCM_BASE_MHZ;
    }
    x->s = smp;
    x->rate_mhz = p->rate_mhz;
    x->adpcm_rate = p->adpcm_rate;
    x->start = p->start;
    x->stop_at = stop_at;
    x->end = p->end;
    x->q = (int64_t)(num / den);
    x->r = num % den;
    x->den = den;
    x->rem = 0;
    x->t_next = now + x->q;
    x->playing = 1;
    x->ended = 0;
    sv_restart(x);
    sv_gains(x, now);
    sv_set(x, now, sv_value(x));                            /* the first value from the call */
}

void npce_voice_stop(uint32_t v)
{
    SVoice *x = svoice_of("npce_voice_stop", v);
    if (!x)
        return;
    x->playing = 0;
    sv_set(x, now, 0);
}

void npce_voice_volume(uint32_t v, uint8_t left, uint8_t right)
{
    SVoice *x = svoice_of("npce_voice_volume", v);
    if (!x)
        return;
    x->fade_n = 0;
    x->vol_l = left;
    x->vol_r = right;
    sv_gains(x, now);
}

void npce_voice_fade(uint32_t v, uint8_t to, uint32_t ms)
{
    SVoice *x = svoice_of("npce_voice_fade", v);
    uint64_t n;
    if (!x)
        return;
    n = (uint64_t)ms * (uint64_t)fs / 1000;                 /* a step at each output sample over ms */
    if (!n) {
        npce_voice_volume(v, to, to);
        return;
    }
    x->from_l = x->vol_l;
    x->from_r = x->vol_r;
    x->to = to;
    x->fade_k = 0;
    x->fade_n = n;
    x->fade_t = (now / Q + 1) * Q;                          /* the next output sample's time */
}

npce_voice_state npce_voice_read(uint32_t v)
{
    npce_voice_state st = { 0, 0, 0, 0 };
    SVoice *x = svoice_of("npce_voice_read", v);
    uint32_t len;
    if (!x)
        return st;
    st.playing = x->playing;
    st.ended = x->ended;
    if (x->playing) {
        len = x->stop_at - x->start;
        st.left = x->pos < x->stop_at ? x->stop_at - x->pos : 0;
        st.half = (uint8_t)(2u * (uint64_t)st.left < (uint64_t)len);
    }
    return st;
}

/* ---- an inspection's sound, on the game thread ---- */

void eng_sound_inspect_ask(void)
{
    if (sound_on_game_thread || !atomic_load(&ready)) {
        int role = eng_role;
        eng_role = ENG_AUDIO;
        snap_take();                    /* the sound is this thread's now (headless), or has not begun */
        eng_role = role;
    } else
        atomic_store_explicit(&snap_state, SNAP_ASKED, memory_order_release);
}

int eng_sound_inspect_ready(void) { return atomic_load_explicit(&snap_state, memory_order_acquire) == SNAP_TAKEN; }

void eng_sound_inspect_write(FILE *f)
{
    static const char *const mode[] = { "off", "wave", "direct" }, *const format[] = { "adpcm", "steps", "pcm16" },
                      *const end[] = { "stop", "on", "loop" };
    int v;
    uint32_t i, n;
    fprintf(f, "sound.at_sample %llu\nsound.rate %lld\nsound.muted %d\n", (unsigned long long)snap.at, (long long)fs,
            snap.muted);
    fprintf(f, "music_code.hz %u\nmusic_code.ticks %llu\nmusic_code.queue %u of %u\n", music.tick ? music.hz : 0,
            (unsigned long long)snap.ticks, snap.queued, queue_size ? queue_size - 1 : 0);
    fprintf(f, "sound.limits psg_voices %u sample_voices %u sample_bytes %u\nsound.adpcm_bytes %u\n",
            atomic_load(&limit_voices), atomic_load(&limit_svoices), atomic_load(&limit_bytes), used_bytes);
    n = nsamples;
    fprintf(f, "samples.count %u\nsamples.columns format bytes values\n", n - 1);
    for (i = 1; i < n; i++) {
        const Sample *s = atomic_load(&samples[i]);
        if (s)
            fprintf(f, "samples.%u %s %u %u\n", i, format[s->format], s->size, s->count);
    }
    fprintf(f, "psg.balance %u %u\npsg.lfo depth %u rate %u hold %u\n", snap.gbal_l, snap.gbal_r, snap.lfo_depth,
            snap.lfo_rate, snap.lfo_hold);
    fprintf(f, "psg.count %d\npsg.columns mode period level left right noise noise_rate step output direct sample "
               "sample_value\n", snap.nvoices);
    for (v = 0; v < snap.nvoices; v++) {
        const Voice *x = &snap.voice[v];
        uint8_t out = 0;
        if (!x->used)
            continue;
        if (x->mode == NPCE_PSG_WAVE)
            out = x->noise ? (uint8_t)(x->nbit ? 31 : 0) : x->wave[x->idx];
        else if (x->mode == NPCE_PSG_DIRECT)
            out = x->direct5;
        fprintf(f, "psg.%d %s %u %u %u %u %u %u %u %u %u %u %u\n", v, mode[x->mode <= 2 ? x->mode : 0], x->period,
                x->level, x->bal_l, x->bal_r, x->noise, x->nrate, x->idx, out, x->direct5, x->play ? x->play->id : 0,
                x->play ? x->ppos : 0);
        {
            char key[32];
            snprintf(key, sizeof key, "psg.%d.wave", v);
            eng_inspect_hex(f, key, x->wave, 32);
        }
    }
    fprintf(f, "voices.count %d\nvoices.columns sample start length rate_mhz adpcm_rate end playing ended at volume_left "
               "volume_right fade_to fade_samples_left\n", snap.nsvoices);
    for (v = 0; v < snap.nsvoices; v++) {
        const SVoice *x = &snap.svoice[v];
        if (!x->used)
            continue;
        fprintf(f, "voices.%d %u %u %u %u %u %s %u %u %u %.9g %.9g %u %llu\n", v, x->s ? x->s->id : 0, x->start,
                x->stop_at - x->start, x->rate_mhz, x->adpcm_rate, end[x->end <= 2 ? x->end : 0], x->playing, x->ended,
                x->pos, x->vol_l, x->vol_r, x->fade_n ? x->to : 0,
                (unsigned long long)(x->fade_n ? x->fade_n - x->fade_k : 0));
    }
    atomic_store(&snap_state, SNAP_IDLE);
}
