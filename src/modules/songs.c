/*
 * The PSG song player (include/npce/songs.h): Hudson's PSG song format played on the engine's PSG voices.
 *
 * Converted from the record of a card's player (which routine each function comes from is listed in the card's notes,
 * cards/, and tests/modules holds each to it): the same steps, the same arithmetic in bytes, the same order. What the
 * record wrote to the sound chip is said here as the engine's voice calls; what it did to map memory, start the timer
 * or pick a register is gone; its tables of pitches and tempos are computed (songs.h), and its instruments are the
 * game's.
 *
 * Kept as the card had them, because they change what is heard: the track's state in bytes that wrap; a call stack of
 * 12 bytes a voice on the main track and 9 on the sub, a nesting past a voice's room landing in the next voice's and,
 * past the last, in the fields the card kept after the stacks (in its order); (outside the card's tables, octaves
 * and notes are the formulas', where the card read the bytes beside its tables). Not kept: a song that read on for ever without a note hung the
 * console; here a read stops after 65,536 commands, the voice is stopped and a fault counted.
 */
#include "npce/songs.h"

enum {
    VOICES = 6, SUB = 0, MAIN = 1,
    STATE_STOPPED = 0x80, STATE_BY_PICTURE = 0x01,
    STATUS_MAIN_IDLE = 0x80, STATUS_SUB_IDLE = 0x40, STATUS_TICKS = 0x0F,
    SONG_NONE = 0x80, TEMPO_FIRST = 0x23, SETUP_SUB_ONLY = 1, SETUP_BOTH = 2, SETUP_LIMIT = 6,
    VOICE_PLAYING = 1, VOICE_TO_STOP = 2, VOICE_PAUSED = 0xFF, WAVE_WRITTEN = 0x80, NOISE_OFF = 0x80,
    NOTE_NEW = 2, NOTE_HELD = 1, NOTE_TIED = 3, COMMAND_FIRST = 0xD0, COMMAND_TIE = 0xDA,
    KIND_PERCUSSION = 0x10, FADE_LIMIT = 0x1E, LEVEL_TOP = 0x7C, ENVELOPE_RELEASE = 0xFB,
    VOLUME_LOWEST = 0xE1, READ_LIMIT = 65536
};

/* One track: six voices' state, each field a byte a voice as the card kept it. */
typedef struct track {
    uint8_t track_lo[6], track_hi[6], octave[6], note_freq_lo[6], note_freq_hi[6], length_left[6], volume[6];
    uint8_t quantize[6], gate_left[6], loop_lo[6], loop_hi[6], transpose[6], length_unit[6];
    uint8_t envelope_lo[6], envelope_hi[6], envelope_at[6], level_lo[6], level_hi[6], rate_lo[6], rate_hi[6];
    uint8_t release_lo[6], release_hi[6], segment_left[6];
    uint8_t fm_lo[6], fm_hi[6], fm_at[6], fm_delay[6], fm_count[6], effect_octave[6];
    uint8_t pe_lo[6], pe_hi[6], pe_at[6], pe_delay[6], pe_count[6], detune[6];
    uint8_t volume_slide[6], volume_fraction[6], right_slide[6], right_fraction[6], left_slide[6], left_fraction[6];
    uint8_t sweep_step[6], sweep_lo[6], sweep_hi[6], sweep_time[6], sweep_count[6], drum_lo[6], drum_hi[6];
    uint8_t stack[72];          /* 12 bytes a voice (main), 9 (sub) */
    /* after the stacks, in the card's order */
    uint8_t kind[6], freq_lo[6], freq_hi[6], volume_out[6], balance[6], wave[6], noise[2], state[6], note_state[6];
    uint8_t fade_step, fade_phase, fade_ticks;
} track;

static struct {
    track tracks[2];            /* SUB, MAIN */
    uint8_t setup, state, status, song, song_wave, divider, tempo, voice_now;
    npce_songs_tables tables;
    const npce_songs_region *regions;
    uint32_t region_count;
    /* The timer: the count the player set, and the count timing the step now */
    uint8_t timer_set, timer_count, timer_running;
    uint32_t hz;
    uint64_t time;              /* in 1 / (hz x 78,750,000) s */
    uint32_t steps, faults;
    uint8_t left[VOICES], right[VOICES];   /* the balance each voice was last given */
    /* the instruments the game gave */
    uint8_t waves[128][32], wave_given[128], silent[VOICES];
    const uint8_t *envelopes[256];
    uint32_t envelope_size[256], missing;
} p;

/* ---------------------------------------------------------------------------------------------------- reading */

static uint8_t peek(uint16_t at)
{
    for (uint32_t i = 0; i < p.region_count; i++) {
        uint16_t off = (uint16_t)(at - p.regions[i].origin);

        if (off < p.regions[i].size)
            return p.regions[i].bytes[off];
    }
    p.faults++;
    return 0;
}

static uint16_t word_at(uint16_t at)
{
    return (uint16_t)(peek(at) | (peek((uint16_t)(at + 1)) << 8));
}

/* A byte of envelope `number`, `at` into it: past its end it holds (0xFF). */
static uint8_t envelope_byte(uint8_t number, unsigned at)
{
    return p.envelopes[number] && at < p.envelope_size[number] ? p.envelopes[number][at] : 0xFF;
}

/* A note's period: round(3,580,000 / (32 x 440 x 2^((n - 45) / 12))), as 254.26... x 2^((45 - n) / 12). */
static uint16_t pitch_period(uint8_t n)
{
    static const double semitone[12] = {
        1, 1.0594630943592953, 1.1224620483093730, 1.1892071150027211, 1.2599210498948732, 1.3348398541700344,
        1.4142135623730950, 1.4983070768766815, 1.5874010519681995, 1.6817928305074291, 1.7817974362806786,
        1.8877486253633870
    };
    int d = 45 - n;
    int octaves = d >= 0 ? d / 12 : -((11 - d) / 12);
    double x = 3580000.0 / 14080.0 * semitone[d - 12 * octaves];

    for (; octaves > 0; octaves--)
        x *= 2;
    for (; octaves < 0; octaves++)
        x /= 2;
    return (uint16_t)(x + 0.5);
}

