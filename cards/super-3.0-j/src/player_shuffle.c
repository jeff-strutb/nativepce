/*
 * The card's CD player: the shuffle's draw of the next track.
 *
 * In a shuffle the program list holds the tracks already drawn, in the order they were drawn, and
 * CardPlayerProgramAt counts them. Track numbers are packed decimal; the draw is made in binary.
 */
#include "player.h"

/*
 * @card 04:4BE6 player_shuffle_draw
 * WHAT IT DOES: Draws a track of the disc at random that the shuffle has not yet played, and adds it to the
 * program list; or says that every track has been drawn.
 * HOW: The first and last tracks turned to binary (first at CardPlayerScratch). The last equal to
 * CardPlayerProgramAt: all drawn, C set. Else the last at CardPlayerScratchB, and ex_rnd until a number from the
 * first to the last comes; turned to packed decimal at CardPlayerScratch, it is looked for in the program list
 * from place 0 to CardPlayerProgramAt. Found: the draw starts again from the first track. Not found: stored at
 * place CardPlayerProgramAt, which goes up one, C clear.
 * ex_rnd is called with the flags clear: I and D are 0 at the call, and its own N, Z and C replace the caller's
 * in the byte it pushes, but V is as ex_bcdbin, ex_binbcd and the ex_rnd before leave it (clear unless a track
 * number's high digit is not decimal, then the caller's). That V reaches only the flags byte ex_rnd pushes
 * below the stack pointer, which nothing reads: not game state (Jeff, 2026-11-28), so it is not carried.
 * WAITS: no.
 * Entry: X (kept; pushed by ex_bcdbin and ex_binbcd). Exit: drawn: A the track, Y the place it went to, C 0.
 * All drawn: A the last track in binary, C 1. X kept.
 */
ShuffleDraw player_shuffle_draw(Held held)
{
    ShuffleDraw draw;

    for (;;) {
        bool listed = false;

        held.a = rd8(CardDiscFirstTrack);
        CALL(0x4BEC, held.a = bcd_to_binary(held.a, held.x));
        WR8(CZP->scratch, held.a);
        held.a = rd8(CardDiscFirstTrack + 1);
        CALL(0x4BF4, held.a = bcd_to_binary(held.a, held.x));
        if (held.a == RD8(CZP->program_at)) {
            draw.held = held;
            draw.all_drawn = true;
            return draw;
        }
        WR8(CZP->scratch_b, held.a);
        do {
            CALL(0x4BFD, held.a = ex_rnd(0).value);
        } while (held.a < RD8(CZP->scratch) || held.a > RD8(CZP->scratch_b));
        CALL(0x4C0A, held.a = binary_to_bcd(held.a, held.x));
        WR8(CZP->scratch, held.a);
        for (held.y = 0;; held.y++) {
            held.a = RD8_IDX(COL(CPLAYER->program), held.y);
            if (held.a == RD8(CZP->scratch)) {
                listed = true;
                break;
            }
            if (held.y == RD8(CZP->program_at)) {
                break;
            }
        }
        if (!listed) {
            break;
        }
    }
    held.a = RD8(CZP->scratch);
    WR8_IDX(COL(CPLAYER->program), held.y, held.a);
    (void)INC8(CZP->program_at);
    draw.held = held;
    draw.all_drawn = false;
    return draw;
}

void abi_player_shuffle_draw(void)
{
    ShuffleDraw draw = player_shuffle_draw(abi_held());

    abi_leave(draw.held);
    abi_flag(P_C, draw.all_drawn);
}

enum {
    WIDGET_TRACK_FIRST = 0x25, WIDGET_TRACK_END = 0x3E, WIDGET_BEFORE_TRACKS = 0x24, COMMAND_BACK = 0x03,
    COMMAND_FORWARD = 0x04, COMMAND_REWIND = 0x05, COMMAND_FAST_FORWARD = 0x06, DRAW_SECONDS = 0x02
};

/*
 * @card 04:4C26 player_shuffle_show
 * WHAT IT DOES: Shows the shuffle drawing: the track squares lit at random one frame at a time.
 * HOW: CardPlayerShuffleDrawing set, no time shown, the program's squares cleared and the seconds started again.
 * Each frame: ex_rnd until a widget from $25 to $3D comes; its track number (packed decimal) shown at
 * CardPlayerShownTrack, the square marked for a frame and painted plain. With bit 0 of
 * CardPlayerShuffleWhilePaused, the command waiting is run unless it is back, forward, rewind or fast forward, and
 * the drawing goes on while paused; else it goes on until two seconds have gone. CardPlayerShuffleDrawing cleared.
 * ex_rnd is called with the flags clear: I and D are 0 at the call, and its own N, Z and C replace the caller's
 * in the byte it pushes; the V the routines before leave reaches only that byte, below the stack pointer, which
 * nothing reads: not game state (Jeff, 2026-11-28), so it is not carried.
 * WAITS: a frame for each square, and the seconds or the pause.
 * Entry: X, Y. Exit: as the last call leaves them.
 */
Held player_shuffle_show(Held held)
{
    SMB(CZP->shuffle_drawing, 0);
    CALL(0x4C2B, held = player_show_no_time(held));
    CALL(0x4C2E, held = player_clear_program_display());
    CALL(0x4C31, player_clear_seconds());
    for (;;) {
        do {
            CALL(0x4C34, held.a = ex_rnd(0).value);
        } while (held.a < WIDGET_TRACK_FIRST || held.a >= WIDGET_TRACK_END);
        push8(held.a);
        held.a = (uint8_t)(held.a - WIDGET_BEFORE_TRACKS);
        CALL(0x4C43, held.a = binary_to_bcd(held.a, held.x));
        WR8(CZP->shown_track, held.a);
        held.a = pull8();
        CALL(0x4C49, held = player_widget_mark(held.a));
        push8(held.a);
        CALL(0x4C4D, held = held_after(held, ex_vsync()));
        held.a = pull8();
        CALL(0x4C51, held = player_widget_plain(held.a));
        if ((RD8(CZP->shuffle_while_paused) & 0x01) != 0) {
            held.a = RD8(CZP->command);
            if (held.a != COMMAND_REWIND && held.a != COMMAND_FAST_FORWARD && held.a != COMMAND_BACK
                && held.a != COMMAND_FORWARD) {
                CALL(0x4C69, held = player_run_command(held));
            }
            if ((RD8(CZP->paused) & 0x01) == 0) {
                break;
            }
        } else {
            held.a = RD8(CZP->seconds);
            if (held.a >= DRAW_SECONDS) {
                break;
            }
        }
    }
    WR8(CZP->shuffle_drawing, 0);
    return held;
}

HELD_ABI(player_shuffle_show)
