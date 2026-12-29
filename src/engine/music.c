/* music.c: the music player (docs/api.md 6.6, plan stage 7): sound files from the game's package, decoded off the audio
 * thread and streamed through a bounded buffer, so a whole track is never in memory.
 *
 * Three threads, and what each may do:
 *   - The game thread opens a track (the file's header, its rate, channels and length: decoders.c) and asks for play,
 *     stop, pause, volume and fade. It tells the decoder thread under a mutex, and the mix through a one-way queue.
 *   - The decoder thread ("npce music") owns the decoders while a track plays: it seeks, decodes and writes frames into
 *     the ring, and waits, sleeps and reads files as it needs.
 *   - The mix (the audio thread; headless, the game thread in order) reads the ring. It takes no lock and never waits:
 *     it reads only atomics and the ring's frames, and what it has not got it does without (below).
 *
 * The ring: RING frames, two floats each, at the file's rate (65,536 frames, 1.37 s at 48 kHz). One writer (the decoder
 * thread) moves `head` on as it writes; one reader (the mix) moves `tail` on as it has done with frames. Each is an
 * atomic written by one side only, so neither waits for the other: the decoder writes only where the mix is not
 * reading (between head and tail + RING), the mix reads only what the decoder has written (below head).
 *
 * A new play or a stop is a new generation, G. The decoder stops writing the old stream and says so (prod_gen = G);
 * the mix, once it has seen both the request (from its queue) and that, drops what is left of the old stream
 * (tail = head) and says so (ack_gen = G); only then does the decoder write the new stream, from the ring's head. So
 * the old stream's frames are never taken for the new one's, and no side waits on the other: until it is done the mix
 * gives silence for the track.
 *
 * The stream. Frame s of a play (s from 0) is the file's frame `from + s` up to the file's end, and with a loop then
 * `loop_from` on, again and again. The decoder writes exactly that sequence: at the file's end it goes on from a second
 * decoder of the same file, already moved to `loop_from` while the ring was full, so the frame after the last is
 * `loop_from` with no gap and no repeat. The mix counts the output samples it has given the stream, n, and is at
 * stream position n x file rate / output rate, kept exactly as a whole number of frames and a remainder over the output
 * rate; the frame being heard is that position's whole frames, mapped to the file's frame as above.
 *
 * To the output's rate: when the file's rate is the output's, each output sample is a frame, as it is. Otherwise each
 * is the stream band-limited and taken at its position: a Kaiser-windowed sinc, its cut-off centred at half the lower of
 * the two rates with a transition of a sixth of that rate, beta 8.1 (at least 82 dB down: the filter stage 6 uses for
 * the PSG), 32 taps at the lower rate (more input frames when the file's rate is the higher), from a table of 512
 * phases interpolated linearly, made on the game thread for each rate a track has.
 *
 * When the decoder falls behind (the frames the next output sample needs are not in the ring and the stream has not
 * ended), the mix gives silence for that sample and does not move on: the music stops where it was and goes on from
 * the same frame when frames come, losing and repeating nothing; its place in time is later by the silence. The
 * shortfall is counted, and the decoder thread reports it (stderr) once it has frames again. Silence before a play's
 * first frame (the decoder starting on it) is counted apart, as waiting; the run's totals of both are reported at its
 * end when either is not 0.
 *
 * Headless, the game thread lets the decoder fill the ring before each piece of the mix (eng_music_headless_fill), so
 * the mix never runs short and a run repeats exactly; that wait is the game thread's, not the mix's. */
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "decoders.h"
#include "engine.h"
#include "host.h"

#define MAX_TRACKS 64
#define RING (1u << 16)                 /* frames */
#define CHUNK_FRAMES 4096               /* the decoder's piece */
#define FPHASES 512
#define CMDS 256                        /* the game's requests to the mix, in flight */
#define BETA 8.1

typedef struct Track {
    char path[512];
    eng_dec *dec[2];                    /* [0] opened by the game thread; [1] for the loop, made by the decoder thread */
    uint32_t rate, channels;
    uint64_t frames;
    int closing;
    int ahead;                          /* a step ahead opened it (eng_music_undo) */
} Track;

