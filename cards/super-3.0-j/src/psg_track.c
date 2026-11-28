/*
 * The card's PSG BIOS player, bank 2: the two tracks' steps and readers, shared by the sub track (set 0) and the main track (set 1).
 *
 * A track's reader runs from its channel's place in the track: each byte below $D0 is a note, which ends the read; each other is a
 * command, whose handler is reached through the track's table of 48 words (PsgSubCommands, PsgMainCommands) by a JMP (table,X)
 * with X the command less $D0, doubled. A handler ends by jumping back to the read (read_next), or first past its own operand byte
 * (skip_byte), or, for command $FF, by returning. On entry to a handler A is the command, X its index, Y the channel, C 0, and
 * the command's byte has been pushed and pulled again.
 */

#include "card.h"
#include "card_access.h"
#include "card_exit.h"
#include "syscard.h"

/* A column of a track's channel arrays, and a single byte of a track: set 0 the sub track, 1 the main track. */
#define COLUMN(set, member) ((set) == TRACK_SUB ? COL(CPSGSUB->member) : COL(CPSGMAIN->member))
#define FIELD(set, member) ((set) == TRACK_SUB ? ADDR_OF8(CPSGSUB->member) : ADDR_OF8(CPSGMAIN->member))
/* Channels 4 and 5's noise byte: the noise column less 4, plus the channel. */
#define NOISE_COL(set) ((uint16_t)(COLUMN(set, noise) - 4))

enum {
    TRACK_SUB = 0, TRACK_MAIN = 1, CHANNELS = 6, COMMAND_FIRST = 0xD0, COMMAND_TIE = 0xDA, LENGTH_BITS = 0x0F,
    NOTE_BITS = 0xF0, NOTE_FIRST = 0x10, KIND_BITS = 0xF0, DEPTH_BITS = 0x0F, KIND_PERCUSSION = 0x10, NOISE_CHANNEL = 4,
    NOISE_OFF = 0x80, NOTE_STATE_NEW = 2, NOTE_STATE_TIED = 3, NOTE_STATE_HELD = 1, STATE_TO_STOP = 2,
    OCTAVE_BITS = 0x07, VOLUME_BITS = 0x1F, VOLUME_LOWEST = 0xE1, QUANTIZE_BITS = 0x07, QUANTIZE_EIGHTHS = 0x08,
    REPEAT_DEFAULT = 2, ENVELOPE_BUILT_IN = 0x10, ENVELOPE_RELEASE = 0xFB, ENVELOPE_RELEASE_BYTES = 3, TEMPO_FIRST = 0x23,
    FADE_STEP_BITS = 0x7F, STATUS_MAIN_IDLE = 0x80, STATUS_SUB_IDLE = 0x40, STATUS_TICKS = 0x0F
};

/* What a handler ends with: back to the read, back to it past the operand byte, or the track's end (RTS). */
typedef enum { NEXT_READ, NEXT_SKIP, NEXT_END } Next;

/* The reader's state across its commands: the track, the channel (Y), and V where an add or subtract or BIT last left it. */
typedef struct {
    uint8_t set;
    uint8_t y;
    bool v;
    bool v_set;
} Reader;

static void reader_v(Reader *r, bool v)
{
    r->v = v;
    r->v_set = true;
}

/* INC of a zero page pair: the low byte, and the high if it wrapped. */
static void step_pair(uint16_t low)
{
    uint8_t value = rd8(low);

    value = (uint8_t)(value + 1);
    wr8(low, value);
    if (value == 0) {
        value = rd8((uint16_t)(low + 1));
        wr8((uint16_t)(low + 1), (uint8_t)(value + 1));
    }
}

/* The byte at the track's place, LDA (CardPsgPtr). */
static uint8_t operand(void)
{
    return RD8_PTR(CZP->psg_ptr.lo);
}

static CardExit with_reader_v(CardExit e, const Reader *r)
{
    if (r->v_set) {
        e = with_v(e, r->v);
    }
    return e;
}

/* The track's routine addresses: its read loop's re-entry (where a handler of nothing points) and each JSR's return. */
static uint16_t read_next_address(uint8_t set)
{
    return set == TRACK_SUB ? 0xCE07 : 0xC3F8;
}

/* ---------------------------------------------------------------- the note: $CE7D and $CF0E (sub), $C46E and $C4FF (main) */

/* $CF5A: the note's state, and the track's place kept for the channel's next read. A the state; X and C as they came. */
static CardExit note_state_body(Reader *r, uint8_t state, uint8_t x, bool c)
{
    uint8_t y = r->y;
    uint8_t value;

    WR8_IDX(COLUMN(r->set, note_state), y, state);
    value = RD8(CZP->psg_ptr.lo);
    WR8_IDX(COLUMN(r->set, track_lo), y, value);
    value = RD8(CZP->psg_ptr.hi);
    WR8_IDX(COLUMN(r->set, track_hi), y, value);
    return with_reader_v(with_c(with_y(with_x(exit_a(value), x), y), c), r);
}

/* $CF2E: a tied note (state 3) is held (state 1); any other starts over: its effects' places and delays reset, state 2. */
static CardExit note_start_body(Reader *r, uint8_t x)
{
    uint8_t set = r->set;
    uint8_t y = r->y;
    uint8_t value = RD8_IDX(COLUMN(set, note_state), y);
    bool c = value >= NOTE_STATE_TIED;

    if (value == NOTE_STATE_TIED) {
        return note_state_body(r, NOTE_STATE_HELD, x, c);
    }
    WR8_IDX(COLUMN(set, fm_at), y, 0);
    WR8_IDX(COLUMN(set, pe_at), y, 0);
    WR8_IDX(COLUMN(set, sweep_lo), y, 0);
    WR8_IDX(COLUMN(set, sweep_hi), y, 0);
    value = RD8_IDX(COLUMN(set, fm_delay), y);
    WR8_IDX(COLUMN(set, fm_count), y, value);
    value = RD8_IDX(COLUMN(set, pe_delay), y);
    WR8_IDX(COLUMN(set, pe_count), y, value);
    value = RD8_IDX(COLUMN(set, sweep_time), y);
    WR8_IDX(COLUMN(set, sweep_count), y, value);
    return note_state_body(r, NOTE_STATE_NEW, x, c);
}

/* $CF0E: a tone's frequency, from its octave, the note and the transpose; channels 4 and 5 set to tones. A the note doubled less 2. */
static CardExit note_tone_body(Reader *r, uint8_t note)
{
    uint8_t set = r->set;
    uint8_t y = r->y;
    uint8_t x = RD8_IDX(COLUMN(set, octave), y);
    uint16_t octaves = set == TRACK_SUB ? COL(CPSGSUBOCT->list) : COL(CPSGMAINOCT->list);
    uint8_t value;
    Sum sum;

    value = RD8_IDX((uint16_t)(octaves - 1), x);
    sum = add8(note, value, false);
    value = RD8_IDX(COLUMN(set, transpose), y);
    sum = add8(sum.value, value, sum.carry);
    reader_v(r, sum.overflow);
    x = sum.value;
    value = RD8_IDX(COL(CPSGNOTES->freqs), x);
    WR8_IDX(COLUMN(set, note_freq_lo), y, value);
    value = RD8_IDX((uint16_t)(COL(CPSGNOTES->freqs) + 1), x);
    WR8_IDX(COLUMN(set, note_freq_hi), y, value);
    if (y >= NOISE_CHANNEL) {
        WR8_IDX(NOISE_COL(set), y, NOISE_OFF);
    }
    return note_start_body(r, x);
}

/*
 * $CE7D: a note byte (high nibble the note, 0 a rest; low nibble its length in units). The length is the low nibble plus one times
 * the channel's length unit, or with no unit the next byte; the gate, when the next byte is not a tie, the length less a quantize
 * count of eighths. Then a rest, a percussion sound (its stream from CardPsgPcTable), a noise (channels 4 and 5 of another kind),
 * or a tone. The note's byte is on the stack: pulled here.
 */
static CardExit note_body(Reader *r, uint8_t note)
{
    uint8_t set = r->set;
    uint8_t y = r->y;
    uint8_t x;
    uint8_t a;
    uint8_t value;
    uint8_t length;
    bool c = false;
    Sum sum;

    x = RD8_IDX(COLUMN(set, length_unit), y);
    if (x != 0) {
        a = (uint8_t)((note & LENGTH_BITS) + 1);
        value = RD8_IDX(COLUMN(set, length_unit), y);
        c = a >= value;
        if (!c) {
            uint8_t swap = a;

            a = x;
            x = swap;
        }
        WR8(CZP->psg_work.lo, a);
        c = false;
        for (;;) {
            x--;
            if (x == 0) {
                break;
            }
            value = RD8(CZP->psg_work.lo);
            sum = add8(a, value, c);
            a = sum.value;
            c = sum.carry;
            reader_v(r, sum.overflow);
        }
    } else {
        a = operand();
        step_pair(ADDR_OF8(CZP->psg_ptr.lo));
    }
    WR8_IDX(COLUMN(set, length_left), y, a);
    length = a;
    x = operand();
    a = length;
    c = x >= COMMAND_TIE;
    if (x != COMMAND_TIE) {
        WR8(CZP->psg_work.lo, (uint8_t)(a >> 3));
        c = true;
        a = RD8_IDX(COLUMN(set, length_left), y);
        x = RD8_IDX(COLUMN(set, quantize), y);
        while (x != 0) {
            value = RD8(CZP->psg_work.lo);
            sum = sub8(a, value, c);
            a = sum.value;
            c = sum.carry;
            reader_v(r, sum.overflow);
            x--;
        }
    }
    WR8_IDX(COLUMN(set, gate_left), y, a);
    a = (uint8_t)(pull8() & NOTE_BITS);
    if (a == 0) {
        return note_state_body(r, 0, x, c);
    }
    sum = sub8(a, NOTE_FIRST, true);
    reader_v(r, sum.overflow);
    a = (uint8_t)(sum.value >> 3);
    c = (sum.value & 0x04) != 0;
    value = (uint8_t)(RD8_IDX(COLUMN(set, kind), y) & KIND_BITS);
    x = value;
    if (value == 0) {
        return note_tone_body(r, a);
    }
    if (x == KIND_PERCUSSION) {
        Sum high;

        value = RD8(CRAM->psg_pc_table.lo);
        sum = add8(a, value, false);
        WR8(CZP->psg_work.lo, sum.value);
        value = RD8(CRAM->psg_pc_table.hi);
        high = add8(0, value, sum.carry);
        WR8(CZP->psg_work.hi, high.value);
        reader_v(r, high.overflow);
        value = RD8_PTR(CZP->psg_work.lo);
        WR8_IDX(COLUMN(set, drum_lo), y, value);
        step_pair(ADDR_OF8(CZP->psg_work.lo));
        value = RD8_PTR(CZP->psg_work.lo);
        WR8_IDX(COLUMN(set, drum_hi), y, value);
        return note_start_body(r, x);
    }
    if (y < NOISE_CHANNEL) {
        return note_tone_body(r, a);
    }
    value = RD8_IDX(COLUMN(set, transpose), y);
    sum = add8(a, value, false);
    reader_v(r, sum.overflow);
    WR8_IDX(NOISE_COL(set), y, (uint8_t)(sum.value >> 1));
    return note_start_body(r, x);
}

