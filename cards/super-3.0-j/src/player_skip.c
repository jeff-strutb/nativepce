/*
 * The card's CD player: pause, the skips back and forward, fast forward and rewind, and the fade's step.
 *
 * Fast forward and rewind move the drive by CardPlayerSeekSeconds from where cd_subq says it is, kept at
 * CardPlayerTimeSaved, and go on while I is held with the same button's command; either one can hand over to the
 * other. In the C that hand-over is a loop rather than the tail jumps of the assembly, so that holding the button
 * does not deepen the C stack.
 */
#include "player.h"

enum {
    WIDGET_PAUSE = 0x01, WIDGET_BACK = 0x03, WIDGET_FORWARD = 0x04, WIDGET_REWIND = 0x05,
    WIDGET_FAST_FORWARD = 0x06, WIDGET_FADE = 0x0A, COMMAND_FORWARD = 0x04, COMMAND_REWIND = 0x05,
    COMMAND_FAST_FORWARD = 0x06, NO_COMMAND = 0xFF, LAST_TRACK_NUMBER = 0x99, SUBQ_STOPPED = 0x03,
    SKIP_BACK_SECONDS = 0x02, SECONDS_AND_ONE = 0x60, SECONDS_BORROW_FIX = 0x40, TIME_BYTES = 3,
    SEEK_TIME = 0x40, PLAY_END_TRACK = 0x83, PAD_I = 0x01, FADE_SECONDS = 0x0A, SHUFFLE_FOR_FADE = 0x02,
    PROGRAM_PLAYING = 0x02
};

/* From $44D0: the forward button painted plain. */
static Held forward_done(Held held)
{
    CALL(0x44D5, held = player_widget_plain(WIDGET_FORWARD));
    return held;
}

/* From $4445: the squares redrawn, the play marked off, the drive sent to the track, the label and clock shown. */
static Held forward_seek(Held held)
{
    CALL(0x4448, held = player_show_track_marks(held));
    CALL(0x444B, held = player_clear_playing());
    CALL(0x444E, held = player_seek_track(held));
    CALL(0x4451, held = player_show_index_label());
    CALL(0x4454, held = player_update_time(held));
    return forward_done(held);
}

/* From $44C5: the drive paused, and the play started again on the new track. */
static Held forward_replay(Held held)
{
    CALL(0x44C8, held = held_after(held, cd_pause(held.x)));
    CALL(0x44CB, held = player_drive_result(held));
    WR8(CZP->playing, 0);
    CALL(0x44D0, held = player_play_if_stopped(held));
    return forward_done(held);
}

/* From $44A4: on to the track now current, as the play is paused, on or stopped. */
static Held forward_to_track(Held held)
{
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return forward_seek(held);
    }
    if ((RD8(CZP->playing) & 0x01) == 0) {
        CALL(0x44AD, held = player_track_start_times(held));
        CALL(0x44B0, player_position_to_track_start(held));
        return forward_done(held);
    }
    held.a = RD8(CZP->track);
    if (held.a != 0) {
        return forward_replay(held);
    }
    CALL(0x44B9, held = player_program_next(held));
    held.a = RD8(CZP->program_at);
    if (held.a == 0 && (RD8(CZP->repeat) & 0x01) == 0) {
        return forward_seek(held);
    }
    CALL(0x44C3, held = player_set_paused());
    return forward_seek(held);
}

/* From $447F: the track in A made current, unless a span is repeated and it lies outside it while playing or paused. */
static Held forward_take(Held held)
{
    if ((RD8(CZP->span) & 0x02) != 0) {
        bool inside;

        held.x = RD8(CZP->playing);
        if (held.x == 0) {
            held.x = RD8(CZP->paused);
        }
        if (held.x != 0) {
            CALL(0x448D, inside = player_check_repeat_span(held.a));
            if (!inside) {
                if ((RD8(CZP->paused) & 0x01) == 0) {
                    CALL(0x44A0, held = player_restart_span(held));
                    return forward_done(held);
                }
                CALL(0x4495, held = player_seek_span_from(held));
                CALL(0x4498, held = player_read_subq(held));
                CALL(0x449B, held = player_follow_track(held));
                return forward_done(held);
            }
        }
    }
    WR8(CZP->track, held.a);
    return forward_to_track(held);
}

