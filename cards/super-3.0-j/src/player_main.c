/*
 * The card's CD player: its start, its main loop, and the dispatch of the buttons.
 *
 * The reset maps banks 04-08 at $4000-$DFFF and jumps to $4000. The loop keeps the clock and the lamps up to date,
 * watches the drive, the end of a track, the intro scan and the span, and runs the command the vertical sync
 * handler leaves in CardPlayerCommand. It never returns; the player is left through commands 7 and 8.
 */
#include "player.h"

enum {
    NO_COMMAND = 0xFF, FIRST_DIGIT_COMMAND = 0x12, COMMAND_LEAVE_FOR_DISC = 0x07, DRIVE_CHANGED_BIT = 0,
    DRIVE_RESET_BIT = 1, WIDGET_COLUMN_FIRST = 0x0E, WIDGET_ROW_FIRST = 0x0F, STYLE_BYTES = 6, SPRITE_BYTES = 8,
    FIRST_PAUSE_SECONDS = 0x02, WAIT_PRESS_SECONDS = 4, INTRO_LAST_FRAME = 0x74
};

/*
 * @card 04:4000 player_main
 * WHAT IT DOES: The CD player's start: its state cleared and its screen set up, then the main loop.
 * HOW: player_clear_state and player_screen_init, then player_main_resume.
 * WAITS: does not return.
 * Entry: nothing the player reads. A, X and Y go only onto the stack, pushed by the block moves and pulled back,
 * so they are not carried (a stack byte nothing reads is not game state, Jeff 2026-11-28): the C starts from 0.
 * Exit: does not return.
 */
void player_main(void)
{
    Held held = { 0, 0, 0 };

    CALL(0x4003, player_clear_state(held));
    CALL(0x4006, held = player_screen_init(held));
    player_main_resume(held);
}

void abi_player_main(void)
{
    player_main();
}

/*
 * @card 04:4006 player_main_resume
 * WHAT IT DOES: Sets the panel up for the disc and runs the player's main loop for ever.
 * HOW: The widget's place $0E, $0F, the first style and the cursor's sprite copied in, the cursor put, the program
 * emptied and the table of contents read, a seek of one second and time mode 1 set, no command. The first track's
 * times and squares; the last track's number with the disc time's seconds 2 shown by player_command_time_mode, four
 * seconds or a press waited, then the first track's. The loop: a drive to be reset is reset; a disc gone or changed
 * gives command 7 and puts the cursor on its button. Else, stopped or paused, the time (the time mode's lamp put
 * out in a program, when it is not); playing, the lamp put back, the clock brought up to date, and with a fade the
 * fade's step, else the end of the track, the intro scan's end and the span's end checked. Then the command run.
 * WAITS: for ever.
 * Entry: X, Y; and from player_leave_for_disc with the stack emptied. Exit: does not return.
 */
void player_main_resume(Held held)
{
    held.a = WIDGET_COLUMN_FIRST;
    WR8(CZP->widget_column, held.a);
    held.a = WIDGET_ROW_FIRST;
    WR8(CZP->widget_row, held.a);
    tii(held, CardPlayerStyleFirst, ADDR_OF(CZP->widget_width), STYLE_BYTES);
    tii(held, CardPlayerCursorSpriteFirst, ADDR_OF(CZP->cursor_sprite), SPRITE_BYTES);
    CALL(0x401F, held = player_cursor_first(held));
    CALL(0x4022, held = player_program_reload(held));
    SMB(CZP->seek_seconds, 0);
    SMB(CZP->time_mode, 1);
    held.a = NO_COMMAND;
    WR8(CZP->command, held.a);
    held.a = rd8(CardDiscFirstTrack);
    WR8(CZP->track, held.a);
    CALL(0x4032, held = player_track_start_times(held));
    CALL(0x4035, held = player_show_track_marks(held));
    held.a = rd8(CardDiscFirstTrack + 1);
    WR8(CZP->track, held.a);
    held.a = FIRST_PAUSE_SECONDS;
    WR8(CZP->subq_disc_time[1], held.a);
    CALL(0x4041, held = player_command_time_mode(held));
    held.a = WAIT_PRESS_SECONDS;
    CALL(0x4046, held = player_wait_press(held));
    held.a = rd8(CardDiscFirstTrack);
    WR8(CZP->track, held.a);
    CALL(0x404E, held = player_command_time_mode(held));
    for (;;) {
        if ((RD8(CZP->drive_flags) & (1u << DRIVE_RESET_BIT)) != 0) {
            CALL(0x4054, held = player_reset_drive());
        } else if ((RD8(CZP->drive_flags) & (1u << DRIVE_CHANGED_BIT)) != 0) {
            held.a = COMMAND_LEAVE_FOR_DISC;
            WR8(CZP->command, held.a);
            CALL(0x4060, held = player_cursor_move(held.a));
            CALL(0x4090, held = player_run_command(held));
            continue;
        }
        if ((RD8(CZP->playing) & 0x01) == 0) {
            if ((RD8(CZP->paused) & 0x01) == 0 && (RD8(CZP->program_mode) & 0x01) != 0
                && (RD8(CZP->time_mode_off) & 0x01) == 0) {
                CALL(0x4071, held = player_hide_time_mode());
            }
            CALL(0x4074, held = player_show_time(held));
            CALL(0x4090, held = player_run_command(held));
            continue;
        }
        if ((RD8(CZP->time_mode_off) & 0x01) != 0) {
            CALL(0x407C, held = player_show_time_mode());
        }
        CALL(0x407F, held = player_update_time(held));
        if ((RD8(CZP->fading) & 0x01) != 0) {
            CALL(0x4085, held = player_fade_step(held));
            continue;
        }
        CALL(0x4089, held = player_check_play_end(held));
        CALL(0x408B, held = player_check_intro_end(held));
        CALL(0x408E, held = player_check_span_end(held));
        CALL(0x4090, held = player_run_command(held));
    }
}