/* ------------------------------------------------------------------------------------------------- the commands' bodies */

/* $D23A: the channel's call stack (PsgSubStackLo and Hi) to CardPsgWork, and its depth (Kind's low nibble) the Y it returns. */
static uint8_t stack_top_body(uint8_t set, uint8_t x)
{
    uint16_t lo = set == TRACK_SUB ? COL(CPSGSUBSTK->lo) : COL(CPSGMAINSTK->lo);
    uint16_t hi = set == TRACK_SUB ? COL(CPSGSUBSTK->hi) : COL(CPSGMAINSTK->hi);
    uint8_t value;

    value = RD8_IDX(lo, x);
    WR8(CZP->psg_work.lo, value);
    value = RD8_IDX(hi, x);
    WR8(CZP->psg_work.hi, value);
    value = RD8_IDX(COLUMN(set, kind), x);
    return (uint8_t)(value & DEPTH_BITS);
}

/* JSR to the track's stack_top from the handler: ret the address after the JSR. */
static uint8_t call_stack_top(uint8_t set, uint8_t x, uint16_t ret)
{
    uint8_t depth;

    jsr_push(ret);
    depth = stack_top_body(set, x);
    jsr_pop();
    return depth;
}

/* The new depth (in CardPsgWork's low byte) into Kind's low nibble. */
static void keep_depth(uint8_t set, uint8_t x)
{
    uint8_t kind = RD8_IDX(COLUMN(set, kind), x);
    uint8_t depth = RD8(CZP->psg_work.lo);

    WR8_IDX(COLUMN(set, kind), x, (uint8_t)((kind & KIND_BITS) | depth));
}

/* A column of the channel set to the operand byte: what most commands are. */
static Next store_operand(Reader *r, uint16_t column)
{
    uint8_t value = operand();

    WR8_IDX(column, r->y, value);
    return NEXT_SKIP;
}

static Next cmd_length_unit(Reader *r, uint8_t command)
{
    uint8_t value = operand();

    (void)command;
    WR8_IDX(COLUMN(r->set, length_unit), r->y, (uint8_t)(value & LENGTH_BITS));
    return NEXT_SKIP;
}

static Next cmd_octave(Reader *r, uint8_t command)
{
    WR8_IDX(COLUMN(r->set, octave), r->y, (uint8_t)(command & OCTAVE_BITS));
    return NEXT_READ;
}

static Next cmd_octave_up(Reader *r, uint8_t command)
{
    uint8_t x = RD8(CRAM->psg_channel);
    uint8_t value = RD8_IDX(COLUMN(r->set, octave), x);

    (void)command;
    WR8_IDX(COLUMN(r->set, octave), x, (uint8_t)(value + 1));
    return NEXT_READ;
}

static Next cmd_octave_down(Reader *r, uint8_t command)
{
    uint8_t x = RD8(CRAM->psg_channel);
    uint8_t value = RD8_IDX(COLUMN(r->set, octave), x);

    (void)command;
    WR8_IDX(COLUMN(r->set, octave), x, (uint8_t)(value - 1));
    return NEXT_READ;
}

static Next cmd_tie(Reader *r, uint8_t command)
{
    (void)command;
    WR8_IDX(COLUMN(r->set, note_state), r->y, NOTE_STATE_TIED);
    return NEXT_READ;
}

static Next cmd_tempo(Reader *r, uint8_t command)
{
    uint8_t number = operand();
    uint8_t value;

    (void)r;
    (void)command;
    if (number < TEMPO_FIRST) {
        number = TEMPO_FIRST;
    }
    value = RD8_IDX((uint16_t)(COL(CPSGTEMPOS->list) - TEMPO_FIRST), number);
    WR8(CRAM->psg_tempo, value);
    return NEXT_SKIP;
}

static Next cmd_volume(Reader *r, uint8_t command)
{
    uint8_t value = operand();
    Sum sum = sub8((uint8_t)(value & VOLUME_BITS), VOLUME_BITS, true);

    (void)command;
    reader_v(r, sum.overflow);
    WR8_IDX(COLUMN(r->set, volume), r->y, sum.value);
    WR8_IDX(COLUMN(r->set, volume_slide), r->y, 0);
    return NEXT_SKIP;
}

static Next cmd_balance(Reader *r, uint8_t command)
{
    uint8_t value = operand();

    (void)command;
    WR8_IDX(COLUMN(r->set, balance), r->y, value);
    WR8_IDX(COLUMN(r->set, right_slide), r->y, 0);
    WR8_IDX(COLUMN(r->set, left_slide), r->y, 0);
    return NEXT_SKIP;
}

static Next cmd_quantize(Reader *r, uint8_t command)
{
    uint8_t value = operand();
    Sum sum = sub8((uint8_t)((uint8_t)(value - 1) & QUANTIZE_BITS), QUANTIZE_EIGHTHS, true);

    (void)command;
    reader_v(r, sum.overflow);
    WR8_IDX(COLUMN(r->set, quantize), r->y, (uint8_t)(sum.value ^ 0xFF));
    return NEXT_SKIP;
}

static Next cmd_volume_add(Reader *r, uint8_t command)
{
    uint8_t volume = RD8_IDX(COLUMN(r->set, volume), r->y);
    uint8_t value = operand();
    Sum sum = add8(volume, value, false);
    uint8_t a = sum.value;

    (void)command;
    reader_v(r, sum.overflow);
    if ((a & 0x80) == 0) {
        a = 0;
    } else if (a < VOLUME_LOWEST) {
        a = VOLUME_LOWEST;
    }
    WR8_IDX(COLUMN(r->set, volume), r->y, a);
    return NEXT_SKIP;
}

static Next cmd_loop(Reader *r, uint8_t command)
{
    uint8_t value = RD8_IDX(COLUMN(r->set, loop_lo), r->y);

    (void)command;
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(r->set, loop_hi), r->y);
    WR8(CZP->psg_ptr.hi, value);
    return NEXT_READ;
}

static Next cmd_loop_mark(Reader *r, uint8_t command)
{
    uint8_t value = RD8(CZP->psg_ptr.lo);

    (void)command;
    WR8_IDX(COLUMN(r->set, loop_lo), r->y, value);
    value = RD8(CZP->psg_ptr.hi);
    WR8_IDX(COLUMN(r->set, loop_hi), r->y, value);
    return NEXT_READ;
}

/* Return addresses of the four handlers' JSRs to stack_top: repeat, repeat_end, call, return. */
static uint16_t stack_ret(uint8_t set, int which)
{
    static const uint16_t sub[4] = { 0xD006, 0xD028, 0xD155, 0xD182 };
    static const uint16_t main_[4] = { 0xC609, 0xC62B, 0xC758, 0xC785 };

    return set == TRACK_SUB ? sub[which] : main_[which];
}

static Next cmd_repeat(Reader *r, uint8_t command)
{
    uint8_t set = r->set;
    uint8_t x = r->y;
    uint8_t count = operand();
    uint8_t depth;
    uint8_t value;

    (void)command;
    if (count == 0) {
        count = REPEAT_DEFAULT;
    }
    push8(count);
    step_pair(ADDR_OF8(CZP->psg_ptr.lo));
    depth = call_stack_top(set, x, stack_ret(set, 0));
    value = RD8(CZP->psg_ptr.lo);
    WR8_PTR_Y(CZP->psg_work.lo, depth, value);
    depth++;
    value = RD8(CZP->psg_ptr.hi);
    WR8_PTR_Y(CZP->psg_work.lo, depth, value);
    depth++;
    value = pull8();
    WR8_PTR_Y(CZP->psg_work.lo, depth, value);
    depth++;
    WR8(CZP->psg_work.lo, depth);
    keep_depth(set, x);
    return NEXT_READ;
}

static Next cmd_repeat_end(Reader *r, uint8_t command)
{
    uint8_t set = r->set;
    uint8_t x = r->y;
    uint8_t depth;
    uint8_t value;

    (void)command;
    depth = call_stack_top(set, x, stack_ret(set, 1));
    depth--;
    value = RD8_PTR_Y(CZP->psg_work.lo, depth);
    value = (uint8_t)(value - 1);
    if (value != 0) {
        WR8_PTR_Y(CZP->psg_work.lo, depth, value);
        depth--;
        value = RD8_PTR_Y(CZP->psg_work.lo, depth);
        WR8(CZP->psg_ptr.hi, value);
        depth--;
        value = RD8_PTR_Y(CZP->psg_work.lo, depth);
        WR8(CZP->psg_ptr.lo, value);
        return NEXT_READ;
    }
    depth = (uint8_t)(depth - 2);
    WR8(CZP->psg_work.lo, depth);
    keep_depth(set, x);
    return NEXT_READ;
}

static Next cmd_wave(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, wave));
}

static Next cmd_envelope(Reader *r, uint8_t command)
{
    uint8_t set = r->set;
    uint8_t x = r->y;
    uint8_t number = operand();
    uint8_t value;
    Sum sum;

    (void)command;
    if (number < ENVELOPE_BUILT_IN) {
        uint8_t index = (uint8_t)(number << 1);

        value = RD8_IDX(COL(CPSGENV->list), index);
        WR8(CZP->psg_work.lo, value);
        value = RD8_IDX((uint16_t)(COL(CPSGENV->list) + 1), index);
        WR8(CZP->psg_work.hi, value);
    } else {
        Sum high;
        uint8_t low;

        sum = sub8(number, ENVELOPE_BUILT_IN, true);
        value = RD8(CRAM->psg_envelope_table.lo);
        sum = add8((uint8_t)(sum.value << 1), value, false);
        WR8(CZP->psg_work.lo, sum.value);
        value = RD8(CRAM->psg_envelope_table.hi);
        high = add8(0, value, sum.carry);
        WR8(CZP->psg_work.hi, high.value);
        reader_v(r, high.overflow);
        low = RD8_PTR(CZP->psg_work.lo);
        step_pair(ADDR_OF8(CZP->psg_work.lo));
        value = RD8_PTR(CZP->psg_work.lo);
        WR8(CZP->psg_work.hi, value);
        WR8(CZP->psg_work.lo, low);
    }
    WR8_IDX(COLUMN(set, release_lo), x, 0);
    WR8_IDX(COLUMN(set, release_hi), x, 0);
    value = RD8_PTR(CZP->psg_work.lo);
    if (value == ENVELOPE_RELEASE) {
        Sum high;

        value = RD8_PTR_Y(CZP->psg_work.lo, 1);
        WR8_IDX(COLUMN(set, release_lo), x, value);
        value = RD8_PTR_Y(CZP->psg_work.lo, 2);
        WR8_IDX(COLUMN(set, release_hi), x, value);
        value = RD8(CZP->psg_work.lo);
        sum = add8(ENVELOPE_RELEASE_BYTES, value, false);
        WR8(CZP->psg_work.lo, sum.value);
        value = RD8(CZP->psg_work.hi);
        high = add8(0, value, sum.carry);
        WR8(CZP->psg_work.hi, high.value);
        reader_v(r, high.overflow);
    }
    value = RD8(CZP->psg_work.lo);
    WR8_IDX(COLUMN(set, envelope_lo), x, value);
    value = RD8(CZP->psg_work.hi);
    WR8_IDX(COLUMN(set, envelope_hi), x, value);
    WR8_IDX(COLUMN(set, segment_left), x, 0);
    WR8_IDX(COLUMN(set, level_hi), x, 0);
    WR8_IDX(COLUMN(set, rate_lo), x, 0);
    WR8_IDX(COLUMN(set, rate_hi), x, 0);
    return NEXT_SKIP;
}

