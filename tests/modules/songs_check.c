/*
 * The PSG song player's checks (plan stage 10), part of modules_check. Test code only.
 *
 *   songs-own             a song and instruments of this project's own, worked by hand step by step: the period the
 *                         formula gives, the envelope's level, the length and gate, the end; the timer's steps by tick;
 *                         an instrument not given
 *   songs-record IMAGE    the formulas against the card's tables (the differences exactly the documented ones), then
 *                         random songs of this project's own in Hudson's format played on the card's own player (its C,
 *                         record.c) and on the module, with the card's instruments read from IMAGE and given to the
 *                         module as a game would give them: what each asked of the PSG compared in meaning after every
 *                         step, the playing masks and the timer's count too; they must agree exactly except in a
 *                         period of a documented note and a count of a documented tempo, and those by exactly the
 *                         documented amounts
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "npce/songs.h"
#include "meaning.h"
#include "record.h"

extern int check_failures;
#define SCHECK(cond, ...) do { if (!(cond)) { check_failures++; if (check_failures <= 20) { printf("FAIL "); \
    printf(__VA_ARGS__); printf("\n"); } } } while (0)

/* ---- the engine's PSG calls, read into meaning ---- */

static psg_meaning mod;

void npce_psg_mode(uint32_t v, npce_psg_kind m)
{
    uint8_t on = m == NPCE_PSG_WAVE;

    if (v > 5)
        return;
    if (on && !mod.voice[v].on)
        mod.voice[v].ons++;
    mod.voice[v].on = on;
}
void npce_psg_wave(uint32_t v, const uint8_t steps[32])
{
    if (v > 5)
        return;
    memcpy(mod.voice[v].wave, steps, 32);
    mod.voice[v].waves++;
}
void npce_psg_period(uint32_t v, uint16_t period) { if (v < 6) mod.voice[v].period = period; }
void npce_psg_volume(uint32_t v, uint8_t level, uint8_t left, uint8_t right)
{
    if (v < 6) {
        mod.voice[v].level = level;
        mod.voice[v].left = left;
        mod.voice[v].right = right;
    }
}
void npce_psg_noise(uint32_t v, uint8_t on, uint8_t rate)
{
    if (v < 6) {
        mod.voice[v].noise = on;
        mod.voice[v].rate = rate;
    }
}
void npce_psg_lfo(uint8_t depth, uint8_t rate, uint8_t hold) { mod.lfo_depth = depth; mod.lfo_rate = rate; mod.lfo_hold = hold; }
void npce_psg_balance(uint8_t left, uint8_t right) { mod.left = left; mod.right = right; }

/* ---- the documented differences (songs.h, docs/system-card.md section 8.1): the card's table against the formulas ---- */

static const struct { uint8_t note; uint16_t card, formula; } PITCH_DIFFERS[] = {
    { 2, 3047, 3048 }, { 8, 2154, 2155 }, { 12, 1711, 1710 }, { 13, 1615, 1614 }, { 17, 1282, 1281 },
    { 20, 1077, 1078 }, { 33, 508, 509 }, { 37, 403, 404 }, { 66, 75, 76 }
};
static const struct { uint8_t tempo, card, formula; } TEMPO_DIFFERS[] = {
    { 43, 101, 102 }, { 76, 58, 57 }, { 92, 48, 47 }, { 94, 47, 46 }, { 131, 34, 33 }
};
#define COUNT(a) (sizeof (a) / sizeof (a)[0])

/* ---- songs-own ---- */

static const uint8_t own_envelope[] = { 0xFC, 0x00, 0x7C, 0xFF };   /* level 0x7C, held */

static void expect_voice0(const char *when, uint8_t on, uint8_t level, uint16_t period)
{
    SCHECK(mod.voice[0].on == on, "%s: voice 0 %s, want %s", when, mod.voice[0].on ? "on" : "off", on ? "on" : "off");
    if (on)
        SCHECK(mod.voice[0].level == level && mod.voice[0].period == period && mod.voice[0].left == 15 &&
               mod.voice[0].right == 15, "%s: voice 0 level %u period %u balance %u %u, want %u %u 15 15", when,
               mod.voice[0].level, mod.voice[0].period, mod.voice[0].left, mod.voice[0].right, level, period);
}

