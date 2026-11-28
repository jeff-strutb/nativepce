/*
 * The card's PSG BIOS, in bank 2 at $C000: Hudson's 21 entries, psg_on to psg_dcnt in Hudson's order, which the entry at $FE0C
 * reaches through its table at $FE2D with A the caller's _AL and X the entry's number doubled. Between psg_off ($C019) and
 * psg_init ($C043) lie 25 bytes of Hudson's text, "CD-ROM PSG" and the driver's name in kana, " BY LU. ": not code.
 *
 * Each track's channels are the arrays of CardPsgMain and CardPsgSub (psg_driver.c). CardPsgMode says which tracks there are:
 * 0 the main track only, 1 the sub track only, 2 and up both.
 */
#include "card.h"
#include "card_access.h"
#include "card_exit.h"
#include "syscard.h"

enum {
    CHANNELS = 6, STATE_STOPPED = 0x80, STATE_MODE = 0x01, TIMER_ON = 0x01, MODE_SUB_ONLY = 1, MODE_LIMIT = 6, MODE_BOTH = 2,
    CONTROL_RESET = 0x40, WAVE_BYTES = 0x20, MAIN_BALANCE_FULL = 0xFF, LFO_FREQ = 0x01, STATUS_IDLE_BOTH = 0xC0,
    STATUS_MAIN_IDLE = 0x80, STATUS_SUB_IDLE = 0x40, STATUS_TICKS = 0x0F, SONG_NONE = 0x80, TEMPO_FIRST = 0x23,
    STOP_ALL = 0x80, CHANNEL_PLAYING = 1, CHANNEL_PAUSED = 0xFF, WAVE_WRITTEN = 0x80, FADE_STEP_BITS = 0x7F, DIVIDER_BITS = 0x07,
    STUB_BYTES = 8, PSG_FUNCTIONS = 21, SETTINGS_BYTES = 0x1E, MAIN_BYTES = 0x19D, SUB_BYTES = 0x18B
};

/*
 * The block moves the CPU makes: Y, A and X pushed, the bytes moved, X, A and Y pulled. TII steps both addresses, TIN the source
 * only, TAI the destination only while its source alternates between the address and the next. No flag changes.
 */
typedef enum { MOVE_TII, MOVE_TIN, MOVE_TAI } MoveKind;