/* A list picked by number from a program's table of pointers (psg_fm's or psg_pe's): its low and high byte, its place 0. */
static Next pick_list(Reader *r, uint16_t table_lo, uint16_t table_hi, uint16_t lo, uint16_t hi, uint16_t at)
{
    uint8_t x = r->y;
    uint8_t y = (uint8_t)(operand() << 1);
    uint8_t value;

    value = rd8(table_lo);
    WR8(CZP->psg_work.lo, value);
    value = rd8(table_hi);
    WR8(CZP->psg_work.hi, value);
    value = RD8_PTR_Y(CZP->psg_work.lo, y);
    WR8_IDX(lo, x, value);
    y++;
    value = RD8_PTR_Y(CZP->psg_work.lo, y);
    WR8_IDX(hi, x, value);
    WR8_IDX(at, x, 0);
    return NEXT_SKIP;
}

static Next cmd_fm(Reader *r, uint8_t command)
{
    (void)command;
    return pick_list(r, ADDR_OF8(CRAM->psg_fm_table.lo), ADDR_OF8(CRAM->psg_fm_table.hi), COLUMN(r->set, fm_lo),
                     COLUMN(r->set, fm_hi), COLUMN(r->set, fm_at));
}

static Next cmd_fm_delay(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, fm_delay));
}

static Next cmd_effect_octave(Reader *r, uint8_t command)
{
    uint8_t value = operand();

    (void)command;
    WR8_IDX(COLUMN(r->set, effect_octave), r->y, (uint8_t)(value & OCTAVE_BITS));
    return NEXT_SKIP;
}

static Next cmd_pe(Reader *r, uint8_t command)
{
    (void)command;
    return pick_list(r, ADDR_OF8(CRAM->psg_pe_table.lo), ADDR_OF8(CRAM->psg_pe_table.hi), COLUMN(r->set, pe_lo),
                     COLUMN(r->set, pe_hi), COLUMN(r->set, pe_at));
}

static Next cmd_pe_delay(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, pe_delay));
}

static Next cmd_detune(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, detune));
}

static Next cmd_sweep_step(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, sweep_step));
}

static Next cmd_sweep_time(Reader *r, uint8_t command)
{
    (void)command;
    return store_operand(r, COLUMN(r->set, sweep_time));
}

static Next cmd_jump(Reader *r, uint8_t command)
{
    uint8_t low = operand();
    uint8_t value;

    (void)r;
    (void)command;
    step_pair(ADDR_OF8(CZP->psg_ptr.lo));
    value = operand();
    WR8(CZP->psg_ptr.hi, value);
    WR8(CZP->psg_ptr.lo, low);
    return NEXT_READ;
}

static Next cmd_call(Reader *r, uint8_t command)
{
    uint8_t set = r->set;
    uint8_t x = r->y;
    uint8_t depth;
    uint8_t value;
    uint8_t low;

    (void)command;
    depth = call_stack_top(set, x, stack_ret(set, 2));
    value = RD8(CZP->psg_ptr.lo);
    WR8_PTR_Y(CZP->psg_work.lo, depth, value);
    depth++;
    value = RD8(CZP->psg_ptr.hi);
    WR8_PTR_Y(CZP->psg_work.lo, depth, value);
    depth++;
    WR8(CZP->psg_work.lo, depth);
    keep_depth(set, x);
    low = operand();
    step_pair(ADDR_OF8(CZP->psg_ptr.lo));
    value = operand();
    WR8(CZP->psg_ptr.hi, value);
    WR8(CZP->psg_ptr.lo, low);
    return NEXT_READ;
}

static Next cmd_return(Reader *r, uint8_t command)
{
    uint8_t set = r->set;
    uint8_t x = r->y;
    uint8_t depth;
    uint8_t value;

    (void)command;
    depth = call_stack_top(set, x, stack_ret(set, 3));
    depth--;
    value = RD8_PTR_Y(CZP->psg_work.lo, depth);
    WR8(CZP->psg_ptr.hi, value);
    depth--;
    value = RD8_PTR_Y(CZP->psg_work.lo, depth);
    WR8(CZP->psg_ptr.lo, value);
    WR8(CZP->psg_work.lo, depth);
    keep_depth(set, x);
    step_pair(ADDR_OF8(CZP->psg_ptr.lo));
    return NEXT_SKIP;
}

static Next cmd_transpose(Reader *r, uint8_t command)
{
    uint8_t value = operand();

    (void)command;
    WR8_IDX(COLUMN(r->set, transpose), r->y, (uint8_t)(value << 1));
    return NEXT_SKIP;
}

static Next cmd_transpose_add(Reader *r, uint8_t command)
{
    uint8_t value = operand();
    uint8_t transpose;
    Sum sum;

    (void)command;
    WR8(CZP->psg_work.lo, (uint8_t)(value << 1));
    transpose = RD8_IDX(COLUMN(r->set, transpose), r->y);
    value = RD8(CZP->psg_work.lo);
    sum = add8(transpose, value, false);
    reader_v(r, sum.overflow);
    WR8_IDX(COLUMN(r->set, transpose), r->y, sum.value);
    return NEXT_SKIP;
}

static Next cmd_transpose_all(Reader *r, uint8_t command)
{
    uint8_t value;
    uint8_t transpose;

    (void)command;
    push8(r->y);
    transpose = (uint8_t)(operand() << 1);
    for (int x = CHANNELS - 1; x >= 0; x--) {
        value = RD8_IDX(COLUMN(r->set, state), x);
        if (value != 0) {
            WR8_IDX(COLUMN(r->set, transpose), x, transpose);
        }
    }
    r->y = pull8();
    return NEXT_SKIP;
}

/* A slide's step from the operand, its fraction cleared. */
static Next start_slide(Reader *r, uint16_t step, uint16_t fraction)
{
    uint8_t value = operand();

    WR8_IDX(step, r->y, value);
    WR8_IDX(fraction, r->y, 0);
    return NEXT_SKIP;
}

static Next cmd_volume_slide(Reader *r, uint8_t command)
{
    (void)command;
    return start_slide(r, COLUMN(r->set, volume_slide), COLUMN(r->set, volume_fraction));
}

static Next cmd_right_slide(Reader *r, uint8_t command)
{
    (void)command;
    return start_slide(r, COLUMN(r->set, right_slide), COLUMN(r->set, right_fraction));
}

static Next cmd_left_slide(Reader *r, uint8_t command)
{
    (void)command;
    return start_slide(r, COLUMN(r->set, left_slide), COLUMN(r->set, left_fraction));
}

static Next cmd_kind(Reader *r, uint8_t command)
{
    uint8_t value = operand();
    uint8_t kind;

    (void)command;
    WR8(CZP->psg_work.lo, (uint8_t)(value << 4));
    kind = RD8_IDX(COLUMN(r->set, kind), r->y);
    value = RD8(CZP->psg_work.lo);
    WR8_IDX(COLUMN(r->set, kind), r->y, (uint8_t)((kind & DEPTH_BITS) | value));
    value = operand();
    if (value == 1) {
        WR8_IDX(COLUMN(r->set, release_lo), r->y, 0);
        WR8_IDX(COLUMN(r->set, release_hi), r->y, 0);
    }
    return NEXT_SKIP;
}

static Next cmd_fade(Reader *r, uint8_t command)
{
    uint8_t step = operand();

    (void)command;
    reader_v(r, true);      /* BIT #$7F: V from the operand's bit 6 */
    if ((step & FADE_STEP_BITS) == 0) {
        return NEXT_SKIP;
    }
    if ((step & 0x80) != 0) {
        step = (uint8_t)((step ^ 0xFF) + 1);
    }
    wr8(FIELD(r->set, fade_step), step);
    wr8(FIELD(r->set, fade_phase), 0);
    wr8(FIELD(r->set, fade_ticks), 0);
    return NEXT_SKIP;
}

static Next cmd_end(Reader *r, uint8_t command)
{
    (void)command;
    WR8_IDX(COLUMN(r->set, state), r->y, STATE_TO_STOP);
    return NEXT_END;
}

/* ------------------------------------------------------------------------------------------------------- the read loop */

typedef Next (*Body)(Reader *r, uint8_t command);

/* Each handler's body and where each track's table points for it. A word pointing at the read's re-entry is a command of nothing. */
static const struct {
    uint16_t sub, main;
    Body body;
} HANDLERS[] = {
    { 0xCF68, 0xC559, cmd_length_unit }, { 0xCF72, 0xC563, cmd_octave }, { 0xCF7A, 0xC56B, cmd_octave_up },
    { 0xCF83, 0xC574, cmd_octave_down }, { 0xCF8C, 0xC57D, cmd_tie }, { 0, 0xC585, cmd_tempo },
    { 0xCF94, 0xC597, cmd_volume }, { 0xCFA5, 0xC5A8, cmd_balance }, { 0xCFB4, 0xC5B7, cmd_quantize },
    { 0xCFC4, 0xC5C7, cmd_volume_add }, { 0xCFDB, 0xC5DE, cmd_loop }, { 0xCFE8, 0xC5EB, cmd_loop_mark },
    { 0xCFF5, 0xC5F8, cmd_repeat }, { 0xD024, 0xC627, cmd_repeat_end }, { 0xD050, 0xC653, cmd_wave },
    { 0xD058, 0xC65B, cmd_envelope }, { 0xD0CB, 0xC6CE, cmd_fm }, { 0xD0EC, 0xC6EF, cmd_fm_delay },
    { 0xD0F4, 0xC6F7, cmd_effect_octave }, { 0xD0FE, 0xC701, cmd_pe }, { 0xD11F, 0xC722, cmd_pe_delay },
    { 0xD127, 0xC72A, cmd_detune }, { 0xD12F, 0xC732, cmd_sweep_step }, { 0xD137, 0xC73A, cmd_sweep_time },
    { 0xD13F, 0xC742, cmd_jump }, { 0xD151, 0xC754, cmd_call }, { 0xD17E, 0xC781, cmd_return },
    { 0xD1A2, 0xC7A5, cmd_transpose }, { 0xD1AB, 0xC7AE, cmd_transpose_add }, { 0xD1BB, 0xC7BE, cmd_transpose_all },
    { 0xD1D1, 0xC7D4, cmd_volume_slide }, { 0xD1DC, 0xC7DF, cmd_right_slide }, { 0xD1E7, 0xC7EA, cmd_left_slide },
    { 0xD1F2, 0xC7F5, cmd_kind }, { 0xD213, 0xC816, cmd_fade }, { 0xD22B, 0xC82E, cmd_end },
};