void songs_own(void)
{
    /* origin 0x8000: the song list (one word), the header (main track, voice 0), the track */
    static const uint8_t data[] = {
        0x02, 0x80,                         /* song 0's header at 0x8002 */
        0x01, 0x05, 0x80,                   /* main track, voice 0; its track at 0x8005 */
        0xD0, 0x00,                         /* no length unit: a note's length follows it */
        0xD4,                               /* octave 4 */
        0xDD, 0xFF,                         /* balance 15, 15 */
        0xA0, 0x03,                         /* A (note 9): n = 12 x 3 + 9 = 45, 3 steps */
        0xFF                                /* the end */
    };
    static const npce_songs_region region = { 0x8000, sizeof data, data };
    npce_songs_tables tables = { 0x8000, 0, 0, 0 };
    uint8_t ramp[32];
    npce_songs_state st;

    memset(&mod, 0, sizeof mod);
    for (int i = 0; i < 32; i++)
        ramp[i] = (uint8_t)i;
    npce_songs_wave(0, ramp);
    npce_songs_envelope(0, own_envelope, sizeof own_envelope);
    npce_songs_data(&region, 1);
    npce_songs_reset(0, 0, 38);
    npce_songs_set_tables(&tables);
    SCHECK(mod.voice[0].waves == 1 && mod.voice[5].waves == 1 && mod.voice[3].wave[31] == 31 && !mod.voice[0].on &&
           mod.left == 15 && mod.right == 15 && mod.lfo_depth == 0, "reset: every voice off and given wave 0, the "
           "PSG's balance full, modulation off");
    npce_songs_on(1);
    npce_songs_play(0, 0);
    /* step 1: the song starts and its note is read: A4, 3,580,000 / (32 x 440) = 254.26, so 254; the envelope sets
     * level 0x7C, 0x7C / 4 + volume 0 = 31 */
    npce_songs_step();
    expect_voice0("step 1", 1, 31, 254);
    SCHECK(mod.voice[0].ons == 1 && mod.voice[0].waves == 1, "step 1: turned on once, no wave given again");
    npce_songs_step();
    expect_voice0("step 2", 1, 31, 254);
    npce_songs_step();
    expect_voice0("step 3", 1, 31, 254);
    SCHECK(npce_songs_playing(0) == 0x01, "playing voice 0 at step 3");
    npce_songs_step();     /* the length runs out: the end read, the voice stopped and the track idle */
    expect_voice0("step 4", 0, 0, 0);
    SCHECK(npce_songs_playing(0) == 0 && npce_songs_playing(1) == 0x80, "nothing playing at step 4; no sub track");

    /* the timer: tempo 38 is a count of round(4,369.56 / 38) = 115; the timer starts at the count it holds, 0 */
    npce_songs_reset(0, 0, 38);       /* a reset forgets the tables: given again, as a game does */
    npce_songs_set_tables(&tables);
    npce_songs_on(0);
    npce_songs_play(0, 0);
    npce_songs_tick(1000);  /* 1 ms: two periods of 1 count (0.143 ms each) pass, the second starting a count of 115 */
    st = npce_songs_read();
    SCHECK(st.steps == 2 && st.count == 115 && st.count_set == 115, "1 ms: steps %u count %u set %u, want 2 115 115",
           st.steps, st.count, st.count_set);
    for (int i = 0; i < 15; i++)
        npce_songs_tick(1000);
    SCHECK(npce_songs_read().steps == 2, "16 ms: 2 steps (the third at 2 x 0.1430 + 116 x 0.1430 = 16.874 ms)");
    npce_songs_tick(1000);
    SCHECK(npce_songs_read().steps == 3, "17 ms: 3 steps");

    /* an instrument not given: the envelope holds the voice at level 0, silent, and is counted */
    memset(&mod, 0, sizeof mod);
    npce_songs_envelope(0, 0, 0);
    npce_songs_reset(0, 0, 38);
    npce_songs_set_tables(&tables);
    npce_songs_on(1);
    npce_songs_play(0, 0);
    npce_songs_step();
    SCHECK(!mod.voice[0].on && npce_songs_read().missing >= 1, "envelope 0 not given: voice 0 silent, counted");
    npce_songs_envelope(0, own_envelope, sizeof own_envelope);
}

