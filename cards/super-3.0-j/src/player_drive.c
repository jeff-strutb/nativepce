/*
 * The card's CD player: its calls to the drive.
 *
 * The plays and seeks are the card's own CD entries, their places given in _AX to _DX. What the drive
 * answers goes to player_drive_result, which notes in CardPlayerDriveFlags what the main loop is to do.
 * cd_subq's ten bytes are kept at CardPlayerSubqStatus.
 */
#include "player.h"

enum {
    LAST_TRACK_NUMBER = 0x99, PLAY_FROM_HERE = 0xC0, PLAY_END_TRACK = 0x83, PLAY_END_DISC = 0xC3,
    SEEK_TRACK_PLAY = 0x82, SEEK_TRACK_HOLD = 0x80, SEEK_TIME_HOLD = 0x40,
    ERROR_NO_DISC = 0x0B, ERROR_TRAY_OPEN = 0x0D, ERROR_RESET_1 = 0x1C, ERROR_RESET_2 = 0x21,
    NOT_READY = 0x04, DISC_CHANGED_BIT = 0, DRIVE_RESET_BIT = 1, DISC_INFO_BYTES = 5, TIME_BYTES = 3,
    READY_TEST = 1, RETRY_FRAMES = 0x0F
};

/*
 * @card 04:41E4 player_start_play
 * WHAT IT DOES: Starts playing: to the end of the current track in a program or a shuffle, else on from
 * where the play was paused, or from the start of the current track.
 * HOW: With bit 1 of CardPlayerProgramMode or CardPlayerShuffle set, and the track not $99, cd_play from
 * here to the next track's start, and its answer to player_drive_result. Otherwise, paused, player_resume_play;
 * else cd_search to the track, playing.
 * WAITS: through cd_play and cd_search.
 * Entry: X, Y. Exit: as player_drive_result's, or player_resume_play's.
 */