static void block_move(MoveKind kind, uint16_t src, uint16_t dst, uint16_t length, uint8_t a, uint8_t x, uint8_t y)
{
    push8(y);
    push8(a);
    push8(x);
    for (uint16_t i = 0; i < length; i++) {
        uint16_t from = kind == MOVE_TAI ? (uint16_t)(src + (i & 1)) : (uint16_t)(src + i);
        uint16_t to = kind == MOVE_TIN ? dst : (uint16_t)(dst + i);
        uint8_t byte = rd8(from);

        wr8(to, byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/* A channel keyed off: CardPsgSelect and the PSG's select made the channel, the control written zero. */
static void key_off(uint8_t x)
{
    WR8(CRAM->psg_select, x);
    WR8(CPSGP->select, x);
    WR8(CPSGP->control, 0);
}

/*
 * @card 02:C000 psg_on
 * WHAT IT DOES: Turns the sound driver on: stops it first if it was running, then sets its mode from _AL's bit 0 (1 stepped by
 * the vertical sync, 0 by the timer) and starts the timer for the timer's mode. The driver stays marked stopped until psg_play.
 * HOW: psg_off when bit 7 of CardPsgState is clear; CardPsgState $80 or bit 0 of _AL; TimerControl 1 when that bit is 0.
 * WAITS: no.
 * Entry: _AL the mode. Exit: A 1, N and Z from it; X, Y, C and V as psg_off left them when it ran, else the caller's.
 */
CardExit psg_on(void)
{
    CardExit e = { 0 };
    uint8_t value;

    value = RD8(CZP->psg_state);
    if ((value & STATE_STOPPED) == 0) {
        jsr_push(0xC007);
        e = psg_off();
        jsr_pop();
    }
    value = RD8(CZP->args[0]);
    value = (uint8_t)((value & STATE_MODE) | STATE_STOPPED);
    WR8(CZP->psg_state, value);
    if ((value & STATE_MODE) == 0) {
        WR8(CTIMER->control, TIMER_ON);
    }
    return card_exit_over(e, exit_a(1));
}

void abi_psg_on(void)
{
    card_exit_apply(psg_on());
}

/*
 * @card 02:C019 psg_off
 * WHAT IT DOES: Turns the sound driver off: every channel stopped and keyed off (psg_astop) if it was running, and the timer
 * stopped in the timer's mode.
 * HOW: psg_astop when bit 7 of CardPsgState is clear; TimerControl 0 when CardPsgState's bit 0 is 0.
 * WAITS: no.
 * Entry: nothing. Exit: A CardPsgState's bit 0, N and Z from it; X, Y and C as psg_astop left them when it ran, else the
 * caller's; V the caller's.
 */
CardExit psg_off(void)
{
    CardExit e = { 0 };
    uint8_t value;

    value = RD8(CZP->psg_state);
    if ((value & STATE_STOPPED) == 0) {
        jsr_push(0xC020);
        e = psg_astop();
        jsr_pop();
    }
    value = RD8(CZP->psg_state);
    value = (uint8_t)(value & STATE_MODE);
    if (value == 0) {
        WR8(CTIMER->control, 0);
    }
    return card_exit_over(e, exit_a(value));
}

void abi_psg_off(void)
{
    card_exit_apply(psg_off());
}

/*
 * @card 02:C043 psg_init
 * WHAT IT DOES: Sets the sound driver up for a mode (0 the main track only, 1 the sub track only, 2 both; 6 and up taken as 2):
 * every channel given the first built-in waveform and keyed off, the PSG's main balance full and its LFO off, the driver's
 * settings and the tracks the mode has cleared, the waveform stub copied to CardPsgWaveStub, the driver marked stopped with no
 * song, both tracks idle, and the mode's divider and tempo set.
 * HOW: Bank 2 mapped at MPR6 while it runs. For channel 5 down to 0: CardPsgSelect and PsgSelect, PsgControl $40 then 0, and a
 * TIN of 32 bytes from PsgWaves. PsgMainBalance $FF, PsgLfoFreq 1, PsgLfoControl 0. A TAI of zeros (the stub's source word) over
 * the $1E bytes from CardPsgSongList, a TII of the 8-byte stub, CardPsgMode, a TAI over CardPsgMain unless the mode is 1 and
 * over CardPsgSub unless it is 0. CardPsgPtr, CardPsgWork and CardSoundBusy zero; CardPsgState's bit 7 set; CardPsgSong $80;
 * CardPsgStatus $C0; CardPsgDivider from PsgModeDividers; psg_tempo with PsgModeTempos's number.
 * WAITS: no.
 * Entry: A the mode. Exit: A the MPR6 bank it found, N and Z from it; X and C as psg_tempo left them; Y the mode; V the caller's.
 */
CardExit psg_init(uint8_t mode)
{
    CardExit e;
    uint8_t value;
    bool carry;

    if (mode >= MODE_LIMIT) {
        mode = MODE_BOTH;
    }
    value = tma(MPR6);
    push8(value);
    tam(MPR6, 2);
    for (int x = CHANNELS - 1; x >= 0; x--) {
        WR8(CRAM->psg_select, (uint8_t)x);
        WR8(CPSGP->select, (uint8_t)x);
        WR8(CPSGP->control, CONTROL_RESET);
        WR8(CPSGP->control, 0);
        block_move(MOVE_TIN, COL(CPSGWAVES->waves), ADDR_OF8(CPSGP->wave), WAVE_BYTES, CONTROL_RESET, (uint8_t)x, mode);
    }
    WR8(CPSGP->main_balance, MAIN_BALANCE_FULL);
    WR8(CPSGP->lfo_freq, LFO_FREQ);
    WR8(CPSGP->lfo_control, 0);
    block_move(MOVE_TAI, (uint16_t)(COL(CPSGINIT->stub) + 1), ADDR_OF(CRAM->psg_song_list), SETTINGS_BYTES, LFO_FREQ, 0xFF, mode);
    block_move(MOVE_TII, COL(CPSGINIT->stub), COL(CRAM->psg_wave_stub), STUB_BYTES, LFO_FREQ, 0xFF, mode);
    WR8(CRAM->psg_mode, mode);
    carry = mode >= MODE_SUB_ONLY;
    if (mode != MODE_SUB_ONLY) {
        block_move(MOVE_TAI, (uint16_t)(COL(CPSGINIT->stub) + 1), COL(CPSGMAIN->track_lo), MAIN_BYTES, LFO_FREQ, 0xFF, mode);
    }
    if (mode == MODE_SUB_ONLY || carry) {
        block_move(MOVE_TAI, (uint16_t)(COL(CPSGINIT->stub) + 1), COL(CPSGSUB->track_lo), SUB_BYTES, LFO_FREQ, 0xFF, mode);
    }
    WR8(CZP->psg_ptr.lo, 0);
    WR8(CZP->psg_ptr.hi, 0);
    WR8(CZP->psg_work.lo, 0);
    WR8(CZP->psg_work.hi, 0);
    WR8(CZP->sound_busy, 0);
    value = RD8(CZP->psg_state);
    WR8(CZP->psg_state, (uint8_t)(value | STATE_STOPPED));
    WR8(CRAM->psg_song, SONG_NONE);
    WR8(CRAM->psg_status, STATUS_IDLE_BOTH);
    value = RD8_IDX(COL(CPSGINIT->dividers), mode);
    WR8(CRAM->psg_divider, value);
    value = RD8_IDX(COL(CPSGINIT->tempos), mode);
    jsr_push(0xC0C3);
    e = psg_tempo(value);
    jsr_pop();
    value = pull8();
    tam(MPR6, value);
    e.a = e.nz = value;
    e.y = mode;
    e.set_a = e.set_nz = e.set_y = true;
    return e;
}

void abi_psg_init(void)
{
    card_exit_apply(psg_init(cpu.a));
}

/* _AL to a setting's low byte and _AH to its high: what psg_bank, psg_track and the table entries leave, A _AH. */
static CardExit set_pair(uint16_t low, uint16_t high)
{
    uint8_t value = RD8(CZP->args[0]);

    wr8(low, value);
    value = RD8(CZP->args[1]);
    wr8(high, value);
    return exit_a(value);
}

/*
 * @card 02:C0DB psg_bank
 * WHAT IT DOES: Gives the driver the two banks its program's tracks and tables lie in: mapped at MPR4 and MPR5 while it steps.
 * HOW: _AL to CardPsgBanks, _AH to the next byte.
 * WAITS: no.
 * Entry: _AL, _AH the banks. Exit: A _AH, N and Z from it.
 */
CardExit psg_bank(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_banks[0]), ADDR_OF8(CRAM->psg_banks[1]));
}

void abi_psg_bank(void)
{
    card_exit_apply(psg_bank());
}

/*
 * @card 02:C0E6 psg_track
 * WHAT IT DOES: Gives the driver its list of song headers.
 * HOW: _AL and _AH to CardPsgSongList.
 * WAITS: no.
 * Entry: _AX the list. Exit: A _AH, N and Z from it.
 */
CardExit psg_track(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_song_list.lo), ADDR_OF8(CRAM->psg_song_list.hi));
}