/* A byte of a voice's call stack, `depth` into it; past the stacks, the fields after them, as the card's memory lay. */
static uint8_t *stack_byte(track *t, int set, uint8_t voice, uint8_t depth)
{
    unsigned room = set == MAIN ? 12 : 9;
    unsigned at = voice * room + depth;
    uint8_t *after[] = { t->kind, t->freq_lo, t->freq_hi, t->volume_out, t->balance, t->wave, t->noise, t->state,
                         t->note_state, &t->fade_step, &t->fade_phase, &t->fade_ticks };
    const unsigned sizes[] = { 6, 6, 6, 6, 6, 6, 2, 6, 6, 1, 1, 1 };

    if (at < VOICES * room)
        return &t->stack[at];
    at -= VOICES * room;
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        if (at < sizes[i])
            return after[i] + at;
        at -= sizes[i];
    }
    return 0;
}

static uint8_t stack_read(track *t, int set, uint8_t voice, uint8_t depth)
{
    uint8_t *b = stack_byte(t, set, voice, depth);

    if (!b) {
        p.faults++;
        return 0;
    }
    return *b;
}

static void stack_write(track *t, int set, uint8_t voice, uint8_t depth, uint8_t value)
{
    uint8_t *b = stack_byte(t, set, voice, depth);

    if (b)
        *b = value;
    else
        p.faults++;
}

/* ---------------------------------------------------------------------------------------------------- the voices */

static void voice_off(uint8_t v)
{
    npce_psg_mode(v, NPCE_PSG_OFF);
}

/* A wave given to a voice, from its first step; a wave not given leaves the voice silent until one given is. */
static void voice_wave(uint8_t v, uint8_t number)
{
    number &= 0x7F;
    if (!p.wave_given[number]) {
        p.silent[v] = 1;
        p.missing++;
        return;
    }
    p.silent[v] = 0;
    npce_psg_wave(v, p.waves[number]);
}

void npce_songs_wave(uint8_t number, const uint8_t steps[32])
{
    number &= 0x7F;
    for (int i = 0; i < 32; i++)
        p.waves[number][i] = (uint8_t)(steps[i] & 0x1F);
    p.wave_given[number] = 1;
}

void npce_songs_envelope(uint8_t number, const uint8_t *bytes, uint32_t size)
{
    p.envelopes[number] = bytes;
    p.envelope_size[number] = bytes ? size : 0;
}

/* ---------------------------------------------------------------------------------------------------- set-up */

/* The timer's count for a tempo number. */
static void set_tempo(uint8_t number)
{
    /* round(7,159,090.9 x 60 / (1,024 x 96 x t)) = round(18,900,000,000 / (4,325,376 t)), in whole numbers */
    uint64_t den = 4325376u * (uint64_t)(number < TEMPO_FIRST ? TEMPO_FIRST : number);

    p.tempo = (uint8_t)((2 * 18900000000u + den) / (2 * den));
}

static void clear_track(track *t)
{
    *t = (track){ 0 };
}

void npce_songs_reset(uint8_t tracks, uint8_t divider, uint8_t tempo)
{
    uint8_t setup = tracks > SETUP_BOTH ? SETUP_BOTH : tracks;

    for (int v = VOICES - 1; v >= 0; v--) {
        voice_off((uint8_t)v);
        voice_wave((uint8_t)v, 0);
    }
    npce_psg_balance(15, 15);
    npce_psg_lfo(0, 1, 0);
    p.tables = (npce_songs_tables){ 0 };
    p.tempo = p.divider = p.status = p.voice_now = p.song = p.song_wave = 0;
    p.setup = setup;
    if (setup != SETUP_SUB_ONLY)
        clear_track(&p.tracks[MAIN]);
    if (setup >= SETUP_SUB_ONLY)
        clear_track(&p.tracks[SUB]);
    p.state |= STATE_STOPPED;
    p.song = SONG_NONE;
    p.status = STATUS_MAIN_IDLE | STATUS_SUB_IDLE;
    p.divider = (uint8_t)(divider & 0x07);
    set_tempo(tempo);
    p.steps = 0;
}

void npce_songs_data(const npce_songs_region *regions, uint32_t count)
{
    p.regions = regions;
    p.region_count = count;
}

void npce_songs_set_tables(const npce_songs_tables *tables)
{
    p.tables = *tables;
}

void npce_songs_on(int by_picture)
{
    if ((p.state & STATE_STOPPED) == 0)
        npce_songs_off();
    p.state = (uint8_t)((by_picture ? STATE_BY_PICTURE : 0) | STATE_STOPPED);
    if (!by_picture && !p.timer_running) {
        p.timer_running = 1;            /* The timer started: it counts from the count it holds */
        p.timer_count = p.timer_set;
        p.time = 0;
    }
}

/* The timer stopped when the player was stepped by it */
void npce_songs_off(void)
{
    if ((p.state & STATE_STOPPED) == 0)
        npce_songs_stop_all();
    if ((p.state & STATE_BY_PICTURE) == 0)
        p.timer_running = 0;
}

void npce_songs_play(uint8_t song, uint8_t wave)
{
    p.song = song;
    p.song_wave = wave;
    p.state &= (uint8_t)~STATE_STOPPED;
}

static uint8_t voices_playing(const track *t)
{
    uint8_t mask = 0;

    for (int v = VOICES - 1; v >= 0; v--)
        mask = (uint8_t)((mask << 1) | (t->state[v] != 0));
    return mask;
}

uint8_t npce_songs_playing(uint8_t track_no)
{
    if (track_no == 0)
        return p.setup == SETUP_SUB_ONLY ? 0x80 : voices_playing(&p.tracks[MAIN]);
    return p.setup == 0 ? 0x80 : voices_playing(&p.tracks[SUB]);
}

/* The stop mask moved on a voice: shifted right, bit 7 (every voice) kept. */
static uint8_t next_mask(uint8_t m)
{
    m = (uint8_t)(m >> 1);
    if (m & 0x40)
        m |= 0x80;
    return m;
}

