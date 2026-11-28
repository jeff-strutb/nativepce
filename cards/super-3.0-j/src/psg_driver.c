/*
 * The card's PSG BIOS player, in bank 2 ($C000 to $DFFF, mapped at MPR6): Hudson's two tracks, main and sub, six channels
 * each, stepped once a tick by run_bank2_tasks. The sub track's channels play over the main track's.
 *
 * Each track's channels are six-byte arrays, the channel the index: CardPsgMain at $22EE and CardPsgSub at $248B, laid out
 * alike but for the call stacks between their two halves (12 bytes a channel for the main track, 9 for the sub), so a member
 * of one is not a fixed distance from the other's. A body shared by the two tracks takes `set` (0 the sub track, 1 the main)
 * and reaches a column through COLUMN or a single byte through FIELD. The noise bytes are channels 4 and 5 only, read as the
 * column less 4 plus the channel, as the assembly's Noise-4.
 */
#include "card.h"
#include "card_access.h"
#include "card_exit.h"
#include "syscard.h"

enum {
    TRACK_SUB = 0, TRACK_MAIN = 1, TEMPO_LIMIT = 0x1E, CHANNELS = 6, STATE_STOP_ASKED = 2, WAVE_BUILT_IN_COUNT = 0x2D,
    WAVE_BYTES = 0x20, ENV_LEVEL_MAX = 0x7C
};

/* A column of a track's channel arrays, and a single byte of a track: set 0 the sub track, 1 the main track. */
#define COLUMN(set, member) ((set) == TRACK_SUB ? COL(CPSGSUB->member) : COL(CPSGMAIN->member))
#define FIELD(set, member) ((set) == TRACK_SUB ? ADDR_OF8(CPSGSUB->member) : ADDR_OF8(CPSGMAIN->member))
/* Channels 4 and 5's noise byte: the noise column less 4, plus the channel. */
#define NOISE_COL(set) ((uint16_t)(COLUMN(set, noise) - 4))

static CardExit fade_tick_body(uint8_t set)
{
    uint8_t step = rd8(FIELD(set, fade_step));
    uint8_t phase;
    uint8_t ticks;
    uint8_t state = 0;
    uint8_t a;
    Sum sum;
    CardExit e = { 0 };

    if (step == 0)
        return exit_a(0);
    phase = rd8(FIELD(set, fade_phase));
    sum = add8(step, phase, false);
    a = sum.value;
    if ((a & 0x80) != 0) {
        ticks = rd8(FIELD(set, fade_ticks));
        wr8(FIELD(set, fade_ticks), (uint8_t)(ticks + 1));
        a = (uint8_t)(a & 0x7F);
    }
    wr8(FIELD(set, fade_phase), a);
    ticks = rd8(FIELD(set, fade_ticks));
    if (ticks < TEMPO_LIMIT)
        return with_v(exit_cmp(ticks, TEMPO_LIMIT), sum.overflow);
    for (int x = CHANNELS - 1; x >= 0; x--) {
        state = RD8_IDX(COLUMN(set, state), x);
        if (state != 0) {
            WR8_IDX(COLUMN(set, state), x, STATE_STOP_ASKED);
            state = STATE_STOP_ASKED;
        }
    }
    e.a = state;
    e.x = 0xFF;
    e.nz = 0xFF;
    e.c = true;
    e.v = sum.overflow;
    e.set_a = e.set_x = e.set_nz = e.set_c = e.set_v = true;
    return e;
}


/* The main track's copy of a routine lies $9FD below the sub track's, and its frames' return addresses with it. */
static inline uint16_t ret_for(uint8_t set, uint16_t address)
{
    return set == 0 ? address : (uint16_t)(address - 0x9FD);
}

static CardExit call_scale(uint8_t set, uint8_t x)
{
    return set == 0 ? psg_sub_scale_amount(x) : psg_main_scale_amount(x);
}

static CardExit call_add_pitch(uint8_t set, uint8_t x)
{
    return set == 0 ? psg_sub_add_pitch(x) : psg_main_add_pitch(x);
}

/*
 * @card 02:D623 psg_sub_fade_tick
 * WHAT IT DOES: Steps the sub track's fade (psg_fdout, or the sub track's command $FE): while it is on, adds the step to a phase and counts its overflows, and when
 * the count reaches $1E asks every playing channel to stop.
 * HOW: CardPsgSubFadeStep (0: off) added to CardPsgSubFadePhase in seven bits; a carry into bit 7 is one tick of CardPsgSubFadeTicks; at $1E ticks
 * every channel whose CardPsgSubState is not zero is set to 2.
 * WAITS: no.
 * Entry: nothing. Exit: off, A 0 and Z; below $1E, A the ticks and C 0; else X $FF, N, C 1, A the last state.
 */
CardExit psg_sub_fade_tick(void)
{
    return fade_tick_body(0);
}

void abi_psg_sub_fade_tick(void)
{
    card_exit_apply(psg_sub_fade_tick());
}

/*
 * @card 02:CC26 psg_main_fade_tick
 * WHAT IT DOES: Steps the main track's fade (psg_fdout): while it is on, adds the step to a phase and counts its overflows, and when
 * the count reaches $1E asks every playing channel to stop.
 * HOW: CardPsgMainFadeStep (0: off) added to CardPsgMainFadePhase in seven bits; a carry into bit 7 is one tick of CardPsgMainFadeTicks; at $1E ticks
 * every channel whose CardPsgMainState is not zero is set to 2.
 * WAITS: no.
 * Entry: nothing. Exit: off, A 0 and Z; below $1E, A the ticks and C 0; else X $FF, N, C 1, A the last state.
 */
CardExit psg_main_fade_tick(void)
{
    return fade_tick_body(1);
}

void abi_psg_main_fade_tick(void)
{
    card_exit_apply(psg_main_fade_tick());
}

static CardExit wave_offset_body(uint8_t number)
{
    CardExit e = { 0 };
    uint8_t a = number;
    uint8_t low = 0;
    uint8_t carry;
    uint8_t value;

    WR8(CZP->psg_ptr.lo, 0);
    for (int i = 0; i < 3; i++) {
        carry = (uint8_t)(a & 1);
        a = (uint8_t)(a >> 1);
        value = RD8(CZP->psg_ptr.lo);
        low = (uint8_t)((carry << 7) | (value >> 1));
        WR8(CZP->psg_ptr.lo, low);
        e.c = (value & 1) != 0;
    }
    WR8(CZP->psg_ptr.hi, a);
    e.a = a;
    e.n = (low & 0x80) != 0;
    e.z = low == 0;
    e.set_a = e.set_n = e.set_z = e.set_c = true;
    return e;
}


/*
 * @card 02:D706 psg_sub_wave_offset
 * WHAT IT DOES: Makes a waveform's number into its offset in a table of waveforms: the number times 32, in CardPsgPtr.
 * HOW: Three shifts of A into CardPsgPtr, the high byte stored last. The same bytes as psg_main_wave_offset.
 * WAITS: no.
 * Entry: A the number. Exit: CardPsgPtr the offset; A the high byte, C the last bit shifted out, N and Z from the last ROR. X, Y kept.
 */
CardExit psg_sub_wave_offset(uint8_t number)
{
    return wave_offset_body(number);
}

void abi_psg_sub_wave_offset(void)
{
    card_exit_apply(psg_sub_wave_offset(cpu.a));
}

/*
 * @card 02:CD04 psg_main_wave_offset
 * WHAT IT DOES: Makes a waveform's number into its offset in a table of waveforms: the number times 32, in CardPsgPtr.
 * HOW: Three shifts of A into CardPsgPtr, the high byte stored last. The same bytes as psg_sub_wave_offset.
 * WAITS: no.
 * Entry: A the number. Exit: CardPsgPtr the offset; A the high byte, C the last bit shifted out, N and Z from the last ROR. X, Y kept.
 */
