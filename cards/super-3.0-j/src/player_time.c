/*
 * The card's CD player: track numbers, the program list, and times in minutes, seconds and frames.
 *
 * Track numbers are packed decimal. A time is three packed decimal bytes, minutes first; there are
 * 75 frames to a second. The jump table's entries the player calls are jumps, so the typed functions
 * they go to are called with the frame of the player's JSR.
 */
#include "player.h"

enum {
    LAST_FRAME_AND_ONE = 0x75, SECONDS_AND_ONE = 0x60, FRAMES_CARRY_FIX = 0x25, SECONDS_CARRY_FIX = 0x40,
    NO_TRACK = 0xFF, TOC_ENTRY_BYTES = 4, TOC_FIRST_PAGE_ENTRIES = 0x31, TOC_SECOND_PAGE_OFFSET = 0xC4,
    DISC_INFO_TRACK_START = 2, PROGRAM_BYTES = 100, TIME_BYTES = 3, ZERO_PAGE_HIGH = 0x20,
    MINUTES = 0, SECONDS = 1, FRAMES = 2
};

/* Where player_toc_entry is to put a track's start: a zero page field, its low byte stored first. */
static void aim_toc_target(uint16_t field)
{
    WR8(CZP->toc_target.lo, (uint8_t)field);
    WR8(CZP->toc_target.hi, ZERO_PAGE_HIGH);
}

static void clear_time_result(void)
{
    WR8(CZP->time_result[0], 0);
    WR8(CZP->time_result[1], 0);
    WR8(CZP->time_result[2], 0);
}

static void clear_time_sum(void)
{
    WR8(CZP->time_sum[0], 0);
    WR8(CZP->time_sum[1], 0);
    WR8(CZP->time_sum[2], 0);
}

/*
 * @card 04:4226 player_track_start_times
 * WHAT IT DOES: Fetches where the current track starts and where the track after it starts.
 * HOW: Nothing for a track not on the disc. player_toc_entry puts the track's start in
 * CardPlayerTrackStart, then the next number's in CardPlayerNextStart.
 * WAITS: no.
 * Entry: the track at CardPlayerTrack. Exit: out of range: A the track, C 1, N and Z from its compare.
 * Else as player_toc_entry's second call leaves them.
 */
Held player_track_start_times(Held held)
{
    uint8_t track;
    bool on_disc;

    held.a = RD8(CZP->track);
    jsr_push(0x422B);
    on_disc = player_check_track(held.a);
    jsr_pop();
    if (!on_disc) {
        return held;
    }
    push8(held.a);
    aim_toc_target(ADDR_OF(CZP->track_start));
    jsr_push(0x4239);
    held = player_toc_entry(held.a);
    jsr_pop();
    track = pull8();
    jsr_push(0x423D);
    track = player_bcd_increment(track);
    jsr_pop();
    aim_toc_target(ADDR_OF(CZP->next_start));
    jsr_push(0x4248);
    held = player_toc_entry(track);
    jsr_pop();
    return held;
}

HELD_ABI(player_track_start_times)

/*
 * @card 04:4249 player_toc_entry
 * WHAT IT DOES: Copies where a track starts, three bytes, from the table of contents kept in RAM.
 * HOW: The track number made binary, less one, times four, indexes CardPlayerToc; from entry $31 on
 * the pointer is moved on $C4 bytes so that the index still fits a byte. The offsets in and out are kept
 * in zero page and loaded again for each byte.
 * WAITS: no.
 * Entry: A the track (packed decimal), the destination at CardPlayerTocTarget. Exit: A the third byte,
 * Y 2 and N and Z from it, X $3E (the pointer's high byte, loaded before ex_bcdbin, which keeps it),
 * C from the second shift, V from the arithmetic on the way.
 */