void abi_psg_track(void)
{
    card_exit_apply(psg_track());
}

/*
 * @card 02:C0F1 psg_wave
 * WHAT IT DOES: Gives the driver the program's waveforms, numbered from $2D.
 * HOW: _AL and _AH to CardPsgWaveTable.
 * WAITS: no.
 * Entry: _AX the table. Exit: A _AH, N and Z from it.
 */
CardExit psg_wave(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_wave_table.lo), ADDR_OF8(CRAM->psg_wave_table.hi));
}

void abi_psg_wave(void)
{
    card_exit_apply(psg_wave());
}

/*
 * @card 02:C0FC psg_env
 * WHAT IT DOES: Gives the driver the program's volume envelopes, numbered from $10.
 * HOW: _AL and _AH to CardPsgEnvelopeTable.
 * WAITS: no.
 * Entry: _AX the table. Exit: A _AH, N and Z from it.
 */
CardExit psg_env(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_envelope_table.lo), ADDR_OF8(CRAM->psg_envelope_table.hi));
}

void abi_psg_env(void)
{
    card_exit_apply(psg_env());
}

/*
 * @card 02:C107 psg_fm
 * WHAT IT DOES: Gives the driver the program's frequency modulation lists.
 * HOW: _AL and _AH to CardPsgFmTable.
 * WAITS: no.
 * Entry: _AX the table. Exit: A _AH, N and Z from it.
 */
CardExit psg_fm(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_fm_table.lo), ADDR_OF8(CRAM->psg_fm_table.hi));
}

void abi_psg_fm(void)
{
    card_exit_apply(psg_fm());
}

/*
 * @card 02:C112 psg_pe
 * WHAT IT DOES: Gives the driver the program's pitch envelope lists.
 * HOW: _AL and _AH to CardPsgPeTable.
 * WAITS: no.
 * Entry: _AX the table. Exit: A _AH, N and Z from it.
 */
CardExit psg_pe(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_pe_table.lo), ADDR_OF8(CRAM->psg_pe_table.hi));
}

void abi_psg_pe(void)
{
    card_exit_apply(psg_pe());
}

/*
 * @card 02:C11D psg_pc
 * WHAT IT DOES: Gives the driver the program's percussion sounds.
 * HOW: _AL and _AH to CardPsgPcTable.
 * WAITS: no.
 * Entry: _AX the table. Exit: A _AH, N and Z from it.
 */
CardExit psg_pc(void)
{
    return set_pair(ADDR_OF8(CRAM->psg_pc_table.lo), ADDR_OF8(CRAM->psg_pc_table.hi));
}

void abi_psg_pc(void)
{
    card_exit_apply(psg_pc());
}