typedef struct Filter {
    uint32_t fr, fs;
    int half;                           /* taps each side, in input frames: the kernel reaches half - 1 back, half on */
    float *t;                           /* (FPHASES + 1) x 2 half */
} Filter;

enum { C_PLAY = 1, C_PAUSE, C_VOLUME, C_FADE };
typedef struct Cmd {
    int kind;
    uint32_t gen, id, rate;
    uint64_t frames, from, loop_from;
    int loop, on;
    const Filter *flt;
    uint8_t v;
    uint32_t ms;
} Cmd;

/* the game thread's */
static Track *tracks[MAX_TRACKS + 1];   /* NULL: free; set by the game thread, cleared by the decoder thread (lock) */
static Filter *filters[32];
static int nfilters;
static uint32_t gen_next;
static uint32_t out_rate;

/* game -> decoder, under lock */
static host_mutex *lock;
static host_cond *work, *progress;
static host_thread *thread;
static struct { uint32_t gen, id; uint64_t from, loop_from; int loop; } req;
static int stopping, closes, stopped;
/* the decoder thread's state, read by the headless fill under the lock */
static uint32_t d_gen;
static int d_acked = 1, d_done = 1, d_busy;
static Track *d_x;

/* game -> mix */
static Cmd cmds[CMDS];
static atomic_uint cmd_head, cmd_tail;

/* decoder <-> mix */
static float ring[RING * 2];
static _Atomic uint64_t head, tail;     /* frames written; frames done with (absolute counts) */
static _Atomic uint32_t prod_gen, ack_gen;
static _Atomic uint64_t prod_end = UINT64_MAX;   /* the absolute frame the stream ends at, once the decoder found it */
static _Atomic uint64_t short_samples, short_gaps, wait_samples;   /* silence for want of the decoder */

/* mix -> game: what npce_track_read gives, under a sequence count (odd while written) */
static atomic_uint st_seq;
static _Atomic uint32_t st_id, st_rate;
static _Atomic uint8_t st_playing, st_paused, st_ended;
static _Atomic uint64_t st_frame;

/* the mix's own */
enum { M_IDLE, M_WAIT, M_PLAY, M_ENDED };
static struct {
    int state;
    uint32_t gen, id, fr;
    uint64_t frames, from, loop_from;
    int loop;
    const Filter *flt;
    uint64_t base;                      /* the absolute ring frame of stream frame 0 */
    uint64_t whole, rem;                /* the position: whole frames and rem / fs */
    uint64_t heard;                     /* the stream frame of the last sample given */
    int given, starved;
    int paused;
    double vol, step;                   /* the volume, 0-255, and its change a sample while fading */
    uint64_t fade_left;
    uint8_t fade_to;
} m = { .vol = 255 };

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

static const Filter *filter_for(uint32_t fr, uint32_t fs)
{
    Filter *f;
    double low = fr < fs ? fr : fs, fc = 0.5 * low / fr, i0b = bessel_i0(BETA);   /* the cut-off, in cycles a frame */
    int p, k, n;
    if (fr == fs)
        return NULL;
    for (k = 0; k < nfilters; k++)
        if (filters[k]->fr == fr && filters[k]->fs == fs)
            return filters[k];
    if (nfilters == (int)(sizeof filters / sizeof *filters))
        return NULL;
    f = (Filter *)calloc(1, sizeof *f);
    if (!f)
        exit(70);
    f->fr = fr;
    f->fs = fs;
    f->half = (int)ceil(16.0 * (double)fr / low);           /* 16 samples of the lower rate each side */
    n = 2 * f->half;
    f->t = (float *)malloc(sizeof *f->t * (size_t)(FPHASES + 1) * (size_t)n);
    if (!f->t)
        exit(70);
    for (p = 0; p <= FPHASES; p++) {
        double frac = (double)p / FPHASES, sum = 0, w[1024];
        for (k = 0; k < n; k++) {
            /* tap k weighs stream frame whole + k - (half - 1); the position is frac past whole */
            double x = (double)(k - (f->half - 1)) - frac, u = x / f->half;
            double s = x == 0 ? 2 * fc : sin(2 * M_PI * fc * x) / (M_PI * x);
            w[k] = fabs(u) >= 1 ? 0 : s * bessel_i0(BETA * sqrt(1 - u * u)) / i0b;
            sum += w[k];
        }
        for (k = 0; k < n; k++)                             /* each phase's gain at 0 Hz exactly 1 */
            f->t[p * n + k] = (float)(w[k] / sum);
    }
    filters[nfilters++] = f;
    return f;
}