Held player_toc_entry(uint8_t track)
{
    uint8_t page = (uint8_t)(ADDR_OF(CPLAYER->toc) >> 8);   /* X from here on */
    uint8_t index;
    uint8_t offset;
    uint8_t at;
    uint8_t byte;
    Held held;

    WR8(CZP->toc_pointer.lo, (uint8_t)ADDR_OF(CPLAYER->toc));
    WR8(CZP->toc_pointer.hi, page);
    jsr_push(0x4254);
    index = (uint8_t)(bcd_to_binary(track, page) - 1);
    jsr_pop();
    if (index >= TOC_FIRST_PAGE_ENTRIES) {
        Sum low;
        Sum high;

        push8((uint8_t)(index - TOC_FIRST_PAGE_ENTRIES));
        low = add8(RD8(CZP->toc_pointer.lo), TOC_SECOND_PAGE_OFFSET, false);
        WR8(CZP->toc_pointer.lo, low.value);
        high = add8(RD8(CZP->toc_pointer.hi), 0, low.carry);
        WR8(CZP->toc_pointer.hi, high.value);
        index = pull8();
    }
    offset = (uint8_t)(index * TOC_ENTRY_BYTES);
    WR8(CZP->toc_from_at, offset);
    WR8(CZP->toc_to_at, 0);
    for (unsigned i = 0; i < TIME_BYTES - 1; i++) {
        byte = RD8_PTR_Y(CZP->toc_pointer.lo, offset);
        (void)INC8(CZP->toc_from_at);
        at = RD8(CZP->toc_to_at);
        WR8_PTR_Y(CZP->toc_target.lo, at, byte);
        (void)INC8(CZP->toc_to_at);
        offset = RD8(CZP->toc_from_at);
    }
    byte = RD8_PTR_Y(CZP->toc_pointer.lo, offset);
    at = RD8(CZP->toc_to_at);
    WR8_PTR_Y(CZP->toc_target.lo, at, byte);
    held.a = byte;
    held.x = page;
    held.y = at;
    return held;
}

void abi_player_toc_entry(void)
{
    abi_leave(player_toc_entry(cpu.a));
}

/*
 * @card 04:41BC player_take_digit_track
 * WHAT IT DOES: Makes the typed track number the current track, if the disc has it.
 * HOW: player_check_track on CardPlayerDigits; in range it is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: nothing. Exit: A the typed number; C 0 taken, C 1 not; N and Z from the check's compare.
 */
DigitTrack player_take_digit_track(void)
{
    DigitTrack typed;

    typed.digits = RD8(CZP->digits);
    jsr_push(0x41C0);
    typed.taken = player_check_track(typed.digits);
    jsr_pop();
    if (typed.taken) {
        WR8(CZP->track, typed.digits);
    }
    return typed;
}

void abi_player_take_digit_track(void)
{
    DigitTrack typed = player_take_digit_track();

    cpu.a = typed.digits;
    abi_flag(P_C, !typed.taken);
}

/*
 * @card 04:41C6 player_check_track
 * WHAT IT DOES: Tells whether the disc has a track of the number in A.
 * HOW: Below CardDiscFirstTrack or above the last track (the byte after it) gives C set.
 * WAITS: no.
 * Entry: A. Exit: C 0 in range, C 1 not; N and Z from the last compare. A, X, Y, V kept.
 */
bool player_check_track(uint8_t track)
{
    if (track < rd8(CardDiscFirstTrack)) {
        return false;
    }
    return track <= rd8(CardDiscFirstTrack + 1);
}

void abi_player_check_track(void)
{
    abi_flag(P_C, !player_check_track(cpu.a));
}

/*
 * @card 04:41D6 player_check_repeat_span
 * WHAT IT DOES: Tells whether the track in A lies in the span being repeated.
 * HOW: Below CardPlayerRepeatFrom or above CardPlayerRepeatTo gives C set.
 * WAITS: no.
 * Entry: A. Exit: C 0 inside, C 1 outside; N and Z from the last compare. A, X, Y, V kept.
 */
bool player_check_repeat_span(uint8_t track)
{
    if (track < RD8(CZP->repeat_from)) {
        return false;
    }
    return track <= RD8(CZP->repeat_to);
}