CardExit psg_main_wave_offset(uint8_t number)
{
    return wave_offset_body(number);
}

void abi_psg_main_wave_offset(void)
{
    card_exit_apply(psg_main_wave_offset(cpu.a));
}

/* The table's address plus the offset psg_sub_wave_offset left in CardPsgPtr, as the two adds make it: the second add's sum. */
static Sum wave_address(uint8_t low_base, uint8_t high_base, bool user)
{
    Sum low;
    Sum high;
    uint8_t value;

    if (user)
        low_base = RD8(CRAM->psg_wave_table.lo);
    value = RD8(CZP->psg_ptr.lo);
    low = add8(low_base, value, false);
    WR8(CZP->psg_ptr.lo, low.value);
    if (user)
        high_base = RD8(CRAM->psg_wave_table.hi);
    value = RD8(CZP->psg_ptr.hi);
    high = add8(high_base, value, low.carry);
    WR8(CZP->psg_ptr.hi, high.value);
    return high;
}

/* One channel of psg_sub_write_channels: what its path leaves in A, C, V and Y (those it touches). */
static CardExit write_channel(uint8_t set, uint8_t channel)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t state;
    uint8_t a;
    bool noise = false;
    Sum sum;

    state = RD8_IDX(COLUMN(set, state), channel);
    e = exit_cmp(state, 1);
    if (((uint8_t)(state - 1) & 0x80) != 0)
        return e;
    WR8(CPSGP->select, channel);
    if (state != 1) {
        WR8(CPSGP->control, 0);
        WR8_IDX(COLUMN(set, state), channel, 0);
        if (set != 0)
            return e;
        value = RD8(CRAM->psg_mode);
        e = exit_cmp(value, 1);
        if (value == 1)
            return e;
        value = RD8_IDX(COL(CPSGMAIN->state), channel);
        e.a = value;
        if (value == 0)
            return e;
        value = RD8_IDX(COL(CPSGMAIN->wave), channel);
        e.a = (uint8_t)(value & 0x7F);
        WR8_IDX(COL(CPSGMAIN->wave), channel, e.a);
        return e;
    }
    if (set != 0 && RD8(CRAM->psg_mode) != 0) {
        value = RD8_IDX(COL(CPSGSUB->state), channel);
        e = exit_cmp(value, 1);
        if (value == 1)
            return e;
    }
    value = RD8_IDX(COLUMN(set, wave), channel);
    a = value;
    if ((value & 0x80) == 0) {
        uint8_t number;
        CardExit step;

        a = (uint8_t)(value | 0x80);
        WR8_IDX(COLUMN(set, wave), channel, a);
        number = (uint8_t)(a & 0x7F);
        if (number < WAVE_BUILT_IN_COUNT) {
            jsr_push(set ? 0xCC8C : 0xD68E);
            step = set ? psg_main_wave_offset(number) : psg_sub_wave_offset(number);
            jsr_pop();
            (void)step;
            sum = wave_address((uint8_t)COL(CPSGWAVES->waves), (uint8_t)(COL(CPSGWAVES->waves) >> 8), false);
        } else {
            jsr_push(set ? 0xCCA1 : 0xD6A3);
            step = set ? psg_main_wave_offset((uint8_t)(number - WAVE_BUILT_IN_COUNT)) : psg_sub_wave_offset((uint8_t)(number - WAVE_BUILT_IN_COUNT));
            jsr_pop();
            (void)step;
            sum = wave_address(0, 0, true);
        }
        e = with_v(with_c(exit_a(sum.value), sum.carry), sum.overflow);
        WR8(CPSGP->control, 0x40);
        WR8(CPSGP->control, 0);
        for (uint8_t y = 0; y < WAVE_BYTES; y++) {
            a = RD8_PTR_Y(CZP->psg_ptr.lo, y);
            WR8(CPSGP->wave, a);
        }
        e = with_y(with_c(e, true), WAVE_BYTES);
        e.a = a;
    }
    if (channel >= 4) {
        value = RD8_IDX(NOISE_COL(set), channel);
        a = value;
        if ((value & 0x80) == 0) {
            a = (uint8_t)(value | 0x80);
            WR8(CPSGP->noise, a);
            noise = true;
        }
    }
    if (!noise) {
        WR8(CPSGP->noise, 0);
        a = RD8_IDX(COLUMN(set, freq_lo), channel);
        WR8(CPSGP->freq_lo, a);
        a = RD8_IDX(COLUMN(set, freq_hi), channel);
        WR8(CPSGP->freq_hi, a);
    }
    a = RD8_IDX(COLUMN(set, balance), channel);
    WR8(CPSGP->balance, a);
    value = RD8_IDX(COLUMN(set, volume_out), channel);
    a = rd8(FIELD(set, fade_ticks));
    sum = sub8(value, a, true);
    if (sum.value == 0 || (sum.value & 0x80) != 0) {
        WR8(CPSGP->control, 0);
        a = sum.value;
    } else {
        a = (uint8_t)(sum.value | 0x80);
        WR8(CPSGP->control, a);
    }
    e.a = a;
    e.set_a = true;
    return with_v(with_c(e, sum.carry), sum.overflow);
}

static CardExit write_channels_body(uint8_t set)
{
    CardExit e = { 0 };

    for (int x = CHANNELS - 1; x >= 0; x--)
        e = card_exit_over(e, write_channel(set, (uint8_t)x));
    e.x = 0xFF;
    e.nz = 0xFF;
    e.set_x = e.set_nz = true;
    e.set_n = e.set_z = false;
    return e;
}

/*
 * @card 02:D64D psg_sub_write_channels
 * WHAT IT DOES: Writes the sub track's six channels to the PSG, from channel 5 down to 0: a channel asked to stop is keyed off and
 * freed; a playing one gets its waveform if it is not yet there, its noise or frequency, its balance and its volume.
 * HOW: CardPsgSubState below 1 skipped; 2 and up: keyed off and freed, and unless CardPsgMode is 1, a main track channel that was playing there has bit 7 of CardPsgMainWave cleared, so its waveform is written again; 1: the waveform when bit 7 of
 * CardPsgSubWave is clear (32 bytes from PsgWaves, or from CardPsgWaveTable for $2D and up), then the noise (channels 4 and 5, bit 7
 * of the noise byte clear) or CardPsgSubFreqLo and Hi, CardPsgSubBalance, and CardPsgSubVolumeOut less CardPsgSubFadeTicks, keyed on, or off if none is left.
 * WAITS: no.
 * Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
 */
CardExit psg_sub_write_channels(void)
{
    return write_channels_body(0);
}

void abi_psg_sub_write_channels(void)
{
    card_exit_apply(psg_sub_write_channels());
}

/*
 * @card 02:CC50 psg_main_write_channels
 * WHAT IT DOES: Writes the main track's six channels to the PSG, from channel 5 down to 0: a channel asked to stop is keyed off and
 * freed; a playing one gets its waveform if it is not yet there, its noise or frequency, its balance and its volume.
 * HOW: CardPsgMainState below 1 skipped; 2 and up: keyed off and freed; 1: skipped when CardPsgMode is not 0 and the sub track's channel is playing (CardPsgSubState 1); else the waveform when bit 7 of
 * CardPsgMainWave is clear (32 bytes from PsgWaves, or from CardPsgWaveTable for $2D and up), then the noise (channels 4 and 5, bit 7
 * of the noise byte clear) or CardPsgMainFreqLo and Hi, CardPsgMainBalance, and CardPsgMainVolumeOut less CardPsgMainFadeTicks, keyed on, or off if none is left.
 * WAITS: no.
 * Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
 */