/* ---- the game thread's calls ---- */

static void post(const Cmd *c)
{
    unsigned h = atomic_load(&cmd_head), t = atomic_load(&cmd_tail);
    if ((h + 1) % CMDS == t) {
        eng_report("npce_track", "more than %d requests to the music player before the sound took them", CMDS - 1);
        return;
    }
    cmds[h] = *c;
    atomic_store(&cmd_head, (h + 1) % CMDS);
}

static void request(uint32_t gen, uint32_t id, uint64_t from, int loop, uint64_t loop_from)
{
    host_mutex_lock(lock);
    req.gen = gen;
    req.id = id;
    req.from = from;
    req.loop = loop;
    req.loop_from = loop_from;
    host_cond_broadcast(work);
    host_mutex_unlock(lock);
}

static Track *track_of(const char *call, npce_track t)
{
    Track *x;
    host_mutex_lock(lock);
    x = t.id && t.id <= MAX_TRACKS ? tracks[t.id] : NULL;
    if (x && x->closing)
        x = NULL;
    host_mutex_unlock(lock);
    if (!x) {
        eng_report(call, "track %u is not open", t.id);
        return NULL;
    }
    return x;
}

npce_track npce_track_open(const char *asset)
{
    static const char call[] = "npce_track_open";
    npce_track r = { 0 };
    char why[160];
    eng_dec *d;
    Track *x;
    int i;
    if (!eng_on(call, ENG_GAME))
        return r;
    if (!asset || strlen(asset) >= sizeof x->path) {
        eng_report(call, "asset %s", asset ? asset : "(none)");
        return r;
    }
    host_mutex_lock(lock);
    for (i = 1; i <= MAX_TRACKS && tracks[i]; i++)
        ;
    host_mutex_unlock(lock);
    if (i > MAX_TRACKS) {
        eng_report(call, "more than %d tracks open", MAX_TRACKS);
        return r;
    }
    if (!(d = eng_dec_open(eng_asset_file(asset), why, sizeof why))) {
        fprintf(stderr, "nativepce: npce_track_open: %s: %s\n", asset, why);
        return r;
    }
    x = (Track *)calloc(1, sizeof *x);
    if (!x)
        exit(70);
    snprintf(x->path, sizeof x->path, "%s", asset);
    x->dec[0] = d;
    x->ahead = eng_ahead != 0;
    eng_dec_info(d, &x->rate, &x->channels, &x->frames);
    host_mutex_lock(lock);
    tracks[i] = x;
    host_mutex_unlock(lock);
    r.id = (uint32_t)i;
    return r;
}

void npce_track_play(npce_track t, uint64_t from, int loop, uint64_t loop_from)
{
    static const char call[] = "npce_track_play";
    Track *x;
    Cmd c = { 0 };
    if (!eng_on(call, ENG_GAME) || !(x = track_of(call, t)))
        return;
    if (from >= x->frames || (loop && loop_from >= x->frames)) {
        eng_report(call, "from %llu, loop_from %llu: the track has %llu frames", (unsigned long long)from,
                   (unsigned long long)loop_from, (unsigned long long)x->frames);
        return;
    }
    if (eng_ahead)
        return;                         /* the real update plays it */
    c.kind = C_PLAY;
    c.gen = ++gen_next;
    c.id = t.id;
    c.rate = x->rate;
    c.frames = x->frames;
    c.from = from;
    c.loop = loop != 0;
    c.loop_from = loop ? loop_from : 0;
    c.flt = out_rate ? filter_for(x->rate, out_rate) : NULL;     /* before the sound starts: made then */
    if (out_rate && x->rate != out_rate && !c.flt) {
        eng_report(call, "more than %d rates of tracks", (int)(sizeof filters / sizeof *filters));
        return;
    }
    request(c.gen, t.id, from, c.loop, c.loop_from);
    post(&c);
}