void abi_player_check_repeat_span(void)
{
    abi_flag(P_C, !player_check_repeat_span(cpu.a));
}

/*
 * @card 04:4590 player_program_next
 * WHAT IT DOES: Moves on in the program list and takes the track there, going back to its start at its end.
 * HOW: The place goes up while it is below CardPlayerProgramLast; at the last place, or on an entry of $FF,
 * it becomes 0. The entry is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: A the track, Y the place; C 1 when it went back to the start, else 0; N and
 * Z from the load, or from the compare with $FF when the place went up. X, V kept.
 */
Held player_program_next(Held held)
{
    uint8_t place = RD8(CZP->program_at);
    bool restart = place >= RD8(CZP->program_last);
    uint8_t track;

    for (;;) {
        place = restart ? 0 : (uint8_t)(place + 1);
        WR8(CZP->program_at, place);
        track = RD8_IDX(COL(CPLAYER->program), place);
        if (restart || track != NO_TRACK) {
            break;
        }
        restart = true;
    }
    WR8(CZP->track, track);
    held.a = track;
    held.y = place;
    return held;
}

HELD_ABI(player_program_next)

/*
 * @card 04:45A9 player_program_previous
 * WHAT IT DOES: Moves back in the program list, if not at its start, and takes the track there.
 * HOW: The place goes down by one unless it is 0; the entry is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: A the track and N and Z from it, Y the place. X, C, V kept.
 */
Held player_program_previous(Held held)
{
    held.y = RD8(CZP->program_at);
    if (held.y != 0) {
        held.y--;
        WR8(CZP->program_at, held.y);
    }
    held.a = RD8_IDX(COL(CPLAYER->program), held.y);
    WR8(CZP->track, held.a);
    return held;
}

HELD_ABI(player_program_previous)

/*
 * @card 04:4C77 player_position_to_track_start
 * WHAT IT DOES: Sets the drive's position, as the player shows it, to the start of the current track.
 * HOW: CardPlayerTrackStart copied over the disc time of cd_subq's answer; the time within the track zeroed.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: all registers and flags kept.
 */
void player_position_to_track_start(Held held)
{
    tii(held, ADDR_OF(CZP->track_start), ADDR_OF(CZP->subq_disc_time), TIME_BYTES);
    WR8(CZP->subq_track_time[0], 0);
    WR8(CZP->subq_track_time[1], 0);
    WR8(CZP->subq_track_time[2], 0);
}

void abi_player_position_to_track_start(void)
{
    player_position_to_track_start(abi_held());
}

/*
 * @card 04:4C85 player_busy_or_paused
 * WHAT IT DOES: Tells whether a play is on, paused or not.
 * HOW: CardPlayerPlaying OR CardPlayerPaused.
 * WAITS: no.
 * Entry: nothing. Exit: A the two ORed, N and Z from it. X, Y, C, V kept.
 */
uint8_t player_busy_or_paused(void)
{
    uint8_t state = RD8(CZP->playing);

    state |= RD8(CZP->paused);
    return state;
}

void abi_player_busy_or_paused(void)
{
    cpu.a = player_busy_or_paused();
    abi_nz(cpu.a);
}

/*
 * @card 04:4D66 player_msf_length
 * WHAT IT DOES: Gives the time from the drive's position to the end of what is being measured: the track, or,
 * by the display mode, the program or the disc.
 * HOW: The disc time from cd_subq is the amount taken away. With bit 0 of CardPlayerTimeMode clear it is taken
 * from the next track's start. Else, with the program in use and bit 0 of CardPlayerProgramShown clear, it
 * goes to player_msf_program_remaining, and otherwise to player_msf_remaining_of_disc.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block moves). Exit: the time at CardPlayerTimeResult, as player_msf_subtract
 * leaves it, with its registers and flags; X, Y kept.
 */