/* From $4475: after the last track, the first again with repeat, or the program's first place. */
static Held forward_wrap(Held held)
{
    if ((RD8(CZP->repeat) & 0x01) == 0) {
        held.a = RD8(CZP->program_mode);
        if (held.a != 0) {
            return forward_to_track(held);
        }
    }
    held.a = rd8(CardDiscFirstTrack);
    return forward_take(held);
}

/* From $4472: the play stopped, then wrapped. */
static Held forward_stop(Held held)
{
    CALL(0x4475, held = player_stop(held));
    return forward_wrap(held);
}

/* From $4418: no shuffle: the program's next place, or the disc's next track, or the end of either. */
static Held forward_in_order(Held held)
{
    if ((RD8(CZP->program_mode) & 0x02) != 0
        && ((RD8(CZP->paused) & 0x01) != 0 || (RD8(CZP->playing) & 0x01) != 0)) {
        held.a = RD8(CZP->program_at);
        if (held.a != RD8(CZP->program_last)) {
            CALL(0x442A, held = player_program_next(held));
            return forward_to_track(held);
        }
        held.a = RD8(CZP->command);
        if (held.a == COMMAND_FORWARD && (RD8(CZP->repeat) & 0x01) == 0) {
            return forward_done(held);
        }
        held.a = NO_COMMAND;
        WR8(CZP->program_at, held.a);
        CALL(0x443C, held = player_program_next(held));
        CALL(0x443F, held = player_show_track_marks(held));
        if ((RD8(CZP->repeat) & 0x01) != 0) {
            return forward_to_track(held);
        }
        CALL(0x4445, held = player_stop(held));
        return forward_seek(held);
    }
    held.a = RD8(CZP->track);
    if (held.a != rd8(CardDiscFirstTrack + 1)) {
        CALL(0x4460, held.a = player_bcd_increment(held.a));
        return forward_take(held);
    }
    if ((RD8(CZP->repeat) & 0x01) != 0) {
        return forward_wrap(held);
    }
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return forward_done(held);
    }
    if ((RD8(CZP->playing) & 0x01) == 0) {
        return forward_to_track(held);
    }
    if ((RD8(CZP->intro_scan) & 0x01) == 0) {
        held.a = RD8(CZP->subq_status);
        if (held.a == 0) {
            return forward_done(held);
        }
    }
    return forward_stop(held);
}

/*
 * @card 04:4301 player_command_pause
 * WHAT IT DOES: The pause button: pauses the play, or sends the drive to the chosen track and waits there.
 * HOW: Already paused does nothing, unless the program list is shown. The end of program flag put right and the
 * pause marked and lit. A program made but not started: the time mode's lamp shown, the program begun at its
 * current place. Stopped: in a shuffle a track is drawn and player_skip_to goes to it; else the shown track.
 * Playing: typed digits outside a program play are the track; else the seconds kept for the pause, cd_pause,
 * and the play marked off. A track is made current and shown, the drive sent to it, the clock and squares
 * brought up to date, and the play marked off.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_command_pause(Held held)
{
    if ((RD8(CZP->program_shown) & 0x01) == 0 && (RD8(CZP->paused) & 0x01) != 0) {
        return held;
    }
    CALL(0x430A, held = player_end_program_flag(held));
    CALL(0x430C, held = player_set_paused());
    if ((RD8(CZP->program_mode) & 0x01) != 0) {
        CALL(0x432E, held = player_show_time_mode());
        held.a = PROGRAM_PLAYING;
        WR8(CZP->program_mode, held.a);
        held.y = RD8(CZP->program_at);
        held.a = RD8_IDX(COL(CPLAYER->program), held.y);
    } else if ((RD8(CZP->playing) & 0x01) == 0) {
        held.a = RD8(CZP->shuffle);
        if (held.a != 0) {
            ShuffleDraw draw;

            CALL(0x4340, draw = player_shuffle_draw(held));
            held = draw.held;
            CALL(0x4343, held = player_skip_to(held));
            return held;
        }
        held.a = RD8(CZP->shown_track);
    } else {
        bool typed = false;

        if ((RD8(CZP->program_mode) & 0x02) == 0) {
            held.a = RD8(CZP->digit_time);
            if (held.a != 0) {
                held.a = RD8(CZP->digits);
                typed = true;
            }
        }
        if (!typed) {
            held.a = RD8(CZP->seconds);
            WR8(CZP->paused_seconds, held.a);
            CALL(0x4324, held = held_after(held, cd_pause(held.x)));
            CALL(0x4327, held = player_drive_result(held));
            CALL(0x432A, held = player_clear_playing());
            return held;
        }
    }
    WR8(CZP->track, held.a);
    WR8(CZP->shown_track, held.a);
    CALL(0x434D, held = player_seek_track(held));
    CALL(0x4350, held = player_update_time(held));
    CALL(0x4353, held = player_show_track_marks(held));
    CALL(0x432A, held = player_clear_playing());
    return held;
}

HELD_ABI(player_command_pause)

/*
 * @card 04:43DA player_command_forward
 * WHAT IT DOES: The forward button.
 * HOW: The button lit, then player_skip_forward.
 * WAITS: as player_skip_forward.
 * Entry: X, Y. Exit: as player_skip_forward's.
 */