void npce_track_stop(void)
{
    Cmd c = { 0 };
    if (!eng_on("npce_track_stop", ENG_GAME) || eng_ahead)
        return;
    c.kind = C_PLAY;                    /* a play of nothing */
    c.gen = ++gen_next;
    request(c.gen, 0, 0, 0, 0);
    post(&c);
}

void npce_track_close(npce_track t)
{
    static const char call[] = "npce_track_close";
    Track *x;
    if (!eng_on(call, ENG_GAME) || !(x = track_of(call, t)) || eng_ahead)
        return;
    if (stopped) {                      /* after the sound has stopped (a game's shutdown): closed here */
        eng_dec_close(x->dec[0]);
        eng_dec_close(x->dec[1]);
        free(x);
        tracks[t.id] = NULL;
        return;
    }
    host_mutex_lock(lock);
    if (req.id == t.id) {               /* playing it: stopped first */
        host_mutex_unlock(lock);
        npce_track_stop();
        host_mutex_lock(lock);
    }
    x->closing = 1;
    closes = 1;
    host_cond_broadcast(work);
    host_mutex_unlock(lock);
}

/* the tracks the steps ahead opened, closed: nothing has played them, as a play is the real update's alone */
void eng_music_undo(void)
{
    int i;
    host_mutex_lock(lock);
    for (i = 1; i <= MAX_TRACKS; i++)
        if (tracks[i] && tracks[i]->ahead) {
            eng_dec_close(tracks[i]->dec[0]);
            free(tracks[i]);
            tracks[i] = NULL;
        }
    host_mutex_unlock(lock);
}

void npce_track_pause(int on)
{
    Cmd c = { 0 };
    if (!eng_on("npce_track_pause", ENG_GAME) || eng_ahead)
        return;
    c.kind = C_PAUSE;
    c.on = on != 0;
    post(&c);
}

void npce_track_volume(uint8_t volume)
{
    Cmd c = { 0 };
    if (!eng_on("npce_track_volume", ENG_GAME) || eng_ahead)
        return;
    c.kind = C_VOLUME;
    c.v = volume;
    post(&c);
}

void npce_track_fade(uint8_t to, uint32_t ms)
{
    Cmd c = { 0 };
    if (!eng_on("npce_track_fade", ENG_GAME) || eng_ahead)
        return;
    c.kind = C_FADE;
    c.v = to;
    c.ms = ms;
    post(&c);
}

npce_track_state npce_track_read(void)
{
    npce_track_state s;
    unsigned a, b;
    memset(&s, 0, sizeof s);
    if (!eng_on("npce_track_read", ENG_GAME))
        return s;
    do {
        a = atomic_load(&st_seq);
        s.track.id = atomic_load(&st_id);
        s.playing = atomic_load(&st_playing);
        s.paused = atomic_load(&st_paused);
        s.ended = atomic_load(&st_ended);
        s.frame = atomic_load(&st_frame);
        s.rate = atomic_load(&st_rate);
        b = atomic_load(&st_seq);
    } while ((a & 1) || a != b);
    return s;
}

/* ---- the decoder thread ---- */

static uint64_t short_told;

static void tell_short(void)
{
    uint64_t gaps = atomic_load(&short_gaps);
    if (gaps != short_told) {
        short_told = gaps;
        fprintf(stderr, "nativepce: music: the decoder fell behind: %llu output samples of silence in %llu gaps so far\n",
                (unsigned long long)atomic_load(&short_samples), (unsigned long long)gaps);
    }
}

/* writes up to n frames of lr at the ring's head */
static void ring_write(const float *lr, uint32_t n)
{
    uint64_t h = atomic_load_explicit(&head, memory_order_relaxed);
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint32_t j = (uint32_t)((h + i) & (RING - 1));
        ring[2 * j] = lr[2 * i];
        ring[2 * j + 1] = lr[2 * i + 1];
    }
    atomic_store_explicit(&head, h + n, memory_order_release);
}

