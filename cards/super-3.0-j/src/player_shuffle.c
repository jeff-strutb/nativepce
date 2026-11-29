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