void npce_songs_stop(uint8_t track_no, uint8_t voices)
{
    int set = track_no == 0 ? MAIN : SUB;
    track *t = &p.tracks[set];
    uint8_t m = voices;

    if (set == MAIN ? p.setup == SETUP_SUB_ONLY : p.setup == 0)
        return;
    if (m & 0x80)
        p.status |= set == MAIN ? STATUS_MAIN_IDLE : STATUS_SUB_IDLE;
    for (uint8_t v = 0; v < VOICES; v++) {
        if (t->state[v] != 0) {
            int stop = 1;

            if (set == SUB && (m & 0x80)) {
                t->state[v] = VOICE_PAUSED;
            } else if (!(m & 0x80)) {
                stop = m & 1;
                if (stop)
                    t->state[v] = 0;
            }
            if (stop) {
                if (set == MAIN) {
                    if (p.setup != 0)
                        stop = p.tracks[SUB].state[v] != VOICE_PLAYING;
                } else if (p.setup != SETUP_SUB_ONLY && p.tracks[MAIN].state[v] != 0) {
                    p.tracks[MAIN].wave[v] &= (uint8_t)~WAVE_WRITTEN;
                    stop = (p.status & STATUS_MAIN_IDLE) != 0;
                }
                if (stop)
                    voice_off(v);
            }
        }
        m = next_mask(m);
    }
}

void npce_songs_stop_all(void)
{
    p.state |= STATE_STOPPED;
    p.status = STATUS_MAIN_IDLE | STATUS_SUB_IDLE;
    for (int v = VOICES - 1; v >= 0; v--) {
        if (p.setup != SETUP_SUB_ONLY)
            p.tracks[MAIN].state[v] = 0;
        if (p.setup >= SETUP_SUB_ONLY)
            p.tracks[SUB].state[v] = 0;
        voice_off((uint8_t)v);
    }
}

void npce_songs_pause(uint8_t voices)
{
    track *t = &p.tracks[MAIN];

    if (p.setup == SETUP_SUB_ONLY)
        return;
    for (uint8_t v = 0; v < VOICES; v++) {
        int asked = voices & 1;

        voices = (uint8_t)(voices >> 1);
        if (!asked || t->state[v] == 0)
            continue;
        t->state[v] = VOICE_PAUSED;
        if (p.setup != 0 && p.tracks[SUB].state[v] == VOICE_PLAYING)
            continue;
        voice_off(v);
    }
}

void npce_songs_resume(uint8_t which)
{
    if (p.setup != SETUP_SUB_ONLY && which != 1) {
        for (int v = VOICES - 1; v >= 0; v--)
            if (p.tracks[MAIN].state[v] != 0)
                p.tracks[MAIN].state[v] = VOICE_PLAYING;
        p.status &= (uint8_t)~STATUS_MAIN_IDLE;
    }
    if (p.setup != 0 && which != 0) {
        for (int v = VOICES - 1; v >= 0; v--) {
            if (p.tracks[SUB].state[v] != 0) {
                p.tracks[SUB].state[v] = VOICE_PLAYING;
                p.tracks[SUB].wave[v] &= (uint8_t)~WAVE_WRITTEN;
            }
        }
        p.status &= (uint8_t)~STATUS_SUB_IDLE;
    }
    p.state &= (uint8_t)~STATE_STOPPED;
}

/* A fade's step, as the fade call and command 0xFE take it: the size of a signed byte; 0 and 0x80 leave the fade. */
static void start_fade(track *t, uint8_t step)
{
    if ((step & 0x7F) == 0)
        return;
    if (step & 0x80)
        step = (uint8_t)-step;
    t->fade_step = step;
    t->fade_phase = 0;
    t->fade_ticks = 0;
}

void npce_songs_fade(uint8_t step)
{
    if (p.setup == SETUP_SUB_ONLY)
        return;
    start_fade(&p.tracks[MAIN], step);
}

void npce_songs_divider(uint8_t steps)
{
    p.divider = (uint8_t)(steps & 0x07);
}

void npce_songs_tempo(uint8_t tempo)
{
    set_tempo(tempo);
}

/* ---------------------------------------------------------------------------------------------------- a song's start */

static void start_song(int set)
{
    track *t = &p.tracks[set];
    uint16_t header;
    uint8_t flags;
    uint8_t mask;
    uint8_t y = 0;

    if (p.song & 0x80)
        return;
    header = word_at((uint16_t)(p.tables.songs + (uint8_t)(p.song << 1)));
    flags = peek(header);
    if (((flags & 0x80) == 0) == (set == SUB))
        return;
    mask = flags;
    for (uint8_t v = 0; v < VOICES; v++) {
        int on = mask & 1;

        mask = (uint8_t)(mask >> 1);
        if (!on)
            continue;
        t->state[v] = 1;
        t->length_left[v] = 1;
        t->note_state[v] = t->quantize[v] = t->volume[v] = t->fm_delay[v] = t->pe_delay[v] = 0;
        t->effect_octave[v] = t->detune[v] = t->sweep_step[v] = t->sweep_time[v] = t->kind[v] = 0;
        t->transpose[v] = t->volume_slide[v] = t->right_slide[v] = t->left_slide[v] = t->length_unit[v] = 0;
        t->envelope_lo[v] = 0;         /* envelope 0, from its first byte */
        t->envelope_hi[v] = 0;
        if (!p.envelopes[0])
            p.missing++;
        t->release_hi[v] = 0x84;
        t->octave[v] = 4;
        y++;
        t->track_lo[v] = t->loop_lo[v] = peek((uint16_t)(header + y));
        y++;
        t->track_hi[v] = t->loop_hi[v] = peek((uint16_t)(header + y));
        if (v >= 4)
            t->noise[v - 4] = NOISE_OFF;
        t->wave[v] = WAVE_WRITTEN;
        if (flags & 0x40)
            t->wave[v] = p.song_wave;
    }
    t->fade_step = 0;
    t->fade_ticks = 0;
    p.song |= 0x80;
    if (set == SUB)
        p.status &= (uint8_t)~STATUS_SUB_IDLE;
    else
        p.status = (uint8_t)((p.status & 0x70) | p.divider);
}

/* ---------------------------------------------------------------------------------------------------- the reader */

typedef enum { NEXT_READ, NEXT_SKIP, NEXT_END } next;

typedef struct reader {
    int set;
    track *t;
    uint8_t v;
    uint16_t at;                /* the place in the track */
} reader;