Held player_msf_length(Held held)
{
    tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_result), TIME_BYTES);
    if ((RD8(CZP->time_mode) & 0x01) == 0) {
        tii(held, ADDR_OF(CZP->next_start), ADDR_OF(CZP->time_from), TIME_BYTES);
        held.a = player_msf_subtract().a;
        return held;
    }
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        held.a = RD8(CZP->program_mode);
        if (held.a != 0) {
            return player_msf_program_remaining(held);
        }
    }
    return player_msf_remaining_of_disc(held);
}

HELD_ABI(player_msf_length)

/*
 * @card 04:4D80 player_msf_program_remaining
 * WHAT IT DOES: Takes the program's elapsed time from the program's total.
 * HOW: player_program_elapsed_time leaves the elapsed time at CardPlayerTimeResult; the total at
 * CardPlayerTimeSum is what it is taken from.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as player_msf_subtract's.
 */
Held player_msf_program_remaining(Held held)
{
    jsr_push(0x4D83);
    held = player_program_elapsed_time(held);
    jsr_pop();
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_from), TIME_BYTES);
    held.a = player_msf_subtract().a;
    return held;
}

HELD_ABI(player_msf_program_remaining)

/*
 * @card 04:4D8C player_msf_remaining_of_disc
 * WHAT IT DOES: Takes the time at CardPlayerTimeResult from the disc's length.
 * HOW: CardDiscLength copied to CardPlayerTimeFrom, then player_msf_subtract.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: as player_msf_subtract's.
 */
Held player_msf_remaining_of_disc(Held held)
{
    tii(held, ADDR_OF(CRAM->disc_length), ADDR_OF(CZP->time_from), TIME_BYTES);
    held.a = player_msf_subtract().a;
    return held;
}

HELD_ABI(player_msf_remaining_of_disc)

/*
 * @card 04:4D93 player_msf_subtract
 * WHAT IT DOES: Takes one time from another.
 * HOW: In decimal, frames then seconds then minutes of CardPlayerTimeFrom less CardPlayerTimeResult, left in
 * CardPlayerTimeResult; a borrow makes frames up with 75 and seconds with 60 and is added to the next amount
 * taken away.
 * WAITS: no (the decimal flag is set inside).
 * Entry: the two times. Exit: C 0 the difference stands, C 1 it went below zero; A the last digits worked out,
 * N and Z from them. X, Y, V kept.
 */
/*
 * Seconds or frames of the amount taken away from those of CardPlayerTimeFrom; a borrow makes the difference up
 * with the radix and adds one to the next amount taken away.
 */
static void subtract_unit(unsigned unit, uint8_t radix)
{
    unsigned next = unit - 1;
    uint8_t from = RD8(CZP->time_from[unit]);
    Bcd part = bcd_sub(from, RD8(CZP->time_result[unit]), true);

    WR8(CZP->time_result[unit], part.value);
    if (!part.carry) {
        part = bcd_add(part.value, radix, false);
        WR8(CZP->time_result[unit], part.value);
        part = bcd_add(RD8(CZP->time_result[next]), 1, false);
        WR8(CZP->time_result[next], part.value);
    }
}

Difference player_msf_subtract(void)
{
    uint8_t from;
    Bcd minutes;
    Difference difference;

    subtract_unit(FRAMES, LAST_FRAME_AND_ONE);
    subtract_unit(SECONDS, SECONDS_AND_ONE);
    from = RD8(CZP->time_from[MINUTES]);
    minutes = bcd_sub(from, RD8(CZP->time_result[MINUTES]), true);
    WR8(CZP->time_result[MINUTES], minutes.value);
    difference.a = minutes.value;
    difference.negative = !minutes.carry;
    return difference;
}

void abi_player_msf_subtract(void)
{
    Difference difference = player_msf_subtract();

    cpu.a = difference.a;
    abi_flag(P_C, difference.negative);
}

/*
 * @card 04:4DCB player_program_total_time
 * WHAT IT DOES: Adds up the lengths of every track in the program.
 * HOW: The sum zeroed, then player_program_sum_times over CardPlayerProgramLast + 1 places.
 * WAITS: no.
 * Entry: CardPlayerProgramLast. Exit: as player_program_sum_times's.
 */
