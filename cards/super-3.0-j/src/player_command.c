/*
 * The card's CD player: what its buttons do, except the span's (player_span.c).
 *
 * A button's number is the command the vertical sync handler leaves in CardPlayerCommand; numbers $12 to $1B
 * are the digits 0 to 9. The routines that wait for a digit poll that byte.
 */
#include "player.h"

enum {
    WIDGET_PLAY = 0x00, WIDGET_PAUSE = 0x01, WIDGET_STOP = 0x02,
    WIDGET_TOTAL = 0x09, WIDGET_FADE = 0x0A, WIDGET_PROGRAM = 0x0B, WIDGET_INTRO_SCAN = 0x0D,
    WIDGET_REPEAT = 0x0E, WIDGET_PLAY_ORDER = 0x10, WIDGET_AUTO_PAUSE = 0x11,
    PLAY_ORDERS = 3, NO_TRACK = 0xFF, NO_COMMAND = 0xFF, FIRST_DIGIT_COMMAND = 0x12, DIGIT_COMMANDS_END = 0x1C,
    FADE_CD = 0x08, WAIT_SECONDS = 4, PLAY_FRAMES = 0x14, TIME_MODES_BIT = 0x04, PROGRAM_MAX = 99,
    PROGRAM_STOP = 0x00, SHOWN_STOP = 0xBC, PROGRAM_SHOWN_SECONDS = 3, DIGIT_SECONDS = 7,
    SCAN_WIDGET_BLINKED = 0x23, BLANKS = 0xBB, SCAN_DIGITS_FIRST = 0x10, SCAN_SECONDS_END = 0x60,
    INTRO_SECONDS = 0x09, PAD_I = 0x01, TIME_BYTES = 3
};

/* The seconds count is waited on until it reaches 4, compared as BMI does. */
static void wait_four_seconds(void)
{
    while (((uint8_t)(RD8(CZP->seconds) - WAIT_SECONDS) & 0x80) != 0) {
    }
}

/* From $4195: the digits forgotten, the seconds of a pause put back, and the play started. */
static Held start_playing(Held held)
{
    WR8(CZP->digit_time, 0);
    if ((RD8(CZP->paused) & 0x01) != 0) {
        held.a = RD8(CZP->paused_seconds);
        WR8(CZP->seconds, held.a);
    }
    CALL(0x41A0, held = player_start_play(held));
    WR8(CZP->paused, 0);
    WR8(CZP->subq_status, 0);
    WR8(CZP->blink_fields, 0);
    CALL(0x41A9, player_clear_seconds());
    SMB(CZP->playing, 0);
    held.y = PLAY_FRAMES;
    CALL(0x41B0, held = player_wait_frames(held));
    CALL(0x41B3, held = player_show_index_label());
    CALL(0x41B6, held = player_update_time(held));
    CALL(0x41BB, held = player_widget_light(WIDGET_PLAY));
    return held;
}

/*
 * @card 04:4163 player_play_current
 * WHAT IT DOES: Starts the play of the current track, or of the program's current place, or takes up a pause.
 * HOW: The squares redrawn and the pause button painted plain. Not paused: in a program the track is the
 * place's (nothing for $FF); no time is shown, the drive is sent to the track, and with auto pause on the
 * screen blinks the track until four seconds have gone. Then the play is started, marked in CardPlayerPlaying,
 * and after 20 frames the clock brought up to date and the play button lit.
 * WAITS: for frames, the drive, and with auto pause four seconds.
 * Entry: X, Y. Exit: as player_widget_light's; or, on an empty place, A $FF and Y the place.
 */
Held player_play_current(Held held)
{
    CALL(0x4166, held = player_show_track_marks(held));
    CALL(0x416B, held = player_widget_plain(WIDGET_PAUSE));
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return start_playing(held);
    }
    if ((RD8(CZP->program_mode) & 0x02) != 0) {
        held.y = RD8(CZP->program_at);
        held.a = RD8_IDX(COL(CPLAYER->program), held.y);
        if (held.a == NO_TRACK) {
            return held;
        }
        WR8(CZP->track, held.a);
        CALL(0x417F, held = player_show_track_marks(held));
    }
    CALL(0x4182, held = player_show_no_time(held));
    CALL(0x4185, player_clear_seconds());
    WR8(CZP->blink, 0);
    SMB(CZP->blink_fields, 0);
    CALL(0x418C, held = player_seek_track(held));
    if ((RD8(CZP->auto_pause) & 0x01) != 0) {
        wait_four_seconds();
        held.a = RD8(CZP->seconds);
    }
    return start_playing(held);
}