CardExit psg_main_write_channels(void)
{
    return write_channels_body(1);
}

void abi_psg_main_write_channels(void)
{
    card_exit_apply(psg_main_write_channels());
}

/* The sum's top bit, which two ROLs and an AND of 1 bring round: the fraction's carry into the whole part. */
static uint8_t fraction_carry(uint8_t sum)
{
    return (uint8_t)(sum >> 7);
}

/* The volume slide of psg_sub_slide_channel: what it leaves in A, C and V. */
static CardExit slide_volume(uint8_t set, uint8_t x)
{
    uint8_t step = RD8_IDX(COLUMN(set, volume_slide), x);
    uint8_t high;
    uint8_t fraction;
    uint8_t carry;
    uint8_t keep;
    Sum sum;
    bool c;

    if (step == 0)
        return exit_a(0);
    if ((step & 0x80) == 0) {
        fraction = RD8_IDX(COLUMN(set, volume_fraction), x);
        sum = add8(step, fraction, false);
        WR8(CZP->psg_work.lo, sum.value);
        carry = fraction_carry(sum.value);
        high = RD8_IDX(COLUMN(set, volume), x);
        sum = add8(carry, high, false);
        c = sum.carry;
        keep = sum.value;
        if (sum.value != 0 && (sum.value & 0x80) == 0) {
            keep = 0;
            WR8_IDX(COLUMN(set, volume_slide), x, 0);
        }
    } else {
        fraction = RD8_IDX(COLUMN(set, volume_fraction), x);
        sum = add8((uint8_t)((step ^ 0xFF) + 1), fraction, false);
        WR8(CZP->psg_work.lo, sum.value);
        carry = fraction_carry(sum.value);
        WR8(CZP->psg_work.hi, carry);
        high = RD8_IDX(COLUMN(set, volume), x);
        sum = sub8(high, RD8(CZP->psg_work.hi), true);
        c = sum.carry;
        keep = sum.value;
        if (sum.value != 0) {
            c = sum.value >= 0xE1;
            if (sum.value < 0xE1) {
                keep = 0xE1;
                WR8_IDX(COLUMN(set, volume_slide), x, 0);
            }
        }
    }
    WR8_IDX(COLUMN(set, volume), x, keep);
    keep = RD8(CZP->psg_work.lo);
    WR8_IDX(COLUMN(set, volume_fraction), x, (uint8_t)(keep & 0x7F));
    return with_v(with_c(exit_a((uint8_t)(keep & 0x7F)), c), sum.overflow);
}

/* The right volume slide (the balance's low nibble): what it leaves in A, C and V (nothing but A if there is none). */
static CardExit slide_right(uint8_t set, uint8_t x)
{
    uint8_t step = RD8_IDX(COLUMN(set, right_slide), x);
    uint8_t value;
    uint8_t carry;
    uint8_t level;
    Sum sum;
    bool c;

    if (step == 0)
        return exit_a(0);
    if ((step & 0x80) == 0) {
        value = RD8_IDX(COLUMN(set, right_fraction), x);
        sum = add8(step, value, false);
        WR8(CZP->psg_work.lo, sum.value);
        carry = fraction_carry(sum.value);
        WR8(CZP->psg_work.hi, carry);
        value = RD8_IDX(COLUMN(set, balance), x);
        sum = add8((uint8_t)(value & 0x0F), RD8(CZP->psg_work.hi), false);
        c = sum.value >= 0x10;
        level = sum.value;
        if (sum.value >= 0x10) {
            level = 0x0F;
            WR8_IDX(COLUMN(set, right_slide), x, 0);
        }
    } else {
        value = RD8_IDX(COLUMN(set, right_fraction), x);
        sum = add8((uint8_t)((step ^ 0xFF) + 1), value, false);
        WR8(CZP->psg_work.lo, sum.value);
        carry = fraction_carry(sum.value);
        WR8(CZP->psg_work.hi, carry);
        value = RD8_IDX(COLUMN(set, balance), x);
        sum = sub8((uint8_t)(value & 0x0F), RD8(CZP->psg_work.hi), true);
        c = sum.carry;
        level = sum.value;
        if (sum.value == 0)
            WR8_IDX(COLUMN(set, right_slide), x, 0);
    }
    WR8(CZP->psg_work.hi, level);
    value = RD8_IDX(COLUMN(set, balance), x);
    level = (uint8_t)((value & 0xF0) | RD8(CZP->psg_work.hi));
    WR8_IDX(COLUMN(set, balance), x, level);
    value = RD8(CZP->psg_work.lo);
    WR8_IDX(COLUMN(set, right_fraction), x, (uint8_t)(value & 0x7F));
    return with_v(with_c(exit_a((uint8_t)(value & 0x7F)), c), sum.overflow);
}

/* The left volume slide (the balance's high nibble): what it leaves in A, C and V (A only if there is none). */
static CardExit slide_left(uint8_t set, uint8_t x)
{
    uint8_t step = RD8_IDX(COLUMN(set, left_slide), x);
    uint8_t value;
    uint8_t level;
    Sum sum;
    Sum fraction;

    if (step == 0)
        return exit_a(0);
    value = RD8_IDX(COLUMN(set, left_fraction), x);
    if ((step & 0x80) == 0) {
        fraction = add8(step, value, false);
        WR8(CZP->psg_work.lo, fraction.value);
        WR8(CZP->psg_work.hi, (uint8_t)((fraction.value & 0x80) >> 3));
        value = RD8_IDX(COLUMN(set, balance), x);
        sum = add8((uint8_t)(value & 0xF0), RD8(CZP->psg_work.hi), false);
        level = sum.value;
        if (sum.carry) {
            level = 0xF0;
            WR8_IDX(COLUMN(set, left_slide), x, 0);
        }
    } else {
        fraction = add8((uint8_t)((step ^ 0xFF) + 1), value, false);
        WR8(CZP->psg_work.lo, fraction.value);
        WR8(CZP->psg_work.hi, (uint8_t)((fraction.value & 0x80) >> 3));
        value = RD8_IDX(COLUMN(set, balance), x);
        sum = sub8((uint8_t)(value & 0xF0), RD8(CZP->psg_work.hi), true);
        level = sum.value;
        if (sum.value == 0)
            WR8_IDX(COLUMN(set, left_slide), x, 0);
    }
    WR8(CZP->psg_work.hi, level);
    value = RD8_IDX(COLUMN(set, balance), x);
    level = (uint8_t)((value & 0x0F) | RD8(CZP->psg_work.hi));
    WR8_IDX(COLUMN(set, balance), x, level);
    value = RD8(CZP->psg_work.lo);
    WR8_IDX(COLUMN(set, left_fraction), x, (uint8_t)(value & 0x7F));
    return with_v(with_c(exit_a((uint8_t)(value & 0x7F)), sum.carry), sum.overflow);
}

static CardExit psg_slide_channel_body(uint8_t set)
{
    uint8_t x = RD8(CRAM->psg_channel);
    CardExit e = exit_x(x);

    e = card_exit_over(e, slide_volume(set, x));
    e = card_exit_over(e, slide_right(set, x));
    return card_exit_over(e, slide_left(set, x));
}

/*
 * @card 02:D257 psg_sub_slide_channel
 * WHAT IT DOES: Moves the current channel's volume, right volume and left volume one step along their slides (commands $F5, $F6, $F7).
 * HOW: Each slide is a signed step (CardPsgSubVolumeSlide, RightSlide, LeftSlide) added to a seven-bit fraction (VolumeFraction,
 * RightFraction, LeftFraction); the carry into bit 7 moves the whole part (CardPsgSubVolume, 0 down to $E1; the low and the high nibble
 * of CardPsgSubBalance) by one, clipped at its limit, where the slide ends by clearing its step.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A and the flags as the last slide left them.
 */
