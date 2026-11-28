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
    DISC_INFO_TRACK_START = 2, PROGRAM_BYTES = 100, TIME_BYTES = 3
};

/*
 * @card 04:4226 player_track_start_times
 * WHAT IT DOES: Fetches where the current track starts and where the track after it starts.
 * HOW: Nothing for a track not on the disc. player_toc_entry puts the track's start in
 * CardPlayerTrackStart, then the next number's in CardPlayerNextStart.
 * WAITS: no.
 * Entry: the track at CardPlayerTrack. Exit: out of range: A the track, C 1, N and Z from its compare.
 * Else as player_toc_entry's second call leaves them.
 */
Regs player_track_start_times(Regs r)
{
    lda(&r, RD8(CZP->track));
    jsr_push(0x422B);
    r = player_check_track(r);
    jsr_pop();
    if (r.c) {
        return r;
    }
    pha(&r);
    ldx(&r, (uint8_t)ADDR_OF(CZP->track_start));
    WR8(CZP->toc_target.lo, r.x);
    ldx(&r, 0x20);
    WR8(CZP->toc_target.hi, r.x);
    jsr_push(0x4239);
    r = player_toc_entry(r);
    jsr_pop();
    pla(&r);
    jsr_push(0x423D);
    r = player_bcd_increment(r);
    jsr_pop();
    ldx(&r, (uint8_t)ADDR_OF(CZP->next_start));
    WR8(CZP->toc_target.lo, r.x);
    ldx(&r, 0x20);
    WR8(CZP->toc_target.hi, r.x);
    jsr_push(0x4248);
    r = player_toc_entry(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_track_start_times)

/*
 * @card 04:4249 player_toc_entry
 * WHAT IT DOES: Copies where a track starts, three bytes, from the table of contents kept in RAM.
 * HOW: The track number made binary, less one, times four, indexes CardPlayerToc; from entry $31 on
 * the pointer is moved on $C4 bytes so that the index still fits a byte. The offsets in and out are kept
 * in zero page and loaded again for each byte.
 * WAITS: no.
 * Entry: A the track (packed decimal), the destination at CardPlayerTocTarget. Exit: A the third byte,
 * Y 2 and N and Z from it, X kept, C from the second shift, V from the arithmetic on the way.
 */
Regs player_toc_entry(Regs r)
{
    ldx(&r, (uint8_t)ADDR_OF(CPLAYER->toc));
    WR8(CZP->toc_pointer.lo, r.x);
    ldx(&r, (uint8_t)(ADDR_OF(CPLAYER->toc) >> 8));
    WR8(CZP->toc_pointer.hi, r.x);
    jsr_push(0x4254);
    bcd_to_binary(&r);
    jsr_pop();
    lda(&r, (uint8_t)(r.a - 1));
    compare(&r, r.a, TOC_FIRST_PAGE_ENTRIES);
    if (r.c) {
        r.c = true;
        sbc(&r, TOC_FIRST_PAGE_ENTRIES);
        pha(&r);
        r.c = false;
        lda(&r, RD8(CZP->toc_pointer.lo));
        adc(&r, TOC_SECOND_PAGE_OFFSET);
        WR8(CZP->toc_pointer.lo, r.a);
        lda(&r, RD8(CZP->toc_pointer.hi));
        adc(&r, 0);
        WR8(CZP->toc_pointer.hi, r.a);
        pla(&r);
    }
    asl_a(&r);
    asl_a(&r);
    WR8(CZP->toc_from_at, r.a);
    ldy(&r, r.a);
    WR8(CZP->toc_to_at, 0);
    for (unsigned i = 0; i < TIME_BYTES - 1; i++) {
        lda(&r, RD8_PTR_Y(CZP->toc_pointer.lo, r.y));
        (void)INC8(CZP->toc_from_at);
        ldy(&r, RD8(CZP->toc_to_at));
        WR8_PTR_Y(CZP->toc_target.lo, r.y, r.a);
        (void)INC8(CZP->toc_to_at);
        ldy(&r, RD8(CZP->toc_from_at));
    }
    lda(&r, RD8_PTR_Y(CZP->toc_pointer.lo, r.y));
    ldy(&r, RD8(CZP->toc_to_at));
    WR8_PTR_Y(CZP->toc_target.lo, r.y, r.a);
    return r;
}

PLAYER_ABI(player_toc_entry)

/*
 * @card 04:41BC player_take_digit_track
 * WHAT IT DOES: Makes the typed track number the current track, if the disc has it.
 * HOW: player_check_track on CardPlayerDigits; in range it is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: nothing. Exit: A the typed number; C 0 taken, C 1 not; N and Z from the check's compare.
 */
Regs player_take_digit_track(Regs r)
{
    lda(&r, RD8(CZP->digits));
    jsr_push(0x41C0);
    r = player_check_track(r);
    jsr_pop();
    if (r.c) {
        return r;
    }
    WR8(CZP->track, r.a);
    r.c = false;
    return r;
}

PLAYER_ABI(player_take_digit_track)

/*
 * @card 04:41C6 player_check_track
 * WHAT IT DOES: Tells whether the disc has a track of the number in A.
 * HOW: Below CardDiscFirstTrack or above the last track (the byte after it) gives C set.
 * WAITS: no.
 * Entry: A. Exit: C 0 in range, C 1 not; N and Z from the last compare. A, X, Y, V kept.
 */
Regs player_check_track(Regs r)
{
    compare(&r, r.a, rd8(CardDiscFirstTrack));
    if (r.c) {
        compare(&r, r.a, rd8(CardDiscFirstTrack + 1));
        if (r.z || !r.c) {
            r.c = false;
            return r;
        }
    }
    r.c = true;
    return r;
}

PLAYER_ABI(player_check_track)

/*
 * @card 04:41D6 player_check_repeat_span
 * WHAT IT DOES: Tells whether the track in A lies in the span being repeated.
 * HOW: Below CardPlayerRepeatFrom or above CardPlayerRepeatTo gives C set.
 * WAITS: no.
 * Entry: A. Exit: C 0 inside, C 1 outside; N and Z from the last compare. A, X, Y, V kept.
 */
Regs player_check_repeat_span(Regs r)
{
    compare(&r, r.a, RD8(CZP->repeat_from));
    if (r.c) {
        compare(&r, r.a, RD8(CZP->repeat_to));
        if (r.z || !r.c) {
            r.c = false;
            return r;
        }
    }
    r.c = true;
    return r;
}

PLAYER_ABI(player_check_repeat_span)

/*
 * @card 04:4590 player_program_next
 * WHAT IT DOES: Moves on in the program list and takes the track there, going back to its start at its end.
 * HOW: The place goes up while it is below CardPlayerProgramLast; at the last place, or on an entry of $FF,
 * it becomes 0. The entry is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: A the track, Y the place; C 1 when it went back to the start, else 0; N and
 * Z from the load, or from the compare with $FF when the place went up. X, V kept.
 */
Regs player_program_next(Regs r)
{
    bool wrap;

    ldy(&r, RD8(CZP->program_at));
    compare(&r, r.y, RD8(CZP->program_last));
    wrap = r.c;
    for (;;) {
        if (wrap) {
            ldy(&r, 0);
            r.c = true;
        } else {
            ldy(&r, (uint8_t)(r.y + 1));
        }
        WR8(CZP->program_at, r.y);
        lda(&r, RD8_IDX(COL(CPLAYER->program), r.y));
        if (r.c) {
            break;
        }
        compare(&r, r.a, NO_TRACK);
        if (!r.z) {
            break;
        }
        wrap = true;
    }
    WR8(CZP->track, r.a);
    return r;
}

PLAYER_ABI(player_program_next)

/*
 * @card 04:45A9 player_program_previous
 * WHAT IT DOES: Moves back in the program list, if not at its start, and takes the track there.
 * HOW: The place goes down by one unless it is 0; the entry is stored at CardPlayerTrack.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: A the track and N and Z from it, Y the place. X, C, V kept.
 */
Regs player_program_previous(Regs r)
{
    ldy(&r, RD8(CZP->program_at));
    if (!r.z) {
        ldy(&r, (uint8_t)(r.y - 1));
        WR8(CZP->program_at, r.y);
    }
    lda(&r, RD8_IDX(COL(CPLAYER->program), r.y));
    WR8(CZP->track, r.a);
    return r;
}

PLAYER_ABI(player_program_previous)

/*
 * @card 04:4C77 player_position_to_track_start
 * WHAT IT DOES: Sets the drive's position, as the player shows it, to the start of the current track.
 * HOW: CardPlayerTrackStart copied over the disc time of cd_subq's answer; the time within the track zeroed.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: all registers and flags kept.
 */
Regs player_position_to_track_start(Regs r)
{
    tii(&r, ADDR_OF(CZP->track_start), ADDR_OF(CZP->subq_disc_time), TIME_BYTES);
    WR8(CZP->subq_track_time[0], 0);
    WR8(CZP->subq_track_time[1], 0);
    WR8(CZP->subq_track_time[2], 0);
    return r;
}

PLAYER_ABI(player_position_to_track_start)

/*
 * @card 04:4C85 player_busy_or_paused
 * WHAT IT DOES: Tells whether a play is on, paused or not.
 * HOW: CardPlayerPlaying OR CardPlayerPaused.
 * WAITS: no.
 * Entry: nothing. Exit: A the two ORed, N and Z from it. X, Y, C, V kept.
 */
Regs player_busy_or_paused(Regs r)
{
    lda(&r, RD8(CZP->playing));
    lda(&r, (uint8_t)(r.a | RD8(CZP->paused)));
    return r;
}

PLAYER_ABI(player_busy_or_paused)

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
Regs player_msf_length(Regs r)
{
    tii(&r, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_result), TIME_BYTES);
    if ((RD8(CZP->time_mode) & 0x01) == 0) {
        tii(&r, ADDR_OF(CZP->next_start), ADDR_OF(CZP->time_from), TIME_BYTES);
        return player_msf_subtract(r);
    }
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        lda(&r, RD8(CZP->program_mode));
        if (!r.z) {
            return player_msf_program_remaining(r);
        }
    }
    return player_msf_remaining_of_disc(r);
}