HELD_ABI(player_play_current)

/*
 * @card 04:435D player_command_stop
 * WHAT IT DOES: The stop button.
 * HOW: The button painted lit and the index label put back, then player_stop.
 * WAITS: through the drive.
 * Entry: nothing. Exit: as player_stop's.
 */
Held player_command_stop(void)
{
    Held held;

    CALL(0x4362, held = player_widget_light(WIDGET_STOP));
    CALL(0x4365, held = player_show_index_label());
    return player_stop(held);
}

void abi_player_command_stop(void)
{
    abi_leave(player_command_stop());
}

/* From $43B9: the track's times fetched, the clock brought up to date and the stop button painted plain. */
static Held stopped(Held held)
{
    CALL(0x43BC, held = player_track_start_times(held));
    CALL(0x43BF, held = player_update_time(held));
    WR8(CZP->blink_fields, 0);
    CALL(0x43C6, held = player_widget_plain(WIDGET_STOP));
    return held;
}

/* From $43A3: stopped on the track in A. */
static Held stop_on(Held held)
{
    WR8(CZP->track, held.a);
    WR8(CZP->shown_track, held.a);
    SMB(CZP->blink_fields, 0);
    WR8(CZP->paused, 0);
    CALL(0x43AE, held = player_show_no_time(held));
    CALL(0x43B0, held = player_clear_modes());
    CALL(0x43B3, held = player_show_track_marks(held));
    if ((RD8(CZP->span) & 0x02) == 0) {
        CALL(0x43B9, held = player_seek_track(held));
    }
    return stopped(held);
}

/*
 * @card 04:4365 player_stop
 * WHAT IT DOES: Stops the play and goes back to its start.
 * HOW: The pause button painted plain and the end of program flag put right. Neither playing nor paused, only the
 * times and the clock. Else, playing, the play marked off and the drive paused. Then back to: the span's
 * first track, the drive sent to the span's start and paused; else the program's first place, or the disc's
 * first track. The modes are cleared and the squares redrawn.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as player_widget_plain's.
 */
Held player_stop(Held held)
{
    CALL(0x436A, held = player_widget_plain(WIDGET_PAUSE));
    CALL(0x436D, held = player_end_program_flag(held));
    if ((RD8(CZP->paused) & 0x01) == 0) {
        if ((RD8(CZP->playing) & 0x01) == 0) {
            return stopped(held);
        }
        CALL(0x4376, held = player_clear_playing());
        WR8(CZP->paused, 0);
        CALL(0x437B, held = held_after(held, cd_pause(held.x)));
        CALL(0x437E, held = player_drive_result(held));
    }
    if ((RD8(CZP->span) & 0x02) != 0) {
        CALL(0x4384, held = player_seek_span_from(held));
        CALL(0x4387, held = held_after(held, cd_pause(held.x)));
        CALL(0x438A, held = player_drive_result(held));
        held.a = RD8(CZP->repeat_from);
        return stop_on(held);
    }
    if ((RD8(CZP->program_mode) & 0x02) != 0) {
        held.a = 1;
        WR8(CZP->program_mode, held.a);
    }
    WR8(CZP->program_at, 0);
    held.a = RD8(CZP->program_mode);
    if (held.a != 0) {
        held.a = RD8(CPLAYER->program[0]);
        return stop_on(held);
    }
    return player_stop_at_disc_start(held);
}

HELD_ABI(player_stop)

/*
 * @card 04:43A0 player_stop_at_disc_start
 * WHAT IT DOES: Stops on the disc's first track.
 * HOW: The first track becomes the current and the shown one, paused is cleared, the modes cleared, the squares
 * redrawn, the drive sent there unless a span is repeated, and the clock brought up to date.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as player_widget_plain's.
 */