/* What the track's end leaves through the loop: A 2 from LDA #2, X the index $5E and C 0 from the dispatch, Y the channel. */
static CardExit end_exit(const Reader *r)
{
    return with_reader_v(with_c(with_y(with_x(exit_a(STATE_TO_STOP), (uint8_t)((0xFF - COMMAND_FIRST) << 1)), r->y), false), r);
}

/* From $CE07: read bytes from CardPsgPtr until a note or the end. `next` is how the handler that led here ended. */
static CardExit read_from(Reader *r, Next next)
{
    uint16_t table = r->set == TRACK_SUB ? COL(CPSGSUBCMD->list) : COL(CPSGMAINCMD->list);

    for (;;) {
        uint8_t byte;
        uint8_t index;
        uint8_t low;
        uint8_t high;
        uint16_t target;
        Body body = 0;

        if (next == NEXT_END) {
            return end_exit(r);
        }
        if (next == NEXT_SKIP) {
            step_pair(ADDR_OF8(CZP->psg_ptr.lo));
        }
        byte = operand();
        step_pair(ADDR_OF8(CZP->psg_ptr.lo));
        push8(byte);
        if (byte < COMMAND_FIRST) {
            return note_body(r, byte);
        }
        index = (uint8_t)((byte - COMMAND_FIRST) << 1);
        (void)pull8();
        low = RD8_IDX(table, index);
        high = RD8_IDX((uint16_t)(table + 1), index);
        target = (uint16_t)(low | (high << 8));
        next = NEXT_READ;
        if (target == read_next_address(r->set)) {
            continue;
        }
        for (unsigned i = 0; i < sizeof HANDLERS / sizeof HANDLERS[0]; i++) {
            if (target == (r->set == TRACK_SUB ? HANDLERS[i].sub : HANDLERS[i].main)) {
                body = HANDLERS[i].body;
            }
        }
        /* The tables are the card's ROM: every word is one of the handlers above. */
        next = body(r, byte);
    }
}

/* $CDF6: a channel's note counted down; at its end the track is read on from the channel's place. */
static CardExit read_track_body(uint8_t set, uint8_t x)
{
    Reader r = { set, x, false, false };
    uint8_t value;

    value = RD8_IDX(COLUMN(set, length_left), x);
    value = (uint8_t)(value - 1);
    WR8_IDX(COLUMN(set, length_left), x, value);
    if (value != 0) {
        CardExit e = { 0 };

        e.nz = value;
        e.set_nz = true;
        return e;
    }
    value = RD8_IDX(COLUMN(set, track_lo), x);
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(set, track_hi), x);
    WR8(CZP->psg_ptr.hi, value);
    return read_from(&r, NEXT_READ);
}

/* A handler entered on its own: its body, then the read it jumps back to. */
static CardExit handler(uint8_t set, Body body, uint8_t command, uint8_t y)
{
    Reader r = { set, y, false, false };
    Next next = body(&r, command);

    if (next == NEXT_END) {
        return exit_a(STATE_TO_STOP);
    }
    return read_from(&r, next);
}

/* --------------------------------------------------------------------------------------------------------- the steps */

/* One JSR of a step: the callee's exit over what the step had. */
#define STEP_CALL(e, ret, call) do { jsr_push(ret); (e) = card_exit_over((e), (call)); jsr_pop(); } while (0)

/*
 * The channels' part of a step, channel 5 down to 0: each with CardPsgSubState (or Main) not zero is read, slid, given its
 * percussion, envelope and pitch effects; then the fade and the PSG's channels. rets: the eight JSRs' return addresses.
 */
static CardExit step_channels(uint8_t set, CardExit e, const uint16_t ret[7])
{
    uint8_t value;

    WR8(CRAM->psg_channel, CHANNELS - 1);
    for (;;) {
        uint8_t x = RD8(CRAM->psg_channel);

        value = RD8_IDX(COLUMN(set, state), x);
        if (value != 0) {
            STEP_CALL(e, ret[0], set == TRACK_SUB ? psg_sub_read_track(x) : psg_main_read_track(x));
            STEP_CALL(e, ret[1], set == TRACK_SUB ? psg_sub_slide_channel() : psg_main_slide_channel());
            STEP_CALL(e, ret[2], set == TRACK_SUB ? psg_sub_percussion() : psg_main_percussion());
            STEP_CALL(e, ret[3], set == TRACK_SUB ? psg_sub_volume_envelope() : psg_main_volume_envelope());
            STEP_CALL(e, ret[4], set == TRACK_SUB ? psg_sub_pitch_effects() : psg_main_pitch_effects());
        }
        value = RD8(CRAM->psg_channel);
        value = (uint8_t)(value - 1);
        WR8(CRAM->psg_channel, value);
        if ((value & 0x80) != 0) {
            break;
        }
    }
    STEP_CALL(e, ret[5], set == TRACK_SUB ? psg_sub_fade_tick() : psg_main_fade_tick());
    STEP_CALL(e, ret[6], set == TRACK_SUB ? psg_sub_write_channels() : psg_main_write_channels());
    return e;
}

/* TST #$40 or TRB #$0F on CardPsgStatus: N and V from the byte's bits 7 and 6, Z from the mask's bits of it. */
static CardExit status_test(CardExit e, uint8_t status, uint8_t mask)
{
    e.set_nz = false;
    e.n = (status & 0x80) != 0;
    e.v = (status & 0x40) != 0;
    e.z = (status & mask) == 0;
    e.set_n = e.set_v = e.set_z = true;
    return e;
}

static const uint16_t SUB_STEP_RETS[7] = { 0xCD2B, 0xCD2E, 0xCD31, 0xCD34, 0xCD37, 0xCD3F, 0xCD42 };
static const uint16_t MAIN_STEP_RETS[7] = { 0xC316, 0xC319, 0xC31C, 0xC31F, 0xC322, 0xC32A, 0xC32D };

static CardExit sub_step_body(void)
{
    CardExit e = { 0 };
    uint8_t status;

    STEP_CALL(e, 0xCD15, psg_sub_start_song());
    status = RD8(CRAM->psg_status);
    e = status_test(e, status, STATUS_SUB_IDLE);
    if ((status & STATUS_SUB_IDLE) == 0) {
        e = step_channels(TRACK_SUB, e, SUB_STEP_RETS);
    }
    return card_exit_over(e, psg_sstat());
}

static CardExit main_step_body(void)
{
    CardExit e = { 0 };
    uint8_t status;
    uint8_t value;
    uint8_t divider;

    STEP_CALL(e, 0xC2F2, psg_main_start_song());
    status = RD8(CRAM->psg_status);
    if ((status & STATUS_MAIN_IDLE) == 0) {
        value = RD8(CRAM->psg_status);
        WR8(CRAM->psg_status, (uint8_t)(value + 1));
        divider = RD8(CRAM->psg_divider);
        if ((status & STATUS_TICKS) >= divider) {
            value = RD8(CRAM->psg_status);
            WR8(CRAM->psg_status, (uint8_t)(value & ~STATUS_TICKS));
            e = status_test(e, value, STATUS_TICKS);
            e = step_channels(TRACK_MAIN, e, MAIN_STEP_RETS);
        }
    }
    return card_exit_over(e, psg_mstat());
}

/*
 * @card 02:CD12 psg_sub_step
 * WHAT IT DOES: Steps the sub track once: starts a song asked for, and unless the track is idle reads, slides, sounds and shapes each playing channel, fades it and writes the PSG; answers which channels play.
 * HOW: psg_sub_start_song; TST #$40 of CardPsgStatus (idle); for CardPsgChannel 5 down to 0 with CardPsgSubState not 0: psg_sub_read_track, psg_sub_slide_channel, psg_sub_percussion, psg_sub_volume_envelope, psg_sub_pitch_effects; psg_sub_fade_tick, psg_sub_write_channels; a tail jump to psg_sstat.
 * WAITS: no.
 * Entry: nothing. Exit: as psg_sstat leaves, over the calls': A the mask of playing channels, which run_bank2_tasks tests for 0.
 */
CardExit psg_sub_step(void)
{
    return sub_step_body();
}

void abi_psg_sub_step(void)
{
    card_exit_apply(psg_sub_step());
}

/*
 * @card 02:CDF6 psg_sub_read_track
 * WHAT IT DOES: A channel's step of the sub track's reader: counts its note down, and at the note's end reads the track on from the channel's place: its commands, until a note or the track's end.
 * HOW: DEC CardPsgSubLengthLeft; at 0, SXY and CardPsgSubTrackLo and Hi to CardPsgPtr; then each byte read and stepped past (sub_read_next): pushed; below $D0 psg_sub_note; else pulled and a JMP through PsgSubCommands by the command less $D0, doubled (a word to the read itself is a command of nothing).
 * WAITS: no.
 * Entry: X the channel. Exit: counting, N and Z from the count, the rest as they were; else as the note or the track's end leaves.
 */
CardExit psg_sub_read_track(uint8_t x)
{
    return read_track_body(TRACK_SUB, x);
}

void abi_psg_sub_read_track(void)
{
    card_exit_apply(psg_sub_read_track(cpu.x));
}

/*
 * @card 02:CE7D psg_sub_note
 * WHAT IT DOES: A note of the sub track: its length and gate, then a rest, a percussion sound, a noise or a tone, and the channel's place kept for its next read.
 * HOW: Length: the low nibble plus one times CardPsgSubLengthUnit (by adds), or with no unit the next byte, to CardPsgSubLengthLeft. Gate: the length, less (a byte at the place not $DA, the tie) CardPsgSubQuantize times an eighth of it, to CardPsgSubGateLeft. The note's byte pulled: high nibble 0 a rest (state 0); else the note less 1 doubled, and by CardPsgSubKind's high nibble: 0 a tone (psg_sub_note_tone); 1 its percussion stream's address, from CardPsgPcTable's word, to CardPsgSubDrumLo and Hi; other kinds on channels 4 and 5 the note plus CardPsgSubTranspose halved, the noise; on 0 to 3 a tone. A tied note (state 3) held (1); any other given state 2 with its effects' places and delays reset. The place to CardPsgSubTrackLo and Hi.
 * WAITS: no.
 * Entry: A the note's byte, which is also on the stack; Y the channel; CardPsgPtr past the byte. Exit: A {T}TrackHi, N and Z from it, Y the channel; X and C as the path left them (the note state's compare, or for a rest the gate's last); V as the last add or subtract left it.
 */