PLAYER_ABI(player_msf_length)

/*
 * @card 04:4D80 player_msf_program_remaining
 * WHAT IT DOES: Takes the program's elapsed time from the program's total.
 * HOW: player_program_elapsed_time leaves the elapsed time at CardPlayerTimeResult; the total at
 * CardPlayerTimeSum is what it is taken from.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as player_msf_subtract's.
 */
Regs player_msf_program_remaining(Regs r)
{
    jsr_push(0x4D83);
    r = player_program_elapsed_time(r);
    jsr_pop();
    tii(&r, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_from), TIME_BYTES);
    return player_msf_subtract(r);
}

PLAYER_ABI(player_msf_program_remaining)

/*
 * @card 04:4D8C player_msf_remaining_of_disc
 * WHAT IT DOES: Takes the time at CardPlayerTimeResult from the disc's length.
 * HOW: CardDiscLength copied to CardPlayerTimeFrom, then player_msf_subtract.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: as player_msf_subtract's.
 */
Regs player_msf_remaining_of_disc(Regs r)
{
    tii(&r, ADDR_OF(CRAM->disc_length), ADDR_OF(CZP->time_from), TIME_BYTES);
    return player_msf_subtract(r);
}

PLAYER_ABI(player_msf_remaining_of_disc)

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
Regs player_msf_subtract(Regs r)
{
    lda(&r, RD8(CZP->time_from[2]));
    r.c = true;
    sbc_decimal(&r, RD8(CZP->time_result[2]));
    WR8(CZP->time_result[2], r.a);
    if (!r.c) {
        adc_decimal(&r, LAST_FRAME_AND_ONE);
        WR8(CZP->time_result[2], r.a);
        lda(&r, RD8(CZP->time_result[1]));
        r.c = false;
        adc_decimal(&r, 1);
        WR8(CZP->time_result[1], r.a);
    }
    lda(&r, RD8(CZP->time_from[1]));
    r.c = true;
    sbc_decimal(&r, RD8(CZP->time_result[1]));
    WR8(CZP->time_result[1], r.a);
    if (!r.c) {
        adc_decimal(&r, SECONDS_AND_ONE);
        WR8(CZP->time_result[1], r.a);
        lda(&r, RD8(CZP->time_result[0]));
        r.c = false;
        adc_decimal(&r, 1);
        WR8(CZP->time_result[0], r.a);
    }
    lda(&r, RD8(CZP->time_from[0]));
    r.c = true;
    sbc_decimal(&r, RD8(CZP->time_result[0]));
    WR8(CZP->time_result[0], r.a);
    r.c = !r.c;
    return r;
}