Held player_program_total_time(Held held)
{
    clear_time_sum();
    held.x = (uint8_t)(RD8(CZP->program_last) + 1);
    return player_program_sum_times(held);
}

HELD_ABI(player_program_total_time)

/*
 * @card 04:4DD4 player_program_sum_times
 * WHAT IT DOES: Adds the lengths of the first X tracks of the program to the sum.
 * HOW: From place 0, each entry that is neither 0 nor $FF has its length found and added; X counts the places
 * down, so 0 means 256.
 * WAITS: no.
 * Entry: X, the sum at CardPlayerTimeSum. Exit: X 0, Y the places gone through, Z 1, N 0.
 */
Held player_program_sum_times(Held held)
{
    held.y = 0;
    do {
        held.a = RD8_IDX(COL(CPLAYER->program), held.y);
        if (held.a != 0 && held.a != NO_TRACK) {
            push8(held.x);
            push8(held.y);
            jsr_push(0x4DE2);
            held = player_track_length(held);
            jsr_pop();
            jsr_push(0x4DE5);
            held.a = player_msf_add_to_sum();
            jsr_pop();
            held.y = pull8();
            held.x = pull8();
        }
        held.y++;
        held.x--;
    } while (held.x != 0);
    return held;
}

HELD_ABI(player_program_sum_times)

/*
 * @card 04:4DEC player_track_length
 * WHAT IT DOES: Works out how long a track is.
 * HOW: The time zeroed; for a track on the disc, its start goes to CardPlayerTimeResult and the next track's to
 * CardPlayerTimeFrom, and one is taken from the other.
 * WAITS: no.
 * Entry: A the track. Exit: the length at CardPlayerTimeResult. Out of range: A kept, C 1. Else as
 * player_msf_subtract leaves them.
 */
Held player_track_length(Held held)
{
    uint8_t track;
    bool on_disc;

    clear_time_result();
    jsr_push(0x4DF5);
    on_disc = player_check_track(held.a);
    jsr_pop();
    if (!on_disc) {
        return held;
    }
    push8(held.a);
    aim_toc_target(ADDR_OF(CZP->time_result));
    jsr_push(0x4E03);
    (void)player_toc_entry(held.a);
    jsr_pop();
    track = pull8();
    aim_toc_target(ADDR_OF(CZP->time_from));
    jsr_push(0x4E0F);
    track = player_bcd_increment(track);
    jsr_pop();
    jsr_push(0x4E12);
    held = player_toc_entry(track);
    jsr_pop();
    jsr_push(0x4E15);
    held.a = player_msf_subtract().a;
    jsr_pop();
    return held;
}

HELD_ABI(player_track_length)

/*
 * @card 04:4E16 player_program_elapsed_time
 * WHAT IT DOES: Works out how far into the program the play is.
 * HOW: The sum kept aside; the lengths of the tracks before CardPlayerProgramAt added up afresh; then the time
 * within the track from cd_subq, or, in an index 0 gap, the disc time less the track's start (zero when that is
 * negative), added to them. The result is copied to CardPlayerTimeResult and the sum kept aside put back.
 * WAITS: no.
 * Entry: A, X, Y. Exit: A, N and Z, C, V as the arithmetic on the way leaves them (player_msf_add_to_sum last);
 * X 0 when tracks were added, else CardPlayerProgramAt.
 */
Held player_program_elapsed_time(Held held)
{
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_saved), TIME_BYTES);
    clear_time_sum();
    held.x = RD8(CZP->program_at);
    if (held.x != 0) {
        jsr_push(0x4E29);
        held = player_program_sum_times(held);
        jsr_pop();
    }
    tii(held, ADDR_OF(CZP->subq_track_time), ADDR_OF(CZP->time_result), TIME_BYTES);
    held.a = RD8(CZP->subq_index);
    if (held.a == 0) {
        Difference into_track;

        tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_from), TIME_BYTES);
        tii(held, ADDR_OF(CZP->track_start), ADDR_OF(CZP->time_result), TIME_BYTES);
        jsr_push(0x4E45);
        into_track = player_msf_subtract();
        jsr_pop();
        held.a = into_track.a;
        if (into_track.negative) {
            clear_time_result();
        }
    }
    jsr_push(0x4E4F);
    held.a = player_msf_add_to_sum();
    jsr_pop();
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_result), TIME_BYTES);
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_sum), TIME_BYTES);
    return held;
}