/*
 * @card 02:C128 psg_tempo
 * WHAT IT DOES: Sets the tempo: the timer's reload for a tempo number, $23 and up (a smaller number is taken as $23), written to
 * the timer by run_bank2_tasks at its next tick.
 * HOW: Bank 2 mapped at MPR6 while it reads PsgTempos; the reload to CardPsgTempo with bit 7 clear.
 * WAITS: no.
 * Entry: A the number. Exit: A the MPR6 bank it found, N and Z from it; X the number used; C 1 unless the number was below $23;
 * Y and V the caller's.
 */
CardExit psg_tempo(uint8_t number)
{
    CardExit e = { 0 };
    uint8_t value;
    bool carry = number >= TEMPO_FIRST;

    value = tma(MPR6);
    push8(value);
    tam(MPR6, 2);
    if (!carry) {
        number = TEMPO_FIRST;
    }
    value = RD8_IDX((uint16_t)(COL(CPSGTEMPOS->list) - TEMPO_FIRST), number);
    WR8(CRAM->psg_tempo, value);
    value = pull8();
    tam(MPR6, value);
    e = with_c(with_x(exit_a(value), number), carry);
    return e;
}

void abi_psg_tempo(void)
{
    card_exit_apply(psg_tempo(cpu.a));
}

/*
 * @card 02:C142 psg_play
 * WHAT IT DOES: Plays a song: the track its header names starts it at the driver's next step. The driver is marked running.
 * HOW: A to CardPsgSong, _AH (the waveform the header's bit 6 asks for) to CardPsgSongWave, CardPsgState's bit 7 cleared.
 * WAITS: no.
 * Entry: A the song, _AH the waveform. Exit: A the new CardPsgState, N and Z from it.
 */
CardExit psg_play(uint8_t song)
{
    uint8_t value;

    WR8(CRAM->psg_song, song);
    value = RD8(CZP->args[1]);
    WR8(CRAM->psg_song_wave, value);
    value = RD8(CZP->psg_state);
    value = (uint8_t)(value & ~STATE_STOPPED);
    WR8(CZP->psg_state, value);
    return exit_a(value);
}

void abi_psg_play(void)
{
    card_exit_apply(psg_play(cpu.a));
}

/* The mask of a track's playing channels, channel 5 first into bit 5: what psg_mstat and psg_sstat leave once they count. */
static CardExit channel_mask(uint16_t state)
{
    uint8_t a = 0;
    uint8_t y = 0;
    bool carry = false;

    for (int x = CHANNELS - 1; x >= 0; x--) {
        y = RD8_IDX(state, x);
        carry = (a & 0x80) != 0;
        a = (uint8_t)((a << 1) | (y != 0 ? 1 : 0));
    }
    return with_c(with_y(with_x(exit_a(a), 0xFF), y), carry);
}

/*
 * @card 02:C151 psg_mstat
 * WHAT IT DOES: Says which of the main track's channels are playing: bit n set for channel n; $80 when the mode has no main track.
 * Also the tail of psg_main_step, whose answer run_bank2_tasks reads.
 * HOW: CardPsgMode 1: A $80. Else for channel 5 down to 0, a carry of CardPsgMainState not zero rolled into A.
 * WAITS: no.
 * Entry: nothing. Exit: mode 1: A $80, X 1, Z and C 1. Else A the mask, X $FF, N 1 and Z 0 from it, Y channel 0's state, C 0.
 * V the caller's.
 */
CardExit psg_mstat(void)
{
    CardExit e;
    uint8_t mode = RD8(CRAM->psg_mode);

    if (mode == MODE_SUB_ONLY) {
        e = with_x(exit_cmp_index(mode, MODE_SUB_ONLY), mode);
        e.a = 0x80;
        e.set_a = true;
        return e;
    }
    e = channel_mask(COL(CPSGMAIN->state));
    e.nz = 0xFF;
    return e;
}

void abi_psg_mstat(void)
{
    card_exit_apply(psg_mstat());
}

/*
 * @card 02:C16C psg_sstat
 * WHAT IT DOES: Says which of the sub track's channels are playing: bit n set for channel n; $80 when the mode has no sub track.
 * Also the tail of psg_sub_step, whose answer run_bank2_tasks reads.
 * HOW: CardPsgMode 0: A $80. Else for channel 5 down to 0, a carry of CardPsgSubState not zero rolled into A.
 * WAITS: no.
 * Entry: nothing. Exit: mode 0: A $80, X 0, Z 1, N 0, C the caller's. Else A the mask, X $FF, N 1 and Z 0 from it, Y channel 0's
 * state, C 0. V the caller's.
 */
CardExit psg_sstat(void)
{
    CardExit e;
    uint8_t mode = RD8(CRAM->psg_mode);

    if (mode == 0) {
        e = exit_x(0);
        e.a = 0x80;
        e.set_a = true;
        return e;
    }
    e = channel_mask(COL(CPSGSUB->state));
    e.nz = 0xFF;
    return e;
}

void abi_psg_sstat(void)
{
    card_exit_apply(psg_sstat());
}