PLAYER_ABI(player_msf_subtract)

/*
 * @card 04:4DCB player_program_total_time
 * WHAT IT DOES: Adds up the lengths of every track in the program.
 * HOW: The sum zeroed, then player_program_sum_times over CardPlayerProgramLast + 1 places.
 * WAITS: no.
 * Entry: CardPlayerProgramLast. Exit: as player_program_sum_times's.
 */
Regs player_program_total_time(Regs r)
{
    WR8(CZP->time_sum[0], 0);
    WR8(CZP->time_sum[1], 0);
    WR8(CZP->time_sum[2], 0);
    ldx(&r, RD8(CZP->program_last));
    ldx(&r, (uint8_t)(r.x + 1));
    return player_program_sum_times(r);
}

PLAYER_ABI(player_program_total_time)

/*
 * @card 04:4DD4 player_program_sum_times
 * WHAT IT DOES: Adds the lengths of the first X tracks of the program to the sum.
 * HOW: From place 0, each entry that is neither 0 nor $FF has its length found and added; X counts the places
 * down, so 0 means 256.
 * WAITS: no.
 * Entry: X, the sum at CardPlayerTimeSum. Exit: X 0, Y the places gone through, Z 1, N 0.
 */
Regs player_program_sum_times(Regs r)
{
    ldy(&r, 0);
    do {
        lda(&r, RD8_IDX(COL(CPLAYER->program), r.y));
        if (!r.z) {
            compare(&r, r.a, NO_TRACK);
            if (!r.z) {
                phx(&r);
                phy(&r);
                jsr_push(0x4DE2);
                r = player_track_length(r);
                jsr_pop();
                jsr_push(0x4DE5);
                r = player_msf_add_to_sum(r);
                jsr_pop();
                ply(&r);
                plx(&r);
            }
        }
        ldy(&r, (uint8_t)(r.y + 1));
        ldx(&r, (uint8_t)(r.x - 1));
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_program_sum_times)

/*
 * @card 04:4DEC player_track_length
 * WHAT IT DOES: Works out how long a track is.
 * HOW: The time zeroed; for a track on the disc, its start goes to CardPlayerTimeResult and the next track's to
 * CardPlayerTimeFrom, and one is taken from the other.
 * WAITS: no.
 * Entry: A the track. Exit: the length at CardPlayerTimeResult. Out of range: A kept, C 1. Else as
 * player_msf_subtract leaves them.
 */
Regs player_track_length(Regs r)
{
    WR8(CZP->time_result[0], 0);
    WR8(CZP->time_result[1], 0);
    WR8(CZP->time_result[2], 0);
    jsr_push(0x4DF5);
    r = player_check_track(r);
    jsr_pop();
    if (r.c) {
        return r;
    }
    pha(&r);
    ldx(&r, (uint8_t)ADDR_OF(CZP->time_result));
    WR8(CZP->toc_target.lo, r.x);
    ldx(&r, 0x20);
    WR8(CZP->toc_target.hi, r.x);
    jsr_push(0x4E03);
    r = player_toc_entry(r);
    jsr_pop();
    pla(&r);
    ldx(&r, (uint8_t)ADDR_OF(CZP->time_from));
    WR8(CZP->toc_target.lo, r.x);
    ldx(&r, 0x20);
    WR8(CZP->toc_target.hi, r.x);
    jsr_push(0x4E0F);
    r = player_bcd_increment(r);
    jsr_pop();
    jsr_push(0x4E12);
    r = player_toc_entry(r);
    jsr_pop();
    jsr_push(0x4E15);
    r = player_msf_subtract(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_track_length)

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
Regs player_program_elapsed_time(Regs r)
{
    tii(&r, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_saved), TIME_BYTES);
    WR8(CZP->time_sum[0], 0);
    WR8(CZP->time_sum[1], 0);
    WR8(CZP->time_sum[2], 0);
    ldx(&r, RD8(CZP->program_at));
    if (!r.z) {
        jsr_push(0x4E29);
        r = player_program_sum_times(r);
        jsr_pop();
    }
    tii(&r, ADDR_OF(CZP->subq_track_time), ADDR_OF(CZP->time_result), TIME_BYTES);
    lda(&r, RD8(CZP->subq_index));
    if (r.z) {
        tii(&r, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_from), TIME_BYTES);
        tii(&r, ADDR_OF(CZP->track_start), ADDR_OF(CZP->time_result), TIME_BYTES);
        jsr_push(0x4E45);
        r = player_msf_subtract(r);
        jsr_pop();
        if (r.c) {
            WR8(CZP->time_result[0], 0);
            WR8(CZP->time_result[1], 0);
            WR8(CZP->time_result[2], 0);
        }
    }
    jsr_push(0x4E4F);
    r = player_msf_add_to_sum(r);
    jsr_pop();
    tii(&r, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_result), TIME_BYTES);
    tii(&r, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_sum), TIME_BYTES);
    return r;
}