CardExit psg_sub_slide_channel(void)
{
    return psg_slide_channel_body(0);
}

/*
 * @card 02:C85A psg_main_slide_channel
 * WHAT IT DOES: Moves the current channel's volume, right volume and left volume one step along their slides (commands $F5, $F6, $F7).
 * HOW: Each slide is a signed step (CardPsgMainVolumeSlide, RightSlide, LeftSlide) added to a seven-bit fraction (VolumeFraction,
 * RightFraction, LeftFraction); the carry into bit 7 moves the whole part (CardPsgMainVolume, 0 down to $E1; the low and the high nibble
 * of CardPsgMainBalance) by one, clipped at its limit, where the slide ends by clearing its step.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A and the flags as the last slide left them.
 */
CardExit psg_main_slide_channel(void)
{
    return psg_slide_channel_body(1);
}


void abi_psg_sub_slide_channel(void)
{
    card_exit_apply(psg_sub_slide_channel());
}

void abi_psg_main_slide_channel(void)
{
    card_exit_apply(psg_main_slide_channel());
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

/* CardPsgPtr kept in the channel's DrumLo and DrumHi: A the high byte, with N and Z from it, is what the stream leaves. */
static uint8_t keep_sequence_pointer(uint8_t set, uint8_t y)
{
    uint8_t value = RD8(CZP->psg_ptr.lo);

    WR8_IDX(COLUMN(set, drum_lo), y, value);
    value = RD8(CZP->psg_ptr.hi);
    WR8_IDX(COLUMN(set, drum_hi), y, value);
    return value;
}

static CardExit percussion_body(uint8_t set)
{
    CardExit e;
    CardExit seen = { 0 };
    uint8_t y = RD8(CRAM->psg_channel);
    uint8_t value;
    uint8_t note;
    uint8_t kind;
    Sum sum;

    kind = (uint8_t)(RD8_IDX(COLUMN(set, kind), y) & 0xF0);
    if (kind != 0x10)
        return with_y(exit_cmp(kind, 0x10), y);
    value = RD8_IDX(COLUMN(set, note_state), y);
    if (value == 0)
        return with_y(with_c(exit_a(0), true), y);
    value = RD8_IDX(COLUMN(set, drum_lo), y);
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(set, drum_hi), y);
    WR8(CZP->psg_ptr.hi, value);
    for (;;) {
        note = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
        step_pair(ADDR_OF8(CZP->psg_ptr.lo));
        if (note < 0xB0) {
            if (y >= 4)
                WR8_IDX(NOISE_COL(set), y, (uint8_t)(note & 0x1F));
            value = keep_sequence_pointer(set, y);
            e = with_y(with_x(with_c(exit_a(value), y >= 4), note), y);
            return card_exit_over(seen, e);
        }
        kind = (uint8_t)(note & 0xF0);
        if (kind == 0xB0) {
            sum = sub8(note, 0xB0, true);
            WR8_IDX(COLUMN(set, freq_hi), y, sum.value);
            value = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
            step_pair(ADDR_OF8(CZP->psg_ptr.lo));
            WR8_IDX(COLUMN(set, freq_lo), y, value);
            if (y >= 4)
                WR8_IDX(NOISE_COL(set), y, 0x80);
            value = keep_sequence_pointer(set, y);
            e = with_v(with_y(with_x(with_c(exit_a(value), y >= 4), note), y), sum.overflow);
            return e;
        }
        if (kind == 0xC0) {
            value = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
            if (value < 0x10) {
                uint8_t index = (uint8_t)(value << 1);

                WR8_IDX(COLUMN(set, envelope_lo), y, RD8_IDX(COL(CPSGENV->list), index));
                WR8_IDX(COLUMN(set, envelope_hi), y, RD8_IDX((uint16_t)(COL(CPSGENV->list) + 1), index));
            } else {
                Sum high;
                uint8_t doubled = (uint8_t)((uint8_t)(value - 0x10) << 1);

                sum = add8(doubled, RD8(CRAM->psg_envelope_table.lo), false);
                WR8(CZP->psg_work.lo, sum.value);
                high = add8(0, RD8(CRAM->psg_envelope_table.hi), sum.carry);
                WR8(CZP->psg_work.hi, high.value);
                seen = with_v(seen, high.overflow);
                value = RD8_PTR_Y(CZP->psg_work.lo, 0);
                WR8_IDX(COLUMN(set, envelope_lo), y, value);
                step_pair(ADDR_OF8(CZP->psg_work.lo));
                value = RD8_PTR_Y(CZP->psg_work.lo, 0);
                WR8_IDX(COLUMN(set, envelope_hi), y, value);
            }
            step_pair(ADDR_OF8(CZP->psg_ptr.lo));
            continue;
        }
        if (kind == 0xD0) {
            value = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
            WR8_IDX(COLUMN(set, balance), y, value);
            step_pair(ADDR_OF8(CZP->psg_ptr.lo));
            continue;
        }
        if (kind == 0xE0) {
            value = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
            WR8_IDX(COLUMN(set, wave), y, value);
            step_pair(ADDR_OF8(CZP->psg_ptr.lo));
            continue;
        }
        WR8_IDX(COLUMN(set, note_state), y, 0);
        value = RD8(CZP->psg_ptr.lo);
        sum = sub8(value, 1, true);
        WR8_IDX(COLUMN(set, drum_lo), y, sum.value);
        value = RD8(CZP->psg_ptr.hi);
        sum = sub8(value, 0, sum.carry);
        WR8_IDX(COLUMN(set, drum_hi), y, sum.value);
        e = with_v(with_c(with_y(with_x(exit_a(sum.value), note), y), sum.carry), sum.overflow);
        return e;
    }
}

/*
 * @card 02:D350 psg_sub_percussion
 * WHAT IT DOES: Plays the current channel's percussion stream when it is a percussion channel with a note: its noise or pitch,
 * taking any envelope, balance or waveform bytes on the way, until a sound or the stream's end.
 * HOW: Only when CardPsgSubKind's high nibble is 1 and CardPsgSubNoteState is not zero. Each byte at CardPsgSubDrumLo and Hi: below $B0 the noise
 * (channels 4 and 5); $Bx the pitch's high nibble and the next byte its low; $C0 an envelope number (below $10 built in, PsgEnvelopeList;
 * else from CardPsgEnvelopeTable), $D0 the balance, $E0 the waveform, each followed by its byte; anything else ends the stream
 * (NoteState 0, the pointer left on the byte). A sound keeps the pointer and returns.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: Y the channel; A, X and the flags as the last step left them.
 */
CardExit psg_sub_percussion(void)
{
    return percussion_body(0);
}

/*
 * @card 02:C953 psg_main_percussion
 * WHAT IT DOES: Plays the current channel's percussion stream when it is a percussion channel with a note: its noise or pitch,
 * taking any envelope, balance or waveform bytes on the way, until a sound or the stream's end.
 * HOW: Only when CardPsgMainKind's high nibble is 1 and CardPsgMainNoteState is not zero. Each byte at CardPsgMainDrumLo and Hi: below $B0 the noise
 * (channels 4 and 5); $Bx the pitch's high nibble and the next byte its low; $C0 an envelope number (below $10 built in, PsgEnvelopeList;
 * else from CardPsgEnvelopeTable), $D0 the balance, $E0 the waveform, each followed by its byte; anything else ends the stream
 * (NoteState 0, the pointer left on the byte). A sound keeps the pointer and returns.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: Y the channel; A, X and the flags as the last step left them.
 */
CardExit psg_main_percussion(void)
{
    return percussion_body(1);
}