/* ---- songs-record ---- */

static uint32_t rng;
static uint32_t rnd(uint32_t n)
{
    rng = rng * 1103515245u + 12345u;
    return (rng >> 8) % n;
}

/* A song blob of this project's own at 0x8000, 16 KB, in Hudson's format. */
static uint8_t blob[0x4000];
static uint32_t at;
#define ORIGIN 0x8000
#define HERE ((uint16_t)(ORIGIN + at))
static void put(uint8_t b) { if (at < sizeof blob) blob[at++] = b; }
static void put16(uint16_t w) { put((uint8_t)w); put((uint8_t)(w >> 8)); }
static void put16_at(uint32_t where, uint16_t w) { blob[where] = (uint8_t)w; blob[where + 1] = (uint8_t)(w >> 8); }

enum { GAME_WAVES = 6, GAME_ENVELOPES = 6, FM_LISTS = 4, PE_LISTS = 4, SOUNDS = 12, SONGS = 8 };
static uint16_t t_songs, t_waves, t_envelopes, t_fm, t_pe, t_pc;

/* the state a voice's track is written with, so its notes stay within the card's tables */
typedef struct { uint8_t octave, unit, transpose, kind, voice; } writer;

static void a_note(writer *w)
{
    uint8_t note = (uint8_t)(rnd(13));     /* 0 a rest, 1-12 C to B */
    uint8_t len = (uint8_t)rnd(16);

    (void)w;    /* a sound for every note: a voice whose kind a loop changed reads a sound for any note it plays */
    put((uint8_t)((note << 4) | (w->unit ? len % 4 : 0)));
    if (!w->unit)
        put((uint8_t)(1 + rnd(12)));
    if (rnd(6) == 0)
        put(0xDA);              /* a tie to the next */
}

/* `once`: not in a part that is played again, where an octave or transpose moved by a step would climb past the card's
 * pitch table (docs/system-card.md section 8.1: the card read past it; the formula goes on) */
static void a_command(writer *w, int track_main, int once)
{
    uint32_t k = rnd(22);

    if (!once && (k == 2 || k == 3 || k == 17))
        k = 5;
    switch (k) {
    case 0: w->unit = (uint8_t)rnd(4); put(0xD0); put(w->unit); break;
    case 1: w->octave = (uint8_t)(1 + rnd(6)); put((uint8_t)(0xD0 | w->octave)); break;
    case 2: if (w->octave < 6) { w->octave++; put(0xD8); } break;
    case 3: if (w->octave > 1) { w->octave--; put(0xD9); } break;
    case 4: put(0xDB); if (track_main) put((uint8_t)(0x23 + rnd(0xDD))); break;   /* the sub track has no tempo */
    case 5: put(0xDC); put((uint8_t)rnd(256)); break;
    case 6: put(0xDD); put((uint8_t)rnd(256)); break;
    case 7: put(0xDE); put((uint8_t)rnd(10)); break;
    case 8: put(0xDF); put((uint8_t)(rnd(16) - 8)); break;
    case 9: put(0xE5); put((uint8_t)(rnd(2) ? rnd(45) : 45 + rnd(GAME_WAVES)) | (rnd(4) == 0 ? 0x80 : 0)); break;
    case 10: put(0xE6); put((uint8_t)(rnd(2) ? rnd(16) : 16 + rnd(GAME_ENVELOPES))); break;
    case 11: put(0xE7); put((uint8_t)rnd(FM_LISTS)); put(0xE8); put((uint8_t)rnd(6)); break;
    case 12: put(0xE9); put((uint8_t)rnd(8)); break;
    case 13: put(0xEA); put((uint8_t)rnd(PE_LISTS)); put(0xEB); put((uint8_t)rnd(6)); break;
    case 14: put(0xEC); put((uint8_t)(rnd(32) - 16)); break;
    case 15: put(0xED); put((uint8_t)(rnd(16) - 8)); put(0xEE); put((uint8_t)rnd(12)); break;
    case 16: w->transpose = (uint8_t)rnd(13); put(0xF2); put(w->transpose); break;
    case 17: if (w->transpose < 12) { put(0xF3); put(1); w->transpose++; } break;
    case 18: put(0xF5 + rnd(3)); put((uint8_t)(rnd(64) - 32)); break;
    case 19: w->kind = (uint8_t)(w->voice >= 4 ? rnd(3) : rnd(2)); put(0xF8); put(w->kind); break;
    case 20: put(0xFE); put(rnd(4) == 0 ? (uint8_t)(rnd(256)) : 0); break;
    default: put((uint8_t)(rnd(2) ? 0xE0 : 0xF9 + rnd(5))); break;    /* commands of nothing */
    }
}