HELD_ABI(player_program_elapsed_time)

/*
 * @card 04:4E5E player_msf_add_to_sum
 * WHAT IT DOES: Adds the time at CardPlayerTimeResult to the sum at CardPlayerTimeSum.
 * HOW: In decimal, frames, seconds, minutes. A carry out of frames (past 74) or seconds (past 59) is added
 * to the next amount of CardPlayerTimeResult itself, which is therefore changed.
 * WAITS: no (the decimal flag is set inside).
 * Entry: the two times. Exit: A the sum's minutes, N and Z from it, C from the last addition. X, Y, V kept.
 */
/*
 * Frames or seconds added into the sum; past the radix the sum is brought back and one is added to the next
 * amount of CardPlayerTimeResult. fix makes the digits up when the addition itself carried.
 */
static void add_unit(unsigned unit, uint8_t radix, uint8_t fix)
{
    unsigned next = unit - 1;
    uint8_t sum = RD8(CZP->time_sum[unit]);
    Bcd part = bcd_add(sum, RD8(CZP->time_result[unit]), false);
    bool carried = part.carry;

    WR8(CZP->time_sum[unit], part.value);
    if (carried) {
        part = bcd_add(part.value, fix, false);
        WR8(CZP->time_sum[unit], part.value);
    } else if (part.value >= radix) {
        carried = true;
        part = bcd_sub(part.value, radix, true);
        WR8(CZP->time_sum[unit], part.value);
    }
    if (carried) {
        part = bcd_add(RD8(CZP->time_result[next]), 1, false);
        WR8(CZP->time_result[next], part.value);
    }
}

uint8_t player_msf_add_to_sum(void)
{
    uint8_t sum;
    Bcd minutes;

    add_unit(FRAMES, LAST_FRAME_AND_ONE, FRAMES_CARRY_FIX);
    add_unit(SECONDS, SECONDS_AND_ONE, SECONDS_CARRY_FIX);
    sum = RD8(CZP->time_sum[MINUTES]);
    minutes = bcd_add(sum, RD8(CZP->time_result[MINUTES]), false);
    WR8(CZP->time_sum[MINUTES], minutes.value);
    return minutes.value;
}

void abi_player_msf_add_to_sum(void)
{
    cpu.a = player_msf_add_to_sum();
}

/*
 * @card 04:4EA8 player_bcd_increment
 * WHAT IT DOES: Adds one to a packed decimal byte.
 * HOW: ADC #1 with the decimal flag set.
 * WAITS: no (the decimal flag is set inside).
 * Entry: A. Exit: A one more, N, Z, C from the addition. X, Y, V kept.
 */
uint8_t player_bcd_increment(uint8_t value)
{
    return bcd_add(value, 1, false).value;
}

void abi_player_bcd_increment(void)
{
    cpu.a = player_bcd_increment(cpu.a);
}

/*
 * @card 04:4EAE player_bcd_decrement
 * WHAT IT DOES: Takes one from a packed decimal byte.
 * HOW: SBC #1 with the decimal flag set.
 * WAITS: no (the decimal flag is set inside).
 * Entry: A. Exit: A one less, N, Z, C from the subtraction. X, Y, V kept.
 */
Decremented player_bcd_decrement(uint8_t value)
{
    Bcd less = bcd_sub(value, 1, true);
    Decremented result = { less.value, !less.carry };

    return result;
}