Held player_start_play(Held held)
{
    held.a = (uint8_t)(RD8(CZP->program_mode) & 0x02);
    held.a |= RD8(CZP->shuffle);
    if (held.a != 0) {
        held.a = RD8(CZP->track);
        if (held.a != LAST_TRACK_NUMBER) {
            jsr_push(0x41F7);
            held.a = player_bcd_increment(held.a);
            jsr_pop();
            WR8(CZP->c.lo, held.a);
            WR8(CZP->d.hi, PLAY_END_TRACK);
            held.a = PLAY_FROM_HERE;
            WR8(CZP->b.hi, held.a);
            jsr_push(0x4204);
            held = held_after(held, cd_play(held.a, held.x));
            jsr_pop();
            jsr_push(0x4207);
            held = player_drive_result(held);
            jsr_pop();
            return held;
        }
    }
    if ((RD8(CZP->paused) & 0x01) != 0) {
        return player_resume_play(held);
    }
    held.a = RD8(CZP->track);
    WR8(CZP->a.lo, held.a);
    held.a = SEEK_TRACK_PLAY;
    WR8(CZP->b.hi, held.a);
    jsr_push(0x4216);
    held = held_after(held, cd_search(held.a, held.x));
    jsr_pop();
    jsr_push(0x4219);
    held = player_drive_result(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_start_play)

/*
 * @card 04:421A player_resume_play
 * WHAT IT DOES: Plays on from where the drive is to the end of the disc.
 * HOW: cd_play with _BH $C0 and _DH $C3. Its answer is not looked at.
 * WAITS: through cd_play.
 * Entry: X, Y. Exit: as cd_play leaves them.
 */
Held player_resume_play(Held held)
{
    WR8(CZP->b.hi, PLAY_FROM_HERE);
    held.a = PLAY_END_DISC;
    WR8(CZP->d.hi, held.a);
    jsr_push(0x4225);
    held = held_after(held, cd_play(held.a, held.x));
    jsr_pop();
    return held;
}

HELD_ABI(player_resume_play)

/*
 * @card 04:4299 player_seek_track
 * WHAT IT DOES: Moves the drive to the start of the current track, going to the disc's first track if the
 * current one is not on it.
 * HOW: In a program play (bit 1 of CardPlayerProgramMode) player_show_program_place first. A track not on the
 * disc becomes the first, also at CardPlayerShownTrack. cd_search without playing, its answer to
 * player_drive_result, then player_track_start_times.
 * WAITS: through cd_search.
 * Entry: X, Y. Exit: as player_track_start_times's.
 */
Held player_seek_track(Held held)
{
    bool on_disc;

    if ((RD8(CZP->program_mode) & 0x02) != 0) {
        jsr_push(0x429F);
        held = player_show_program_place();
        jsr_pop();
    }
    held.a = RD8(CZP->track);
    jsr_push(0x42A4);
    on_disc = player_check_track(held.a);
    jsr_pop();
    if (!on_disc) {
        held.a = rd8(CardDiscFirstTrack);
        WR8(CZP->track, held.a);
        WR8(CZP->shown_track, held.a);
    }
    WR8(CZP->a.lo, held.a);
    held.a = SEEK_TRACK_HOLD;
    WR8(CZP->b.hi, held.a);
    jsr_push(0x42AF);
    held = held_after(held, cd_search(held.a, held.x));
    jsr_pop();
    jsr_push(0x42B2);
    held = player_drive_result(held);
    jsr_pop();
    jsr_push(0x42B5);
    held = player_track_start_times(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_seek_track)

/*
 * @card 04:42BF player_drive_result
 * WHAT IT DOES: Notes what a call to the drive says has happened to the disc or the drive.
 * HOW: Answers $0B and $0D set bit 0 of CardPlayerDriveFlags, $1C and $21 bit 1. Otherwise, when
 * CardCdNotReady is 4, cd_contnts is tried until it answers 0, and the disc's tracks and length are compared
 * with those at CardPlayerDiscInfo through _AX and _BX: any difference sets bit 0.
 * WAITS: while cd_contnts fails.
 * Entry: A the drive's answer, X, Y. Exit: A, X, Y as the path leaves them. No caller reads its flags.
 */
Held player_drive_result(Held held)
{
    if (held.a == ERROR_TRAY_OPEN || held.a == ERROR_NO_DISC) {
        SMB(CZP->drive_flags, DISC_CHANGED_BIT);
        return held;
    }
    if (held.a == ERROR_RESET_1 || held.a == ERROR_RESET_2) {
        SMB(CZP->drive_flags, DRIVE_RESET_BIT);
        return held;
    }
    held.a = RD8(CRAM->cd_not_ready);
    if (held.a != NOT_READY) {
        return held;
    }
    do {
        jsr_push(0x42E0);
        held = held_after(held, cd_contnts(held.a, held.x));
        jsr_pop();
    } while (held.a != 0);
    WR8(CZP->a.lo, (uint8_t)CardDiscFirstTrack);
    WR8(CZP->a.hi, (uint8_t)(CardDiscFirstTrack >> 8));
    WR8(CZP->b.lo, (uint8_t)ADDR_OF(CZP->disc_info));
    held.a = (uint8_t)(ADDR_OF(CZP->disc_info) >> 8);
    WR8(CZP->b.hi, held.a);
    for (held.y = 0; held.y < DISC_INFO_BYTES; held.y++) {
        uint8_t kept;

        held.a = RD8_PTR_Y(CZP->a.lo, held.y);
        kept = RD8_PTR_Y(CZP->b.lo, held.y);
        if (held.a != kept) {
            SMB(CZP->drive_flags, DISC_CHANGED_BIT);
            return held;
        }
    }
    return held;
}

HELD_ABI(player_drive_result)

/*
 * @card 04:48CE player_seek_span_from
 * WHAT IT DOES: Moves the drive to where the span being repeated starts.
 * HOW: CardPlayerSpanFrom copied to _AX and _BL, cd_search by time without playing, its answer to
 * player_drive_result.
 * WAITS: through cd_search.
 * Entry: A, X, Y (pushed by the block move). Exit: as player_drive_result's.
 */
Held player_seek_span_from(Held held)
{
    tii(held, ADDR_OF(CZP->span_from_time), ADDR_OF(CZP->a), TIME_BYTES);
    held.a = SEEK_TIME_HOLD;
    WR8(CZP->b.hi, held.a);
    jsr_push(0x48DC);
    held = held_after(held, cd_search(held.a, held.x));
    jsr_pop();
    jsr_push(0x48DF);
    held = player_drive_result(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_seek_span_from)

/*
 * @card 04:4C8A player_read_subq
 * WHAT IT DOES: Reads where the drive is.
 * HOW: cd_subq to CardPlayerSubqStatus, its answer to player_drive_result.
 * WAITS: through cd_subq.
 * Entry: X, Y. Exit: as player_drive_result's.
 */
Held player_read_subq(Held held)
{
    WR8(CZP->b.lo, (uint8_t)ADDR_OF(CZP->subq_status));
    held.a = (uint8_t)(ADDR_OF(CZP->subq_status) >> 8);
    WR8(CZP->b.hi, held.a);
    jsr_push(0x4C95);
    held = held_after(held, cd_subq(held.a, held.x));
    jsr_pop();
    jsr_push(0x4C98);
    held = player_drive_result(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_read_subq)

/*
 * @card 04:55C5 player_reset_drive
 * WHAT IT DOES: Resets the CD unit and reads the disc afresh.
 * HOW: cd_reset; cd_stat 1 until it answers 0, 15 frames apart; cd_contnts; CardCdNotReady and
 * CardPlayerDriveFlags cleared; the disc's tracks and length copied to CardPlayerDiscInfo.
 * WAITS: until the drive is ready.
 * Entry: nothing. Exit: as cd_contnts leaves the registers.
 */
Held player_reset_drive(void)
{
    Held held = { 0, 0, 0 };

    CALL(0x55C8, held = held_after(held, cd_reset()));
    for (;;) {
        held.a = READY_TEST;
        CALL(0x55CD, held = held_after(held, cd_stat(held.a, held.x)));
        if (held.a == 0) {
            break;
        }
        held.y = RETRY_FRAMES;
        CALL(0x55D6, held = player_wait_frames(held));
    }
    CALL(0x55DB, held = held_after(held, cd_contnts(held.a, held.x)));
    WR8(CRAM->cd_not_ready, 0);
    WR8(CZP->drive_flags, 0);
    tii(held, CardDiscFirstTrack, ADDR_OF(CZP->disc_info), DISC_INFO_BYTES);
    return held;
}

void abi_player_reset_drive(void)
{
    abi_leave(player_reset_drive());
}