void abi_psg_sub_percussion(void)
{
    card_exit_apply(psg_sub_percussion());
}

void abi_psg_main_percussion(void)
{
    card_exit_apply(psg_main_percussion());
}

static CardExit psg_add_pitch_body(uint8_t set, uint8_t x)
{
    Sum low;
    Sum high;
    uint8_t value;

    value = RD8_IDX(COLUMN(set, freq_lo), x);
    low = add8(value, RD8(CZP->psg_work.lo), false);
    WR8_IDX(COLUMN(set, freq_lo), x, low.value);
    value = RD8_IDX(COLUMN(set, freq_hi), x);
    high = add8(value, RD8(CZP->psg_work.hi), low.carry);
    WR8_IDX(COLUMN(set, freq_hi), x, high.value);
    return with_v(with_c(exit_a(high.value), high.carry), high.overflow);
}

/*
 * @card 02:D611 psg_sub_add_pitch
 * WHAT IT DOES: Adds the amount in CardPsgWork and CardPsgWorkHi to the channel's frequency.
 * HOW: A 16-bit add to CardPsgSubFreqLo and CardPsgSubFreqHi.
 * WAITS: no.
 * Entry: X the channel, CardPsgWork the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
 */
CardExit psg_sub_add_pitch(uint8_t x)
{
    return psg_add_pitch_body(0, x);
}

/*
 * @card 02:CC14 psg_main_add_pitch
 * WHAT IT DOES: Adds the amount in CardPsgWork and CardPsgWorkHi to the channel's frequency.
 * HOW: A 16-bit add to CardPsgMainFreqLo and CardPsgMainFreqHi.
 * WAITS: no.
 * Entry: X the channel, CardPsgWork the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
 */
CardExit psg_main_add_pitch(uint8_t x)
{
    return psg_add_pitch_body(1, x);
}


void abi_psg_sub_add_pitch(void)
{
    card_exit_apply(psg_sub_add_pitch(cpu.x));
}

void abi_psg_main_add_pitch(void)
{
    card_exit_apply(psg_main_add_pitch(cpu.x));
}

static CardExit psg_scale_amount_body(uint8_t set, uint8_t x)
{
    uint8_t value;
    uint8_t y;
    uint8_t low;
    uint8_t high;
    bool carry = false;
    Sum sum;
    CardExit e;

    WR8(CZP->psg_work.hi, 0);
    value = RD8(CZP->psg_work.lo);
    if ((value & 0x80) != 0)
        WR8(CZP->psg_work.hi, (uint8_t)(RD8(CZP->psg_work.hi) - 1));
    value = RD8_IDX(COLUMN(set, effect_octave), x);
    if (value == 0)
        return exit_a(0);
    sum = sub8(value, RD8_IDX(COLUMN(set, octave), x), true);
    y = sum.value;
    carry = sum.carry;
    e = with_v(exit_a(sum.value), sum.overflow);
    if ((y & 0x80) == 0) {
        while (y != 0) {
            low = RD8(CZP->psg_work.lo);
            WR8(CZP->psg_work.lo, (uint8_t)(low << 1));
            high = RD8(CZP->psg_work.hi);
            WR8(CZP->psg_work.hi, (uint8_t)((high << 1) | (low >> 7)));
            carry = (high & 0x80) != 0;
            y--;
        }
        e.nz = 0;
        e.set_nz = true;
        return with_y(with_c(e, carry), 0);
    }
    while (y != 0) {
        high = RD8(CZP->psg_work.hi);
        WR8(CZP->psg_work.hi, (uint8_t)(high >> 1));
        low = RD8(CZP->psg_work.lo);
        WR8(CZP->psg_work.lo, (uint8_t)((high << 7) | (low >> 1)));
        carry = (low & 1) != 0;
        y++;
    }
    value = RD8(CZP->psg_work.hi);
    if (value != 0) {
        WR8(CZP->psg_work.hi, 0xFF);
        value = 0xFF;
    }
    e = with_y(with_c(e, carry), 0);
    e.a = e.nz = value;
    return e;
}

/*
 * @card 02:D5E2 psg_sub_scale_amount
 * WHAT IT DOES: Makes the byte in CardPsgWork a signed 16-bit amount in CardPsgWork and CardPsgWorkHi, shifted by the channel's
 * effect octave less its octave.
 * HOW: CardPsgWorkHi the sign of CardPsgWork; with CardPsgSubEffectOctave not zero, less CardPsgSubOctave, a shift count: left for plus, right
 * for minus; a right shift that leaves anything in the high byte makes it $FF.
 * WAITS: no.
 * Entry: X the channel, CardPsgWork the byte. Exit: CardPsgWork and CardPsgWorkHi the amount; A, Y and the flags as the last step left
 * them. X kept.
 */
CardExit psg_sub_scale_amount(uint8_t x)
{
    return psg_scale_amount_body(0, x);
}

/*
 * @card 02:CBE5 psg_main_scale_amount
 * WHAT IT DOES: Makes the byte in CardPsgWork a signed 16-bit amount in CardPsgWork and CardPsgWorkHi, shifted by the channel's
 * effect octave less its octave.
 * HOW: CardPsgWorkHi the sign of CardPsgWork; with CardPsgMainEffectOctave not zero, less CardPsgMainOctave, a shift count: left for plus, right
 * for minus; a right shift that leaves anything in the high byte makes it $FF.
 * WAITS: no.
 * Entry: X the channel, CardPsgWork the byte. Exit: CardPsgWork and CardPsgWorkHi the amount; A, Y and the flags as the last step left
 * them. X kept.
 */
CardExit psg_main_scale_amount(uint8_t x)
{
    return psg_scale_amount_body(1, x);
}


void abi_psg_sub_scale_amount(void)
{
    card_exit_apply(psg_sub_scale_amount(cpu.x));
}

void abi_psg_main_scale_amount(void)
{
    card_exit_apply(psg_main_scale_amount(cpu.x));
}

/* JSR psg_sub_scale_amount and then psg_sub_add_pitch: the channel in X; what the two leave, the second over the first. */
static CardExit scale_and_add(uint8_t set, uint8_t x, uint16_t first_ret, uint16_t second_ret)
{
    CardExit first;
    CardExit second;

    jsr_push(ret_for(set, first_ret));
    first = call_scale(set, x);
    jsr_pop();
    jsr_push(ret_for(set, second_ret));
    second = call_add_pitch(set, x);
    jsr_pop();
    return card_exit_over(first, second);
}

/* A memory byte counted down or up by one: the new value. */
static uint8_t step_byte(uint16_t at, int by)
{
    uint8_t value = rd8(at);

    value = (uint8_t)(value + by);
    wr8(at, value);
    return value;
}

/* The vibrato of psg_sub_pitch_effects, the step in Y: what it leaves in C, V and Y (the A and flags the detune after it loads over). */
static CardExit pitch_sweep(uint8_t set, uint8_t x, uint8_t y)
{
    CardExit scale;
    CardExit add;
    uint8_t value;
    Sum low;
    Sum high;

    value = RD8_IDX(COLUMN(set, sweep_time), x);
    if (value != 0 && step_byte((uint16_t)(COLUMN(set, sweep_count) + x), -1) == 0) {
        (void)step_byte((uint16_t)(COLUMN(set, sweep_count) + x), 1);
        value = RD8_IDX(COLUMN(set, sweep_lo), x);
        WR8(CZP->psg_work.lo, value);
        value = RD8_IDX(COLUMN(set, sweep_hi), x);
        WR8(CZP->psg_work.hi, value);
        jsr_push(ret_for(set, 0xD547));
        add = call_add_pitch(set, x);
        jsr_pop();
        return add;
    }
    WR8(CZP->psg_work.lo, y);
    jsr_push(ret_for(set, 0xD54E));
    scale = call_scale(set, x);
    jsr_pop();
    value = RD8_IDX(COLUMN(set, sweep_lo), x);
    low = add8(value, RD8(CZP->psg_work.lo), false);
    WR8_IDX(COLUMN(set, sweep_lo), x, low.value);
    WR8(CZP->psg_work.lo, low.value);
    value = RD8_IDX(COLUMN(set, sweep_hi), x);
    high = add8(value, RD8(CZP->psg_work.hi), low.carry);
    WR8_IDX(COLUMN(set, sweep_hi), x, high.value);
    WR8(CZP->psg_work.hi, high.value);
    jsr_push(ret_for(set, 0xD566));
    add = call_add_pitch(set, x);
    jsr_pop();
    return card_exit_over(scale, add);
}

