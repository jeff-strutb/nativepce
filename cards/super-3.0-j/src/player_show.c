/*
 * The card's CD player: its lamps, the track squares and the clock.
 *
 * The clock's fields are packed decimal; $AA and $BB are the digit pairs shown when there is nothing to
 * count. CardPlayerTimeMode picks what is counted: bit 0 the time left rather than the time gone, bit 1 the
 * whole disc or program rather than the track.
 */
#include "player.h"

enum {
    WIDGET_PLAY = 0x00, WIDGET_PAUSE = 0x01, WIDGET_INTRO_SCAN = 0x0D, WIDGET_PLAY_ORDER = 0x10,
    WIDGET_TIME_MODE_FIRST = 0x1C, WIDGET_TIME_MODE_END = 0x20, WIDGET_PROGRAM_PLACE = 0x20, WIDGET_INDEX = 0x21,
    WIDGET_BEFORE_TRACKS = 0x24, TRACKS_SHOWN = 0x1A, INTRO_SECONDS = 0x09,
    DASHES = 0xAA, BLANKS = 0xBB, SUBQ_PLAYING_MAX = 0x01, SUBQ_STOPPED = 0x03, TIME_BYTES = 3
};

static Held plain(uint8_t widget, uint16_t ret)
{
    Held held;

    jsr_push(ret);
    held = player_widget_plain(widget);
    jsr_pop();
    return held;
}

static Held light(uint8_t widget, uint16_t ret)
{
    Held held;

    jsr_push(ret);
    held = player_widget_light(widget);
    jsr_pop();
    return held;
}

/*
 * @card 04:4291 player_clear_playing
 * WHAT IT DOES: Marks that nothing is playing.
 * HOW: CardPlayerPlaying zeroed and the play button painted plain.
 * WAITS: no.
 * Entry: nothing. Exit: A 0, the rest as player_widget_plain's.
 */
Held player_clear_playing(void)
{
    WR8(CZP->playing, 0);
    return plain(WIDGET_PLAY, 0x4298);
}

void abi_player_clear_playing(void)
{
    abi_leave(player_clear_playing());
}

/*
 * @card 04:4355 player_set_paused
 * WHAT IT DOES: Marks the play paused.
 * HOW: Bit 0 of CardPlayerPaused set and the pause button painted lit.
 * WAITS: no.
 * Entry: nothing. Exit: A 1, the rest as player_widget_light's.
 */
Held player_set_paused(void)
{
    SMB(CZP->paused, 0);
    return light(WIDGET_PAUSE, 0x435C);
}

void abi_player_set_paused(void)
{
    abi_leave(player_set_paused());
}

/*
 * @card 04:43C7 player_clear_modes
 * WHAT IT DOES: Turns the intro scan and the shuffle off.
 * HOW: CardPlayerIntroScan and CardPlayerShuffle zeroed, their buttons painted plain, and the scan's length
 * set back to 9 seconds.
 * WAITS: no.
 * Entry: nothing. Exit: A 9, N and Z from it; X, Y, C, V as the second paint leaves them.
 */
Held player_clear_modes(void)
{
    Held held;

    WR8(CZP->intro_scan, 0);
    (void)plain(WIDGET_INTRO_SCAN, 0x43CE);
    WR8(CZP->shuffle, 0);
    held = plain(WIDGET_PLAY_ORDER, 0x43D5);
    held.a = INTRO_SECONDS;
    WR8(CZP->intro_seconds, held.a);
    return held;
}

void abi_player_clear_modes(void)
{
    abi_leave(player_clear_modes());
}

/*
 * @card 04:49A8 player_show_time_mode
 * WHAT IT DOES: Lights the lamp of the time mode in use.
 * HOW: Widget $1C plus CardPlayerTimeMode painted lit, and CardPlayerTimeModeOff zeroed.
 * WAITS: no.
 * Entry: nothing. Exit: A the widget; X, Y as player_widget_light's.
 */
Held player_show_time_mode(void)
{
    uint8_t widget = (uint8_t)(RD8(CZP->time_mode) + WIDGET_TIME_MODE_FIRST);
    Held held = light(widget, 0x49B0);

    WR8(CZP->time_mode_off, 0);
    return held;
}

void abi_player_show_time_mode(void)
{
    abi_leave(player_show_time_mode());
}