void abi_player_bcd_decrement(void)
{
    Decremented result = player_bcd_decrement(cpu.a);

    cpu.a = result.value;
    abi_flag(P_C, !result.borrowed);
}

/*
 * @card 04:4EB4 player_program_reload
 * WHAT IT DOES: Empties the program list and reads the disc's table of contents again.
 * HOW: player_program_clear_list, then player_read_toc.
 * WAITS: through cd_dinfo.
 * Entry: A, X, Y. Exit: as player_read_toc's.
 */
Held player_program_reload(Held held)
{
    jsr_push(0x4EB6);
    held = player_program_clear_list(held);
    jsr_pop();
    jsr_push(0x4EB8);
    held = player_read_toc(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_program_reload)

/*
 * @card 04:4EB9 player_program_clear_list
 * WHAT IT DOES: Empties the program list.
 * HOW: $FF in the first place, and a block move over itself that carries it through 99 places; the count of
 * tracks in the list and the place are zeroed.
 * WAITS: no.
 * Entry: X, Y (pushed by the block move). Exit: A $FF, N 1, Z 0. X, Y, C, V kept.
 */
Held player_program_clear_list(Held held)
{
    held.a = NO_TRACK;
    WR8(CPLAYER->program[0], held.a);
    tii(held, ADDR_OF(CPLAYER->program), ADDR_OF(CPLAYER->program[1]), PROGRAM_BYTES - 2);
    WR8(CZP->program_at, 0);
    WR8(CZP->program_count, 0);
    return held;
}

HELD_ABI(player_program_clear_list)

/*
 * @card 04:4ECA player_read_toc
 * WHAT IT DOES: Reads where every track starts, and the disc's length, into CardPlayerToc.
 * HOW: cd_dinfo for each track number from the first to the last, four bytes apart through the pointer at
 * _BX; then CardDiscLength after the last track's entry.
 * WAITS: through cd_dinfo.
 * Entry: X (passed on to cd_dinfo). Exit: A the length's last byte and N and Z from it, Y 6, C 1; X, V as
 * the loop leaves them.
 */
Held player_read_toc(Held held)
{
    uint8_t track;

    WR8(CZP->b.lo, (uint8_t)ADDR_OF(CPLAYER->toc));
    WR8(CZP->b.hi, (uint8_t)(ADDR_OF(CPLAYER->toc) >> 8));
    track = rd8(CardDiscFirstTrack);
    WR8(CZP->a.hi, track);
    for (;;) {
        Sum low;
        Sum high;

        WR8(CZP->a.lo, DISC_INFO_TRACK_START);
        held.a = DISC_INFO_TRACK_START;
        jsr_push(0x4EDE);
        held = held_after(held, cd_dinfo(held.a, held.x));
        jsr_pop();
        track = RD8(CZP->a.hi);
        if (track == rd8(CardDiscFirstTrack + 1)) {
            break;
        }
        jsr_push(0x4EE7);
        track = player_bcd_increment(track);
        jsr_pop();
        WR8(CZP->a.hi, track);
        low = add8(RD8(CZP->b.lo), TOC_ENTRY_BYTES, false);
        WR8(CZP->b.lo, low.value);
        high = add8(0, RD8(CZP->b.hi), low.carry);
        WR8(CZP->b.hi, high.value);
    }
    for (unsigned i = 0; i < TIME_BYTES; i++) {
        held.y = (uint8_t)(TOC_ENTRY_BYTES + i);
        held.a = RD8(CRAM->disc_length[i]);
        WR8_PTR_Y(CZP->b.lo, held.y, held.a);
    }
    return held;
}

HELD_ABI(player_read_toc)

/*
 * @card 04:4FBE player_clear_seconds
 * WHAT IT DOES: Starts the player's count of seconds again.
 * HOW: CardPlayerSeconds zeroed.
 * WAITS: no.
 * Entry: nothing. Exit: all registers and flags kept.
 */
void player_clear_seconds(void)
{
    WR8(CZP->seconds, 0);
}

void abi_player_clear_seconds(void)
{
    player_clear_seconds();
}