static uint8_t operand(const reader *r)
{
    return peek(r->at);
}

/* The note's state, and the place kept for the voice's next read. */
static void note_state(reader *r, uint8_t state)
{
    r->t->note_state[r->v] = state;
    r->t->track_lo[r->v] = (uint8_t)r->at;
    r->t->track_hi[r->v] = (uint8_t)(r->at >> 8);
}

/* A tied note held; any other started over, its effects' places and delays reset. */
static void note_start(reader *r)
{
    track *t = r->t;
    uint8_t v = r->v;

    if (t->note_state[v] == NOTE_TIED) {
        note_state(r, NOTE_HELD);
        return;
    }
    t->fm_at[v] = t->pe_at[v] = t->sweep_lo[v] = t->sweep_hi[v] = 0;
    t->fm_count[v] = t->fm_delay[v];
    t->pe_count[v] = t->pe_delay[v];
    t->sweep_count[v] = t->sweep_time[v];
    note_state(r, NOTE_NEW);
}

/* A tone: the period from the octave, the note and the transpose. */
static void note_tone(reader *r, uint8_t note)
{
    track *t = r->t;
    uint8_t v = r->v;
    unsigned sum = (unsigned)note + (uint8_t)(24 * (t->octave[v] - 1));     /* the octave's first note, two bytes a note */
    uint8_t index = (uint8_t)(sum + t->transpose[v] + (sum > 0xFF));
    uint16_t period = pitch_period((uint8_t)(index >> 1));

    t->note_freq_lo[v] = (uint8_t)period;
    t->note_freq_hi[v] = (uint8_t)(period >> 8);
    if (v >= 4)
        t->noise[v - 4] = NOISE_OFF;
    note_start(r);
}

/* A note: the length and gate, then a rest, a percussion sound, a noise or a tone. */
static void note(reader *r, uint8_t byte)
{
    track *t = r->t;
    uint8_t v = r->v;
    uint8_t length;
    uint8_t kind;
    uint8_t n;

    if (t->length_unit[v] != 0) {
        uint8_t a = (uint8_t)((byte & 0x0F) + 1);
        uint8_t x = t->length_unit[v];
        uint8_t each;
        int carry = 0;

        if (a < x) {
            uint8_t swap = a;

            a = x;
            x = swap;
        }
        each = a;
        while (--x != 0) {
            unsigned s = (unsigned)a + each + carry;

            a = (uint8_t)s;
            carry = s > 0xFF;
        }
        length = a;
    } else {
        length = operand(r);
        r->at++;
    }
    t->length_left[v] = length;
    if (operand(r) != COMMAND_TIE) {
        uint8_t eighth = (uint8_t)(length >> 3);
        uint8_t a = length;
        int carry = 1;

        for (uint8_t x = t->quantize[v]; x != 0; x--) {
            int d = (int)a - eighth - (carry ? 0 : 1);

            a = (uint8_t)d;
            carry = d >= 0;
        }
        length = a;
    }
    t->gate_left[v] = length;
    if ((byte & 0xF0) == 0) {
        note_state(r, 0);
        return;
    }
    n = (uint8_t)(((byte & 0xF0) - 0x10) >> 3);
    kind = (uint8_t)(t->kind[v] & 0xF0);
    if (kind == 0) {
        note_tone(r, n);
    } else if (kind == KIND_PERCUSSION) {
        uint16_t at = (uint16_t)(p.tables.percussion + n);

        t->drum_lo[v] = peek(at);
        t->drum_hi[v] = peek((uint16_t)(at + 1));
        note_start(r);
    } else if (v < 4) {
        note_tone(r, n);
    } else {
        t->noise[v - 4] = (uint8_t)((uint8_t)(n + t->transpose[v]) >> 1);
        note_start(r);
    }
}

/* The call stack's depth, in the kind's low nibble, set after a push or a pull. */
static void keep_depth(track *t, uint8_t v, uint8_t depth)
{
    t->kind[v] = (uint8_t)((t->kind[v] & 0xF0) | depth);
}

/* A list from a table of pointers by the operand (commands 0xE7, 0xEA): its place, and its position 0. */
static void pick_list(reader *r, uint16_t table, uint8_t *lo, uint8_t *hi, uint8_t *at)
{
    uint8_t y = (uint8_t)(operand(r) << 1);

    lo[r->v] = peek((uint16_t)(table + y));
    y++;
    hi[r->v] = peek((uint16_t)(table + y));
    at[r->v] = 0;
}

/* An envelope selected by number: counted when the game has not given it. */
static void envelope_select(track *t, uint8_t v, uint8_t number, uint8_t from)
{
    t->envelope_lo[v] = number;
    t->envelope_hi[v] = from;
    if (!p.envelopes[number])
        p.missing++;
}