PLAYER_ABI(player_program_elapsed_time)

/*
 * @card 04:4E5E player_msf_add_to_sum
 * WHAT IT DOES: Adds the time at CardPlayerTimeResult to the sum at CardPlayerTimeSum.
 * HOW: In decimal, frames, seconds, minutes. A carry out of frames (past 74) or seconds (past 59) is added
 * to the next amount of CardPlayerTimeResult itself, which is therefore changed.
 * WAITS: no (the decimal flag is set inside).
 * Entry: the two times. Exit: A the sum's minutes, N and Z from it, C from the last addition. X, Y, V kept.
 */
Regs player_msf_add_to_sum(Regs r)
{
    bool carried;

    lda(&r, RD8(CZP->time_sum[2]));
    r.c = false;
    adc_decimal(&r, RD8(CZP->time_result[2]));
    WR8(CZP->time_sum[2], r.a);
    carried = r.c;
    if (carried) {
        r.c = false;
        adc_decimal(&r, FRAMES_CARRY_FIX);
        WR8(CZP->time_sum[2], r.a);
    } else {
        compare(&r, r.a, LAST_FRAME_AND_ONE);
        carried = r.c;
        if (carried) {
            r.c = true;
            sbc_decimal(&r, LAST_FRAME_AND_ONE);
            WR8(CZP->time_sum[2], r.a);
        }
    }
    if (carried) {
        lda(&r, RD8(CZP->time_result[1]));
        r.c = false;
        adc_decimal(&r, 1);
        WR8(CZP->time_result[1], r.a);
    }
    lda(&r, RD8(CZP->time_sum[1]));
    r.c = false;
    adc_decimal(&r, RD8(CZP->time_result[1]));
    WR8(CZP->time_sum[1], r.a);
    carried = r.c;
    if (carried) {
        r.c = false;
        adc_decimal(&r, SECONDS_CARRY_FIX);
        WR8(CZP->time_sum[1], r.a);
    } else {
        compare(&r, r.a, SECONDS_AND_ONE);
        carried = r.c;
        if (carried) {
            r.c = true;
            sbc_decimal(&r, SECONDS_AND_ONE);
            WR8(CZP->time_sum[1], r.a);
        }
    }
    if (carried) {
        lda(&r, RD8(CZP->time_result[0]));
        r.c = false;
        adc_decimal(&r, 1);
        WR8(CZP->time_result[0], r.a);
    }
    lda(&r, RD8(CZP->time_sum[0]));
    r.c = false;
    adc_decimal(&r, RD8(CZP->time_result[0]));
    WR8(CZP->time_sum[0], r.a);
    return r;
}