Held player_stop_at_disc_start(Held held)
{
    held.a = rd8(CardDiscFirstTrack);
    return stop_on(held);
}

HELD_ABI(player_stop_at_disc_start)

/*
 * @card 04:46F0 player_command_fade
 * WHAT IT DOES: The fade out button.
 * HOW: Only while playing, with no intro scan, no span and no fade under way: CardPlayerFading set, the button
 * lit, cd_fade with 8, and the fade's seconds counted from 0.
 * WAITS: no.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_command_fade(Held held)
{
    if ((RD8(CZP->intro_scan) & 0x01) != 0) {
        return held;
    }
    if ((RD8(CZP->playing) & 0x01) == 0) {
        return held;
    }
    held.a = RD8(CZP->span);
    if (held.a != 0) {
        return held;
    }
    held.a = RD8(CZP->fading);
    if (held.a != 0) {
        return held;
    }
    held.a ^= 0x01;
    WR8(CZP->fading, held.a);
    CALL(0x4707, held = player_widget_light(WIDGET_FADE));
    CALL(0x470C, held.a = cd_fade(FADE_CD));
    WR8(CPLAYER->fade_seconds, 0);
    return held;
}

HELD_ABI(player_command_fade)

/*
 * @card 04:4777 player_command_play_order
 * WHAT IT DOES: The play order button: the order goes round normal and the two shuffles.
 * HOW: Only with no program, and nothing playing or paused. A span is cleared first, repeat set and its lamp
 * lit. CardPlayerShuffle counts 0 to 2; a shuffle turns auto pause off. The button is painted in the palette
 * of the order and the program list emptied.
 * WAITS: no.
 * Entry: X, Y. Exit: as player_program_clear_list's, or as the test that refused.
 */
Held player_command_play_order(Held held)
{
    held.a = RD8(CZP->program_mode);
    if (held.a != 0) {
        return held;
    }
    CALL(0x477E, held.a = player_busy_or_paused());
    if (held.a != 0) {
        return held;
    }
    held.a = RD8(CZP->span);
    if (held.a != 0) {
        CALL(0x4787, held = player_clear_span());
        SMB(CZP->repeat, 0);
        CALL(0x478E, held = player_widget_light(WIDGET_REPEAT));
    }
    held.a = (uint8_t)(RD8(CZP->shuffle) + 1);
    if (((uint8_t)(held.a - PLAY_ORDERS) & 0x80) == 0) {
        held.a = 0;
    }
    WR8(CZP->shuffle, held.a);
    held.x = held.a;
    if (held.x != 0) {
        push8(held.x);
        WR8(CZP->auto_pause, 0);
        CALL(0x47A3, held = player_widget_plain(WIDGET_AUTO_PAUSE));
        held.x = pull8();
    }
    CALL(0x47A9, held = player_widget_paint_index(WIDGET_PLAY_ORDER, held.x));
    CALL(0x47AC, held = player_program_clear_list(held));
    return held;
}

HELD_ABI(player_command_play_order)

/*
 * @card 04:47AD player_command_repeat
 * WHAT IT DOES: The repeat button.
 * HOW: With a span, player_clear_span and no more. Else bit 0 of CardPlayerRepeat flips and the button is
 * painted to match.
 * WAITS: no.
 * Entry: X, Y. Exit: as the call's.
 */
Held player_command_repeat(Held held)
{
    held.a = RD8(CZP->span);
    if (held.a != 0) {
        CALL(0x47B4, held = player_clear_span());
        return held;
    }
    held.a = (uint8_t)(RD8(CZP->repeat) ^ 0x01);
    WR8(CZP->repeat, held.a);
    held.x = held.a;
    CALL(0x47C1, held = player_widget_paint_index(WIDGET_REPEAT, held.x));
    return held;
}

HELD_ABI(player_command_repeat)

