/*
 * The card's CD player: repeating a span of the disc (its A-B repeat).
 *
 * CardPlayerSpan counts the button: 1 once the start is marked, 2 once the end is, when the play goes round.
 * The two places are disc times, with their tracks at CardPlayerRepeatFrom and CardPlayerRepeatTo.
 */
#include "player.h"

enum {
    WIDGET_INTRO_SCAN = 0x0D, WIDGET_REPEAT = 0x0E, WIDGET_SPAN = 0x0F, SPAN_STATES = 3, SPAN_STARTED = 1,
    WAIT_SECONDS = 4, MARK_FRAMES = 0x0A, PLAY_FRAMES = 0x0F, TIME_BYTES = 3
};

/* Two times of zero page made the operands of player_msf_subtract: from less taken. */
static Difference span_difference(Held *held, uint16_t from, uint16_t taken, uint16_t ret)
{
    Difference difference;

    tii(*held, from, ADDR_OF(CZP->time_from), TIME_BYTES);
    tii(*held, taken, ADDR_OF(CZP->time_result), TIME_BYTES);
    CALL(ret, difference = player_msf_subtract());
    held->a = difference.a;
    return difference;
}

/* From $4809: the end marked at the drive's position, the two put in order, and the span started. */
static Held end_span(Held held)
{
    bool swap;

    tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->span_to_time), TIME_BYTES);
    WR8(CZP->repeat_to, held.x);
    swap = held.x < RD8(CZP->repeat_from);
    if (swap) {
        held.a = RD8(CZP->repeat_from);
        WR8(CZP->repeat_to, held.a);
        WR8(CZP->repeat_from, held.x);
    } else {
        swap = span_difference(&held, ADDR_OF(CZP->span_to_time), ADDR_OF(CZP->span_from_time), 0x482F).negative;
    }
    if (swap) {
        tii(held, ADDR_OF(CZP->span_from_time), ADDR_OF(CZP->time_result), TIME_BYTES);
        tii(held, ADDR_OF(CZP->span_to_time), ADDR_OF(CZP->span_from_time), TIME_BYTES);
        tii(held, ADDR_OF(CZP->time_result), ADDR_OF(CZP->span_to_time), TIME_BYTES);
    }
    CALL(0x4849, held = player_show_track_marks(held));
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return held;
    }
    return player_restart_span(held);
}

/* From $47DA: the span button's state set to A and acted on. */
static Held set_span(Held held)
{
    WR8(CZP->span, held.a);
    held.x = held.a;
    CALL(0x47E2, held = player_widget_paint_index(WIDGET_SPAN, held.x));
    held.x = RD8(CZP->track);
    held.a = RD8(CZP->span);
    if (held.a == 0) {
        return player_clear_span();
    }
    if (held.a != SPAN_STARTED) {
        return end_span(held);
    }
    WR8(CZP->repeat_from, held.x);
    WR8(CZP->repeat, 0);
    CALL(0x47F5, held = player_widget_plain(WIDGET_REPEAT));
    WR8(CZP->intro_scan, 0);
    CALL(0x47FC, held = player_widget_plain(WIDGET_INTRO_SCAN));
    tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->span_from_time), TIME_BYTES);
    held.y = MARK_FRAMES;
    CALL(0x4808, held = player_wait_frames(held));
    return held;
}

/*
 * @card 04:47C2 player_command_span
 * WHAT IT DOES: The span button: marks the start, then the end, then drops the span.
 * HOW: Refused with a program or a shuffle. Stopped, only a complete span is dropped. Playing or paused,
 * CardPlayerSpan goes up and wraps at 3 and the button is painted to match: 1 marks the current track and the
 * drive's position as the start, turning repeat and the intro scan off; 2 marks the end; 0 clears.
 * WAITS: for frames and the drive.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_command_span(Held held)
{
    held.a = RD8(CZP->program_mode);
    held.a |= RD8(CZP->shuffle);
    if (held.a != 0) {
        return held;
    }
    CALL(0x47CB, held.a = player_busy_or_paused());
    if (held.a == 0) {
        if ((RD8(CZP->span) & 0x02) != 0) {
            return player_clear_span();
        }
        return held;
    }
    held.a = (uint8_t)(RD8(CZP->span) + 1);
    if (((uint8_t)(held.a - SPAN_STATES) & 0x80) == 0) {
        return player_span_off(held);
    }
    return set_span(held);
}

HELD_ABI(player_command_span)

/*
 * @card 04:47D9 player_span_off
 * WHAT IT DOES: Sets the span button back to off.
 * HOW: CardPlayerSpan 0, the button painted, then player_clear_span.
 * WAITS: for frames and the drive.
 * Entry: X, Y. Exit: as player_clear_span's.
 */