/* The stop mask moved on a channel: shifted right, bit 7 (stop all) kept by setting it again from bit 6. BIT #$40 leaves V 1. */
static uint8_t next_mask(uint8_t y)
{
    uint8_t a = (uint8_t)(y >> 1);

    if ((a & 0x40) != 0) {
        a = (uint8_t)(a | STOP_ALL);
    }
    return a;
}

/* What the stop loops leave: A and Y the last mask, X 6, N 0, Z and C 1 from CPX #6, V 1 from the BIT. */
static CardExit stop_exit(uint8_t y)
{
    CardExit e = with_v(with_c(exit_cmp_index(CHANNELS, CHANNELS), true), true);

    e.a = e.y = y;
    e.x = CHANNELS;
    e.set_a = e.set_y = e.set_x = true;
    return e;
}

/*
 * @card 02:C185 psg_mstop
 * WHAT IT DOES: Stops main track channels: bit n of A for channel n, or bit 7 for every channel and the whole track. Each
 * playing channel asked for is freed (not with bit 7: the whole track is made idle instead) and keyed off, unless the sub track
 * plays over it there.
 * HOW: Nothing in mode 1. Bit 7: CardPsgStatus's bit 7 (the main track idle) set. For channel 0 to 5 with CardPsgMainState not
 * zero: without bit 7, the mask's low bit (shifted out each channel) picks it, and its state is zeroed; then, unless CardPsgMode
 * is not 0 and CardPsgSubState is 1, CardPsgSelect and PsgSelect made the channel and PsgControl zero.
 * WAITS: no.
 * Entry: A the mask. Exit: mode 1: A the mask, X 1, Z and C 1. Else A and Y the mask shifted six times (bit 7 kept), X 6, N 0,
 * Z, C and V 1.
 */
CardExit psg_mstop(uint8_t mask)
{
    uint8_t mode = RD8(CRAM->psg_mode);
    uint8_t y = mask;
    uint8_t value;

    if (mode == MODE_SUB_ONLY) {
        CardExit e = with_x(exit_cmp_index(mode, MODE_SUB_ONLY), mode);

        e.a = mask;
        e.set_a = true;
        return e;
    }
    if ((y & STOP_ALL) != 0) {
        value = RD8(CRAM->psg_status);
        WR8(CRAM->psg_status, (uint8_t)(value | STATUS_MAIN_IDLE));
    }
    for (uint8_t x = 0; x < CHANNELS; x++) {
        value = RD8_IDX(COL(CPSGMAIN->state), x);
        if (value != 0) {
            bool stop = true;

            if ((y & STOP_ALL) == 0) {
                stop = (y & 1) != 0;
                if (stop) {
                    WR8_IDX(COL(CPSGMAIN->state), x, 0);
                }
            }
            if (stop) {
                value = RD8(CRAM->psg_mode);
                if (value != 0) {
                    value = RD8_IDX(COL(CPSGSUB->state), x);
                    stop = value != CHANNEL_PLAYING;
                }
                if (stop) {
                    key_off(x);
                }
            }
        }
        y = next_mask(y);
    }
    return stop_exit(y);
}

void abi_psg_mstop(void)
{
    card_exit_apply(psg_mstop(cpu.a));
}

/*
 * @card 02:C1CA psg_sstop
 * WHAT IT DOES: Stops sub track channels: bit n of A for channel n, or bit 7 for every channel and the whole track. Each playing
 * channel asked for is freed (with bit 7: marked paused, $FF, and the whole track made idle) and keyed off; where the main track
 * plays under it, the main track's waveform is written again, and unless the main track is idle the channel is left to it.
 * HOW: Nothing in mode 0. Bit 7: CardPsgStatus's bit 6 (the sub track idle) set. For channel 0 to 5 with CardPsgSubState not
 * zero: with bit 7 its state $FF; else the mask's low bit (shifted out each channel) picks it, and its state is zeroed. Then,
 * unless CardPsgMode is 1 or CardPsgMainState is 0, bit 7 of CardPsgMainWave cleared, and the channel kept for the main track
 * when CardPsgStatus's bit 7 is clear; otherwise CardPsgSelect and PsgSelect made the channel and PsgControl zero.
 * WAITS: no.
 * Entry: A the mask. Exit: mode 0: A the mask, X 0, Z 1, N 0, C the caller's. Else A and Y the mask shifted six times (bit 7
 * kept), X 6, N 0, Z, C and V 1.
 */