CardExit psg_sub_note(uint8_t note, uint8_t y)
{
    Reader r = { TRACK_SUB, y, false, false };

    return note_body(&r, note);
}

void abi_psg_sub_note(void)
{
    card_exit_apply(psg_sub_note(cpu.a, cpu.y));
}

/*
 * @card 02:CF0E psg_sub_note_tone
 * WHAT IT DOES: A tone of the sub track: its frequency from its octave, the note and the transpose, then the note started or held.
 * HOW: PsgSubOctaves-1 by CardPsgSubOctave plus the note plus CardPsgSubTranspose indexes PsgNoteFreqs: the word to CardPsgSubNoteFreqLo and Hi; channels 4 and 5 set to tones (CardPsgSubNoise $80); then as psg_sub_note: the state and the place.
 * WAITS: no.
 * Entry: A the note less 1, doubled; Y the channel. Exit: as psg_sub_note's, X the frequency's index.
 */
CardExit psg_sub_note_tone(uint8_t note, uint8_t y)
{
    Reader r = { TRACK_SUB, y, false, false };

    return note_tone_body(&r, note);
}

void abi_psg_sub_note_tone(void)
{
    card_exit_apply(psg_sub_note_tone(cpu.a, cpu.y));
}

/*
 * @card 02:CF68 psg_sub_cmd_length_unit
 * WHAT IT DOES: Command $D0: Sets the channel's length unit: each note's length is its low nibble plus one, times the unit; 0 takes the length from the byte after the note.
 * HOW: The operand's low nibble to CardPsgSubLengthUnit; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_length_unit(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_length_unit, command, y);
}

void abi_psg_sub_cmd_length_unit(void)
{
    card_exit_apply(psg_sub_cmd_length_unit(cpu.a, cpu.y));
}

/*
 * @card 02:CF72 psg_sub_cmd_octave
 * WHAT IT DOES: Command $D1-$D7: Sets the channel's octave from the command itself.
 * HOW: The command's low three bits to CardPsgSubOctave; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_octave(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_octave, command, y);
}

void abi_psg_sub_cmd_octave(void)
{
    card_exit_apply(psg_sub_cmd_octave(cpu.a, cpu.y));
}

/*
 * @card 02:CF7A psg_sub_cmd_octave_up
 * WHAT IT DOES: Command $D8: Moves the channel's octave up one.
 * HOW: INC CardPsgSubOctave of CardPsgChannel's channel; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_octave_up(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_octave_up, command, y);
}

void abi_psg_sub_cmd_octave_up(void)
{
    card_exit_apply(psg_sub_cmd_octave_up(cpu.a, cpu.y));
}

/*
 * @card 02:CF83 psg_sub_cmd_octave_down
 * WHAT IT DOES: Command $D9: Moves the channel's octave down one.
 * HOW: DEC CardPsgSubOctave of CardPsgChannel's channel; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_octave_down(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_octave_down, command, y);
}

void abi_psg_sub_cmd_octave_down(void)
{
    card_exit_apply(psg_sub_cmd_octave_down(cpu.a, cpu.y));
}

/*
 * @card 02:CF8C psg_sub_cmd_tie
 * WHAT IT DOES: Command $DA: Ties the next note to this one: it is held, not started again.
 * HOW: CardPsgSubNoteState 3; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_tie(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_tie, command, y);
}

void abi_psg_sub_cmd_tie(void)
{
    card_exit_apply(psg_sub_cmd_tie(cpu.a, cpu.y));
}

/*
 * @card 02:CF94 psg_sub_cmd_volume
 * WHAT IT DOES: Command $DC: Sets the channel's volume: the operand's low five bits, 0 down to $1F less, and stops its volume slide.
 * HOW: The bits less $1F to CardPsgSubVolume, CardPsgSubVolumeSlide 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_volume(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_volume, command, y);
}

void abi_psg_sub_cmd_volume(void)
{
    card_exit_apply(psg_sub_cmd_volume(cpu.a, cpu.y));
}

/*
 * @card 02:CFA5 psg_sub_cmd_balance
 * WHAT IT DOES: Command $DD: Sets the channel's balance and stops both its balance slides.
 * HOW: The operand to CardPsgSubBalance, CardPsgSubRightSlide and LeftSlide 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_balance(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_balance, command, y);
}

void abi_psg_sub_cmd_balance(void)
{
    card_exit_apply(psg_sub_cmd_balance(cpu.a, cpu.y));
}

/*
 * @card 02:CFB4 psg_sub_cmd_quantize
 * WHAT IT DOES: Command $DE: Sets how much of each note is held before its release: an operand of 1 to 8 eighths.
 * HOW: 8 less the operand's count (the operand less 1 in three bits, less 8, inverted) to CardPsgSubQuantize; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_quantize(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_quantize, command, y);
}

void abi_psg_sub_cmd_quantize(void)
{
    card_exit_apply(psg_sub_cmd_quantize(cpu.a, cpu.y));
}

/*
 * @card 02:CFC4 psg_sub_cmd_volume_add
 * WHAT IT DOES: Command $DF: Adds the signed operand to the channel's volume, kept between $E1 (-31) and 0.
 * HOW: CardPsgSubVolume plus the operand: not negative made 0, below $E1 made $E1; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_volume_add(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_volume_add, command, y);
}

void abi_psg_sub_cmd_volume_add(void)
{
    card_exit_apply(psg_sub_cmd_volume_add(cpu.a, cpu.y));
}

/*
 * @card 02:CFDB psg_sub_cmd_loop
 * WHAT IT DOES: Command $E1: Sends the track back to its loop point: its start, or where command $E2 marked.
 * HOW: CardPsgSubLoopLo and Hi to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_loop(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_loop, command, y);
}

void abi_psg_sub_cmd_loop(void)
{
    card_exit_apply(psg_sub_cmd_loop(cpu.a, cpu.y));
}

/*
 * @card 02:CFE8 psg_sub_cmd_loop_mark
 * WHAT IT DOES: Command $E2: Marks the track's loop point here.
 * HOW: CardPsgPtr to CardPsgSubLoopLo and Hi; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_loop_mark(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_loop_mark, command, y);
}

void abi_psg_sub_cmd_loop_mark(void)
{
    card_exit_apply(psg_sub_cmd_loop_mark(cpu.a, cpu.y));
}

/*
 * @card 02:CFF5 psg_sub_cmd_repeat
 * WHAT IT DOES: Command $E3: Starts a repeat of what follows, the operand's count of times (0 taken as 2).
 * HOW: The place after the operand and the count pushed on the channel's call stack (psg_sub_stack_top), its depth in CardPsgSubKind's low nibble 3 more; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_repeat(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_repeat, command, y);
}

void abi_psg_sub_cmd_repeat(void)
{
    card_exit_apply(psg_sub_cmd_repeat(cpu.a, cpu.y));
}

/*
 * @card 02:D024 psg_sub_cmd_repeat_end
 * WHAT IT DOES: Command $E4: Ends a repeat: while its count lasts the track goes back to the repeat's start; at its end the repeat is dropped.
 * HOW: The count on the channel's call stack less 1: not 0, kept, and CardPsgPtr from the stack; 0, the depth in CardPsgSubKind 3 less; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_repeat_end(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_repeat_end, command, y);
}

void abi_psg_sub_cmd_repeat_end(void)
{
    card_exit_apply(psg_sub_cmd_repeat_end(cpu.a, cpu.y));
}

/*
 * @card 02:D050 psg_sub_cmd_wave
 * WHAT IT DOES: Command $E5: Sets the channel's waveform, written to the PSG at its next step (bit 7 clear).
 * HOW: The operand to CardPsgSubWave; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_wave(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_wave, command, y);
}

void abi_psg_sub_cmd_wave(void)
{
    card_exit_apply(psg_sub_cmd_wave(cpu.a, cpu.y));
}

/*
 * @card 02:D058 psg_sub_cmd_envelope
 * WHAT IT DOES: Command $E6: Sets the channel's volume envelope: below $10 one of bank 2's, else from CardPsgEnvelopeTable's list; a list that starts $FB gives the release's rate first.
 * HOW: The list's address (PsgEnvelopeList, or the table's word for the operand less $10) to CardPsgWork; CardPsgSubReleaseLo and Hi 0, or the two bytes after a $FB, which the list then starts past; the list to CardPsgSubEnvelopeLo and Hi, SegmentLeft, LevelHi, RateLo and Hi 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_envelope(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_envelope, command, y);
}

void abi_psg_sub_cmd_envelope(void)
{
    card_exit_apply(psg_sub_cmd_envelope(cpu.a, cpu.y));
}

/*
 * @card 02:D0CB psg_sub_cmd_fm
 * WHAT IT DOES: Command $E7: Sets the channel's frequency modulation list from CardPsgFmTable, from its start.
 * HOW: The table's word for the operand to CardPsgSubFmLo and Hi, CardPsgSubFmAt 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_fm(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_fm, command, y);
}

void abi_psg_sub_cmd_fm(void)
{
    card_exit_apply(psg_sub_cmd_fm(cpu.a, cpu.y));
}

/*
 * @card 02:D0EC psg_sub_cmd_fm_delay
 * WHAT IT DOES: Command $E8: Sets the frames from a note's start before its modulation.
 * HOW: The operand to CardPsgSubFmDelay; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_fm_delay(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_fm_delay, command, y);
}

void abi_psg_sub_cmd_fm_delay(void)
{
    card_exit_apply(psg_sub_cmd_fm_delay(cpu.a, cpu.y));
}

/*
 * @card 02:D0F4 psg_sub_cmd_effect_octave
 * WHAT IT DOES: Command $E9: Sets the octave the channel's effects' amounts are written for.
 * HOW: The operand's low three bits to CardPsgSubEffectOctave; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_effect_octave(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_effect_octave, command, y);
}

void abi_psg_sub_cmd_effect_octave(void)
{
    card_exit_apply(psg_sub_cmd_effect_octave(cpu.a, cpu.y));
}

/*
 * @card 02:D0FE psg_sub_cmd_pe
 * WHAT IT DOES: Command $EA: Sets the channel's pitch envelope list from CardPsgPeTable, from its start.
 * HOW: The table's word for the operand to CardPsgSubPeLo and Hi, CardPsgSubPeAt 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_pe(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_pe, command, y);
}

void abi_psg_sub_cmd_pe(void)
{
    card_exit_apply(psg_sub_cmd_pe(cpu.a, cpu.y));
}

/*
 * @card 02:D11F psg_sub_cmd_pe_delay
 * WHAT IT DOES: Command $EB: Sets the frames from a note's start before its pitch envelope.
 * HOW: The operand to CardPsgSubPeDelay; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_pe_delay(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_pe_delay, command, y);
}

void abi_psg_sub_cmd_pe_delay(void)
{
    card_exit_apply(psg_sub_cmd_pe_delay(cpu.a, cpu.y));
}

/*
 * @card 02:D127 psg_sub_cmd_detune
 * WHAT IT DOES: Command $EC: Sets an amount added to the channel's every frequency.
 * HOW: The operand to CardPsgSubDetune; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_detune(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_detune, command, y);
}

void abi_psg_sub_cmd_detune(void)
{
    card_exit_apply(psg_sub_cmd_detune(cpu.a, cpu.y));
}

/*
 * @card 02:D12F psg_sub_cmd_sweep_step
 * WHAT IT DOES: Command $ED: Sets the channel's pitch sweep's step.
 * HOW: The operand to CardPsgSubSweepStep; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_sweep_step(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_sweep_step, command, y);
}

void abi_psg_sub_cmd_sweep_step(void)
{
    card_exit_apply(psg_sub_cmd_sweep_step(cpu.a, cpu.y));
}

/*
 * @card 02:D137 psg_sub_cmd_sweep_time
 * WHAT IT DOES: Command $EE: Sets the frames the channel's pitch sweep moves before it holds.
 * HOW: The operand to CardPsgSubSweepTime; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_sweep_time(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_sweep_time, command, y);
}

void abi_psg_sub_cmd_sweep_time(void)
{
    card_exit_apply(psg_sub_cmd_sweep_time(cpu.a, cpu.y));
}

/*
 * @card 02:D13F psg_sub_cmd_jump
 * WHAT IT DOES: Command $EF: Sends the track to the address in its two operand bytes.
 * HOW: The word, low byte first, to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_jump(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_jump, command, y);
}

void abi_psg_sub_cmd_jump(void)
{
    card_exit_apply(psg_sub_cmd_jump(cpu.a, cpu.y));
}

/*
 * @card 02:D151 psg_sub_cmd_call
 * WHAT IT DOES: Command $F0: Calls a part of the track at the address in its two operand bytes: the place of the address is pushed, to come back to.
 * HOW: CardPsgPtr pushed on the channel's call stack (psg_sub_stack_top), its depth in CardPsgSubKind 2 more, the word to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_call(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_call, command, y);
}

void abi_psg_sub_cmd_call(void)
{
    card_exit_apply(psg_sub_cmd_call(cpu.a, cpu.y));
}

/*
 * @card 02:D17E psg_sub_cmd_return
 * WHAT IT DOES: Command $F1: Returns from a call to the place after the call's address.
 * HOW: CardPsgPtr pulled from the channel's call stack, its depth in CardPsgSubKind 2 less, stepped past the address's first byte; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_return(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_return, command, y);
}

void abi_psg_sub_cmd_return(void)
{
    card_exit_apply(psg_sub_cmd_return(cpu.a, cpu.y));
}

/*
 * @card 02:D1A2 psg_sub_cmd_transpose
 * WHAT IT DOES: Command $F2: Sets the semitones added to the channel's notes.
 * HOW: The operand doubled to CardPsgSubTranspose; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_transpose(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_transpose, command, y);
}

void abi_psg_sub_cmd_transpose(void)
{
    card_exit_apply(psg_sub_cmd_transpose(cpu.a, cpu.y));
}

/*
 * @card 02:D1AB psg_sub_cmd_transpose_add
 * WHAT IT DOES: Command $F3: Adds semitones to the channel's transpose.
 * HOW: The operand doubled, in CardPsgWork, added to CardPsgSubTranspose; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_transpose_add(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_transpose_add, command, y);
}

void abi_psg_sub_cmd_transpose_add(void)
{
    card_exit_apply(psg_sub_cmd_transpose_add(cpu.a, cpu.y));
}

/*
 * @card 02:D1BB psg_sub_cmd_transpose_all
 * WHAT IT DOES: Command $F4: Sets the semitones added to the notes of every channel of the track that is playing.
 * HOW: Y kept on the stack; the operand doubled to CardPsgSubTranspose of each channel, 5 down to 0, whose CardPsgSubState is not 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_transpose_all(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_transpose_all, command, y);
}

void abi_psg_sub_cmd_transpose_all(void)
{
    card_exit_apply(psg_sub_cmd_transpose_all(cpu.a, cpu.y));
}

/*
 * @card 02:D1D1 psg_sub_cmd_volume_slide
 * WHAT IT DOES: Command $F5: Starts a slide of the channel's volume: the signed operand its step.
 * HOW: The operand to CardPsgSubVolumeSlide, CardPsgSubVolumeFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_volume_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_volume_slide, command, y);
}

void abi_psg_sub_cmd_volume_slide(void)
{
    card_exit_apply(psg_sub_cmd_volume_slide(cpu.a, cpu.y));
}

/*
 * @card 02:D1DC psg_sub_cmd_right_slide
 * WHAT IT DOES: Command $F6: Starts a slide of the channel's right volume: the signed operand its step.
 * HOW: The operand to CardPsgSubRightSlide, CardPsgSubRightFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_right_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_right_slide, command, y);
}

void abi_psg_sub_cmd_right_slide(void)
{
    card_exit_apply(psg_sub_cmd_right_slide(cpu.a, cpu.y));
}

/*
 * @card 02:D1E7 psg_sub_cmd_left_slide
 * WHAT IT DOES: Command $F7: Starts a slide of the channel's left volume: the signed operand its step.
 * HOW: The operand to CardPsgSubLeftSlide, CardPsgSubLeftFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_left_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_left_slide, command, y);
}

void abi_psg_sub_cmd_left_slide(void)
{
    card_exit_apply(psg_sub_cmd_left_slide(cpu.a, cpu.y));
}

/*
 * @card 02:D1F2 psg_sub_cmd_kind
 * WHAT IT DOES: Command $F8: Sets the channel's kind: 0 tones, 1 percussion (which has no release).
 * HOW: The operand in CardPsgSubKind's high nibble, its depth kept; for 1, CardPsgSubReleaseLo and Hi 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_kind(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_kind, command, y);
}

void abi_psg_sub_cmd_kind(void)
{
    card_exit_apply(psg_sub_cmd_kind(cpu.a, cpu.y));
}

/*
 * @card 02:D213 psg_sub_cmd_fade
 * WHAT IT DOES: Command $FE: Fades the sub track out: the operand's size its step, the fade from nothing. 0 or $80 leaves the fade as it is.
 * HOW: BIT #$7F; the step to CardPsgSubFadeStep, CardPsgSubFadePhase and FadeTicks 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_sub_cmd_fade(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_fade, command, y);
}

void abi_psg_sub_cmd_fade(void)
{
    card_exit_apply(psg_sub_cmd_fade(cpu.a, cpu.y));
}

/*
 * @card 02:D22B psg_sub_cmd_end
 * WHAT IT DOES: Command $FF: Ends the channel's part of the track: it is stopped at the track's next write to the PSG.
 * HOW: CardPsgSubState 2; RTS.
 * WAITS: no.
 * Entry: A the command, Y the channel. Exit: A 2, N and Z from it; the rest as they were.
 */