Held player_span_off(Held held)
{
    held.a = 0;
    return set_span(held);
}

HELD_ABI(player_span_off)

/*
 * @card 04:484F player_clear_span
 * WHAT IT DOES: Forgets the span and lets the play go on.
 * HOW: The button painted plain and both times zeroed. Playing: the play resumed and the squares redrawn.
 * Else, with a complete span and not paused, back to the disc's first track; then the squares redrawn.
 * CardPlayerSpan is cleared.
 * WAITS: through the drive.
 * Entry: nothing. Exit: as player_show_track_marks's.
 */
Held player_clear_span(void)
{
    Held held;

    CALL(0x4854, held = player_widget_plain(WIDGET_SPAN));
    WR8(CZP->span_from_time[0], 0);
    tii(held, ADDR_OF(CZP->span_from_time), ADDR_OF(CZP->span_from_time[1]), 2 * TIME_BYTES - 1);
    if ((RD8(CZP->playing) & 0x01) != 0) {
        WR8(CZP->span, 0);
        CALL(0x4865, held = player_resume_play(held));
        CALL(0x4868, held = player_show_track_marks(held));
        return held;
    }
    held.a = RD8(CZP->paused);
    if (held.a == 0 && (RD8(CZP->span) & 0x02) != 0) {
        WR8(CZP->span, 0);
        CALL(0x4875, held = player_stop_at_disc_start(held));
    }
    WR8(CZP->span, 0);
    CALL(0x487A, held = player_show_track_marks(held));
    return held;
}

void abi_player_clear_span(void)
{
    abi_leave(player_clear_span());
}

/*
 * @card 04:487B player_check_span_end
 * WHAT IT DOES: Goes back to the span's start when the play has left the span.
 * HOW: Only with a complete span: the drive's position less the start, then the end less the position; either
 * below zero goes to player_restart_span.
 * WAITS: as player_restart_span.
 * Entry: A, X, Y (pushed). Exit: as the path taken leaves them.
 */
Held player_check_span_end(Held held)
{
    if ((RD8(CZP->span) & 0x02) == 0) {
        return held;
    }
    if (!span_difference(&held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->span_from_time), 0x4890).negative) {
        if (!span_difference(&held, ADDR_OF(CZP->span_to_time), ADDR_OF(CZP->subq_disc_time), 0x48A3).negative) {
            return held;
        }
    }
    return player_restart_span(held);
}

HELD_ABI(player_check_span_end)

/*
 * @card 04:48A5 player_restart_span
 * WHAT IT DOES: Plays the span again from its start.
 * HOW: The seconds cleared, the play marked off and the drive sent to the start. With auto pause on, the
 * start's track is shown and blinked for four seconds. Then the play is resumed, and after 15 frames marked.
 * WAITS: through the drive, for frames, and with auto pause four seconds.
 * Entry: X, Y. Exit: as player_wait_frames's.
 */
Held player_restart_span(Held held)
{
    CALL(0x48A8, player_clear_seconds());
    WR8(CZP->playing, 0);
    CALL(0x48AC, held = player_seek_span_from(held));
    if ((RD8(CZP->auto_pause) & 0x01) != 0) {
        held.a = RD8(CZP->repeat_from);
        WR8(CZP->track, held.a);
        CALL(0x48B6, held = player_update_time(held));
        CALL(0x48B9, held = player_show_track_marks(held));
        SMB(CZP->blink_fields, 0);
        do {
            held.a = RD8(CZP->seconds);
        } while (((uint8_t)(held.a - WAIT_SECONDS) & 0x80) != 0);
        WR8(CZP->blink_fields, 0);
    }
    CALL(0x48C6, held = player_resume_play(held));
    held.y = PLAY_FRAMES;
    CALL(0x48CB, held = player_wait_frames(held));
    SMB(CZP->playing, 0);
    return held;
}

HELD_ABI(player_restart_span)