PLAYER_ABI(player_msf_add_to_sum)

/*
 * @card 04:4EA8 player_bcd_increment
 * WHAT IT DOES: Adds one to a packed decimal byte.
 * HOW: ADC #1 with the decimal flag set.
 * WAITS: no (the decimal flag is set inside).
 * Entry: A. Exit: A one more, N, Z, C from the addition. X, Y, V kept.
 */
Regs player_bcd_increment(Regs r)
{
    r.c = false;
    adc_decimal(&r, 1);
    return r;
}

PLAYER_ABI(player_bcd_increment)

/*
 * @card 04:4EAE player_bcd_decrement
 * WHAT IT DOES: Takes one from a packed decimal byte.
 * HOW: SBC #1 with the decimal flag set.
 * WAITS: no (the decimal flag is set inside).
 * Entry: A. Exit: A one less, N, Z, C from the subtraction. X, Y, V kept.
 */
Regs player_bcd_decrement(Regs r)
{
    r.c = true;
    sbc_decimal(&r, 1);
    return r;
}

PLAYER_ABI(player_bcd_decrement)

/*
 * @card 04:4EB4 player_program_reload
 * WHAT IT DOES: Empties the program list and reads the disc's table of contents again.
 * HOW: player_program_clear_list, then player_read_toc.
 * WAITS: through cd_dinfo.
 * Entry: A, X, Y. Exit: as player_read_toc's.
 */