Held player_command_forward(Held held)
{
    CALL(0x43DF, held = player_widget_light(WIDGET_FORWARD));
    return player_skip_forward(held);
}

HELD_ABI(player_command_forward)

/*
 * @card 04:43DF player_skip_forward
 * WHAT IT DOES: Goes on to the next track: the next drawn in a shuffle, the program's next place, or the disc's
 * next track, wrapping or stopping at the end.
 * HOW: In a shuffle, while playing: a track is drawn; all drawn, with repeat the list is emptied and the draw
 * made again, else the play stops and wraps. A drawn track goes to player_skip_to, or with bit 0 of the shuffle
 * on is taken as the next. Without a shuffle: in a program play the next place, at the last one the first
 * again (with repeat, or unless the forward button asked) and a stop without repeat; else the next track, and
 * after the last the first with repeat, or a stop when the drive has stopped by itself or in an intro scan. A new
 * track outside a repeated span restarts the span. Then on to the track: paused, the drive sent there; stopped,
 * its times; playing, the drive paused and the play started again. The forward button painted plain.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
 */
Held player_skip_forward(Held held)
{
    held.a = RD8(CZP->shuffle);
    if (held.a == 0) {
        return forward_in_order(held);
    }
    for (;;) {
        ShuffleDraw draw;

        if ((RD8(CZP->playing) & 0x01) == 0) {
            return forward_done(held);
        }
        CALL(0x43E9, draw = player_shuffle_draw(held));
        held = draw.held;
        if (!draw.all_drawn) {
            if ((RD8(CZP->shuffle) & 0x01) != 0) {
                return forward_take(held);
            }
            return player_skip_to(held);
        }
        if ((RD8(CZP->repeat) & 0x01) == 0) {
            return forward_stop(held);
        }
        CALL(0x43F4, held = player_program_clear_list(held));
    }
}

HELD_ABI(player_skip_forward)

/*
 * @card 04:43F9 player_skip_to
 * WHAT IT DOES: In a shuffle, goes to the drawn track and pauses there while the next is drawn on the screen.
 * HOW: The track in A made current, the forward button painted plain, the play marked off, the drive sent there
 * and the pause marked. No command waiting; bit 0 of CardPlayerShuffleWhilePaused set, so the drawing runs the
 * buttons and goes on while paused; player_shuffle_show, the clock brought up to date, and the forward button
 * painted plain.
 * WAITS: through the drive and the drawing.
 * Entry: A the track, X, Y. Exit: as player_widget_plain's.
 */
Held player_skip_to(Held held)
{
    WR8(CZP->track, held.a);
    CALL(0x4400, held = player_widget_plain(WIDGET_FORWARD));
    CALL(0x4403, held = player_clear_playing());
    CALL(0x4406, held = player_seek_track(held));
    CALL(0x4409, held = player_set_paused());
    held.a = NO_COMMAND;
    WR8(CZP->command, held.a);
    SMB(CZP->shuffle_while_paused, 0);
    CALL(0x4412, held = player_shuffle_show(held));
    CALL(0x4415, held = player_update_time(held));
    return forward_done(held);
}

HELD_ABI(player_skip_to)

/* From $4555: the back button painted plain. */
static Held back_done(Held held)
{
    CALL(0x455A, held = player_widget_plain(WIDGET_BACK));
    return held;
}