/*
 * @card 04:48E0 player_command_intro_scan
 * WHAT IT DOES: The intro scan button: turns the scan on or off, and when turned on while stopped asks how
 * many seconds of each track to play.
 * HOW: CardPlayerIntroScan flips and the button is painted. On: a span is cleared; stopped with no program the
 * disc's squares are marked from its first track. Stopped, the button is lit, the time field shows 10 and
 * player_type_scan_length takes two digits; two typed digits are then held until a button is pressed. A value
 * of 0, or above 60, starts again (so turning the scan off); else CardPlayerIntroSeconds is one less. Off, or
 * playing, the length is 9.
 * WAITS: for the digits.
 * Entry: nothing. Exit: A the length stored; X, Y as the path left them.
 */
Held player_command_intro_scan(void)
{
    Held held;

    for (;;) {
        ScanDigits entry;
        Decremented less;

        held.x = (uint8_t)(RD8(CZP->intro_scan) ^ 0x01);
        WR8(CZP->intro_scan, held.x);
        CALL(0x48EC, held = player_widget_paint_index(WIDGET_INTRO_SCAN, held.x));
        held.a = RD8(CZP->intro_scan);
        if (held.a == 0) {
            break;
        }
        CALL(0x48F3, held = player_clear_span());
        CALL(0x48F6, held.a = player_busy_or_paused());
        if (held.a == 0) {
            held.a = RD8(CZP->program_mode);
            if (held.a == 0) {
                push8(RD8(CZP->track));
                held.a = rd8(CardDiscFirstTrack);
                WR8(CZP->track, held.a);
                CALL(0x4907, held = player_mark_disc_tracks(held));
                held.a = pull8();
                WR8(CZP->track, held.a);
            }
        }
        SMB(CZP->intro_scan, 0);
        CALL(0x490F, held.a = player_busy_or_paused());
        if (held.a != 0) {
            break;
        }
        CALL(0x4916, held = player_widget_light(WIDGET_INTRO_SCAN));
        WR8(CZP->shown_minutes, BLANKS);
        held.a = SCAN_DIGITS_FIRST;
        WR8(CZP->shown_seconds, held.a);
        CALL(0x4920, entry = player_type_scan_length(held));
        held = entry.held;
        if (entry.typed) {
            WR8(CPLAYER->pressed, 0);
            do {
                held.a = RD8(CPLAYER->pressed);
            } while (held.a == 0);
        }
        held.a = RD8(CZP->shown_seconds);
        if (held.a == 0) {
            continue;
        }
        CALL(0x4931, less = player_bcd_decrement(held.a));
        held.a = less.value;
        if (held.a >= SCAN_SECONDS_END) {
            continue;
        }
        WR8(CZP->intro_seconds, held.a);
        return held;
    }
    held.a = INTRO_SECONDS;
    WR8(CZP->intro_seconds, held.a);
    return held;
}

void abi_player_command_intro_scan(void)
{
    abi_leave(player_command_intro_scan());
}

/*
 * @card 04:493D player_type_scan_length
 * WHAT IT DOES: Takes two digits into the seconds field.
 * HOW: The seconds field blinks and the number buttons are shown; each digit command shifts into
 * CardPlayerShownSeconds. After two the buttons are put away. Any other command ends the entry at once,
 * leaving the buttons shown.
 * WAITS: for the buttons, on the vertical sync handler.
 * Entry: A, X, Y (pushed). Exit: C 0 two digits typed, C 1 not; the rest as player_blink_stop leaves them.
 */
ScanDigits player_type_scan_length(Held held)
{
    ScanDigits entry;

    WR8(CZP->blink_widget, SCAN_WIDGET_BLINKED);
    held.a = NO_COMMAND;
    WR8(CZP->command, held.a);
    CALL(0x4948, held = player_numbers_show(held));
    WR8(CZP->second_digit, 0);
    do {
        do {
            held.a = RD8(CZP->command);
        } while (held.a == NO_COMMAND);
        if (held.a < FIRST_DIGIT_COMMAND || held.a >= DIGIT_COMMANDS_END) {
            CALL(0x497F, held = player_blink_stop());
            entry.held = held;
            entry.typed = false;
            return entry;
        }
        WR8(CZP->digit, (uint8_t)(held.a - FIRST_DIGIT_COMMAND));
        held.a = (uint8_t)(RD8(CZP->shown_seconds) << 4);
        held.a = (uint8_t)(held.a + RD8(CZP->digit));
        WR8(CZP->shown_seconds, held.a);
        WR8(CZP->command, NO_COMMAND);
        held.a = (uint8_t)(RD8(CZP->second_digit) ^ 0x01);
        WR8(CZP->second_digit, held.a);
    } while (held.a != 0);
    CALL(0x4977, held = player_numbers_hide());
    CALL(0x497A, held = player_blink_stop());
    entry.held = held;
    entry.typed = true;
    return entry;
}