CardExit psg_sstop(uint8_t mask)
{
    uint8_t mode = RD8(CRAM->psg_mode);
    uint8_t y = mask;
    uint8_t value;

    if (mode == 0) {
        CardExit e = exit_x(0);

        e.a = mask;
        e.set_a = true;
        return e;
    }
    if ((y & STOP_ALL) != 0) {
        value = RD8(CRAM->psg_status);
        WR8(CRAM->psg_status, (uint8_t)(value | STATUS_SUB_IDLE));
    }
    for (uint8_t x = 0; x < CHANNELS; x++) {
        value = RD8_IDX(COL(CPSGSUB->state), x);
        if (value != 0) {
            bool stop = true;

            if ((y & STOP_ALL) != 0) {
                WR8_IDX(COL(CPSGSUB->state), x, CHANNEL_PAUSED);
            } else {
                stop = (y & 1) != 0;
                if (stop) {
                    WR8_IDX(COL(CPSGSUB->state), x, 0);
                }
            }
            if (stop) {
                value = RD8(CRAM->psg_mode);
                if (value != MODE_SUB_ONLY) {
                    value = RD8_IDX(COL(CPSGMAIN->state), x);
                    if (value != 0) {
                        value = RD8_IDX(COL(CPSGMAIN->wave), x);
                        WR8_IDX(COL(CPSGMAIN->wave), x, (uint8_t)(value & ~WAVE_WRITTEN));
                        value = RD8(CRAM->psg_status);
                        stop = (value & STATUS_MAIN_IDLE) != 0;
                    }
                }
                if (stop) {
                    key_off(x);
                }
            }
        }
        y = next_mask(y);
    }
    return stop_exit(y);
}

void abi_psg_sstop(void)
{
    card_exit_apply(psg_sstop(cpu.a));
}

/*
 * @card 02:C221 psg_astop
 * WHAT IT DOES: Stops everything: the driver marked stopped, both tracks idle, every channel of the mode's tracks freed and every
 * channel keyed off.
 * HOW: CardPsgState's bit 7 set, CardPsgStatus $C0; for channel 5 down to 0: CardPsgMainState zero unless CardPsgMode is 1,
 * CardPsgSubState zero unless it is 0; CardPsgSelect and PsgSelect the channel, PsgControl zero.
 * WAITS: no.
 * Entry: nothing. Exit: A $C0, X $FF, N 1 and Z 0, Y the mode, C 1 unless the mode is 0. V the caller's.
 */
CardExit psg_astop(void)
{
    CardExit e;
    uint8_t value;
    uint8_t mode;

    value = RD8(CZP->psg_state);
    WR8(CZP->psg_state, (uint8_t)(value | STATE_STOPPED));
    WR8(CRAM->psg_status, STATUS_IDLE_BOTH);
    mode = RD8(CRAM->psg_mode);
    for (int x = CHANNELS - 1; x >= 0; x--) {
        if (mode != MODE_SUB_ONLY) {
            WR8_IDX(COL(CPSGMAIN->state), x, 0);
        }
        if (mode >= MODE_SUB_ONLY) {
            WR8_IDX(COL(CPSGSUB->state), x, 0);
        }
        key_off((uint8_t)x);
    }
    e = with_c(with_y(with_x(exit_a(STATUS_IDLE_BOTH), 0xFF), mode), mode >= MODE_SUB_ONLY);
    e.nz = 0xFF;
    return e;
}

void abi_psg_astop(void)
{
    card_exit_apply(psg_astop());
}

/*
 * @card 02:C24A psg_mvoff
 * WHAT IT DOES: Pauses main track channels: bit n of A for channel n. Each playing channel asked for is marked paused ($FF) and
 * keyed off, unless the sub track plays over it there.
 * HOW: Nothing in mode 1. For channel 0 to 5, the mask shifted right each time: a carry and CardPsgMainState not zero make its
 * state $FF; then unless CardPsgMode is not 0 and CardPsgSubState is 1, CardPsgSelect and PsgSelect the channel and PsgControl
 * zero.
 * WAITS: no.
 * Entry: A the mask. Exit: mode 1: A the mask, X 1, Z and C 1. Else A the mask shifted six times, X 6, N 0, Z and C 1, Y the last
 * byte it loaded (the caller's if none). V the caller's.
 */
CardExit psg_mvoff(uint8_t mask)
{
    CardExit e;
    uint8_t mode = RD8(CRAM->psg_mode);
    uint8_t a = mask;
    uint8_t y = 0;
    bool y_set = false;

    if (mode == MODE_SUB_ONLY) {
        e = with_x(exit_cmp_index(mode, MODE_SUB_ONLY), mode);
        e.a = mask;
        e.set_a = true;
        return e;
    }
    for (uint8_t x = 0; x < CHANNELS; x++) {
        bool carry = (a & 1) != 0;

        a = (uint8_t)(a >> 1);
        if (!carry) {
            continue;
        }
        y = RD8_IDX(COL(CPSGMAIN->state), x);
        y_set = true;
        if (y == 0) {
            continue;
        }
        y = CHANNEL_PAUSED;
        WR8_IDX(COL(CPSGMAIN->state), x, CHANNEL_PAUSED);
        y = RD8(CRAM->psg_mode);
        if (y != 0) {
            y = RD8_IDX(COL(CPSGSUB->state), x);
            if (y == CHANNEL_PLAYING) {
                continue;
            }
        }
        key_off(x);
    }
    e = with_c(exit_cmp_index(CHANNELS, CHANNELS), true);
    e.a = a;
    e.x = CHANNELS;
    e.set_a = e.set_x = true;
    if (y_set) {
        e = with_y(e, y);
    }
    return e;
}