/*
 * @card 04:49B3 player_hide_time_mode
 * WHAT IT DOES: Puts out the four time mode lamps.
 * HOW: Widgets $1C to $1F painted plain, then bit 0 of CardPlayerTimeModeOff set.
 * WAITS: no.
 * Entry: nothing. Exit: A $20, Z 1, N 0, C 1; X, Y as the last paint leaves them.
 */
Held player_hide_time_mode(void)
{
    uint8_t widget = WIDGET_TIME_MODE_FIRST;
    Held held;

    do {
        held = plain(widget, 0x49B8);
        widget = (uint8_t)(held.a + 1);
    } while (widget < WIDGET_TIME_MODE_END);
    held.a = widget;
    SMB(CZP->time_mode_off, 0);
    return held;
}

void abi_player_hide_time_mode(void)
{
    abi_leave(player_hide_time_mode());
}

/*
 * @card 04:4B56 player_show_program_place
 * WHAT IT DOES: Shows the place in the program, counted from 1, where the index is shown.
 * HOW: The index label painted plain and the program label lit; CardPlayerProgramAt made packed decimal,
 * one added, stored at CardPlayerShownIndex.
 * WAITS: no.
 * Entry: nothing. Exit: A the number shown; X, Y as player_widget_light's.
 */
Held player_show_program_place(void)
{
    Held held;

    (void)plain(WIDGET_INDEX, 0x4B5B);
    held = light(WIDGET_PROGRAM_PLACE, 0x4B60);
    held.a = RD8(CZP->program_at);
    jsr_push(0x4B65);
    held.a = binary_to_bcd(held.a, held.x);
    jsr_pop();
    jsr_push(0x4B68);
    held.a = player_bcd_increment(held.a);
    jsr_pop();
    WR8(CZP->shown_index, held.a);
    return held;
}

void abi_player_show_program_place(void)
{
    abi_leave(player_show_program_place());
}

/*
 * @card 04:4B6B player_show_index_label
 * WHAT IT DOES: Labels the number shown as the index again.
 * HOW: The program label painted plain and the index label lit.
 * WAITS: no.
 * Entry: nothing. Exit: as player_widget_light's.
 */
Held player_show_index_label(void)
{
    (void)plain(WIDGET_PROGRAM_PLACE, 0x4B70);
    return light(WIDGET_INDEX, 0x4B75);
}

void abi_player_show_index_label(void)
{
    abi_leave(player_show_index_label());
}

/*
 * @card 04:4C99 player_update_time
 * WHAT IT DOES: Reads where the drive is and brings the clock up to date.
 * HOW: player_read_subq. With the drive's state 0 or 1, player_follow_track; else the index is taken as 1, the
 * position as the current track's start, and player_show_time.
 * WAITS: through cd_subq.
 * Entry: X, Y. Exit: as player_show_time's.
 */
Held player_update_time(Held held)
{
    uint8_t status;

    jsr_push(0x4C9B);
    held = player_read_subq(held);
    jsr_pop();
    status = RD8(CZP->subq_status);
    if (status == 0 || status == SUBQ_PLAYING_MAX) {
        held.a = status;
        return player_follow_track(held);
    }
    held.a = 1;
    WR8(CZP->subq_index, held.a);
    jsr_push(0x4CAA);
    player_position_to_track_start(held);
    jsr_pop();
    return player_show_time(held);
}

HELD_ABI(player_update_time)

/*
 * @card 04:4CAC player_follow_track
 * WHAT IT DOES: Makes the track the drive is in the current one when the play has moved into another, then
 * shows the clock.
 * HOW: Nothing but the clock in a program play or a shuffle, or when CardPlayerSubqTrack is the current
 * track or past the disc's last. A track below the current one is taken. One above it is taken too, but with
 * auto pause on the drive's state is set to 3, and then it is taken only while a span is repeated. A change of
 * track fetches its times, redraws the squares and restarts the count of seconds.
 * WAITS: no.
 * Entry: X, Y. Exit: as player_show_time's.
 */