CardExit psg_sub_cmd_end(uint8_t command, uint8_t y)
{
    return handler(TRACK_SUB, cmd_end, command, y);
}

void abi_psg_sub_cmd_end(void)
{
    card_exit_apply(psg_sub_cmd_end(cpu.a, cpu.y));
}

/*
 * @card 02:D231 psg_sub_skip_byte
 * WHAT IT DOES: The end of most of the sub track's commands: the read stepped past the command's operand byte and taken on.
 * HOW: INC CardPsgPtr (and its high byte when it wraps); a jump back to the read.
 * WAITS: no.
 * Entry: Y the channel, CardPsgPtr at the operand. Exit: as the read it goes back to leaves.
 */
CardExit psg_sub_skip_byte(uint8_t y)
{
    Reader r = { TRACK_SUB, y, false, false };

    return read_from(&r, NEXT_SKIP);
}

void abi_psg_sub_skip_byte(void)
{
    card_exit_apply(psg_sub_skip_byte(cpu.y));
}

/*
 * @card 02:D23A psg_sub_stack_top
 * WHAT IT DOES: Finds the top of a channel's call stack in the sub track: the stack's address and the depth in it.
 * HOW: PsgSubStackLo and Hi (CardPsgSubStack plus 9 a channel) to CardPsgWork; CardPsgSubKind's low nibble to Y.
 * WAITS: no.
 * Entry: X the channel. Exit: A and Y the depth, N and Z from it; X kept.
 */
CardExit psg_sub_stack_top(uint8_t x)
{
    uint8_t depth = stack_top_body(TRACK_SUB, x);

    return with_y(exit_a(depth), depth);
}

void abi_psg_sub_stack_top(void)
{
    card_exit_apply(psg_sub_stack_top(cpu.x));
}

/*
 * @card 02:C2EF psg_main_step
 * WHAT IT DOES: Steps the main track once a divider's count of ticks: starts a song asked for, and unless the track is idle counts the tick and, once the count reaches CardPsgDivider, reads, slides, sounds and shapes each playing channel, fades it and writes the PSG; answers which channels play.
 * HOW: psg_main_start_song; CardPsgStatus bit 7 (idle) set: nothing; else INC CardPsgStatus, and when its old low nibble is not below CardPsgDivider, TRB #$0F, then for CardPsgChannel 5 down to 0 with CardPsgMainState not 0: psg_main_read_track, psg_main_slide_channel, psg_main_percussion, psg_main_volume_envelope, psg_main_pitch_effects; psg_main_fade_tick, psg_main_write_channels; a tail jump to psg_mstat.
 * WAITS: no.
 * Entry: nothing. Exit: as psg_mstat leaves, over the calls': A the mask of playing channels, which run_bank2_tasks tests for 0.
 */
CardExit psg_main_step(void)
{
    return main_step_body();
}

void abi_psg_main_step(void)
{
    card_exit_apply(psg_main_step());
}

/*
 * @card 02:C3E7 psg_main_read_track
 * WHAT IT DOES: A channel's step of the main track's reader: counts its note down, and at the note's end reads the track on from the channel's place: its commands, until a note or the track's end.
 * HOW: DEC CardPsgMainLengthLeft; at 0, SXY and CardPsgMainTrackLo and Hi to CardPsgPtr; then each byte read and stepped past (main_read_next): pushed; below $D0 psg_main_note; else pulled and a JMP through PsgMainCommands by the command less $D0, doubled (a word to the read itself is a command of nothing).
 * WAITS: no.
 * Entry: X the channel. Exit: counting, N and Z from the count, the rest as they were; else as the note or the track's end leaves.
 */