/* The pitch slide through a list of psg_sub_pitch_effects: what it leaves in C, V and Y (the A and flags the portamento after it loads over). */
static CardExit pitch_envelope(uint8_t set, uint8_t x)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t y;
    uint8_t item;

    value = RD8_IDX(COLUMN(set, pe_delay), x);
    if (value == 0)
        return e;
    if (step_byte((uint16_t)(COLUMN(set, pe_count) + x), -1) != 0)
        return e;
    (void)step_byte((uint16_t)(COLUMN(set, pe_count) + x), 1);
    value = RD8_IDX(COLUMN(set, pe_lo), x);
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(set, pe_hi), x);
    WR8(CZP->psg_ptr.hi, value);
    y = RD8_IDX(COLUMN(set, pe_at), x);
    e = with_y(e, y);
    item = RD8_PTR_Y(CZP->psg_ptr.lo, y);
    if (item == 0x80) {
        if (y == 0)
            return with_c(e, true);
        y--;
        item = RD8_PTR_Y(CZP->psg_ptr.lo, y);
    }
    WR8(CZP->psg_work.lo, item);
    push8(y);
    e = card_exit_over(e, scale_and_add(set, x, 0xD5A0, 0xD5A3));
    y = pull8();
    y++;
    if (y == 0)
        y--;
    WR8_IDX(COLUMN(set, pe_at), x, y);
    return with_y(e, y);
}

/* The portamento through a list of psg_sub_pitch_effects: what it leaves in A, N, Z, C, V and Y. */
static CardExit pitch_fm(uint8_t set, uint8_t x)
{
    CardExit e;
    uint8_t count;
    uint8_t value;
    uint8_t y;
    uint8_t item;

    value = RD8_IDX(COLUMN(set, fm_delay), x);
    if (value == 0)
        return exit_a(0);
    count = step_byte((uint16_t)(COLUMN(set, fm_count) + x), -1);
    if (count != 0) {
        e = exit_a(value);
        e.nz = count;               /* N and Z from the DEC */
        return e;
    }
    (void)step_byte((uint16_t)(COLUMN(set, fm_count) + x), 1);
    value = RD8_IDX(COLUMN(set, fm_lo), x);
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(set, fm_hi), x);
    WR8(CZP->psg_ptr.hi, value);
    y = RD8_IDX(COLUMN(set, fm_at), x);
    for (;;) {
        item = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        if (item != 0x80)
            break;
        if (y == 0) {
            e = with_y(with_c(exit_a(0x80), true), 0);
            e.nz = 0;
            return e;
        }
        WR8_IDX(COLUMN(set, fm_at), x, 0);
        y = 0;
    }
    WR8(CZP->psg_work.lo, item);
    e = scale_and_add(set, x, 0xD5DB, 0xD5DE);
    e.nz = step_byte((uint16_t)(COLUMN(set, fm_at) + x), 1);
    return with_y(e, e.set_y ? e.y : y);
}

static CardExit psg_pitch_effects_body(uint8_t set)
{
    uint8_t x = RD8(CRAM->psg_channel);
    uint8_t value;
    uint8_t kind;
    CardExit e = exit_x(x);

    kind = (uint8_t)(RD8_IDX(COLUMN(set, kind), x) & 0xF0);
    if (kind != 0)
        return card_exit_over(e, exit_a(kind));
    value = RD8_IDX(COLUMN(set, note_freq_lo), x);
    WR8_IDX(COLUMN(set, freq_lo), x, value);
    value = RD8_IDX(COLUMN(set, note_freq_hi), x);
    WR8_IDX(COLUMN(set, freq_hi), x, value);
    value = RD8_IDX(COLUMN(set, sweep_step), x);
    e = card_exit_over(e, with_y(exit_a(value), value));
    if (value != 0)
        e = card_exit_over(e, pitch_sweep(set, x, value));
    value = RD8_IDX(COLUMN(set, detune), x);
    e = card_exit_over(e, exit_a(value));
    if (value != 0) {
        WR8(CZP->psg_work.lo, value);
        e = card_exit_over(e, scale_and_add(set, x, 0xD570, 0xD573));
    }
    e = card_exit_over(e, pitch_envelope(set, x));
    return card_exit_over(e, pitch_fm(set, x));
}

/*
 * @card 02:D510 psg_sub_pitch_effects
 * WHAT IT DOES: Works a tone channel's pitch effects for the frame: the note's frequency put back, then its sweep, its detune, its
 * pitch envelope and its frequency modulation added.
 * HOW: Only when CardPsgSubKind's high nibble is 0. CardPsgSubFreqLo and Hi from NoteFreqLo and Hi; the sweep (SweepStep, command $ED):
 * the step scaled and added to SweepLo and Hi and those added, or, once SweepCount (from SweepTime, $EE) runs out, SweepLo and Hi
 * added as they are; the detune ($EC) scaled and added; the pitch envelope (PeDelay, $EB), once PeCount runs out each frame the next
 * byte of the list at PeLo and Hi from PeAt scaled and added, $80 holding the last; the modulation (FmDelay, $E8) the same with the
 * list at FmLo and Hi from FmAt, $80 sending it back to its start.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
 */
CardExit psg_sub_pitch_effects(void)
{
    return psg_pitch_effects_body(0);
}

/*
 * @card 02:CB13 psg_main_pitch_effects
 * WHAT IT DOES: Works a tone channel's pitch effects for the frame: the note's frequency put back, then its sweep, its detune, its
 * pitch envelope and its frequency modulation added.
 * HOW: Only when CardPsgMainKind's high nibble is 0. CardPsgMainFreqLo and Hi from NoteFreqLo and Hi; the sweep (SweepStep, command $ED):
 * the step scaled and added to SweepLo and Hi and those added, or, once SweepCount (from SweepTime, $EE) runs out, SweepLo and Hi
 * added as they are; the detune ($EC) scaled and added; the pitch envelope (PeDelay, $EB), once PeCount runs out each frame the next
 * byte of the list at PeLo and Hi from PeAt scaled and added, $80 holding the last; the modulation (FmDelay, $E8) the same with the
 * list at FmLo and Hi from FmAt, $80 sending it back to its start.
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
 */
CardExit psg_main_pitch_effects(void)
{
    return psg_pitch_effects_body(1);
}


void abi_psg_sub_pitch_effects(void)
{
    card_exit_apply(psg_sub_pitch_effects());
}

void abi_psg_main_pitch_effects(void)
{
    card_exit_apply(psg_main_pitch_effects());
}