void abi_player_type_scan_length(void)
{
    ScanDigits entry = player_type_scan_length(abi_held());

    abi_leave(entry.held);
    abi_flag(P_C, !entry.typed);
}

/*
 * @card 04:4981 player_command_time_mode
 * WHAT IT DOES: The time display button: goes to the next of the four time modes.
 * HOW: Stopped with a program, player_show_total_with_track instead. Else the lamps are put out,
 * CardPlayerTimeMode goes up and wraps at 4, its lamp is lit, the clock is brought up to date (from the drive
 * while playing), and with a program its total time worked out again.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as the last call's.
 */
Held player_command_time_mode(Held held)
{
    CALL(0x4984, held.a = player_busy_or_paused());
    if (held.a == 0 && (RD8(CZP->program_mode) & 0x01) != 0) {
        return player_show_total_with_track();
    }
    CALL(0x498B, held = player_hide_time_mode());
    (void)INC8(CZP->time_mode);
    if ((RD8(CZP->time_mode) & TIME_MODES_BIT) != 0) {
        WR8(CZP->time_mode, 0);
    }
    CALL(0x4994, held = player_show_time_mode());
    held.a = RD8(CZP->playing);
    if (held.a != 0) {
        CALL(0x499B, held = player_update_time(held));
    } else {
        CALL(0x49A0, held = player_show_time(held));
    }
    held.a = RD8(CZP->program_mode);
    if (held.a != 0) {
        CALL(0x49A7, held = player_program_total_time(held));
    }
    return held;
}

HELD_ABI(player_command_time_mode)

/*
 * @card 04:49C0 player_show_total_with_track
 * WHAT IT DOES: While button I is held, shows what the program's total would be with the shown track added.
 * HOW: The button lit; the shown track's length added to a total kept aside in CardPlayerTimeSaved, the sum
 * shown and the total put back; once I is let go the old total is shown, the colon cleared and the button
 * painted plain.
 * WAITS: for button I to be let go.
 * Entry: nothing. Exit: as player_widget_plain's.
 */
Held player_show_total_with_track(void)
{
    Held held;

    CALL(0x49C5, held = player_widget_light(WIDGET_TOTAL));
    held.a = RD8(CZP->shown_track);
    CALL(0x49CA, held = player_track_length(held));
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->time_saved), TIME_BYTES);
    CALL(0x49D4, held.a = player_msf_add_to_sum());
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->shown_minutes), TIME_BYTES);
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_sum), TIME_BYTES);
    do {
        held.a = (uint8_t)(RD8(CRAM->pad_now[0]) & PAD_I);
    } while (held.a != 0);
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->shown_minutes), TIME_BYTES);
    WR8(CZP->colon_shown, 0);
    CALL(0x49F7, held = player_widget_plain(WIDGET_TOTAL));
    return held;
}

void abi_player_show_total_with_track(void)
{
    abi_leave(player_show_total_with_track());
}

/*
 * @card 04:49F8 player_command_auto_pause
 * WHAT IT DOES: The auto pause button.
 * HOW: Nothing in a shuffle. Else bit 0 of CardPlayerAutoPause flips and the button is painted to match.
 * WAITS: no.
 * Entry: X, Y. Exit: as player_widget_paint_index's, or A the shuffle.
 */