void abi_psg_mvoff(void)
{
    card_exit_apply(psg_mvoff(cpu.a));
}

/*
 * @card 02:C27C psg_cont
 * WHAT IT DOES: Lets paused tracks play on: with A 0 the main track, 1 the sub track, 2 and up both (as the mode has them). Each
 * of the track's channels that is not free is set playing, the sub track's waveforms written again, the track made not idle,
 * and the driver marked running.
 * HOW: Unless CardPsgMode or A is 1: CardPsgMainState not zero made 1, channel 5 down to 0, and CardPsgStatus's bit 7 cleared.
 * Unless CardPsgMode or A is 0: CardPsgSubState not zero made 1 with bit 7 of CardPsgSubWave cleared, and CardPsgStatus's bit 6
 * cleared. Then CardPsgState's bit 7 cleared.
 * WAITS: no.
 * Entry: A which tracks. Exit: A the new CardPsgState, N and Z from it; Y the A given; X $FF when a track's channels were set, else
 * the caller's; C from the last compare made (CardPsgMode with 1, else A with 1); V the caller's.
 */
CardExit psg_cont(uint8_t which)
{
    CardExit e;
    uint8_t mode = RD8(CRAM->psg_mode);
    uint8_t value;
    bool carry = mode >= MODE_SUB_ONLY;
    bool looped = false;

    if (mode != MODE_SUB_ONLY) {
        carry = which >= MODE_SUB_ONLY;
        if (which != MODE_SUB_ONLY) {
            for (int x = CHANNELS - 1; x >= 0; x--) {
                value = RD8_IDX(COL(CPSGMAIN->state), x);
                if (value != 0) {
                    WR8_IDX(COL(CPSGMAIN->state), x, CHANNEL_PLAYING);
                }
            }
            looped = true;
            value = RD8(CRAM->psg_status);
            WR8(CRAM->psg_status, (uint8_t)(value & ~STATUS_MAIN_IDLE));
        }
    }
    mode = RD8(CRAM->psg_mode);
    if (mode != 0 && which != 0) {
        for (int x = CHANNELS - 1; x >= 0; x--) {
            value = RD8_IDX(COL(CPSGSUB->state), x);
            if (value != 0) {
                WR8_IDX(COL(CPSGSUB->state), x, CHANNEL_PLAYING);
                value = RD8_IDX(COL(CPSGSUB->wave), x);
                WR8_IDX(COL(CPSGSUB->wave), x, (uint8_t)(value & ~WAVE_WRITTEN));
            }
        }
        looped = true;
        value = RD8(CRAM->psg_status);
        WR8(CRAM->psg_status, (uint8_t)(value & ~STATUS_SUB_IDLE));
    }
    value = RD8(CZP->psg_state);
    value = (uint8_t)(value & ~STATE_STOPPED);
    WR8(CZP->psg_state, value);
    e = with_c(with_y(exit_a(value), which), carry);
    if (looped) {
        e = with_x(e, 0xFF);
    }
    return e;
}

void abi_psg_cont(void)
{
    card_exit_apply(psg_cont(cpu.a));
}

/*
 * @card 02:C2CD psg_fdout
 * WHAT IT DOES: Fades the main track out: A's size, its low seven bits not zero, is the fade's step (a negative A is taken by its
 * size), and the fade starts from nothing. A of 0 or $80 leaves the fade as it is.
 * HOW: Nothing in mode 1. BIT #$7F; CardPsgMainFadePhase and FadeTicks zero; the step to CardPsgMainFadeStep.
 * WAITS: no.
 * Entry: A the step. Exit: mode 1: A the step, X 1, Z and C 1. Low bits 0: A the step, X the mode, N 0, Z 1, V 1, C 1 unless the
 * mode is 0. Else A the step stored, N and Z from it, X the mode, C and V 1.
 */