/* From $44EA: the play marked off and started again. */
static Held back_replay(Held held)
{
    WR8(CZP->playing, 0);
    CALL(0x44EF, held = player_play_current(held));
    return back_done(held);
}

/* cd_subq's track is the one before the skip, two seconds or more into it. */
static bool back_into_track(void)
{
    uint8_t value = RD8(CZP->subq_track);

    if (value != RD8(CPLAYER->skip_track)) {
        return false;
    }
    value = RD8(CZP->subq_track_time[0]);
    if (value != 0) {
        return true;
    }
    value = RD8(CZP->subq_track_time[1]);
    return value >= SKIP_BACK_SECONDS;
}

/* From $455B: paused: back to the start of this track if two seconds in, else to the one before; the drive sent there. */
static Held back_paused(Held held)
{
    CALL(0x455E, held = player_read_subq(held));
    if (back_into_track()) {
        held.a = RD8(CPLAYER->skip_track);
        WR8(CZP->track, held.a);
        if ((RD8(CZP->program_mode) & 0x02) != 0) {
            held.a = RD8(CPLAYER->skip_place);
            WR8(CZP->program_at, held.a);
            held.y = held.a;
            held.a = RD8_IDX(COL(CPLAYER->program), held.y);
            WR8(CZP->track, held.a);
        }
    }
    CALL(0x4585, held = player_show_track_marks(held));
    CALL(0x4588, held = player_seek_track(held));
    CALL(0x458B, held = player_show_index_label());
    CALL(0x458E, held = player_update_time(held));
    return back_done(held);
}

/*
 * @card 04:44D6 player_command_back
 * WHAT IT DOES: The back button: to the start of the track, or to the one before when the play is less than two
 * seconds into it.
 * HOW: The button lit, the track kept at CardPlayerSkipTrack. In a shuffle the track is started again (paused,
 * as below). Else the program's place before (kept at CardPlayerSkipPlace) or the disc's track before; one
 * outside a repeated span is put back. Paused: by cd_subq, two seconds or more into the kept track goes back to
 * its start, else to the one before, and the drive is sent there. Stopped: the times of the new track. Playing:
 * two seconds or more into the kept track, it is started again; else the drive paused and the new track played.
 * The button painted plain.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as player_widget_plain's.
 */
Held player_command_back(Held held)
{
    CALL(0x44DB, held = player_widget_light(WIDGET_BACK));
    held.a = RD8(CZP->track);
    WR8(CPLAYER->skip_track, held.a);
    held.a = RD8(CZP->shuffle);
    if (held.a != 0) {
        if ((RD8(CZP->paused) & 0x01) != 0) {
            return back_paused(held);
        }
        if ((RD8(CZP->playing) & 0x01) == 0) {
            return back_done(held);
        }
        return back_replay(held);
    }
    if ((RD8(CZP->program_mode) & 0x02) != 0) {
        held.a = RD8(CZP->program_at);
        WR8(CPLAYER->skip_place, held.a);
        CALL(0x44FC, held = player_program_previous(held));
    } else {
        held.a = RD8(CZP->track);
        if (held.a != rd8(CardDiscFirstTrack)) {
            CALL(0x4508, held.a = player_bcd_decrement(held.a).value);
            WR8(CZP->track, held.a);
        }
    }
    if ((RD8(CZP->span) & 0x02) != 0) {
        bool inside;

        CALL(0x4510, inside = player_check_repeat_span(held.a));
        if (!inside) {
            held.a = RD8(CPLAYER->skip_track);
            WR8(CZP->track, held.a);
            return back_done(held);
        }
    }
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return back_paused(held);
    }
    if ((RD8(CZP->playing) & 0x01) == 0) {
        CALL(0x4522, held = player_track_start_times(held));
        CALL(0x4525, player_position_to_track_start(held));
        return back_done(held);
    }
    CALL(0x452A, held = player_read_subq(held));
    if (back_into_track()) {
        held.a = RD8(CPLAYER->skip_track);
        WR8(CZP->track, held.a);
        if ((RD8(CZP->program_mode) & 0x02) != 0) {
            held.a = RD8(CPLAYER->skip_place);
            WR8(CZP->program_at, held.a);
        }
        return back_replay(held);
    }
    CALL(0x454D, held = held_after(held, cd_pause(held.x)));
    CALL(0x4550, held = player_drive_result(held));
    WR8(CZP->playing, 0);
    CALL(0x4555, held = player_play_if_stopped(held));
    return back_done(held);
}