static void a_body(writer *w, int main_track, int depth, const uint16_t *subs, int nsubs)
{
    int items = 2 + (int)rnd(6);

    for (int i = 0; i < items; i++) {
        uint32_t k = rnd(10);

        if (k < 5) {
            a_note(w);
        } else if (k < 8) {
            a_command(w, main_track, 0);
        } else if (k == 8 && depth < 2) {
            put(0xE3);
            put((uint8_t)rnd(4));
            a_body(w, main_track, depth + 1, subs, nsubs);
            a_note(w);
            put(0xE4);
        } else if (nsubs) {
            put(0xF0);
            put16(subs[rnd((uint32_t)nsubs)]);
        }
    }
    a_note(w);
}

static void make_songs(void)
{
    uint32_t list, pc;
    uint16_t subs[4];

    memset(blob, 0, sizeof blob);
    at = 0;
    t_songs = HERE;
    list = at;
    at += 2 * SONGS;
    /* the game's waves (45 on) and envelopes (16 on) */
    t_waves = HERE;
    for (int i = 0; i < GAME_WAVES * 32; i++)
        put((uint8_t)rnd(32));
    t_envelopes = HERE;
    {
        uint32_t table = at;

        at += 2 * GAME_ENVELOPES;
        for (int e = 0; e < GAME_ENVELOPES; e++) {
            put16_at(table + 2 * (uint32_t)e, HERE);
            if (rnd(2)) {
                put(0xFB);
                put((uint8_t)rnd(256));
                put((uint8_t)(0xFC + rnd(4)));
            }
            for (int n = (int)rnd(4); n >= 0; n--) {
                uint32_t k = rnd(5);

                if (k == 0) {
                    put(0xFC); put((uint8_t)rnd(256)); put((uint8_t)rnd(0x7D));
                } else if (k == 1) {
                    put(0xFB); put((uint8_t)rnd(256)); put((uint8_t)rnd(256));
                } else {
                    put((uint8_t)rnd(0xFB)); put((uint8_t)rnd(256)); put((uint8_t)(rnd(2) ? rnd(8) : 0xF8 + rnd(8)));
                }
            }
            put((uint8_t)(0xFD + rnd(3)));
        }
    }
    /* frequency modulation and pitch envelope lists: small signed steps, 0x80 at the end */
    for (int which = 0; which < 2; which++) {
        uint32_t table = at;
        int lists = which ? PE_LISTS : FM_LISTS;

        (which ? (t_pe = HERE) : (t_fm = HERE));
        at += 2 * (uint32_t)lists;
        for (int l = 0; l < lists; l++) {
            put16_at(table + 2 * (uint32_t)l, HERE);
            for (int n = 1 + (int)rnd(8); n > 0; n--)
                put((uint8_t)(rnd(15) - 7));
            put(0x80);
        }
    }
    /* percussion sounds: streams of noise, pitches, envelopes, balances, waves, an end */
    t_pc = HERE;
    pc = at;
    at += 2 * SOUNDS;
    for (int s = 0; s < SOUNDS; s++) {
        put16_at(pc + 2 * (uint32_t)s, HERE);
        for (int n = 1 + (int)rnd(6); n > 0; n--) {
            switch (rnd(6)) {
            case 0: put((uint8_t)rnd(0xB0)); break;
            case 1: put((uint8_t)(0xB0 + rnd(16))); put((uint8_t)rnd(256)); break;
            case 2: put(0xC0); put((uint8_t)(rnd(2) ? rnd(16) : 16 + rnd(GAME_ENVELOPES))); break;
            case 3: put(0xD0); put((uint8_t)rnd(256)); break;
            case 4: put(0xE0); put((uint8_t)rnd(45)); break;
            default: put((uint8_t)rnd(0xB0)); break;
            }
        }
        put(0xF0);
    }
    /* subroutines, each a note or more and a return */
    for (int i = 0; i < 4; i++) {
        writer w = { 4, 0, 0, 0, 0 };

        subs[i] = HERE;
        for (int n = 1 + (int)rnd(3); n > 0; n--)
            a_note(&w);
        put(0xF1);
    }
    /* the songs: main and sub, each some voices, each voice a track */
    for (int s = 0; s < SONGS; s++) {
        int sub = s % 3 == 2;
        uint8_t voices = (uint8_t)(1 + rnd(63));
        uint32_t header;
        uint16_t tracks[6];
        int n = 0;

        if (sub)
            voices &= 0x3C | (uint8_t)rnd(4);
        if (!voices)
            voices = 0x10;
        put16_at(list + 2 * (uint32_t)s, HERE);
        header = at;
        put((uint8_t)((sub ? 0x80 : 0) | (rnd(4) == 0 ? 0x40 : 0) | voices));
        for (int v = 0; v < 6; v++)
            if (voices & (1 << v)) {
                n++;
                at += 2;
            }
        n = 0;
        for (int v = 0; v < 6; v++) {
            writer w = { 4, 0, 0, 0, (uint8_t)v };
            uint16_t mark;

            if (!(voices & (1 << v)))
                continue;
            tracks[n] = HERE;
            put16_at(header + 1 + 2 * (uint32_t)n, tracks[n]);
            n++;
            for (int c = (int)rnd(5); c > 0; c--)
                a_command(&w, !sub, 1);
            put(0xE2);              /* the loop's mark */
            mark = HERE;
            (void)mark;
            a_body(&w, !sub, 0, subs, 4);
            put(rnd(3) ? 0xE1 : 0xFF);
        }
    }
}