/* One command, 0xD0 to 0xFF; the reader's place is at its operand. */
static next command(reader *r, uint8_t c)
{
    track *t = r->t;
    uint8_t v = r->v;
    uint8_t value;
    uint8_t depth;

    if (c >= 0xD1 && c <= 0xD7) {
        t->octave[v] = (uint8_t)(c & 0x07);
        return NEXT_READ;
    }
    switch (c) {
    case 0xD0:
        t->length_unit[v] = (uint8_t)(operand(r) & 0x0F);
        return NEXT_SKIP;
    case 0xD8:
        t->octave[p.voice_now]++;
        return NEXT_READ;
    case 0xD9:
        t->octave[p.voice_now]--;
        return NEXT_READ;
    case 0xDA:
        t->note_state[v] = NOTE_TIED;
        return NEXT_READ;
    case 0xDB:
        if (r->set == SUB)
            return NEXT_READ;       /* the sub track has no tempo: a command of nothing */
        set_tempo(operand(r));
        return NEXT_SKIP;
    case 0xDC:
        t->volume[v] = (uint8_t)((operand(r) & 0x1F) - 0x1F);
        t->volume_slide[v] = 0;
        return NEXT_SKIP;
    case 0xDD:
        t->balance[v] = operand(r);
        t->right_slide[v] = t->left_slide[v] = 0;
        return NEXT_SKIP;
    case 0xDE:
        t->quantize[v] = (uint8_t)~(uint8_t)((((uint8_t)(operand(r) - 1)) & 0x07) - 8);
        return NEXT_SKIP;
    case 0xDF:
        value = (uint8_t)(t->volume[v] + operand(r));
        if ((value & 0x80) == 0)
            value = 0;
        else if (value < VOLUME_LOWEST)
            value = VOLUME_LOWEST;
        t->volume[v] = value;
        return NEXT_SKIP;
    case 0xE1:
        r->at = (uint16_t)(t->loop_lo[v] | (t->loop_hi[v] << 8));
        return NEXT_READ;
    case 0xE2:
        t->loop_lo[v] = (uint8_t)r->at;
        t->loop_hi[v] = (uint8_t)(r->at >> 8);
        return NEXT_READ;
    case 0xE3:
        value = operand(r);
        if (value == 0)
            value = 2;
        r->at++;
        depth = (uint8_t)(t->kind[v] & 0x0F);
        stack_write(t, r->set, v, depth, (uint8_t)r->at);
        depth++;
        stack_write(t, r->set, v, depth, (uint8_t)(r->at >> 8));
        depth++;
        stack_write(t, r->set, v, depth, value);
        depth++;
        keep_depth(t, v, depth);
        return NEXT_READ;
    case 0xE4:
        depth = (uint8_t)((t->kind[v] & 0x0F) - 1);
        value = (uint8_t)(stack_read(t, r->set, v, depth) - 1);
        if (value != 0) {
            uint8_t hi;

            stack_write(t, r->set, v, depth, value);
            depth--;
            hi = stack_read(t, r->set, v, depth);
            depth--;
            r->at = (uint16_t)(stack_read(t, r->set, v, depth) | (hi << 8));
            return NEXT_READ;
        }
        keep_depth(t, v, (uint8_t)(depth - 2));
        return NEXT_READ;
    case 0xE5:
        t->wave[v] = operand(r);
        return NEXT_SKIP;
    case 0xE6: {
        uint8_t number = operand(r);
        uint8_t from = 0;

        t->release_lo[v] = t->release_hi[v] = 0;
        if (envelope_byte(number, 0) == ENVELOPE_RELEASE) {
            t->release_lo[v] = envelope_byte(number, 1);
            t->release_hi[v] = envelope_byte(number, 2);
            from = 3;
        }
        envelope_select(t, v, number, from);
        t->segment_left[v] = t->level_hi[v] = t->rate_lo[v] = t->rate_hi[v] = 0;
        return NEXT_SKIP;
    }
    case 0xE7:
        pick_list(r, p.tables.modulations, t->fm_lo, t->fm_hi, t->fm_at);
        return NEXT_SKIP;
    case 0xE8:
        t->fm_delay[v] = operand(r);
        return NEXT_SKIP;
    case 0xE9:
        t->effect_octave[v] = (uint8_t)(operand(r) & 0x07);
        return NEXT_SKIP;
    case 0xEA:
        pick_list(r, p.tables.pitch_envelopes, t->pe_lo, t->pe_hi, t->pe_at);
        return NEXT_SKIP;
    case 0xEB:
        t->pe_delay[v] = operand(r);
        return NEXT_SKIP;
    case 0xEC:
        t->detune[v] = operand(r);
        return NEXT_SKIP;
    case 0xED:
        t->sweep_step[v] = operand(r);
        return NEXT_SKIP;
    case 0xEE:
        t->sweep_time[v] = operand(r);
        return NEXT_SKIP;
    case 0xEF: {
        uint8_t lo = operand(r);

        r->at++;
        r->at = (uint16_t)(lo | (operand(r) << 8));
        return NEXT_READ;
    }
    case 0xF0: {
        uint8_t lo;

        depth = (uint8_t)(t->kind[v] & 0x0F);
        stack_write(t, r->set, v, depth, (uint8_t)r->at);
        depth++;
        stack_write(t, r->set, v, depth, (uint8_t)(r->at >> 8));
        depth++;
        keep_depth(t, v, depth);
        lo = operand(r);
        r->at++;
        r->at = (uint16_t)(lo | (operand(r) << 8));
        return NEXT_READ;
    }
    case 0xF1: {
        uint8_t hi;

        depth = (uint8_t)((t->kind[v] & 0x0F) - 1);
        hi = stack_read(t, r->set, v, depth);
        depth--;
        r->at = (uint16_t)(stack_read(t, r->set, v, depth) | (hi << 8));
        keep_depth(t, v, depth);
        r->at++;
        return NEXT_SKIP;
    }
    case 0xF2:
        t->transpose[v] = (uint8_t)(operand(r) << 1);
        return NEXT_SKIP;
    case 0xF3:
        t->transpose[v] = (uint8_t)(t->transpose[v] + (uint8_t)(operand(r) << 1));
        return NEXT_SKIP;
    case 0xF4:
        value = (uint8_t)(operand(r) << 1);
        for (int x = VOICES - 1; x >= 0; x--)
            if (t->state[x] != 0)
                t->transpose[x] = value;
        return NEXT_SKIP;
    case 0xF5:
        t->volume_slide[v] = operand(r);
        t->volume_fraction[v] = 0;
        return NEXT_SKIP;
    case 0xF6:
        t->right_slide[v] = operand(r);
        t->right_fraction[v] = 0;
        return NEXT_SKIP;
    case 0xF7:
        t->left_slide[v] = operand(r);
        t->left_fraction[v] = 0;
        return NEXT_SKIP;
    case 0xF8:
        t->kind[v] = (uint8_t)((t->kind[v] & 0x0F) | (uint8_t)(operand(r) << 4));
        if (operand(r) == 1)
            t->release_lo[v] = t->release_hi[v] = 0;
        return NEXT_SKIP;
    case 0xFE:
        start_fade(t, operand(r));
        return NEXT_SKIP;
    case 0xFF:
        t->state[v] = VOICE_TO_STOP;
        return NEXT_END;
    default:                        /* 0xE0 and 0xF9 to 0xFD: commands of nothing */
        return NEXT_READ;
    }
}