/* the other decoder of x moved to loop_from, opened here the first time (decoder thread, unlocked) */
static int spare_to(Track *x, int other, uint64_t loop_from)
{
    if (!x->dec[other]) {
        char why[160];
        x->dec[other] = eng_dec_open(eng_asset_file(x->path), why, sizeof why);
        if (!x->dec[other])
            fprintf(stderr, "nativepce: music: %s: a second decoder for the loop: %s\n", x->path, why);
    }
    return x->dec[other] && eng_dec_seek(x->dec[other], loop_from);
}

static void decoder_thread(void *arg)
{
    static float buf[CHUNK_FRAMES * 2];
    int loop = 0, cur = 0, spare_ready = 0;
    uint64_t from = 0, loop_from = 0;
    (void)arg;
    host_mutex_lock(lock);
    for (;;) {
        Track *x = d_x;
        int i;
        if (stopping)
            break;
        if (req.gen != d_gen) {         /* a new play or a stop: the old stream's writing ends here */
            d_gen = req.gen;
            from = req.from;
            loop = req.loop;
            loop_from = req.loop_from;
            d_x = req.id ? tracks[req.id] : NULL;
            atomic_store(&prod_end, UINT64_MAX);
            atomic_store(&prod_gen, d_gen);
            d_acked = 0;
            d_done = !d_x;
            continue;
        }
        if (closes) {                   /* closed tracks, once not in use (a closed track was stopped first) */
            closes = 0;
            for (i = 1; i <= MAX_TRACKS; i++)
                if (tracks[i] && tracks[i]->closing) {
                    if (tracks[i] == d_x) {
                        closes = 1;
                        continue;
                    }
                    eng_dec_close(tracks[i]->dec[0]);
                    eng_dec_close(tracks[i]->dec[1]);
                    free(tracks[i]);
                    tracks[i] = NULL;
                }
        }
        if (!d_acked) {
            if (atomic_load(&ack_gen) != d_gen) {
                host_cond_wait(work, lock, 1000000);       /* the mix acknowledges at its next piece */
                continue;
            }
            d_acked = 1;
            if (x) {                    /* the stream starts: the decoder to `from` */
                d_busy = 1;
                host_mutex_unlock(lock);
                cur = 0;
                spare_ready = 0;
                if (!eng_dec_seek(x->dec[0], from)) {
                    fprintf(stderr, "nativepce: music: %s: cannot seek to frame %llu\n", x->path, (unsigned long long)from);
                    atomic_store(&prod_end, atomic_load(&head));
                    d_done = 1;
                }
                host_mutex_lock(lock);
                d_busy = 0;
            }
            continue;
        }
        if (x && !d_done && RING - (atomic_load(&head) - atomic_load(&tail)) >= CHUNK_FRAMES) {
            uint32_t got;
            d_busy = 1;
            host_mutex_unlock(lock);
            tell_short();
            got = eng_dec_read(x->dec[cur], buf, CHUNK_FRAMES);
            if (got)
                ring_write(buf, got);
            else if (!loop) {           /* the file's end */
                atomic_store(&prod_end, atomic_load(&head));
                d_done = 1;
            } else {                    /* on from loop_from: the other decoder, moved there already if it could be */
                int other = 1 - cur;
                if (spare_ready != 1 && !spare_to(x, other, loop_from)) {
                    fprintf(stderr, "nativepce: music: %s: cannot go back to frame %llu\n", x->path,
                            (unsigned long long)loop_from);
                    atomic_store(&prod_end, atomic_load(&head));
                    d_done = 1;
                }
                cur = other;
                spare_ready = 0;
            }
            host_mutex_lock(lock);
            d_busy = 0;
            continue;
        }
        if (x && !d_done && loop && spare_ready == 0) {   /* the ring is full: the other decoder to loop_from, ready */
            d_busy = 1;
            host_mutex_unlock(lock);
            spare_ready = spare_to(x, 1 - cur, loop_from);
            host_mutex_lock(lock);
            d_busy = 0;
            if (!spare_ready)
                spare_ready = -1;       /* (tried: again at the file's end, and reported there) */
            continue;
        }
        /* nothing to do until the mix has room, or the game asks */
        host_cond_broadcast(progress);
        host_cond_wait(work, lock, 2000000);
    }
    host_mutex_unlock(lock);
}