/* the card's tables, read from the image the check was given */
static const uint8_t *img;
static uint16_t card_pitch(int n) { return (uint16_t)(img[0x571A + 2 * n] | (img[0x571B + 2 * n] << 8)); }
static uint8_t card_tempo(int t) { return img[0x57C4 + t - 0x23]; }

/* the instruments a game converted from the card would give: the card's waves 0-44 and envelopes 0-15 from its ROM,
 * the song's own from its tables; an envelope's bytes as far as the card's reader can reach (256) */
static void give_instruments(void)
{
    for (int w = 0; w < 45; w++)
        npce_songs_wave((uint8_t)w, img + 0x59A6 + 32 * w);
    for (int w = 0; w < GAME_WAVES; w++)
        npce_songs_wave((uint8_t)(45 + w), blob + (t_waves - ORIGIN) + 32 * w);
    for (int e = 0; e < 16; e++) {
        uint16_t ptr = (uint16_t)(img[0x58A1 + 2 * e] | (img[0x58A2 + 2 * e] << 8));

        npce_songs_envelope((uint8_t)e, img + 0x4000 + (ptr - 0xC000), 256);
    }
    for (int e = 0; e < GAME_ENVELOPES; e++) {
        uint32_t off = (t_envelopes - ORIGIN) + 2 * (uint32_t)e;
        uint16_t ptr = (uint16_t)(blob[off] | (blob[off + 1] << 8));
        uint32_t from = ptr - ORIGIN;

        npce_songs_envelope((uint8_t)(16 + e), blob + from, sizeof blob - from < 256 ? sizeof blob - from : 256);
    }
}

static uint32_t seen_pitch[COUNT(PITCH_DIFFERS)], seen_tempo[COUNT(TEMPO_DIFFERS)];