CardExit psg_main_read_track(uint8_t x)
{
    return read_track_body(TRACK_MAIN, x);
}

void abi_psg_main_read_track(void)
{
    card_exit_apply(psg_main_read_track(cpu.x));
}

/*
 * @card 02:C46E psg_main_note
 * WHAT IT DOES: A note of the main track: its length and gate, then a rest, a percussion sound, a noise or a tone, and the channel's place kept for its next read.
 * HOW: Length: the low nibble plus one times CardPsgMainLengthUnit (by adds), or with no unit the next byte, to CardPsgMainLengthLeft. Gate: the length, less (a byte at the place not $DA, the tie) CardPsgMainQuantize times an eighth of it, to CardPsgMainGateLeft. The note's byte pulled: high nibble 0 a rest (state 0); else the note less 1 doubled, and by CardPsgMainKind's high nibble: 0 a tone (psg_main_note_tone); 1 its percussion stream's address, from CardPsgPcTable's word, to CardPsgMainDrumLo and Hi; other kinds on channels 4 and 5 the note plus CardPsgMainTranspose halved, the noise; on 0 to 3 a tone. A tied note (state 3) held (1); any other given state 2 with its effects' places and delays reset. The place to CardPsgMainTrackLo and Hi.
 * WAITS: no.
 * Entry: A the note's byte, which is also on the stack; Y the channel; CardPsgPtr past the byte. Exit: A {T}TrackHi, N and Z from it, Y the channel; X and C as the path left them (the note state's compare, or for a rest the gate's last); V as the last add or subtract left it.
 */
CardExit psg_main_note(uint8_t note, uint8_t y)
{
    Reader r = { TRACK_MAIN, y, false, false };

    return note_body(&r, note);
}

void abi_psg_main_note(void)
{
    card_exit_apply(psg_main_note(cpu.a, cpu.y));
}

/*
 * @card 02:C4FF psg_main_note_tone
 * WHAT IT DOES: A tone of the main track: its frequency from its octave, the note and the transpose, then the note started or held.
 * HOW: PsgMainOctaves-1 by CardPsgMainOctave plus the note plus CardPsgMainTranspose indexes PsgNoteFreqs: the word to CardPsgMainNoteFreqLo and Hi; channels 4 and 5 set to tones (CardPsgMainNoise $80); then as psg_main_note: the state and the place.
 * WAITS: no.
 * Entry: A the note less 1, doubled; Y the channel. Exit: as psg_main_note's, X the frequency's index.
 */
CardExit psg_main_note_tone(uint8_t note, uint8_t y)
{
    Reader r = { TRACK_MAIN, y, false, false };

    return note_tone_body(&r, note);
}

void abi_psg_main_note_tone(void)
{
    card_exit_apply(psg_main_note_tone(cpu.a, cpu.y));
}