/* ---- the mix: the audio thread (headless, the game thread in order) ---- */

static void publish(void)
{
    uint64_t c = m.heard, f;
    uint64_t len1 = m.frames - m.from;
    if (c < len1)
        f = m.from + c;
    else if (m.loop)
        f = m.loop_from + (c - len1) % (m.frames - m.loop_from);
    else
        f = m.frames - 1;
    atomic_fetch_add(&st_seq, 1);
    atomic_store(&st_id, m.state == M_IDLE ? 0 : m.id);
    atomic_store(&st_rate, m.state == M_IDLE ? 0 : m.fr);
    atomic_store(&st_playing, (uint8_t)((m.state == M_WAIT && m.id) || m.state == M_PLAY));
    atomic_store(&st_paused, (uint8_t)m.paused);
    atomic_store(&st_ended, (uint8_t)(m.state == M_ENDED));
    atomic_store(&st_frame, m.state == M_IDLE ? 0 : f);
    atomic_fetch_add(&st_seq, 1);
}

/* the game's requests, and the flush of an old stream once the decoder has stopped writing it */
void eng_music_service(void)
{
    unsigned h = atomic_load(&cmd_head), t = atomic_load(&cmd_tail);
    while (t != h) {
        const Cmd *c = &cmds[t];
        switch (c->kind) {
        case C_PLAY:
            m.state = M_WAIT;
            m.gen = c->gen;
            m.id = c->id;
            m.fr = c->rate;
            m.frames = c->frames;
            m.from = c->from;
            m.loop = c->loop;
            m.loop_from = c->loop_from;
            m.flt = c->flt;
            m.paused = 0;
            break;
        case C_PAUSE:
            m.paused = c->on;
            break;
        case C_VOLUME:
            m.vol = c->v;
            m.fade_left = 0;
            break;
        case C_FADE: {
            uint64_t n = (uint64_t)c->ms * out_rate / 1000;
            if (!n) {
                m.vol = c->v;
                m.fade_left = 0;
            } else {
                m.step = ((double)c->v - m.vol) / (double)n;
                m.fade_left = n;
                m.fade_to = c->v;
            }
            break;
        }
        }
        t = (t + 1) % CMDS;
    }
    atomic_store(&cmd_tail, t);
    if (m.state == M_WAIT && atomic_load(&prod_gen) == m.gen) {
        uint64_t h0 = atomic_load(&head);              /* the decoder writes nothing more until acknowledged */
        atomic_store(&tail, h0);
        m.base = h0;
        m.whole = m.rem = 0;
        m.heard = 0;
        m.given = 0;
        m.starved = 0;
        m.state = m.id ? M_PLAY : M_IDLE;
        atomic_store(&ack_gen, m.gen);
    }
}

/* the stream frame s (absolute a), 0 outside what the stream has */
static inline void frame_at(uint64_t s, uint64_t end, float *l, float *r)
{
    uint32_t j;
    if (s >= end) {
        *l = *r = 0;
        return;
    }
    j = (uint32_t)((m.base + s) & (RING - 1));
    *l = ring[2 * j];
    *r = ring[2 * j + 1];
}