Held player_follow_track(Held held)
{
    uint8_t current;
    bool take = true;

    held.a = (uint8_t)(RD8(CZP->program_mode) & 0x02);
    held.a |= RD8(CZP->shuffle);
    if (held.a != 0) {
        return player_show_time(held);
    }
    held.a = RD8(CZP->subq_track);
    current = RD8(CZP->track);
    if (held.a == current) {
        return player_show_time(held);
    }
    if (held.a > current) {
        bool on_disc;

        jsr_push(0x4CBF);
        on_disc = player_check_track(held.a);
        jsr_pop();
        if (!on_disc) {
            return player_show_time(held);
        }
        if ((RD8(CZP->auto_pause) & 0x01) != 0) {
            push8(held.a);
            WR8(CZP->subq_status, SUBQ_STOPPED);
            held.a = pull8();
            take = (RD8(CZP->span) & 0x02) != 0;
        }
    }
    if (take) {
        WR8(CZP->track, held.a);
    }
    jsr_push(0x4CD2);
    held = player_track_start_times(held);
    jsr_pop();
    jsr_push(0x4CD5);
    held = player_show_track_marks(held);
    jsr_pop();
    jsr_push(0x4CD8);
    player_clear_seconds();
    jsr_pop();
    return player_show_time(held);
}

HELD_ABI(player_follow_track)

/* From $4D3A: the same digit pair as minutes and as seconds. */
static Held fill_time(Held held, uint8_t digits)
{
    held.a = digits;
    WR8(CZP->shown_minutes, held.a);
    WR8(CZP->shown_seconds, held.a);
    return held;
}

/* A time of zero page, three bytes, copied to the clock's fields. */
static Held show_field(Held held, uint16_t time)
{
    tii(held, time, ADDR_OF(CZP->shown_minutes), TIME_BYTES);
    return held;
}

/* From $4D5C: the time left, as player_msf_length works it out. */
static Held show_length(Held held)
{
    jsr_push(0x4D5E);
    held = player_msf_length(held);
    jsr_pop();
    return show_field(held, ADDR_OF(CZP->time_result));
}

/* From $4D1E: the time of the shown track, as the time mode asks. */
static Held show_track_time(Held held)
{
    bool on_disc;

    held.a = RD8(CZP->shown_track);
    jsr_push(0x4D23);
    on_disc = player_check_track(held.a);
    jsr_pop();
    if (!on_disc) {
        return fill_time(held, DASHES);
    }
    held.a = RD8(CZP->time_mode);
    if (held.a == 0) {
        return show_field(held, ADDR_OF(CZP->subq_track_time));
    }
    held.a = RD8(CZP->shuffle);
    if (held.a != 0 && (RD8(CZP->time_mode) & 0x01) != 0) {
        return fill_time(held, DASHES);
    }
    if ((RD8(CZP->time_mode) & 0x02) != 0) {
        return show_length(held);
    }
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        held.a = RD8(CZP->program_mode);
        if (held.a != 0) {
            jsr_push(0x4D4C);
            held = player_program_elapsed_time(held);
            jsr_pop();
            return show_field(held, ADDR_OF(CZP->time_result));
        }
    }
    return show_field(held, ADDR_OF(CZP->subq_disc_time));
}

/* From $4CF9: the clock when nothing is playing or paused. */
static Held show_idle_time(Held held)
{
    held.a = DASHES;
    WR8(CZP->shown_index, held.a);
    if ((RD8(CZP->program_mode) & 0x01) != 0) {
        jsr_push(0x4D03);
        held = player_msf_program_remaining(held);
        jsr_pop();
        return show_field(held, ADDR_OF(CZP->time_result));
    }
    held.a = BLANKS;
    held.x = RD8(CZP->shuffle);
    if (held.x != 0 || (RD8(CZP->time_mode) & 0x02) == 0) {
        return fill_time(held, held.a);
    }
    return show_track_time(held);
}