/*
 * @card 02:C559 psg_main_cmd_length_unit
 * WHAT IT DOES: Command $D0: Sets the channel's length unit: each note's length is its low nibble plus one, times the unit; 0 takes the length from the byte after the note.
 * HOW: The operand's low nibble to CardPsgMainLengthUnit; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_length_unit(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_length_unit, command, y);
}

void abi_psg_main_cmd_length_unit(void)
{
    card_exit_apply(psg_main_cmd_length_unit(cpu.a, cpu.y));
}

/*
 * @card 02:C563 psg_main_cmd_octave
 * WHAT IT DOES: Command $D1-$D7: Sets the channel's octave from the command itself.
 * HOW: The command's low three bits to CardPsgMainOctave; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_octave(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_octave, command, y);
}

void abi_psg_main_cmd_octave(void)
{
    card_exit_apply(psg_main_cmd_octave(cpu.a, cpu.y));
}

/*
 * @card 02:C56B psg_main_cmd_octave_up
 * WHAT IT DOES: Command $D8: Moves the channel's octave up one.
 * HOW: INC CardPsgMainOctave of CardPsgChannel's channel; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_octave_up(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_octave_up, command, y);
}

void abi_psg_main_cmd_octave_up(void)
{
    card_exit_apply(psg_main_cmd_octave_up(cpu.a, cpu.y));
}

/*
 * @card 02:C574 psg_main_cmd_octave_down
 * WHAT IT DOES: Command $D9: Moves the channel's octave down one.
 * HOW: DEC CardPsgMainOctave of CardPsgChannel's channel; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_octave_down(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_octave_down, command, y);
}

void abi_psg_main_cmd_octave_down(void)
{
    card_exit_apply(psg_main_cmd_octave_down(cpu.a, cpu.y));
}

/*
 * @card 02:C57D psg_main_cmd_tie
 * WHAT IT DOES: Command $DA: Ties the next note to this one: it is held, not started again.
 * HOW: CardPsgMainNoteState 3; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_tie(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_tie, command, y);
}

void abi_psg_main_cmd_tie(void)
{
    card_exit_apply(psg_main_cmd_tie(cpu.a, cpu.y));
}

/*
 * @card 02:C585 psg_main_cmd_tempo
 * WHAT IT DOES: Command $DB: Sets the tempo from the track: the timer's reload for the operand's tempo number ($23 and up; a smaller number is taken as $23).
 * HOW: PsgTempos's byte to CardPsgTempo, bit 7 clear, for run_bank2_tasks to write; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_tempo(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_tempo, command, y);
}

void abi_psg_main_cmd_tempo(void)
{
    card_exit_apply(psg_main_cmd_tempo(cpu.a, cpu.y));
}

/*
 * @card 02:C597 psg_main_cmd_volume
 * WHAT IT DOES: Command $DC: Sets the channel's volume: the operand's low five bits, 0 down to $1F less, and stops its volume slide.
 * HOW: The bits less $1F to CardPsgMainVolume, CardPsgMainVolumeSlide 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_volume(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_volume, command, y);
}

void abi_psg_main_cmd_volume(void)
{
    card_exit_apply(psg_main_cmd_volume(cpu.a, cpu.y));
}

/*
 * @card 02:C5A8 psg_main_cmd_balance
 * WHAT IT DOES: Command $DD: Sets the channel's balance and stops both its balance slides.
 * HOW: The operand to CardPsgMainBalance, CardPsgMainRightSlide and LeftSlide 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_balance(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_balance, command, y);
}

void abi_psg_main_cmd_balance(void)
{
    card_exit_apply(psg_main_cmd_balance(cpu.a, cpu.y));
}

/*
 * @card 02:C5B7 psg_main_cmd_quantize
 * WHAT IT DOES: Command $DE: Sets how much of each note is held before its release: an operand of 1 to 8 eighths.
 * HOW: 8 less the operand's count (the operand less 1 in three bits, less 8, inverted) to CardPsgMainQuantize; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_quantize(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_quantize, command, y);
}

void abi_psg_main_cmd_quantize(void)
{
    card_exit_apply(psg_main_cmd_quantize(cpu.a, cpu.y));
}

/*
 * @card 02:C5C7 psg_main_cmd_volume_add
 * WHAT IT DOES: Command $DF: Adds the signed operand to the channel's volume, kept between $E1 (-31) and 0.
 * HOW: CardPsgMainVolume plus the operand: not negative made 0, below $E1 made $E1; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_volume_add(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_volume_add, command, y);
}

void abi_psg_main_cmd_volume_add(void)
{
    card_exit_apply(psg_main_cmd_volume_add(cpu.a, cpu.y));
}

/*
 * @card 02:C5DE psg_main_cmd_loop
 * WHAT IT DOES: Command $E1: Sends the track back to its loop point: its start, or where command $E2 marked.
 * HOW: CardPsgMainLoopLo and Hi to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_loop(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_loop, command, y);
}

void abi_psg_main_cmd_loop(void)
{
    card_exit_apply(psg_main_cmd_loop(cpu.a, cpu.y));
}

/*
 * @card 02:C5EB psg_main_cmd_loop_mark
 * WHAT IT DOES: Command $E2: Marks the track's loop point here.
 * HOW: CardPsgPtr to CardPsgMainLoopLo and Hi; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_loop_mark(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_loop_mark, command, y);
}

void abi_psg_main_cmd_loop_mark(void)
{
    card_exit_apply(psg_main_cmd_loop_mark(cpu.a, cpu.y));
}

/*
 * @card 02:C5F8 psg_main_cmd_repeat
 * WHAT IT DOES: Command $E3: Starts a repeat of what follows, the operand's count of times (0 taken as 2).
 * HOW: The place after the operand and the count pushed on the channel's call stack (psg_main_stack_top), its depth in CardPsgMainKind's low nibble 3 more; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_repeat(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_repeat, command, y);
}

void abi_psg_main_cmd_repeat(void)
{
    card_exit_apply(psg_main_cmd_repeat(cpu.a, cpu.y));
}

/*
 * @card 02:C627 psg_main_cmd_repeat_end
 * WHAT IT DOES: Command $E4: Ends a repeat: while its count lasts the track goes back to the repeat's start; at its end the repeat is dropped.
 * HOW: The count on the channel's call stack less 1: not 0, kept, and CardPsgPtr from the stack; 0, the depth in CardPsgMainKind 3 less; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_repeat_end(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_repeat_end, command, y);
}

void abi_psg_main_cmd_repeat_end(void)
{
    card_exit_apply(psg_main_cmd_repeat_end(cpu.a, cpu.y));
}

/*
 * @card 02:C653 psg_main_cmd_wave
 * WHAT IT DOES: Command $E5: Sets the channel's waveform, written to the PSG at its next step (bit 7 clear).
 * HOW: The operand to CardPsgMainWave; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_wave(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_wave, command, y);
}

void abi_psg_main_cmd_wave(void)
{
    card_exit_apply(psg_main_cmd_wave(cpu.a, cpu.y));
}

/*
 * @card 02:C65B psg_main_cmd_envelope
 * WHAT IT DOES: Command $E6: Sets the channel's volume envelope: below $10 one of bank 2's, else from CardPsgEnvelopeTable's list; a list that starts $FB gives the release's rate first.
 * HOW: The list's address (PsgEnvelopeList, or the table's word for the operand less $10) to CardPsgWork; CardPsgMainReleaseLo and Hi 0, or the two bytes after a $FB, which the list then starts past; the list to CardPsgMainEnvelopeLo and Hi, SegmentLeft, LevelHi, RateLo and Hi 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_envelope(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_envelope, command, y);
}

void abi_psg_main_cmd_envelope(void)
{
    card_exit_apply(psg_main_cmd_envelope(cpu.a, cpu.y));
}

/*
 * @card 02:C6CE psg_main_cmd_fm
 * WHAT IT DOES: Command $E7: Sets the channel's frequency modulation list from CardPsgFmTable, from its start.
 * HOW: The table's word for the operand to CardPsgMainFmLo and Hi, CardPsgMainFmAt 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_fm(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_fm, command, y);
}

void abi_psg_main_cmd_fm(void)
{
    card_exit_apply(psg_main_cmd_fm(cpu.a, cpu.y));
}

/*
 * @card 02:C6EF psg_main_cmd_fm_delay
 * WHAT IT DOES: Command $E8: Sets the frames from a note's start before its modulation.
 * HOW: The operand to CardPsgMainFmDelay; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_fm_delay(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_fm_delay, command, y);
}

void abi_psg_main_cmd_fm_delay(void)
{
    card_exit_apply(psg_main_cmd_fm_delay(cpu.a, cpu.y));
}

/*
 * @card 02:C6F7 psg_main_cmd_effect_octave
 * WHAT IT DOES: Command $E9: Sets the octave the channel's effects' amounts are written for.
 * HOW: The operand's low three bits to CardPsgMainEffectOctave; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_effect_octave(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_effect_octave, command, y);
}

void abi_psg_main_cmd_effect_octave(void)
{
    card_exit_apply(psg_main_cmd_effect_octave(cpu.a, cpu.y));
}

/*
 * @card 02:C701 psg_main_cmd_pe
 * WHAT IT DOES: Command $EA: Sets the channel's pitch envelope list from CardPsgPeTable, from its start.
 * HOW: The table's word for the operand to CardPsgMainPeLo and Hi, CardPsgMainPeAt 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_pe(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_pe, command, y);
}

void abi_psg_main_cmd_pe(void)
{
    card_exit_apply(psg_main_cmd_pe(cpu.a, cpu.y));
}

/*
 * @card 02:C722 psg_main_cmd_pe_delay
 * WHAT IT DOES: Command $EB: Sets the frames from a note's start before its pitch envelope.
 * HOW: The operand to CardPsgMainPeDelay; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_pe_delay(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_pe_delay, command, y);
}

void abi_psg_main_cmd_pe_delay(void)
{
    card_exit_apply(psg_main_cmd_pe_delay(cpu.a, cpu.y));
}

/*
 * @card 02:C72A psg_main_cmd_detune
 * WHAT IT DOES: Command $EC: Sets an amount added to the channel's every frequency.
 * HOW: The operand to CardPsgMainDetune; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_detune(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_detune, command, y);
}

void abi_psg_main_cmd_detune(void)
{
    card_exit_apply(psg_main_cmd_detune(cpu.a, cpu.y));
}

/*
 * @card 02:C732 psg_main_cmd_sweep_step
 * WHAT IT DOES: Command $ED: Sets the channel's pitch sweep's step.
 * HOW: The operand to CardPsgMainSweepStep; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_sweep_step(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_sweep_step, command, y);
}

void abi_psg_main_cmd_sweep_step(void)
{
    card_exit_apply(psg_main_cmd_sweep_step(cpu.a, cpu.y));
}

/*
 * @card 02:C73A psg_main_cmd_sweep_time
 * WHAT IT DOES: Command $EE: Sets the frames the channel's pitch sweep moves before it holds.
 * HOW: The operand to CardPsgMainSweepTime; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_sweep_time(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_sweep_time, command, y);
}

void abi_psg_main_cmd_sweep_time(void)
{
    card_exit_apply(psg_main_cmd_sweep_time(cpu.a, cpu.y));
}

/*
 * @card 02:C742 psg_main_cmd_jump
 * WHAT IT DOES: Command $EF: Sends the track to the address in its two operand bytes.
 * HOW: The word, low byte first, to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_jump(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_jump, command, y);
}

void abi_psg_main_cmd_jump(void)
{
    card_exit_apply(psg_main_cmd_jump(cpu.a, cpu.y));
}

/*
 * @card 02:C754 psg_main_cmd_call
 * WHAT IT DOES: Command $F0: Calls a part of the track at the address in its two operand bytes: the place of the address is pushed, to come back to.
 * HOW: CardPsgPtr pushed on the channel's call stack (psg_main_stack_top), its depth in CardPsgMainKind 2 more, the word to CardPsgPtr; then back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_call(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_call, command, y);
}

void abi_psg_main_cmd_call(void)
{
    card_exit_apply(psg_main_cmd_call(cpu.a, cpu.y));
}

/*
 * @card 02:C781 psg_main_cmd_return
 * WHAT IT DOES: Command $F1: Returns from a call to the place after the call's address.
 * HOW: CardPsgPtr pulled from the channel's call stack, its depth in CardPsgMainKind 2 less, stepped past the address's first byte; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_return(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_return, command, y);
}

void abi_psg_main_cmd_return(void)
{
    card_exit_apply(psg_main_cmd_return(cpu.a, cpu.y));
}

/*
 * @card 02:C7A5 psg_main_cmd_transpose
 * WHAT IT DOES: Command $F2: Sets the semitones added to the channel's notes.
 * HOW: The operand doubled to CardPsgMainTranspose; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_transpose(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_transpose, command, y);
}

void abi_psg_main_cmd_transpose(void)
{
    card_exit_apply(psg_main_cmd_transpose(cpu.a, cpu.y));
}

/*
 * @card 02:C7AE psg_main_cmd_transpose_add
 * WHAT IT DOES: Command $F3: Adds semitones to the channel's transpose.
 * HOW: The operand doubled, in CardPsgWork, added to CardPsgMainTranspose; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_transpose_add(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_transpose_add, command, y);
}

void abi_psg_main_cmd_transpose_add(void)
{
    card_exit_apply(psg_main_cmd_transpose_add(cpu.a, cpu.y));
}

/*
 * @card 02:C7BE psg_main_cmd_transpose_all
 * WHAT IT DOES: Command $F4: Sets the semitones added to the notes of every channel of the track that is playing.
 * HOW: Y kept on the stack; the operand doubled to CardPsgMainTranspose of each channel, 5 down to 0, whose CardPsgMainState is not 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_transpose_all(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_transpose_all, command, y);
}

void abi_psg_main_cmd_transpose_all(void)
{
    card_exit_apply(psg_main_cmd_transpose_all(cpu.a, cpu.y));
}

/*
 * @card 02:C7D4 psg_main_cmd_volume_slide
 * WHAT IT DOES: Command $F5: Starts a slide of the channel's volume: the signed operand its step.
 * HOW: The operand to CardPsgMainVolumeSlide, CardPsgMainVolumeFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_volume_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_volume_slide, command, y);
}

void abi_psg_main_cmd_volume_slide(void)
{
    card_exit_apply(psg_main_cmd_volume_slide(cpu.a, cpu.y));
}

/*
 * @card 02:C7DF psg_main_cmd_right_slide
 * WHAT IT DOES: Command $F6: Starts a slide of the channel's right volume: the signed operand its step.
 * HOW: The operand to CardPsgMainRightSlide, CardPsgMainRightFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_right_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_right_slide, command, y);
}

void abi_psg_main_cmd_right_slide(void)
{
    card_exit_apply(psg_main_cmd_right_slide(cpu.a, cpu.y));
}

/*
 * @card 02:C7EA psg_main_cmd_left_slide
 * WHAT IT DOES: Command $F7: Starts a slide of the channel's left volume: the signed operand its step.
 * HOW: The operand to CardPsgMainLeftSlide, CardPsgMainLeftFraction 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_left_slide(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_left_slide, command, y);
}

void abi_psg_main_cmd_left_slide(void)
{
    card_exit_apply(psg_main_cmd_left_slide(cpu.a, cpu.y));
}

/*
 * @card 02:C7F5 psg_main_cmd_kind
 * WHAT IT DOES: Command $F8: Sets the channel's kind: 0 tones, 1 percussion (which has no release).
 * HOW: The operand in CardPsgMainKind's high nibble, its depth kept; for 1, CardPsgMainReleaseLo and Hi 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_kind(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_kind, command, y);
}

void abi_psg_main_cmd_kind(void)
{
    card_exit_apply(psg_main_cmd_kind(cpu.a, cpu.y));
}

/*
 * @card 02:C816 psg_main_cmd_fade
 * WHAT IT DOES: Command $FE: Fades the main track out: the operand's size its step, the fade from nothing. 0 or $80 leaves the fade as it is.
 * HOW: BIT #$7F; the step to CardPsgMainFadeStep, CardPsgMainFadePhase and FadeTicks 0; then past its operand byte, back to the read
 * WAITS: no.
 * Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
 */
CardExit psg_main_cmd_fade(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_fade, command, y);
}

void abi_psg_main_cmd_fade(void)
{
    card_exit_apply(psg_main_cmd_fade(cpu.a, cpu.y));
}

/*
 * @card 02:C82E psg_main_cmd_end
 * WHAT IT DOES: Command $FF: Ends the channel's part of the track: it is stopped at the track's next write to the PSG.
 * HOW: CardPsgMainState 2; RTS.
 * WAITS: no.
 * Entry: A the command, Y the channel. Exit: A 2, N and Z from it; the rest as they were.
 */
CardExit psg_main_cmd_end(uint8_t command, uint8_t y)
{
    return handler(TRACK_MAIN, cmd_end, command, y);
}

void abi_psg_main_cmd_end(void)
{
    card_exit_apply(psg_main_cmd_end(cpu.a, cpu.y));
}

/*
 * @card 02:C834 psg_main_skip_byte
 * WHAT IT DOES: The end of most of the main track's commands: the read stepped past the command's operand byte and taken on.
 * HOW: INC CardPsgPtr (and its high byte when it wraps); a jump back to the read.
 * WAITS: no.
 * Entry: Y the channel, CardPsgPtr at the operand. Exit: as the read it goes back to leaves.
 */
CardExit psg_main_skip_byte(uint8_t y)
{
    Reader r = { TRACK_MAIN, y, false, false };

    return read_from(&r, NEXT_SKIP);
}

void abi_psg_main_skip_byte(void)
{
    card_exit_apply(psg_main_skip_byte(cpu.y));
}

/*
 * @card 02:C83D psg_main_stack_top
 * WHAT IT DOES: Finds the top of a channel's call stack in the main track: the stack's address and the depth in it.
 * HOW: PsgMainStackLo and Hi (CardPsgMainStack plus 12 a channel) to CardPsgWork; CardPsgMainKind's low nibble to Y.
 * WAITS: no.
 * Entry: X the channel. Exit: A and Y the depth, N and Z from it; X kept.
 */
CardExit psg_main_stack_top(uint8_t x)
{
    uint8_t depth = stack_top_body(TRACK_MAIN, x);

    return with_y(exit_a(depth), depth);
}

void abi_psg_main_stack_top(void)
{
    card_exit_apply(psg_main_stack_top(cpu.x));
}