/* A voice's read: the note counted down; at its end the track read on to a note or its end. */
static void read_track(int set, uint8_t v)
{
    track *t = &p.tracks[set];
    reader r = { set, t, v, 0 };
    next n = NEXT_READ;

    if (--t->length_left[v] != 0)
        return;
    r.at = (uint16_t)(t->track_lo[v] | (t->track_hi[v] << 8));
    for (uint32_t reads = 0;; reads++) {
        uint8_t byte;

        if (n == NEXT_END)
            return;
        if (reads == READ_LIMIT) {
            t->state[v] = VOICE_TO_STOP;
            p.faults++;
            return;
        }
        if (n == NEXT_SKIP)
            r.at++;
        byte = peek(r.at);
        r.at++;
        if (byte < COMMAND_FIRST) {
            note(&r, byte);
            return;
        }
        n = command(&r, byte);
    }
}

/* ---------------------------------------------------------------------------------------------------- slides */

/* The slides: the volume, right and left slides, each a signed step into a 7-bit fraction. */
static void slide(track *t, uint8_t v)
{
    uint8_t step = t->volume_slide[v];

    if (step != 0) {
        uint8_t sum;
        uint8_t keep;

        if ((step & 0x80) == 0) {
            sum = (uint8_t)(step + t->volume_fraction[v]);
            keep = (uint8_t)(t->volume[v] + (sum >> 7));
            if (keep != 0 && (keep & 0x80) == 0) {
                keep = 0;
                t->volume_slide[v] = 0;
            }
        } else {
            sum = (uint8_t)((uint8_t)-step + t->volume_fraction[v]);
            keep = (uint8_t)(t->volume[v] - (sum >> 7));
            if (keep != 0 && keep < VOLUME_LOWEST) {
                keep = VOLUME_LOWEST;
                t->volume_slide[v] = 0;
            }
        }
        t->volume[v] = keep;
        t->volume_fraction[v] = (uint8_t)(sum & 0x7F);
    }
    step = t->right_slide[v];
    if (step != 0) {
        uint8_t sum;
        uint8_t level;

        if ((step & 0x80) == 0) {
            sum = (uint8_t)(step + t->right_fraction[v]);
            level = (uint8_t)((t->balance[v] & 0x0F) + (sum >> 7));
            if (level >= 0x10) {
                level = 0x0F;
                t->right_slide[v] = 0;
            }
        } else {
            sum = (uint8_t)((uint8_t)-step + t->right_fraction[v]);
            level = (uint8_t)((t->balance[v] & 0x0F) - (sum >> 7));
            if (level == 0)
                t->right_slide[v] = 0;
        }
        t->balance[v] = (uint8_t)((t->balance[v] & 0xF0) | level);
        t->right_fraction[v] = (uint8_t)(sum & 0x7F);
    }
    step = t->left_slide[v];
    if (step != 0) {
        uint8_t sum;
        uint8_t level;
        uint8_t carry = 0;

        if ((step & 0x80) == 0) {
            unsigned s;

            sum = (uint8_t)(step + t->left_fraction[v]);
            s = (unsigned)(t->balance[v] & 0xF0) + ((sum & 0x80) >> 3);
            level = (uint8_t)s;
            carry = s > 0xFF;
            if (carry) {
                level = 0xF0;
                t->left_slide[v] = 0;
            }
        } else {
            sum = (uint8_t)((uint8_t)-step + t->left_fraction[v]);
            level = (uint8_t)((t->balance[v] & 0xF0) - ((sum & 0x80) >> 3));
            if (level == 0)
                t->left_slide[v] = 0;
        }
        t->balance[v] = (uint8_t)((t->balance[v] & 0x0F) | level);
        t->left_fraction[v] = (uint8_t)(sum & 0x7F);
    }
}

/* ---------------------------------------------------------------------------------------------------- percussion */

/* Percussion: a percussion voice's stream, to its next sound or its end. */
static void percussion(int set, uint8_t v)
{
    track *t = &p.tracks[set];
    uint16_t at;

    (void)set;
    if ((t->kind[v] & 0xF0) != KIND_PERCUSSION || t->note_state[v] == 0)
        return;
    at = (uint16_t)(t->drum_lo[v] | (t->drum_hi[v] << 8));
    for (uint32_t reads = 0; reads < READ_LIMIT; reads++) {
        uint8_t byte = peek(at);
        uint8_t kind = (uint8_t)(byte & 0xF0);

        at++;
        if (byte < 0xB0) {
            if (v >= 4)
                t->noise[v - 4] = (uint8_t)(byte & 0x1F);
        } else if (kind == 0xB0) {
            t->freq_hi[v] = (uint8_t)(byte - 0xB0);
            t->freq_lo[v] = peek(at);
            at++;
            if (v >= 4)
                t->noise[v - 4] = NOISE_OFF;
        } else if (kind == 0xC0 || kind == 0xD0 || kind == 0xE0) {
            uint8_t value = peek(at);

            if (kind == 0xC0)
                envelope_select(t, v, value, 0);
            else if (kind == 0xD0) {
                t->balance[v] = value;
            } else {
                t->wave[v] = value;
            }
            at++;
            continue;
        } else {
            t->note_state[v] = 0;
            at--;
        }
        t->drum_lo[v] = (uint8_t)at;
        t->drum_hi[v] = (uint8_t)(at >> 8);
        return;
    }
    t->state[v] = VOICE_TO_STOP;
    p.faults++;
}

/* ---------------------------------------------------------------------------------------------------- the envelope */

/* The level moved by a rate, clipped at 0, or at 0x7C for a rising rate. */
static void move_level(track *t, uint8_t v, uint8_t rate_lo, uint8_t rate_hi)
{
    unsigned lo = (unsigned)t->level_lo[v] + rate_lo;
    uint8_t hi = (uint8_t)(t->level_hi[v] + rate_hi + (lo > 0xFF));

    t->level_lo[v] = (uint8_t)lo;
    if (hi & 0x80) {
        hi = 0;
        t->level_lo[v] = 0;
        if ((rate_hi & 0x80) == 0)
            hi = LEVEL_TOP;
    }
    t->level_hi[v] = hi;
}

/* A segment: its length (0 for 0xFF) and its two rate bytes. */
static void segment(track *t, uint8_t v, uint8_t number, unsigned from, uint8_t y, uint8_t length)
{
    t->segment_left[v] = length == 0 ? 0xFF : length;
    y++;
    t->rate_lo[v] = envelope_byte(number, from + y);
    y++;
    t->rate_hi[v] = envelope_byte(number, from + y);
    y++;
    t->envelope_at[v] = y;
}