/* the track's next n output samples, added to lr (two doubles a sample) */
void eng_music_mix(double *lr, int n)
{
    int k;
    eng_music_service();
    if (m.state == M_WAIT && m.id)      /* asked to play, the decoder not yet started on it: silence, counted */
        atomic_fetch_add(&wait_samples, (uint64_t)n);
    if (m.state != M_PLAY) {
        if (m.fade_left) {              /* a fade runs on in silence */
            uint64_t s = (uint64_t)n < m.fade_left ? (uint64_t)n : m.fade_left;
            m.vol += m.step * (double)s;
            m.fade_left -= s;
            if (!m.fade_left)
                m.vol = m.fade_to;
        }
        publish();
        return;
    }
    for (k = 0; k < n; k++) {
        uint64_t hd = atomic_load_explicit(&head, memory_order_acquire), pe = atomic_load(&prod_end);
        uint64_t have = hd - m.base, end = pe == UINT64_MAX ? UINT64_MAX : pe - m.base, need;
        float l = 0, r = 0;
        double g;
        if (m.fade_left) {
            m.vol += m.step;
            if (!--m.fade_left)
                m.vol = m.fade_to;
        }
        if (m.whole >= end) {           /* the stream's end: every frame given */
            m.state = M_ENDED;
            break;
        }
        if (m.paused)
            continue;
        need = m.flt ? m.whole + (uint64_t)m.flt->half + 1 : m.whole + 1;     /* frames the sample needs */
        if (need > have && end == UINT64_MAX) {         /* the decoder is behind: silence, and no move */
            if (!m.given) {             /* before the play's first frame: its start, waiting for the decoder */
                atomic_fetch_add(&wait_samples, 1);
                continue;
            }
            if (!m.starved)
                atomic_fetch_add(&short_gaps, 1);
            m.starved = 1;
            atomic_fetch_add(&short_samples, 1);
            continue;
        }
        m.starved = 0;
        if (!m.flt)
            frame_at(m.whole, end, &l, &r);
        else {
            const Filter *f = m.flt;
            int taps = 2 * f->half, i;
            uint64_t ph = m.rem * FPHASES, p = ph / f->fs;
            float a = (float)((double)(ph % f->fs) / (double)f->fs);
            const float *t0 = &f->t[p * (uint64_t)taps], *t1 = t0 + taps;
            for (i = 0; i < taps; i++) {
                int64_t s = (int64_t)m.whole + i - (f->half - 1);
                float fl, fr_, w;
                if (s < 0)
                    continue;
                frame_at((uint64_t)s, end, &fl, &fr_);
                w = t0[i] + (t1[i] - t0[i]) * a;
                l += fl * w;
                r += fr_ * w;
            }
        }
        g = m.vol / 255.0;
        lr[2 * k] += l * g;
        lr[2 * k + 1] += r * g;
        m.heard = m.whole;
        m.given = 1;
        /* on: fr / fs frames a sample */
        m.rem += m.fr;
        if (m.rem >= out_rate) {
            m.whole += m.rem / out_rate;
            m.rem %= out_rate;
        }
        {
            uint64_t keep = m.flt ? (m.whole >= (uint64_t)(m.flt->half - 1) ? m.whole - (uint64_t)(m.flt->half - 1) : 0)
                                  : m.whole;
            atomic_store_explicit(&tail, m.base + keep, memory_order_release);
        }
    }
    if (m.state == M_ENDED)
        m.heard = m.whole ? m.whole - 1 : 0;
    publish();
}

/* ---- start, stop, headless ---- */

void eng_music_init(void)
{
    lock = host_mutex_new();
    work = host_cond_new();
    progress = host_cond_new();
    thread = host_thread_start(decoder_thread, NULL, "npce music");
}

/* on the game thread, before the mix first runs: the rate, and the filter of any play asked for before it was known */
void eng_music_start(uint32_t rate)
{
    unsigned t = atomic_load(&cmd_tail), h = atomic_load(&cmd_head);
    out_rate = rate;
    for (; t != h; t = (t + 1) % CMDS)
        if (cmds[t].kind == C_PLAY && cmds[t].id && cmds[t].rate != rate) {
            cmds[t].flt = filter_for(cmds[t].rate, rate);
            if (!cmds[t].flt)
                eng_report("npce_track_play", "more than %d rates of tracks", (int)(sizeof filters / sizeof *filters));
        }
}

void eng_music_stop(void)
{
    int i;
    host_mutex_lock(lock);
    stopping = 1;
    host_cond_broadcast(work);
    host_mutex_unlock(lock);
    host_thread_join(thread);
    if (atomic_load(&short_samples) || atomic_load(&wait_samples) || getenv("NPCE_SOUND_INFO"))
        fprintf(stderr, "nativepce: music: in all, %llu output samples of silence waiting for the decoder to start a "
                "play, and %llu where it fell behind, in %llu gaps\n", (unsigned long long)atomic_load(&wait_samples),
                (unsigned long long)atomic_load(&short_samples), (unsigned long long)atomic_load(&short_gaps));
    /* the tracks the game closed and the decoder thread had not yet freed; the rest stay open for its shutdown */
    for (i = 1; i <= MAX_TRACKS; i++)
        if (tracks[i] && tracks[i]->closing) {
            eng_dec_close(tracks[i]->dec[0]);
            eng_dec_close(tracks[i]->dec[1]);
            free(tracks[i]);
            tracks[i] = NULL;
        }
    stopped = 1;
}