static int compare(uint32_t seed, uint32_t step)
{
    psg_meaning r;
    int bad = 0;

    rec_psg(&r, 1);
    for (int v = 0; v < 6; v++) {
        voice_meaning *a = &r.voice[v], *b = &mod.voice[v];

        if (memcmp(a->wave, b->wave, 32) || a->waves != b->waves || a->ons != b->ons || a->on != b->on)
            bad = 1;
        if (a->on && (a->level != b->level || a->left != b->left || a->right != b->right || a->noise != b->noise))
            bad = 1;
        if (a->on && a->noise && a->rate != b->rate)
            bad = 1;
        if (a->on && !a->noise && a->period != b->period) {
            uint16_t note = a->note;
            int allowed = 0;

            for (size_t i = 0; i < COUNT(PITCH_DIFFERS); i++)
                if (note == PITCH_DIFFERS[i].card &&
                    (uint16_t)(b->period - a->period) == (uint16_t)(PITCH_DIFFERS[i].formula - PITCH_DIFFERS[i].card)) {
                    allowed = 1;
                    seen_pitch[i]++;
                }
            if (!allowed)
                bad = 1;
        }
        if (bad && getenv("SONGS_TRACE")) {
            for (int set = 0; set < 2; set++) {
                uint16_t base = set ? 0x22EE : 0x248B;
                uint16_t k = set ? 0x168 : 0x156;   /* kind */
                printf("%s: state %u kind %02X octave %u transpose %u note %u freq %u wave %02X noise %02X "
                       "drum %04X note_state %u\n", set ? "main" : "sub", rec_ram((uint16_t)(base + (set ? 0x18E : 0x17C) + v)),
                       rec_ram((uint16_t)(base + k + v)), rec_ram((uint16_t)(base + 0x0C + v)),
                       rec_ram((uint16_t)(base + 0x42 + v)),
                       rec_ram((uint16_t)(base + 0x12 + v)) | (rec_ram((uint16_t)(base + 0x18 + v)) << 8),
                       rec_ram((uint16_t)(base + k + 6 + v)) | (rec_ram((uint16_t)(base + k + 12 + v)) << 8),
                       rec_ram((uint16_t)(base + k + 30 + v)), v >= 4 ? rec_ram((uint16_t)(base + k + 36 + v - 4)) : 0,
                       rec_ram((uint16_t)(base + 0x114 + v)) | (rec_ram((uint16_t)(base + 0x11A + v)) << 8),
                       rec_ram((uint16_t)(base + (set ? 0x194 : 0x182) + v)));
            }
        }
        if (bad) {
            SCHECK(0, "seed %u step %u voice %d: the card on %u level %u balance %u %u period %u noise %u/%u waves %u "
                   "ons %u; the module on %u level %u balance %u %u period %u noise %u/%u waves %u ons %u", seed, step,
                   v, a->on, a->level, a->left, a->right, a->period, a->noise, a->rate, a->waves, a->ons, b->on,
                   b->level, b->left, b->right, b->period, b->noise, b->rate, b->waves, b->ons);
            return 0;
        }
        b->waves = b->ons = 0;
    }
    if (r.left != mod.left || r.right != mod.right || r.lfo_depth != mod.lfo_depth || r.lfo_rate != mod.lfo_rate ||
        r.lfo_hold != mod.lfo_hold) {
        SCHECK(0, "seed %u step %u: the PSG's balance or modulation differ", seed, step);
        return 0;
    }
    if (rec_songs_playing(0) != npce_songs_playing(0) || rec_songs_playing(1) != npce_songs_playing(1)) {
        SCHECK(0, "seed %u step %u: playing %02X %02X, the card's %02X %02X", seed, step, npce_songs_playing(0),
               npce_songs_playing(1), rec_songs_playing(0), rec_songs_playing(1));
        return 0;
    }
    {
        uint8_t a = rec_timer_count(), b = npce_songs_read().count_set;

        if (a != b) {
            int allowed = 0;

            for (size_t i = 0; i < COUNT(TEMPO_DIFFERS); i++)
                if (a == TEMPO_DIFFERS[i].card && b == TEMPO_DIFFERS[i].formula) {
                    allowed = 1;
                    seen_tempo[i]++;
                }
            if (!allowed) {
                SCHECK(0, "seed %u step %u: the timer's count %u, the card's %u", seed, step, b, a);
                return 0;
            }
        }
    }
    return 1;
}