HELD_ABI(player_command_back)

/* What a step of fast forward or rewind leaves: the registers, and which of the two goes on. */
typedef struct {
    Held held;
    uint8_t next;
} SeekStep;

enum { SEEK_DONE, SEEK_FAST_FORWARD, SEEK_REWIND };

static SeekStep seek_step(Held held, uint8_t next)
{
    SeekStep step = { held, next };

    return step;
}

/* From $4685: both buttons painted plain. */
static SeekStep seek_done(Held held)
{
    CALL(0x468A, held = player_widget_plain(WIDGET_FAST_FORWARD));
    held.a--;
    CALL(0x468E, held = player_widget_plain(held.a));
    return seek_step(held, SEEK_DONE);
}

/* From $4624: the drive sent to the time kept, the clock followed, and the button's command looked at while I is held. */
static SeekStep seek_to_saved(Held held)
{
    bool played = false;

    held.a = RD8(CZP->paused);
    if (held.a != 0) {
        tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->subq_disc_time), TIME_BYTES);
    }
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->args), TIME_BYTES);
    held.a = (uint8_t)(RD8(CZP->program_mode) & PROGRAM_PLAYING);
    held.a |= RD8(CZP->shuffle);
    if (held.a != 0) {
        held.a = (uint8_t)(SEEK_TIME | RD8(CZP->paused));
        WR8(CZP->b.hi, held.a);
        held.a = RD8(CZP->track);
        if (held.a != LAST_TRACK_NUMBER) {
            CALL(0x465B, held.a = player_bcd_increment(held.a));
            WR8(CZP->c.lo, held.a);
            held.a = PLAY_END_TRACK;
            WR8(CZP->d.hi, held.a);
            CALL(0x4664, held = held_after(held, cd_play(held.a, held.x)));
            played = true;
        }
    }
    if (!played) {
        held.a = (uint8_t)((RD8(CZP->paused) ^ 0x01) << 1);
        held.a |= SEEK_TIME;
        WR8(CZP->b.hi, held.a);
        CALL(0x464A, held = held_after(held, cd_search(held.a, held.x)));
    }
    CALL(0x4667, held = player_drive_result(held));
    held.a = RD8(CZP->drive_flags);
    if (held.a != 0) {
        return seek_done(held);
    }
    CALL(0x466E, held = player_read_subq(held));
    CALL(0x4671, held = player_follow_track(held));
    held.a = (uint8_t)(RD8(CRAM->pad_now[0]) & PAD_I);
    if (held.a == 0) {
        return seek_done(held);
    }
    held.a = RD8(CZP->command);
    if (held.a == COMMAND_FAST_FORWARD) {
        return seek_step(held, SEEK_FAST_FORWARD);
    }
    if (held.a == COMMAND_REWIND) {
        return seek_step(held, SEEK_REWIND);
    }
    return seek_done(held);
}

/* From $45B6: one step of fast forward. */
static SeekStep fast_forward_step(Held held)
{
    Difference difference;
    Bcd seconds;

    held.a = RD8(CZP->subq_status);
    if (held.a == SUBQ_STOPPED) {
        return seek_done(held);
    }
    CALL(0x45BF, held.a = player_busy_or_paused());
    if (held.a == 0) {
        return seek_done(held);
    }
    CALL(0x45C9, held = player_widget_light(WIDGET_FAST_FORWARD));
    CALL(0x45CC, held = player_read_subq(held));
    tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_saved), TIME_BYTES);
    held.a = RD8(CZP->time_saved[1]);
    seconds = bcd_add(held.a, RD8(CZP->seek_seconds), false);
    held.a = seconds.value;
    WR8(CZP->time_saved[1], held.a);
    if (held.a >= SECONDS_AND_ONE) {
        held.a = bcd_sub(held.a, SECONDS_AND_ONE, true).value;
        WR8(CZP->time_saved[1], held.a);
        held.a = RD8(CZP->time_saved[0]);
        CALL(0x45E8, held.a = player_bcd_increment(held.a));
        WR8(CZP->time_saved[0], held.a);
    }
    tii(held, CardDiscLength, ADDR_OF(CZP->time_from), TIME_BYTES);
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_result), TIME_BYTES);
    CALL(0x45FC, difference = player_msf_subtract());
    held.a = difference.a;
    if (difference.negative) {
        return seek_done(held);
    }
    tii(held, ADDR_OF(CZP->next_start), ADDR_OF(CZP->time_from), TIME_BYTES);
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_result), TIME_BYTES);
    CALL(0x4612, difference = player_msf_subtract());
    held.a = difference.a;
    if (difference.negative) {
        held.a = (uint8_t)(RD8(CZP->program_mode) & PROGRAM_PLAYING);
        held.a |= RD8(CZP->shuffle);
        if (held.a != 0) {
            CALL(0x4621, held = player_widget_plain(WIDGET_FAST_FORWARD));
            held = player_skip_forward(held);
            return seek_step(held, SEEK_DONE);
        }
    }
    return seek_to_saved(held);
}