/* headless, on the game thread before each piece of the mix: the decoder has done all it can (the ring full, or the
   stream written to its end), so the mix that follows never runs short and the run repeats exactly */
void eng_music_headless_fill(void)
{
    for (;;) {
        int ok;
        eng_music_service();            /* (the flush the decoder may be waiting for) */
        host_mutex_lock(lock);
        ok = !d_busy && req.gen == d_gen && d_acked &&
             (!d_x || d_done || RING - (atomic_load(&head) - atomic_load(&tail)) < CHUNK_FRAMES);
        if (!ok)
            host_cond_wait(progress, lock, 1000000);
        host_mutex_unlock(lock);
        if (ok)
            return;
    }
}

/* ---- an inspection (inspect.c) ---- */

/* the mix's state, copied on the mix's own thread when sound.c takes the sound's (no lock, no wait, nothing changed) */
static struct {
    int state, paused, loop;
    uint32_t id, fr;
    uint64_t frames, from, loop_from, heard, whole;
    double vol;
    uint64_t fade_left;
    uint8_t fade_to;
    uint64_t short_samples, wait_samples;
} mv;

void eng_music_inspect_take(void)
{
    mv.state = m.state;
    mv.paused = m.paused;
    mv.loop = m.loop;
    mv.id = m.id;
    mv.fr = m.fr;
    mv.frames = m.frames;
    mv.from = m.from;
    mv.loop_from = m.loop_from;
    mv.heard = m.heard;
    mv.whole = m.whole;
    mv.vol = m.vol;
    mv.fade_left = m.fade_left;
    mv.fade_to = m.fade_to;
    mv.short_samples = atomic_load(&short_samples);
    mv.wait_samples = atomic_load(&wait_samples);
}

/* the game thread: that copy, and the tracks open (under the lock the game thread takes for them) */
void eng_music_inspect_write(FILE *f)
{
    static const char *const state[] = { "idle", "waiting", "playing", "ended" };
    uint64_t frame = 0;
    int i;
    if (mv.state != M_IDLE) {
        /* the frame being heard, as publish() gives it */
        uint64_t len1 = mv.frames - mv.from;
        frame = mv.heard < len1 ? mv.from + mv.heard
                : mv.loop ? mv.loop_from + (mv.heard - len1) % (mv.frames - mv.loop_from) : mv.frames - 1;
    }
    fprintf(f, "music.state %s\nmusic.track %u\nmusic.frame %llu\nmusic.rate %u\nmusic.frames %llu\n", state[mv.state],
            mv.state == M_IDLE ? 0 : mv.id, (unsigned long long)frame, mv.state == M_IDLE ? 0 : mv.fr,
            (unsigned long long)mv.frames);
    fprintf(f, "music.from %llu\nmusic.loop %d from %llu\nmusic.paused %d\nmusic.volume %.9g\nmusic.fade to %u samples %llu\n",
            (unsigned long long)mv.from, mv.loop, (unsigned long long)mv.loop_from, mv.paused, mv.vol,
            mv.fade_left ? mv.fade_to : 0, (unsigned long long)mv.fade_left);
    fprintf(f, "music.silence waiting %llu behind %llu\n", (unsigned long long)mv.wait_samples,
            (unsigned long long)mv.short_samples);
    fprintf(f, "tracks.columns asset rate channels frames\n");
    host_mutex_lock(lock);
    for (i = 1; i <= MAX_TRACKS; i++)
        if (tracks[i] && !tracks[i]->closing)
            fprintf(f, "tracks.%d %s %u %u %llu\n", i, tracks[i]->path, tracks[i]->rate, tracks[i]->channels,
                    (unsigned long long)tracks[i]->frames);
    host_mutex_unlock(lock);
}