void abi_player_main_resume(void)
{
    player_main_resume(abi_held());
}

/*
 * @card 04:4092 player_check_play_end
 * WHAT IT DOES: Goes on to the next track when the drive has stopped playing by itself.
 * HOW: Playing and not paused, with a status from cd_subq other than 0 and no span repeated: player_skip_forward.
 * WAITS: through player_skip_forward.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_check_play_end(Held held)
{
    if ((RD8(CZP->playing) & 0x01) == 0 || (RD8(CZP->paused) & 0x01) != 0) {
        return held;
    }
    held.a = RD8(CZP->subq_status);
    if (held.a == 0 || (RD8(CZP->span) & 0x02) != 0) {
        return held;
    }
    CALL(0x40A2, held = player_skip_forward(held));
    return held;
}

HELD_ABI(player_check_play_end)

/*
 * @card 04:40A3 player_check_intro_end
 * WHAT IT DOES: In an intro scan, goes on to the next track once the scan's seconds of this one have played.
 * HOW: With bit 0 of CardPlayerIntroScan: the time within the track at a minute or more, or its seconds above
 * CardPlayerIntroSeconds, or equal with the frames at $74 or more: player_skip_forward.
 * WAITS: through player_skip_forward.
 * Entry: X, Y. Exit: as the path taken leaves them.
 */
Held player_check_intro_end(Held held)
{
    if ((RD8(CZP->intro_scan) & 0x01) == 0) {
        return held;
    }
    held.a = RD8(CZP->subq_track_time[0]);
    if (held.a == 0) {
        uint8_t seconds;

        held.a = RD8(CZP->subq_track_time[1]);
        seconds = RD8(CZP->intro_seconds);
        if (held.a < seconds) {
            return held;
        }
        if (held.a == seconds) {
            held.a = RD8(CZP->subq_track_time[2]);
            if (held.a < INTRO_LAST_FRAME) {
                return held;
            }
        }
    }
    CALL(0x40BB, held = player_skip_forward(held));
    return held;
}

HELD_ABI(player_check_intro_end)

/* From $40DF: the JMP through CardPlayerCommands by X, the command doubled; the routine returns to the JSR's caller. */
static Held run_from_table(Held held)
{
    uint8_t low = RD8_IDX(COL(CARDPLAYERCOMMANDS->at), held.x);
    uint8_t high = RD8_IDX((uint16_t)(COL(CARDPLAYERCOMMANDS->at) + 1), held.x);

    switch ((uint16_t)(low | (high << 8))) {
    case 0x4106:
        return player_command_play(held);
    case 0x4301:
        return player_command_pause(held);
    case 0x435D:
        return player_command_stop();
    case 0x44D6:
        return player_command_back(held);
    case 0x43DA:
        return player_command_forward(held);
    case 0x468F:
        return player_command_rewind(held);
    case 0x45B6:
        return player_command_fast_forward(held);
    case 0x4A09:
        return player_leave_for_disc(held);
    case 0x55E8:
        player_leave_for_program17(held);
        return held;
    case 0x4981:
        return player_command_time_mode(held);
    case 0x46F0:
        return player_command_fade(held);
    case 0x4AC9:
        return player_command_program_add(held);
    case 0x4B76:
        return player_command_program_clear(held);
    case 0x48E0:
        return player_command_intro_scan();
    case 0x47AD:
        return player_command_repeat(held);
    case 0x47C2:
        return player_command_span(held);
    case 0x4777:
        return player_command_play_order(held);
    default: /* $49F8, command $11: the table's 18 words are all the commands below $12 */
        return player_command_auto_pause(held);
    }
}

/*
 * @card 04:40BC player_run_command
 * WHAT IT DOES: Runs the command waiting in CardPlayerCommand, if any.
 * HOW: $FF is none. Else it is kept at CardPlayerCommandRun; $12 and up go to player_command_digit, the others
 * through CardPlayerCommands with X the command doubled, then CardPlayerDigitTime is cleared. Unless a new
 * command came while it ran, CardPlayerCommand becomes $FF.
 * WAITS: as the command run.
 * Entry: X, Y. Exit: A the command left waiting; X, Y as the command leaves them.
 */
Held player_run_command(Held held)
{
    held.a = RD8(CZP->command);
    if (held.a == NO_COMMAND) {
        return held;
    }
    WR8(CZP->command_run, held.a);
    if (held.a >= FIRST_DIGIT_COMMAND) {
        CALL(0x40CB, held = player_command_digit(held));
    } else {
        held.a = (uint8_t)(held.a << 1);
        held.x = held.a;
        CALL(0x40D2, held = run_from_table(held));
        WR8(CZP->digit_time, 0);
    }
    held.a = RD8(CZP->command);
    if (held.a == RD8(CZP->command_run)) {
        held.a = NO_COMMAND;
    }
    WR8(CZP->command, held.a);
    return held;
}

HELD_ABI(player_run_command)