/* From $46EA: the rewind button painted plain. */
static SeekStep rewind_done(Held held)
{
    CALL(0x46EF, held = player_widget_plain(WIDGET_REWIND));
    return seek_step(held, SEEK_DONE);
}

/* From $468F: one step of rewind. */
static SeekStep rewind_step(Held held)
{
    Difference difference;

    held.a = RD8(CZP->subq_status);
    if (held.a == SUBQ_STOPPED) {
        return rewind_done(held);
    }
    CALL(0x4698, held.a = player_busy_or_paused());
    if (held.a == 0) {
        return rewind_done(held);
    }
    CALL(0x46A1, held = player_widget_light(WIDGET_REWIND));
    CALL(0x46A4, held = player_read_subq(held));
    tii(held, ADDR_OF(CZP->subq_disc_time), ADDR_OF(CZP->time_saved), TIME_BYTES);
    held.a = RD8(CZP->time_saved[1]);
    held.a = bcd_sub(held.a, RD8(CZP->seek_seconds), true).value;
    WR8(CZP->time_saved[1], held.a);
    if (held.a >= SECONDS_AND_ONE) {
        Decremented minutes;

        held.a = bcd_sub(held.a, SECONDS_BORROW_FIX, true).value;
        WR8(CZP->time_saved[1], held.a);
        held.a = RD8(CZP->time_saved[0]);
        CALL(0x46C0, minutes = player_bcd_decrement(held.a));
        held.a = minutes.value;
        WR8(CZP->time_saved[0], held.a);
        if (minutes.borrowed) {
            return rewind_done(held);
        }
    }
    tii(held, ADDR_OF(CZP->time_saved), ADDR_OF(CZP->time_from), TIME_BYTES);
    tii(held, ADDR_OF(CZP->track_start), ADDR_OF(CZP->time_result), TIME_BYTES);
    CALL(0x46D6, difference = player_msf_subtract());
    held.a = difference.a;
    if (difference.negative) {
        held.a = (uint8_t)(RD8(CZP->program_mode) & PROGRAM_PLAYING);
        held.a |= RD8(CZP->shuffle);
        if (held.a != 0) {
            return rewind_done(held);
        }
        held.a = RD8(CZP->track);
        if (held.a == rd8(CardDiscFirstTrack)) {
            return rewind_done(held);
        }
    }
    return seek_to_saved(held);
}

/* The steps run while one hands over to the other, as their JMPs do. */
static Held seek_run(SeekStep step)
{
    while (step.next != SEEK_DONE) {
        step = step.next == SEEK_FAST_FORWARD ? fast_forward_step(step.held) : rewind_step(step.held);
    }
    return step.held;
}

/*
 * @card 04:45B6 player_command_fast_forward
 * WHAT IT DOES: The fast forward button: moves the drive on by CardPlayerSeekSeconds, again while I is held.
 * HOW: Nothing with the drive stopped (cd_subq's status 3) or nothing playing or paused. The button lit; the
 * drive's time from cd_subq kept at CardPlayerTimeSaved and its seconds moved on (packed decimal, the minutes
 * carried). Past the disc's end: nothing. Past the next track's start in a program play or a shuffle:
 * player_skip_forward. Else player_seek_saved.
 * WAITS: through the drive, and while I is held.
 * Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
 */
Held player_command_fast_forward(Held held)
{
    return seek_run(fast_forward_step(held));
}

HELD_ABI(player_command_fast_forward)