/* The envelope's next segment. */
static void envelope_next(track *t, uint8_t v)
{
    uint8_t number = t->envelope_lo[v];
    unsigned from = t->envelope_hi[v];
    uint8_t y = t->envelope_at[v];

    if (!p.envelopes[number]) {         /* not given: held at level 0 */
        t->level_lo[v] = t->level_hi[v] = 0;
        t->segment_left[v] = 0xFF;
        t->rate_lo[v] = t->rate_hi[v] = 0;
        return;
    }
    for (uint32_t reads = 0; reads < READ_LIMIT; reads++) {
        uint8_t item = envelope_byte(number, from + y);

        if (item < 0xFB) {
            segment(t, v, number, from, y, item);
            return;
        }
        if (item == 0xFB) {
            y = (uint8_t)(y + 3);
            continue;
        }
        if (item != 0xFC) {
            t->segment_left[v] = 0xFF;
            t->rate_lo[v] = t->rate_hi[v] = 0;
            return;
        }
        y++;
        t->level_lo[v] = envelope_byte(number, from + y);
        y++;
        t->level_hi[v] = envelope_byte(number, from + y);
        y++;
        item = envelope_byte(number, from + y);
        if (item < 0xFB) {
            segment(t, v, number, from, y, item);
            return;
        }
        t->segment_left[v] = 0;
        t->envelope_at[v] = y;
        return;
    }
    p.faults++;
}

static void volume_envelope(int set, uint8_t v)
{
    track *t = &p.tracks[set];
    uint8_t state = t->note_state[v];
    uint8_t out;

    if (state == 0) {
        t->volume_out[v] = 0;
        return;
    }
    if (state & 0x80) {
        move_level(t, v, t->release_lo[v], t->release_hi[v]);
    } else if (state == NOTE_NEW) {
        t->note_state[v]--;
        t->envelope_at[v] = 0;
        envelope_next(t, v);
    } else {
        if (--t->gate_left[v] == 0)
            t->note_state[v] = (uint8_t)(state | 0x80);
        if (t->segment_left[v] == 0) {
            envelope_next(t, v);
        } else {
            move_level(t, v, t->rate_lo[v], t->rate_hi[v]);
            if (t->segment_left[v] != 0xFF)
                t->segment_left[v]--;
        }
    }
    out = (uint8_t)((t->level_hi[v] >> 2) + t->volume[v]);
    t->volume_out[v] = (out & 0x80) ? 0 : out;
}

/* ---------------------------------------------------------------------------------------------------- pitch effects */

/* An amount: a signed byte made a 16-bit amount, shifted by the effect octave less the octave. */
static uint16_t scale_amount(track *t, uint8_t v, uint8_t amount)
{
    uint8_t lo = amount;
    uint8_t hi = (amount & 0x80) ? 0xFF : 0;
    uint8_t y;

    if (t->effect_octave[v] == 0)
        return (uint16_t)(lo | (hi << 8));
    y = (uint8_t)(t->effect_octave[v] - t->octave[v]);
    if ((y & 0x80) == 0) {
        for (; y != 0; y--) {
            hi = (uint8_t)((hi << 1) | (lo >> 7));
            lo = (uint8_t)(lo << 1);
        }
    } else {
        for (; y != 0; y++) {
            lo = (uint8_t)((hi << 7) | (lo >> 1));
            hi = (uint8_t)(hi >> 1);
        }
        if (hi != 0)
            hi = 0xFF;
    }
    return (uint16_t)(lo | (hi << 8));
}

static void add_pitch(track *t, uint8_t v, uint16_t amount)
{
    uint16_t f = (uint16_t)((t->freq_lo[v] | (t->freq_hi[v] << 8)) + amount);

    t->freq_lo[v] = (uint8_t)f;
    t->freq_hi[v] = (uint8_t)(f >> 8);
}

/* The pitch effects: the note's period put back, then the sweep, detune, pitch envelope and modulation added. */
static void pitch_effects(int set, uint8_t v)
{
    track *t = &p.tracks[set];

    if ((t->kind[v] & 0xF0) != 0)
        return;
    t->freq_lo[v] = t->note_freq_lo[v];
    t->freq_hi[v] = t->note_freq_hi[v];
    if (t->sweep_step[v] != 0) {
        if (t->sweep_time[v] != 0 && --t->sweep_count[v] == 0) {
            t->sweep_count[v]++;
            add_pitch(t, v, (uint16_t)(t->sweep_lo[v] | (t->sweep_hi[v] << 8)));
        } else {
            uint16_t sweep = (uint16_t)((t->sweep_lo[v] | (t->sweep_hi[v] << 8)) +
                                        scale_amount(t, v, t->sweep_step[v]));

            t->sweep_lo[v] = (uint8_t)sweep;
            t->sweep_hi[v] = (uint8_t)(sweep >> 8);
            add_pitch(t, v, sweep);
        }
    }
    if (t->detune[v] != 0)
        add_pitch(t, v, scale_amount(t, v, t->detune[v]));
    if (t->pe_delay[v] != 0 && --t->pe_count[v] == 0) {
        uint16_t list = (uint16_t)(t->pe_lo[v] | (t->pe_hi[v] << 8));
        uint8_t y = t->pe_at[v];
        uint8_t item;
        int hold = 0;

        t->pe_count[v]++;
        item = peek((uint16_t)(list + y));
        if (item == 0x80) {
            if (y == 0)
                hold = 1;
            else
                item = peek((uint16_t)(list + --y));
        }
        if (!hold) {
            add_pitch(t, v, scale_amount(t, v, item));
            y++;
            if (y == 0)
                y--;
            t->pe_at[v] = y;
        }
    }
    if (t->fm_delay[v] != 0 && --t->fm_count[v] == 0) {
        uint16_t list = (uint16_t)(t->fm_lo[v] | (t->fm_hi[v] << 8));
        uint8_t y = t->fm_at[v];
        uint8_t item;

        t->fm_count[v]++;
        for (;;) {
            item = peek((uint16_t)(list + y));
            if (item != 0x80)
                break;
            if (y == 0)
                return;
            t->fm_at[v] = 0;
            y = 0;
        }
        add_pitch(t, v, scale_amount(t, v, item));
        t->fm_at[v]++;
    }
}