Held player_command_auto_pause(Held held)
{
    held.a = RD8(CZP->shuffle);
    if (held.a != 0) {
        return held;
    }
    held.a = (uint8_t)(RD8(CZP->auto_pause) ^ 0x01);
    WR8(CZP->auto_pause, held.a);
    held.x = held.a;
    CALL(0x4A08, held = player_widget_paint_index(WIDGET_AUTO_PAUSE, held.x));
    return held;
}

HELD_ABI(player_command_auto_pause)

/* From $4B18: the entry refused; stopped, the disc's first track becomes the current one. */
static Held refuse_entry(Held held)
{
    CALL(0x4B1B, held.a = player_busy_or_paused());
    if (held.a != 0) {
        return held;
    }
    held.a = rd8(CardDiscFirstTrack);
    WR8(CZP->track, held.a);
    return held;
}

/*
 * @card 04:4AC9 player_command_program_add
 * WHAT IT DOES: The button that adds to the program: the shown track, or with none shown a stop.
 * HOW: Refused in a shuffle, in a running program, and at 99 entries. A span is turned off first (and repeat
 * flipped). With CardPlayerShownTrack 0 a 0 is entered, shown as $BC, but not first nor after another; else the
 * track must be on the disc. The entry goes at the count, which becomes the last place and goes up; the program
 * is then shown. A refused entry while stopped makes the disc's first track current.
 * WAITS: for a button, in player_show_program.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_command_program_add(Held held)
{
    held.a = RD8(CZP->shuffle);
    if (held.a != 0) {
        return held;
    }
    CALL(0x4AD0, held.a = player_busy_or_paused());
    if (held.a != 0 && (RD8(CZP->program_mode) & 0x02) != 0) {
        return held;
    }
    held.y = RD8(CZP->program_count);
    if (held.y >= PROGRAM_MAX) {
        return held;
    }
    held.a = RD8(CZP->span);
    if (held.a != 0) {
        push8(held.y);
        CALL(0x4AE3, held = player_span_off(held));
        CALL(0x4AE6, held = player_command_repeat(held));
        held.y = pull8();
    }
    held.a = RD8(CZP->shown_track);
    if (held.a == PROGRAM_STOP) {
        if (held.y == 0) {
            return refuse_entry(held);
        }
        held.y--;
        held.x = RD8_IDX(COL(CPLAYER->program), held.y);
        if (held.x == PROGRAM_STOP) {
            return refuse_entry(held);
        }
        held.y++;
        held.x = SHOWN_STOP;
        WR8(CZP->shown_track, held.x);
    } else {
        bool on_disc;

        CALL(0x4AFF, on_disc = player_check_track(held.a));
        if (!on_disc) {
            return refuse_entry(held);
        }
    }
    WR8_IDX(COL(CPLAYER->program), held.y, held.a);
    WR8(CZP->program_last, held.y);
    (void)INC8(CZP->program_count);
    CALL(0x4B0B, held.a = player_busy_or_paused());
    if (held.a != 0) {
        SMB(CZP->program_shown, 0);
    }
    CALL(0x4B12, held = player_hide_time_mode());
    CALL(0x4B14, held = player_show_program());
    CALL(0x4B17, held = player_show_time_mode());
    return held;
}

HELD_ABI(player_command_program_add)

/*
 * @card 04:4B23 player_show_program
 * WHAT IT DOES: Shows the program for three seconds or until a button: its count, total time and squares.
 * HOW: The place shown, then the count as packed decimal in its stead; CardPlayerProgramMode 1 and the program
 * button lit; the total time copied to the clock, the program's squares marked; after the wait the index label
 * put back, and with bit 0 of CardPlayerProgramShown set the squares of the play redrawn.
 * WAITS: three seconds, or until a button.
 * Entry: nothing. Exit: as the last call's.
 */