/*
 * @card 04:4CD8 player_show_time
 * WHAT IT DOES: Sets the clock's track, index, minutes and seconds.
 * HOW: With bit 0 of CardPlayerShuffleDrawing set, player_show_no_time. The track shown is the current one, or, while a
 * number is being typed (CardPlayerDigitTime), the typed digits: those show no time while a play is on or
 * paused. Stopped, the index is dashes and the time is the program's remaining time, blanks, or the track's as
 * below. Playing or paused, the index is cd_subq's, the colon is shown when it and the time mode are 0, and the
 * time is the track's gone, left, the disc's or the program's, as CardPlayerTimeMode and the program ask;
 * dashes for a track not on the disc, or for time left in a shuffle.
 * WAITS: no.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_show_time(Held held)
{
    if ((RD8(CZP->shuffle_drawing) & 0x01) != 0) {
        return player_show_no_time(held);
    }
    held.a = RD8(CZP->track);
    held.x = RD8(CZP->digit_time);
    if (held.x != 0) {
        held.a = RD8(CZP->digits);
        WR8(CZP->shown_track, held.a);
        jsr_push(0x4CE7);
        held.a = player_busy_or_paused();
        jsr_pop();
        if (held.a == 0) {
            return show_idle_time(held);
        }
        return player_show_no_time(held);
    }
    WR8(CZP->shown_track, held.a);
    jsr_push(0x4CF7);
    held.a = player_busy_or_paused();
    jsr_pop();
    if (held.a == 0) {
        return show_idle_time(held);
    }
    held.a = RD8(CZP->subq_index);
    WR8(CZP->shown_index, held.a);
    held.a |= RD8(CZP->time_mode);
    if (held.a == 0) {
        SMB(CZP->colon_shown, 0);
    } else {
        WR8(CZP->colon_shown, 0);
    }
    return show_track_time(held);
}

HELD_ABI(player_show_time)

/*
 * @card 04:4CE9 player_show_no_time
 * WHAT IT DOES: Shows dashes for the index and blanks for the time, with no colon.
 * HOW: Bit 0 of CardPlayerColonShown cleared; $AA to the index, $BB to the minutes and seconds.
 * WAITS: no.
 * Entry: X, Y. Exit: A $BB, N 1, Z 0; X, Y, C, V kept.
 */
Held player_show_no_time(Held held)
{
    RMB(CZP->colon_shown, 0);
    WR8(CZP->shown_index, DASHES);
    return fill_time(held, BLANKS);
}

HELD_ABI(player_show_no_time)

/*
 * @card 04:4F0B player_show_track_marks
 * WHAT IT DOES: Shows the current track's number and marks the squares of what is to be played.
 * HOW: Nothing for a track not on the disc. The number to CardPlayerShownTrack and every square cleared;
 * then in a shuffle player_mark_current_track; with bit 0 of CardPlayerProgramShown set, or with no program,
 * player_mark_disc_tracks; else player_mark_program.
 * WAITS: for the vertical sync.
 * Entry: X, Y. Exit: not on the disc: A the track, C 1. Else as the marking routine's.
 */
Held player_show_track_marks(Held held)
{
    bool on_disc;

    held.a = RD8(CZP->track);
    jsr_push(0x4F10);
    on_disc = player_check_track(held.a);
    jsr_pop();
    if (!on_disc) {
        return held;
    }
    WR8(CZP->shown_track, held.a);
    jsr_push(0x4F17);
    held = player_clear_program_display();
    jsr_pop();
    held.a = RD8(CZP->shuffle);
    if (held.a != 0) {
        return player_mark_current_track(held);
    }
    if ((RD8(CZP->program_shown) & 0x01) != 0) {
        return player_mark_disc_tracks(held);
    }
    held.a = RD8(CZP->program_mode);
    if (held.a != 0) {
        return player_mark_program(held);
    }
    return player_mark_disc_tracks(held);
}

HELD_ABI(player_show_track_marks)

/*
 * @card 04:4F35 player_mark_current_track
 * WHAT IT DOES: Marks the current track alone.
 * HOW: Its number made binary: below $1A the widget $24 plus the number is marked, else player_track_sprite.
 * WAITS: no.
 * Entry: X, Y. Exit: A the widget, the rest as player_widget_mark's; or as player_track_sprite's.
 */
Held player_mark_current_track(Held held)
{
    held.a = RD8(CZP->track);
    jsr_push(0x4F3A);
    held.a = bcd_to_binary(held.a, held.x);
    jsr_pop();
    if (held.a >= TRACKS_SHOWN) {
        return player_track_sprite(held);
    }
    jsr_push(0x4F44);
    held = player_widget_mark((uint8_t)(held.a + WIDGET_BEFORE_TRACKS));
    jsr_pop();
    return held;
}

HELD_ABI(player_mark_current_track)