/*
 * @card 04:4624 player_seek_saved
 * WHAT IT DOES: Sends the drive to the time at CardPlayerTimeSaved, and goes on with fast forward or rewind while
 * I is held with their command.
 * HOW: Paused, the time is also shown as the drive's. The time copied to _AX and _BL; in a program play or a
 * shuffle (the track not $99) cd_play from it to the next track's start, playing unless paused; else cd_search
 * by time, playing unless paused. The answer to player_drive_result; with the drive's flags clear, cd_subq and the
 * clock followed. I held: command 6 fast forward again, command 5 rewind. Else both buttons painted plain.
 * WAITS: through the drive, and while I is held.
 * Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
 */
Held player_seek_saved(Held held)
{
    return seek_run(seek_to_saved(held));
}

HELD_ABI(player_seek_saved)

/*
 * @card 04:468F player_command_rewind
 * WHAT IT DOES: The rewind button: moves the drive back by CardPlayerSeekSeconds, again while I is held.
 * HOW: Nothing with the drive stopped (cd_subq's status 3) or nothing playing or paused. The button lit; the
 * drive's time from cd_subq kept at CardPlayerTimeSaved and its seconds taken back (packed decimal; below a minute
 * the minutes borrowed, and nothing at the disc's start). Before the track's start: nothing in a program play,
 * a shuffle or on the first track. Else player_seek_saved.
 * WAITS: through the drive, and while I is held.
 * Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
 */
Held player_command_rewind(Held held)
{
    return seek_run(rewind_step(held));
}

HELD_ABI(player_command_rewind)

/*
 * @card 04:4710 player_fade_step
 * WHAT IT DOES: While a fade runs, blinks its button, and after ten seconds ends it: on to the next track paused,
 * or a stop after the last.
 * HOW: Only with CardPlayerFading. The button blinked with CardPlayerBlink; from CardPlayerFadeSeconds 10 it is
 * painted plain. In a shuffle player_skip_forward with CardPlayerShuffle 2, put back unless it became 0. Else at
 * the program's last place or the disc's last track player_stop, and with repeat the pause marked; otherwise the
 * play paused, player_skip_forward, the clock brought up to date and the pause marked. Then cd_fade 0 ends the
 * fade, CardPlayerFading cleared and no command waiting.
 * WAITS: through the drive.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_fade_step(Held held)
{
    if ((RD8(CZP->fading) & 0x01) == 0) {
        return held;
    }
    if ((RD8(CZP->blink) & 0x01) != 0) {
        CALL(0x4722, held = player_widget_plain(WIDGET_FADE));
    } else {
        CALL(0x471B, held = player_widget_light(WIDGET_FADE));
    }
    held.a = RD8(CPLAYER->fade_seconds);
    if (((uint8_t)(held.a - FADE_SECONDS) & 0x80) != 0) {
        return held;
    }
    CALL(0x472E, held = player_widget_plain(WIDGET_FADE));
    held.a = RD8(CZP->shuffle);
    if (held.a != 0) {
        held.a = RD8(CZP->shuffle);
        push8(held.a);
        held.a = SHUFFLE_FOR_FADE;
        WR8(CZP->shuffle, held.a);
        CALL(0x473C, held = player_skip_forward(held));
        held.a = pull8();
        held.x = RD8(CZP->shuffle);
        if (held.x != 0) {
            WR8(CZP->shuffle, held.a);
        }
    } else {
        bool last;

        if ((RD8(CZP->program_mode) & 0x02) != 0) {
            held.a = RD8(CZP->program_at);
            last = held.a == RD8(CZP->program_last);
        } else {
            held.a = RD8(CZP->track);
            last = held.a == rd8(CardDiscFirstTrack + 1);
        }
        if (last) {
            CALL(0x475A, held = player_stop(held));
            if ((RD8(CZP->repeat) & 0x01) != 0) {
                CALL(0x476C, held = player_set_paused());
            }
        } else {
            held.a = 0x01;
            WR8(CZP->paused, held.a);
            CALL(0x4766, held = player_skip_forward(held));
            CALL(0x4769, held = player_update_time(held));
            CALL(0x476C, held = player_set_paused());
        }
    }
    held.a = 0;
    CALL(0x4770, held.a = cd_fade(held.a));
    WR8(CZP->fading, 0);
    held.a = NO_COMMAND;
    WR8(CZP->command, held.a);
    return held;
}

HELD_ABI(player_fade_step)