Regs player_program_reload(Regs r)
{
    jsr_push(0x4EB6);
    r = player_program_clear_list(r);
    jsr_pop();
    jsr_push(0x4EB8);
    r = player_read_toc(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_program_reload)

/*
 * @card 04:4EB9 player_program_clear_list
 * WHAT IT DOES: Empties the program list.
 * HOW: $FF in the first place, and a block move over itself that carries it through 99 places; the count of
 * tracks in the list and the place are zeroed.
 * WAITS: no.
 * Entry: X, Y (pushed by the block move). Exit: A $FF, N 1, Z 0. X, Y, C, V kept.
 */
Regs player_program_clear_list(Regs r)
{
    lda(&r, NO_TRACK);
    WR8(CPLAYER->program[0], r.a);
    tii(&r, ADDR_OF(CPLAYER->program), ADDR_OF(CPLAYER->program[1]), PROGRAM_BYTES - 2);
    WR8(CZP->program_at, 0);
    WR8(CZP->program_count, 0);
    return r;
}

PLAYER_ABI(player_program_clear_list)

/*
 * @card 04:4ECA player_read_toc
 * WHAT IT DOES: Reads where every track starts, and the disc's length, into CardPlayerToc.
 * HOW: cd_dinfo for each track number from the first to the last, four bytes apart through the pointer at
 * _BX; then CardDiscLength after the last track's entry.
 * WAITS: through cd_dinfo.
 * Entry: X (passed on to cd_dinfo). Exit: A the length's last byte and N and Z from it, Y 6, C 1; X, V as
 * the loop leaves them.
 */
Regs player_read_toc(Regs r)
{
    lda(&r, (uint8_t)ADDR_OF(CPLAYER->toc));
    WR8(CZP->b.lo, r.a);
    lda(&r, (uint8_t)(ADDR_OF(CPLAYER->toc) >> 8));
    WR8(CZP->b.hi, r.a);
    lda(&r, rd8(CardDiscFirstTrack));
    WR8(CZP->a.hi, r.a);
    for (;;) {
        lda(&r, DISC_INFO_TRACK_START);
        WR8(CZP->a.lo, r.a);
        jsr_push(0x4EDE);
        take(&r, cd_dinfo(r.a, r.x));
        jsr_pop();
        lda(&r, RD8(CZP->a.hi));
        compare(&r, r.a, rd8(CardDiscFirstTrack + 1));
        if (r.z) {
            break;
        }
        jsr_push(0x4EE7);
        r = player_bcd_increment(r);
        jsr_pop();
        WR8(CZP->a.hi, r.a);
        r.c = false;
        lda(&r, RD8(CZP->b.lo));
        adc(&r, TOC_ENTRY_BYTES);
        WR8(CZP->b.lo, r.a);
        lda(&r, 0);
        adc(&r, RD8(CZP->b.hi));
        WR8(CZP->b.hi, r.a);
    }
    ldy(&r, TOC_ENTRY_BYTES);
    lda(&r, RD8(CRAM->disc_length[0]));
    WR8_PTR_Y(CZP->b.lo, r.y, r.a);
    ldy(&r, (uint8_t)(r.y + 1));
    lda(&r, RD8(CRAM->disc_length[1]));
    WR8_PTR_Y(CZP->b.lo, r.y, r.a);
    ldy(&r, (uint8_t)(r.y + 1));
    lda(&r, RD8(CRAM->disc_length[2]));
    WR8_PTR_Y(CZP->b.lo, r.y, r.a);
    return r;
}

PLAYER_ABI(player_read_toc)

/*
 * @card 04:4FBE player_clear_seconds
 * WHAT IT DOES: Starts the player's count of seconds again.
 * HOW: CardPlayerSeconds zeroed.
 * WAITS: no.
 * Entry: nothing. Exit: all registers and flags kept.
 */
Regs player_clear_seconds(Regs r)
{
    WR8(CZP->seconds, 0);
    return r;
}

PLAYER_ABI(player_clear_seconds)