CardExit psg_fdout(uint8_t step)
{
    CardExit e;
    uint8_t mode = RD8(CRAM->psg_mode);

    e = with_x(exit_cmp_index(mode, MODE_SUB_ONLY), mode);
    if (mode == MODE_SUB_ONLY) {
        e.a = step;
        e.set_a = true;
        return e;
    }
    e.a = step;
    e.set_a = true;
    e = with_v(e, true);
    if ((step & FADE_STEP_BITS) == 0) {
        e.set_nz = false;
        e.n = false;
        e.z = true;
        e.set_n = e.set_z = true;
        return e;
    }
    WR8(CPSGMAIN->fade_phase, 0);
    WR8(CPSGMAIN->fade_ticks, 0);
    if ((step & 0x80) != 0) {
        step = (uint8_t)((step ^ 0xFF) + 1);
    }
    WR8(CPSGMAIN->fade_step, step);
    return with_x(with_v(with_c(exit_a(step), true), true), mode);
}

void abi_psg_fdout(void)
{
    card_exit_apply(psg_fdout(cpu.a));
}

/*
 * @card 02:C2E9 psg_dcnt
 * WHAT IT DOES: Sets the main track's divider: it steps once in this many ticks plus one, 0 to 7.
 * HOW: A's low three bits to CardPsgDivider.
 * WAITS: no.
 * Entry: A the divider. Exit: A its low three bits, N and Z from it.
 */
CardExit psg_dcnt(uint8_t divider)
{
    uint8_t value = (uint8_t)(divider & DIVIDER_BITS);

    WR8(CRAM->psg_divider, value);
    return exit_a(value);
}

void abi_psg_dcnt(void)
{
    card_exit_apply(psg_dcnt(cpu.a));
}

/* The JMP (PsgBiosEntries,X): the function the word names, with A as the entry loaded it. */
static CardExit psg_bios_jump(uint16_t target, uint8_t a)
{
    switch (target) {
    case 0xC000:
        return psg_on();
    case 0xC019:
        return psg_off();
    case 0xC043:
        return psg_init(a);
    case 0xC0DB:
        return psg_bank();
    case 0xC0E6:
        return psg_track();
    case 0xC0F1:
        return psg_wave();
    case 0xC0FC:
        return psg_env();
    case 0xC107:
        return psg_fm();
    case 0xC112:
        return psg_pe();
    case 0xC11D:
        return psg_pc();
    case 0xC128:
        return psg_tempo(a);
    case 0xC142:
        return psg_play(a);
    case 0xC151:
        return psg_mstat();
    case 0xC16C:
        return psg_sstat();
    case 0xC185:
        return psg_mstop(a);
    case 0xC1CA:
        return psg_sstop(a);
    case 0xC221:
        return psg_astop();
    case 0xC24A:
        return psg_mvoff(a);
    case 0xC27C:
        return psg_cont(a);
    case 0xC2CD:
        return psg_fdout(a);
    default: /* $C2E9: the table's 21st word, the last the bound lets through */
        return psg_dcnt(a);
    }
}

/*
 * @card 00:FE0C psg_bios
 * WHAT IT DOES: The PSG BIOS's one entry: runs the function _DH names (0 psg_on to 20 psg_dcnt) with A the caller's _AL; a
 * number of 21 or more runs nothing.
 * HOW: X and Y pushed, MPR6 kept on the stack and set to bank 2; below 21 the number doubled indexes PsgBiosEntries, through a
 * JMP (table,X) that is called with a JSR; the function's A carried through Y while MPR6 is pulled back; Y and X pulled.
 * WAITS: no.
 * Entry: _DH the function, _AL its A; X, Y (kept). Exit: A as the function left it, or _AL when it did not set it; for a number
 * of 21 or more A the number. X and Y the caller's, N and Z from X. C and V as the function left them: C 0 when it did not set
 * it, 1 for a number of 21 or more; V the caller's when not set.
 */
CardExit psg_bios(uint8_t x, uint8_t y)
{
    CardExit e = { 0 };
    CardExit step = { 0 };
    uint16_t table = COL(CPSGENTRIES->list);
    uint8_t value;
    uint8_t a;
    bool carry = true;

    push8(x);
    push8(y);
    value = tma(MPR6);
    push8(value);
    tam(MPR6, 2);
    a = RD8(CZP->args[7]);
    if (a < PSG_FUNCTIONS) {
        uint8_t index = (uint8_t)(a << 1);
        uint8_t low;
        uint8_t high;

        a = RD8(CZP->args[0]);
        jsr_push(0xFE22);
        low = RD8_IDX(table, index);
        high = RD8_IDX((uint16_t)(table + 1), index);
        step = psg_bios_jump((uint16_t)(low | (high << 8)), a);
        jsr_pop();
        if (step.set_a) {
            a = step.a;
        }
        carry = step.set_c && step.c;
    }
    value = pull8();
    tam(MPR6, value);
    y = pull8();
    x = pull8();
    e = with_c(with_y(with_x(exit_a(a), x), y), carry);
    e.nz = x;
    if (step.set_v) {
        e = with_v(e, step.v);
    }
    return e;
}

void abi_psg_bios(void)
{
    card_exit_apply(psg_bios(cpu.x, cpu.y));
}