/* ---------------------------------------------------------------------------------------------------- the fade */

/* The fade: the step into a 7-bit phase; each carry a tick; at 0x1E ticks every voice asked to stop. */
static void fade_tick(track *t)
{
    uint8_t a;

    if (t->fade_step == 0)
        return;
    a = (uint8_t)(t->fade_step + t->fade_phase);
    if (a & 0x80) {
        t->fade_ticks++;
        a &= 0x7F;
    }
    t->fade_phase = a;
    if (t->fade_ticks < FADE_LIMIT)
        return;
    for (int v = VOICES - 1; v >= 0; v--)
        if (t->state[v] != 0)
            t->state[v] = VOICE_TO_STOP;
}

/* ---------------------------------------------------------------------------------------------------- to the voices */

/* , one voice: stop it, or give it its wave, noise or period, balance and volume. */
static void write_voice(int set, uint8_t v)
{
    track *t = &p.tracks[set];
    uint8_t state = t->state[v];
    uint8_t level;

    if ((uint8_t)(state - 1) & 0x80)
        return;
    if (state != VOICE_PLAYING) {
        voice_off(v);
        t->state[v] = 0;
        if (set == SUB && p.setup != SETUP_SUB_ONLY && p.tracks[MAIN].state[v] != 0)
            p.tracks[MAIN].wave[v] &= 0x7F;
        return;
    }
    if (set == MAIN && p.setup != 0 && p.tracks[SUB].state[v] == VOICE_PLAYING)
        return;
    if ((t->wave[v] & WAVE_WRITTEN) == 0) {
        uint8_t number;

        t->wave[v] |= WAVE_WRITTEN;
        number = (uint8_t)(t->wave[v] & 0x7F);
        voice_off(v);
        voice_wave(v, number);
    }
    if (v >= 4 && (t->noise[v - 4] & 0x80) == 0) {
        npce_psg_noise(v, 1, (uint8_t)(t->noise[v - 4] & 0x1F));
    } else {
        npce_psg_noise(v, 0, 0);
        npce_psg_period(v, (uint16_t)(((t->freq_hi[v] & 0x0F) << 8) | t->freq_lo[v]));
    }
    p.left[v] = (uint8_t)(t->balance[v] >> 4);
    p.right[v] = (uint8_t)(t->balance[v] & 0x0F);
    level = (uint8_t)(t->volume_out[v] - t->fade_ticks);
    if (level == 0 || (level & 0x80) || p.silent[v]) {
        voice_off(v);
    } else {
        npce_psg_volume(v, (uint8_t)(level & 0x1F), p.left[v], p.right[v]);
        npce_psg_mode(v, NPCE_PSG_WAVE);
    }
}

/* ---------------------------------------------------------------------------------------------------- a step */

/* The voices' part of a track's step, voice 5 down to 0, then the fade and the voices written. */
static void step_voices(int set)
{
    track *t = &p.tracks[set];

    for (int v = VOICES - 1; v >= 0; v--) {
        p.voice_now = (uint8_t)v;
        if (t->state[v] == 0)
            continue;
        read_track(set, (uint8_t)v);
        slide(t, (uint8_t)v);
        percussion(set, (uint8_t)v);
        volume_envelope(set, (uint8_t)v);
        pitch_effects(set, (uint8_t)v);
    }
    p.voice_now = 0xFF;
    fade_tick(t);
    for (int v = VOICES - 1; v >= 0; v--)
        write_voice(set, (uint8_t)v);
}

/* The step the timer's interrupt ran: the sub track's step, the main track's, the tempo. */
static void step(void)
{
    if (p.setup != 0) {
        start_song(SUB);
        if ((p.status & STATUS_SUB_IDLE) == 0)
            step_voices(SUB);
        if (npce_songs_playing(1) == 0)
            p.status |= STATUS_SUB_IDLE;
    }
    if (p.setup != SETUP_SUB_ONLY) {
        uint8_t status;

        start_song(MAIN);
        status = p.status;
        if ((status & STATUS_MAIN_IDLE) == 0) {
            p.status = (uint8_t)(status + 1);
            if ((status & STATUS_TICKS) >= p.divider) {
                p.status &= (uint8_t)~STATUS_TICKS;
                step_voices(MAIN);
            }
        }
        if (npce_songs_playing(0) == 0)
            p.status |= STATUS_MAIN_IDLE;
    }
    if ((p.state & STATE_BY_PICTURE) == 0 && (p.tempo & 0x80) == 0) {
        p.timer_set = p.tempo;
        p.tempo |= 0x80;
    }
    p.steps++;
}

void npce_songs_step(void)
{
    if ((p.state & STATE_STOPPED) == 0)
        step();
}

/*
 * Stepping by tempo, as the console's timer did: a period of (count + 1) x 1,024 cycles of 78,750,000 / 11 Hz, counted
 * here in 1 / (hz x 78,750,000) s, exactly. At each period's end the timer took the count it held for the next period,
 * and the player's step, which ran after, may set another for the period after that. The timer runs while the player
 * is stopped; it steps only a player running.
 */
void npce_songs_tick(uint32_t hz)
{
    if (hz == 0)
        return;
    if (p.hz != hz) {
        p.time = p.hz ? p.time * hz / p.hz : 0;
        p.hz = hz;
    }
    if (!p.timer_running)
        return;
    p.time += 78750000u;
    for (;;) {
        uint64_t period = (uint64_t)((p.timer_count & 0x7F) + 1) * 1024u * 11u * hz;

        if (p.time < period)
            break;
        p.time -= period;
        p.timer_count = p.timer_set;
        if (p.state == 0)
            step();
    }
}

npce_songs_state npce_songs_read(void)
{
    npce_songs_state s;

    s.running = (p.state & STATE_STOPPED) == 0;
    s.main_playing = npce_songs_playing(0);
    s.sub_playing = npce_songs_playing(1);
    s.count = p.timer_count;
    s.count_set = p.timer_set;
    s.steps = p.steps;
    s.faults = p.faults;
    s.missing = p.missing;
    return s;
}