/* The end the volume envelope's paths join at, $D4A3: the level made the channel's volume. What it leaves: A the volume, N and Z from the sum. */
static CardExit env_volume(uint8_t set, uint8_t x)
{
    CardExit e = { 0 };
    uint8_t level = RD8_IDX(COLUMN(set, level_hi), x);
    uint8_t shifted = (uint8_t)(level >> 2);
    Sum sum = add8(shifted, RD8_IDX(COLUMN(set, volume), x), false);
    uint8_t volume = (sum.value & 0x80) != 0 ? 0 : sum.value;

    WR8_IDX(COLUMN(set, volume_out), x, volume);
    e.a = volume;
    e.nz = volume;              /* from the ADC, or the CLA that replaced a negative sum */
    e.c = sum.carry;
    e.v = sum.overflow;
    e.set_a = e.set_nz = e.set_c = e.set_v = true;
    return e;
}

/* From $D4CE: a segment's length and its two rates read from the list at $E8 from Y, the position kept; gives Y after them. */
static uint8_t env_segment(uint8_t set, uint8_t x, uint8_t y, uint8_t length)
{
    uint8_t value;

    if (length == 0)
        length = 0xFF;
    WR8_IDX(COLUMN(set, segment_left), x, length);
    y++;
    value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
    WR8_IDX(COLUMN(set, rate_lo), x, value);
    y++;
    value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
    WR8_IDX(COLUMN(set, rate_hi), x, value);
    y++;
    WR8_IDX(COLUMN(set, envelope_at), x, y);
    return y;
}

/* From $D4B3: the next segment of the envelope's list; gives Y as it ends. */
static uint8_t env_next(uint8_t set, uint8_t x)
{
    uint8_t y = RD8_IDX(COLUMN(set, envelope_at), x);
    uint8_t value;
    uint8_t item;

    value = RD8_IDX(COLUMN(set, envelope_lo), x);
    WR8(CZP->psg_ptr.lo, value);
    value = RD8_IDX(COLUMN(set, envelope_hi), x);
    WR8(CZP->psg_ptr.hi, value);
    for (;;) {
        item = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        if (item < 0xFB)
            return env_segment(set, x, y, item);
        if (item == 0xFB) {
            y = (uint8_t)(y + 3);
            continue;
        }
        if (item != 0xFC) {
            WR8_IDX(COLUMN(set, segment_left), x, 0xFF);
            WR8_IDX(COLUMN(set, rate_lo), x, 0);
            WR8_IDX(COLUMN(set, rate_hi), x, 0);
            return y;
        }
        y++;
        value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        WR8_IDX(COLUMN(set, level_lo), x, value);
        y++;
        value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        WR8_IDX(COLUMN(set, level_hi), x, value);
        y++;
        item = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        if (item < 0xFB)
            return env_segment(set, x, y, item);
        WR8_IDX(COLUMN(set, segment_left), x, 0);
        WR8_IDX(COLUMN(set, envelope_at), x, y);
        return y;
    }
}

/* ADC of the level by a rate, clipped at 0 or at $7C: $D444 for the held part and $D470 for the release. Gives the Y the clip loads, or -1. */
static int env_move_level(uint8_t set, uint8_t x, uint16_t rate_low, uint16_t rate_high)
{
    Sum low;
    Sum high;
    uint8_t level;
    uint8_t rate;
    int y = -1;

    level = RD8_IDX(COLUMN(set, level_lo), x);
    low = add8(level, rd8((uint16_t)(rate_low + x)), false);
    WR8_IDX(COLUMN(set, level_lo), x, low.value);
    level = RD8_IDX(COLUMN(set, level_hi), x);
    high = add8(level, rd8((uint16_t)(rate_high + x)), low.carry);
    level = high.value;
    if ((high.value & 0x80) != 0) {
        level = 0;
        WR8_IDX(COLUMN(set, level_lo), x, 0);
        rate = rd8((uint16_t)(rate_high + x));
        y = rate;
        if ((rate & 0x80) == 0)
            level = ENV_LEVEL_MAX;
    }
    WR8_IDX(COLUMN(set, level_hi), x, level);
    return y;
}

static CardExit psg_volume_envelope_body(uint8_t set)
{
    uint8_t x = RD8(CRAM->psg_channel);
    uint8_t state;
    uint8_t value;
    int y = -1;
    CardExit e = exit_x(x);

    state = RD8_IDX(COLUMN(set, note_state), x);
    if (state == 0) {
        WR8_IDX(COLUMN(set, volume_out), x, 0);
        return card_exit_over(e, exit_a(0));
    }
    if ((state & 0x80) != 0) {
        y = env_move_level(set, x, COLUMN(set, release_lo), COLUMN(set, release_hi));
    } else if (state == 2) {
        (void)step_byte((uint16_t)(COLUMN(set, note_state) + x), -1);
        WR8_IDX(COLUMN(set, envelope_at), x, 0);
        y = env_next(set, x);
    } else {
        if (step_byte((uint16_t)(COLUMN(set, gate_left) + x), -1) == 0)
            WR8_IDX(COLUMN(set, note_state), x, (uint8_t)(state | 0x80));
        value = RD8_IDX(COLUMN(set, segment_left), x);
        if (value == 0) {
            y = env_next(set, x);
        } else {
            y = env_move_level(set, x, COLUMN(set, rate_lo), COLUMN(set, rate_hi));
            value = RD8_IDX(COLUMN(set, segment_left), x);
            if (value != 0xFF)
                (void)step_byte((uint16_t)(COLUMN(set, segment_left) + x), -1);
        }
    }
    e = card_exit_over(e, env_volume(set, x));
    return y >= 0 ? with_y(e, (uint8_t)y) : e;
}

/*
 * @card 02:D422 psg_sub_volume_envelope
 * WHAT IT DOES: Works the current channel's volume envelope for the frame: a new note starts the envelope's list, a held note moves
 * the level by the segment's rate until the gate closes, a released one by the release rate; the volume is the level over 4 plus the
 * channel's volume.
 * HOW: CardPsgSubNoteState 0: VolumeOut 0. Bit 7 (released): LevelLo and Hi moved by ReleaseLo and Hi. 2 (a new note): made 1, EnvelopeAt
 * cleared, the next segment read. Else: GateLeft counted down, at 0 the state's bit 7 set; with SegmentLeft 0 the next segment read,
 * else the level moved by RateLo and Hi and SegmentLeft counted down unless it is $FF. A level below 0 is 0, or $7C for a rising
 * rate. The list at EnvelopeLo and Hi from EnvelopeAt: below $FB a segment (its length, 0 for $FF, and its two rate bytes); $FB skips
 * three bytes; $FC sets the level, then a segment follows or the segment is 0; anything else holds (SegmentLeft $FF, rate 0).
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
 */
CardExit psg_sub_volume_envelope(void)
{
    return psg_volume_envelope_body(0);
}

/*
 * @card 02:CA25 psg_main_volume_envelope
 * WHAT IT DOES: Works the current channel's volume envelope for the frame: a new note starts the envelope's list, a held note moves
 * the level by the segment's rate until the gate closes, a released one by the release rate; the volume is the level over 4 plus the
 * channel's volume.
 * HOW: CardPsgMainNoteState 0: VolumeOut 0. Bit 7 (released): LevelLo and Hi moved by ReleaseLo and Hi. 2 (a new note): made 1, EnvelopeAt
 * cleared, the next segment read. Else: GateLeft counted down, at 0 the state's bit 7 set; with SegmentLeft 0 the next segment read,
 * else the level moved by RateLo and Hi and SegmentLeft counted down unless it is $FF. A level below 0 is 0, or $7C for a rising
 * rate. The list at EnvelopeLo and Hi from EnvelopeAt: below $FB a segment (its length, 0 for $FF, and its two rate bytes); $FB skips
 * three bytes; $FC sets the level, then a segment follows or the segment is 0; anything else holds (SegmentLeft $FF, rate 0).
 * WAITS: no.
 * Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
 */
CardExit psg_main_volume_envelope(void)
{
    return psg_volume_envelope_body(1);
}