/* One seed's song, on a fresh card and a fresh module (a child process: the module's state is a program's, from its
 * start, as the card's machine is). Gives 0 when every step agreed. */
static int one_seed(const uint8_t *image, uint32_t seed, uint32_t steps, uint32_t *total, uint32_t *calls)
{
        uint8_t mode = (uint8_t)rnd(6);
        npce_songs_region region;
        npce_songs_tables tables;
        uint8_t by_picture;

        rng = seed * 7919u;
        make_songs();
        mode = (uint8_t)rnd(6);
        by_picture = (uint8_t)(rnd(3) == 0);
        rec_init(image);
        rec_game(blob, sizeof blob);
        memset(&mod, 0, sizeof mod);
        give_instruments();
        region = (npce_songs_region){ ORIGIN, sizeof blob, blob };
        npce_songs_data(&region, 1);

        rec_songs_reset(mode);
        npce_songs_reset(mode > 2 ? 2 : mode, img[0x40CF + mode], img[0x40D5 + mode]);
        rec_songs_banks();
        rec_songs_tables(t_songs, t_waves, t_envelopes, t_fm, t_pe, t_pc);
        tables = (npce_songs_tables){ t_songs, t_fm, t_pe, t_pc };
        npce_songs_set_tables(&tables);
        rec_songs_on(by_picture);
        npce_songs_on(by_picture);
        if (!compare(seed, 0))
            return 1;
        for (uint32_t step = 1; step <= steps; step++) {
            if (rnd(40) == 0 || step == 1) {
                uint8_t song = (uint8_t)rnd(SONGS), wave = (uint8_t)rnd(45);

                rec_songs_play(song, wave);
                npce_songs_play(song, wave);
                (*calls)++;
            } else if (rnd(60) == 0) {
                uint8_t a = (uint8_t)rnd(256), track = (uint8_t)rnd(2);

                switch (rnd(8)) {
                case 0: rec_songs_stop(track, a); npce_songs_stop(track, a); break;
                case 1: rec_songs_pause(a); npce_songs_pause(a); break;
                case 2: { uint8_t w = (uint8_t)rnd(3); rec_songs_resume(w); npce_songs_resume(w); break; }
                case 3: rec_songs_fade(a); npce_songs_fade(a); break;
                case 4: rec_songs_divider(a); npce_songs_divider(a); break;
                case 5:     /* half the time a tempo whose count the card's table and the formula give apart */
                    if (rnd(2))
                        a = TEMPO_DIFFERS[rnd(COUNT(TEMPO_DIFFERS))].tempo;
                    rec_songs_tempo(a); npce_songs_tempo(a); break;
                case 6: rec_songs_stop_all(); npce_songs_stop_all(); break;
                default: rec_songs_off(); npce_songs_off(); rec_songs_on(by_picture); npce_songs_on(by_picture); break;
                }
                (*calls)++;
            }
            if (rec_songs_step()) {
                SCHECK(0, "seed %u step %u: the card's step did not end", seed, step);
                return 1;
            }
            npce_songs_step();
            (*total)++;
            if (!compare(seed, step))
                return 1;
        }
        return 0;
}