Held player_show_program(void)
{
    Held held;

    CALL(0x4B25, held = player_show_program_place());
    held.a = RD8(CZP->program_count);
    CALL(0x4B2A, held.a = binary_to_bcd(held.a, held.x));
    WR8(CZP->shown_index, held.a);
    WR8(CZP->program_mode, 1);
    CALL(0x4B35, held = player_widget_light(WIDGET_PROGRAM));
    CALL(0x4B38, held = player_program_total_time(held));
    tii(held, ADDR_OF(CZP->time_sum), ADDR_OF(CZP->shown_minutes), TIME_BYTES);
    CALL(0x4B42, held = player_clear_program_display());
    CALL(0x4B45, held = player_mark_program(held));
    held.a = PROGRAM_SHOWN_SECONDS;
    CALL(0x4B4A, held = player_wait_press(held));
    CALL(0x4B4C, held = player_show_index_label());
    if ((RD8(CZP->program_shown) & 0x01) != 0) {
        CALL(0x4B52, held = player_clear_program_display());
        CALL(0x4B55, held = player_show_track_marks(held));
    }
    return held;
}

void abi_player_show_program(void)
{
    abi_leave(player_show_program());
}

/*
 * @card 04:4B76 player_command_program_clear
 * WHAT IT DOES: The button that clears the program.
 * HOW: Nothing without a program. With the program shown, the end flag is put right and the play button, or
 * while paused the pause button, lit. The program goes, and the list is emptied; stopped, the disc's first
 * track is taken. The squares, the program button and the clock are redrawn.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as player_update_time's, or A 0.
 */
Held player_command_program_clear(Held held)
{
    held.a = RD8(CZP->program_mode);
    if (held.a == 0) {
        return held;
    }
    if ((RD8(CZP->program_shown) & 0x01) != 0) {
        CALL(0x4B80, held = player_end_program_flag(held));
        CALL(0x4B88, held = player_widget_light((uint8_t)(WIDGET_PLAY + RD8(CZP->paused))));
    }
    WR8(CZP->program_mode, 0);
    CALL(0x4B8D, held = player_program_clear_list(held));
    CALL(0x4B90, held.a = player_busy_or_paused());
    if (held.a == 0) {
        CALL(0x4B95, held = player_show_time_mode());
        held.a = rd8(CardDiscFirstTrack);
        WR8(CZP->track, held.a);
        CALL(0x4B9D, held = player_track_start_times(held));
    }
    CALL(0x4BA0, held = player_show_track_marks(held));
    CALL(0x4BA5, held = player_widget_plain(WIDGET_PROGRAM));
    CALL(0x4BA8, held = player_update_time(held));
    return held;
}

HELD_ABI(player_command_program_clear)

/*
 * @card 04:4BA9 player_command_digit
 * WHAT IT DOES: A digit button: types a track number, two digits, within seven seconds.
 * HOW: Nothing in a shuffle. With no digit still counting, CardPlayerDigits starts at 0. The digit in
 * CardPlayerCommand shifts into it; stopped, it becomes the current track and the drive's position is shown at
 * its start. CardPlayerCommand is set back to none.
 * WAITS: for CardPlayerCommand to hold a digit, which it does on entry from the dispatch.
 * Entry: X, Y. Exit: A $FF; X the digits typed, or as on entry in a shuffle; Y as the calls left it.
 */
Held player_command_digit(Held held)
{
    held.a = RD8(CZP->shuffle);
    if (held.a == 0) {
        held.a = RD8(CZP->digit_time);
        if (held.a == 0) {
            WR8(CZP->digits, 0);
        }
        WR8(CZP->digit_time, DIGIT_SECONDS);
        do {
            held.a = RD8(CZP->command);
        } while (held.a < FIRST_DIGIT_COMMAND || held.a >= DIGIT_COMMANDS_END);
        WR8(CZP->digit, (uint8_t)(held.a - FIRST_DIGIT_COMMAND));
        held.a = (uint8_t)(RD8(CZP->digits) << 4);
        held.a = (uint8_t)(held.a + RD8(CZP->digit));
        WR8(CZP->digits, held.a);
        held.x = held.a;
        CALL(0x4BD5, held.a = player_busy_or_paused());
        if (held.a == 0) {
            held.a = RD8(CZP->digits);
            WR8(CZP->track, held.a);
            CALL(0x4BDE, held = player_track_start_times(held));
            CALL(0x4BE1, player_position_to_track_start(held));
        }
    }
    held.a = NO_COMMAND;
    WR8(CZP->command, held.a);
    return held;
}

HELD_ABI(player_command_digit)