void abi_psg_sub_volume_envelope(void)
{
    card_exit_apply(psg_sub_volume_envelope());
}

void abi_psg_main_volume_envelope(void)
{
    card_exit_apply(psg_main_volume_envelope());
}

static CardExit start_song_body(uint8_t set)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t header;
    uint8_t y;
    uint8_t song;

    song = RD8(CRAM->psg_song);
    if ((song & 0x80) != 0)
        return exit_a(song);
    y = (uint8_t)(song << 1);
    value = RD8(CRAM->psg_song_list.lo);
    WR8(CZP->psg_work.lo, value);
    value = RD8(CRAM->psg_song_list.hi);
    WR8(CZP->psg_work.hi, value);
    value = RD8_PTR_Y(CZP->psg_work.lo, y);
    WR8(CZP->psg_ptr.lo, value);
    y++;
    value = RD8_PTR_Y(CZP->psg_work.lo, y);
    WR8(CZP->psg_ptr.hi, value);
    header = RD8_PTR_Y(CZP->psg_ptr.lo, 0);
    if (((header & 0x80) == 0) == (set == 0))
        return with_y(with_c(exit_a(header), false), y);
    WR8(CZP->psg_work.lo, header);
    WR8(CZP->psg_work.hi, header);
    y = 0;
    for (uint8_t x = 0; x < CHANNELS; x++) {
        uint8_t mask = RD8(CZP->psg_work.lo);

        WR8(CZP->psg_work.lo, (uint8_t)(mask >> 1));
        if ((mask & 1) == 0)
            continue;
        WR8_IDX(COLUMN(set, state), x, 1);
        WR8_IDX(COLUMN(set, length_left), x, 1);
        WR8_IDX(COLUMN(set, note_state), x, 0);
        WR8_IDX(COLUMN(set, quantize), x, 0);
        WR8_IDX(COLUMN(set, volume), x, 0);
        WR8_IDX(COLUMN(set, fm_delay), x, 0);
        WR8_IDX(COLUMN(set, pe_delay), x, 0);
        WR8_IDX(COLUMN(set, effect_octave), x, 0);
        WR8_IDX(COLUMN(set, detune), x, 0);
        WR8_IDX(COLUMN(set, sweep_step), x, 0);
        WR8_IDX(COLUMN(set, sweep_time), x, 0);
        WR8_IDX(COLUMN(set, kind), x, 0);
        WR8_IDX(COLUMN(set, transpose), x, 0);
        WR8_IDX(COLUMN(set, volume_slide), x, 0);
        WR8_IDX(COLUMN(set, right_slide), x, 0);
        WR8_IDX(COLUMN(set, left_slide), x, 0);
        WR8_IDX(COLUMN(set, length_unit), x, 0);
        value = RD8_IDX(COL(CPSGENV->list), 0);
        WR8_IDX(COLUMN(set, envelope_lo), x, value);
        value = RD8_IDX(COL(CPSGENV->list), 1);
        WR8_IDX(COLUMN(set, envelope_hi), x, value);
        WR8_IDX(COLUMN(set, release_hi), x, 0x84);
        WR8_IDX(COLUMN(set, octave), x, 4);
        y++;
        value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        WR8_IDX(COLUMN(set, track_lo), x, value);
        WR8_IDX(COLUMN(set, loop_lo), x, value);
        y++;
        value = RD8_PTR_Y(CZP->psg_ptr.lo, y);
        WR8_IDX(COLUMN(set, track_hi), x, value);
        WR8_IDX(COLUMN(set, loop_hi), x, value);
        if (x >= 4)
            WR8_IDX(NOISE_COL(set), x, 0x80);
        WR8_IDX(COLUMN(set, wave), x, 0x80);
        value = RD8(CZP->psg_work.hi);
        if ((value & 0x40) != 0) {
            value = RD8(CRAM->psg_song_wave);
            WR8_IDX(COLUMN(set, wave), x, value);
        }
    }
    wr8(FIELD(set, fade_step), 0);
    wr8(FIELD(set, fade_ticks), 0);
    value = RD8(CRAM->psg_song);
    WR8(CRAM->psg_song, (uint8_t)(value | 0x80));
    if (set == 0) {
        uint8_t flags = RD8(CRAM->psg_status);

        WR8(CRAM->psg_status, (uint8_t)(flags & ~0x40));
        e.a = 0x40;
        e.n = (flags & 0x80) != 0;
        e.v = (flags & 0x40) != 0;
        e.z = (flags & 0x40) == 0;      /* TRB: Z from the mask AND the old byte */
        e.set_n = e.set_v = e.set_z = true;
    } else {
        uint8_t flags = RD8(CRAM->psg_status);
        uint8_t kept = (uint8_t)((flags & 0x70) | RD8(CRAM->psg_divider));

        WR8(CRAM->psg_status, kept);
        e.a = e.nz = kept;
        e.v = (value & 0x40) != 0;
        e.set_nz = e.set_v = true;
    }
    e.set_a = true;
    e.x = CHANNELS;
    e.y = y;
    e.c = true;
    e.set_x = e.set_y = e.set_c = true;
    return e;
}

/*
 * @card 02:CD45 psg_sub_start_song
 * WHAT IT DOES: Starts CardPsgSong on the sub track, if one is asked for and it is the sub track's: sets up each channel its
 * header names.
 * HOW: CardPsgSong (bit 7 set: none, or started) indexes the list at CardPsgSongList; the header's first byte has bit 7 set
 * for the sub track, and its bits 0 to 5 the channels. For each: CardPsgSubState and LengthLeft 1, the note state, effects and slides
 * cleared, the first built-in envelope, ReleaseHi $84, Octave 4, TrackLo and Hi and LoopLo and Hi from the header, the noise byte $80 (tones),
 * the waveform byte $80 (nothing to write), or CardPsgSongWave when the header's bit 6 is set; then CardPsgSubFadeStep and FadeTicks cleared, CardPsgSong marked
 * started, and the sub track's idle bit (bit 6 of CardPsgStatus) cleared.
 * WAITS: no.
 * Entry: nothing. Exit: A $40, X 6, Y the header bytes read, C 1; N, V and Z from the TRB: CardPsgStatus's old bits 7 and 6, and its bit 6 clear.
 */
CardExit psg_sub_start_song(void)
{
    return start_song_body(0);
}

/*
 * @card 02:C330 psg_main_start_song
 * WHAT IT DOES: Starts CardPsgSong on the main track, if one is asked for and it is the main track's: sets up each channel its
 * header names.
 * HOW: CardPsgSong (bit 7 set: none, or started) indexes the list at CardPsgSongList; the header's first byte has bit 7 clear
 * for the main track, and its bits 0 to 5 the channels. For each: CardPsgMainState and LengthLeft 1, the note state, effects and slides
 * cleared, the first built-in envelope, ReleaseHi $84, Octave 4, TrackLo and Hi and LoopLo and Hi from the header, the noise byte $80 (tones),
 * the waveform byte $80 (nothing to write), or CardPsgSongWave when the header's bit 6 is set; then CardPsgMainFadeStep and FadeTicks cleared, CardPsgSong marked
 * started, and CardPsgStatus's main track bits set: bit 7 (idle) cleared, the tick count made CardPsgDivider so it steps at once.
 * WAITS: no.
 * Entry: nothing. Exit: A the new CardPsgStatus, N and Z from it, X 6, Y the header bytes read, C 1, V bit 6 of CardPsgSong's old byte (the TSB).
 */
CardExit psg_main_start_song(void)
{
    return start_song_body(1);
}

void abi_psg_sub_start_song(void)
{
    card_exit_apply(psg_sub_start_song());
}

void abi_psg_main_start_song(void)
{
    card_exit_apply(psg_main_start_song());
}