void songs_record(const uint8_t *image, uint32_t seeds, uint32_t steps)
{
    uint32_t pitch_differs = 0, tempo_differs = 0, calls = 0, total = 0;

    img = image;
    /* the formulas against the card's tables: the differences are exactly the documented ones */
    for (int n = 0; n < 85; n++) {
        uint16_t f = 0;
        int documented = -1;

        /* the module's own period for note n: a song of one note would show it; the formula is in songs.h */
        for (size_t i = 0; i < COUNT(PITCH_DIFFERS); i++)
            if (PITCH_DIFFERS[i].note == n)
                documented = (int)i;
        {
            /* round(3,580,000 / (32 x 440 x 2^((n - 45) / 12))), in long double here, independently of the module */
            long double x = 3580000.0L / (32.0L * 440.0L);
            for (int k = 45; k < n; k++)
                x /= 1.05946309435929526456182529494634170077920431749418562855L;
            for (int k = n; k < 45; k++)
                x *= 1.05946309435929526456182529494634170077920431749418562855L;
            f = (uint16_t)(x + 0.5L);
        }
        if (f != card_pitch(n)) {
            pitch_differs++;
            SCHECK(documented >= 0 && PITCH_DIFFERS[documented].card == card_pitch(n) &&
                   PITCH_DIFFERS[documented].formula == f, "pitch %d: the card's %u, the formula's %u: not documented",
                   n, card_pitch(n), f);
        } else {
            SCHECK(documented < 0, "pitch %d documented as differing and does not", n);
        }
    }
    for (int t = 0x23; t <= 0xFF; t++) {
        uint64_t den = 4325376u * (uint64_t)t;
        uint8_t f = (uint8_t)((2 * 18900000000u + den) / (2 * den));
        int documented = -1;

        for (size_t i = 0; i < COUNT(TEMPO_DIFFERS); i++)
            if (TEMPO_DIFFERS[i].tempo == t)
                documented = (int)i;
        if (f != card_tempo(t)) {
            tempo_differs++;
            SCHECK(documented >= 0 && TEMPO_DIFFERS[documented].card == card_tempo(t) &&
                   TEMPO_DIFFERS[documented].formula == f, "tempo %d: the card's %u, the formula's %u: not documented",
                   t, card_tempo(t), f);
        } else {
            SCHECK(documented < 0, "tempo %d documented as differing and does not", t);
        }
    }
    printf("     songs: the formulas against the card's tables: %u pitches and %u tempos differ, each documented\n",
           pitch_differs, tempo_differs);

    for (uint32_t seed = 1; seed <= seeds; seed++) {
        int fds[2];
        pid_t pid;
        int status = 0;
        struct { uint32_t pitch[COUNT(PITCH_DIFFERS)], tempo[COUNT(TEMPO_DIFFERS)], total, calls, failures; } out;

        fflush(stdout);
        if (pipe(fds) != 0 || (pid = fork()) < 0) {
            SCHECK(0, "seed %u: no child process", seed);
            return;
        }
        if (pid == 0) {
            close(fds[0]);
            memset(&out, 0, sizeof out);
            out.failures = (uint32_t)one_seed(image, seed, steps, &out.total, &out.calls);
            memcpy(out.pitch, seen_pitch, sizeof out.pitch);
            memcpy(out.tempo, seen_tempo, sizeof out.tempo);
            fflush(stdout);
            if (write(fds[1], &out, sizeof out) != (ssize_t)sizeof out)
                _exit(3);
            _exit(0);
        }
        close(fds[1]);
        if (read(fds[0], &out, sizeof out) != (ssize_t)sizeof out)
            out.failures = 1;
        close(fds[0]);
        waitpid(pid, &status, 0);
        if (out.failures || status != 0) {
            check_failures++;
            return;
        }
        total += out.total;
        calls += out.calls;
        for (size_t i = 0; i < COUNT(PITCH_DIFFERS); i++)
            seen_pitch[i] += out.pitch[i];
        for (size_t i = 0; i < COUNT(TEMPO_DIFFERS); i++)
            seen_tempo[i] += out.tempo[i];
    }
    {
        uint32_t notes = 0, tempos = 0;

        for (size_t i = 0; i < COUNT(PITCH_DIFFERS); i++)
            notes += seen_pitch[i] != 0;
        for (size_t i = 0; i < COUNT(TEMPO_DIFFERS); i++)
            tempos += seen_tempo[i] != 0;
        printf("     songs: %u seeds, %u steps, %u calls, every step the same in meaning but for the documented: "
               "%u of the %zu differing notes heard and %u of the %zu differing tempos set, each by its documented "
               "count\n", seeds, total, calls, notes, COUNT(PITCH_DIFFERS), tempos, COUNT(TEMPO_DIFFERS));
        SCHECK(notes == COUNT(PITCH_DIFFERS) && tempos == COUNT(TEMPO_DIFFERS), "every documented difference seen, "
               "and only those: %u notes, %u tempos", notes, tempos);
    }
}
