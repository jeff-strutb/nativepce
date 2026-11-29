/*
 * The card's CD+G player: the menu, the drive and the numbers over the picture.
 *
 * Eleven items, each a sprite of CardCdgMenuSprites: play, pause, stop, back, forward, channel down, channel up, the
 * time shown, repeat, the disc again and back to the CD player. The pad's I runs the item the cursor is on while the
 * menu shows, SELECT shows or hides it, the directions move the cursor by CardCdgMenuMoves. The numbers show the
 * channel, the track and, as chosen, the track's or the disc's minutes and seconds.
 *
 * The cd_* calls are given the A they are entered with (where one is pushed, it is the A the original holds); an X
 * a call only pushes, below the stack pointer where nothing reads it, is given as 0 unless the original's X is a
 * value this code holds (a stack byte nothing reads is not game state, Jeff, 2026-11-28).
 */
#include "player17.h"

enum {
    BIT0 = 0x01, KEY_I = 0x01, KEY_SELECT = 0x04, KEY_DIRECTIONS = 0xF0, NO_ITEM = 0xFF,
    SAME_FRAMES_LIMIT = 0x80, CHANNEL_DIGITS = 0x0F, CHANNEL_START = 4, TIME_STEP = 3, TIME_NOT_SHOWN = 0x04,
    ICON_PLAY = 0, ICON_PAUSE = 2, ICON_BACK = 4, ICON_FORWARD = 5, ICON_TIME = 8, ICON_REPEAT = 9,
    ICON_DISC = 0x0A, ICON_LEAVE = 0x0B, LIT = 1, LIT_DISC = 3, IN_FRONT = 0x80, ICON_ATTRIBUTE = 14,
    SPRITE_BYTES = 8, MENU_SPRITE_BYTES = 0x68, NUMBER_SPRITE_BYTES = 0x58,
    ITEM_PAUSE_DOUBLED = 2, CURSOR_SPRITE = 0x0B, CURSOR_START_X = 0x0118, CURSOR_START_Y = 0x0054, ITEM_DISC = 9,
    NUMBERS_Y = 0x38, DIGIT_PATTERNS = 0x80, CHANNEL_SPRITE = 1, NUMBERS_SPRITE = 4,
    PLAY_TO_DISC_END = 0xC0, PLAY_MODE = 0xC3, SEARCH_BY_TRACK = 0x80, DINFO_TRACK = 2, DATA_TRACK = 0x04,
    WAIT_RETRY_FRAMES = 0x10, NOT_READY_RETRY = 4, PAD_I_ALONE = 1, STAT_TEST = 1,
    LAST_FRAME = 0x74, FRAMES_AND_ONE = 0x75, LAST_SECOND = 0x59, SECONDS_AND_ONE = 0x60,
    VDC_MAWR_REG = 0, VDC_DATA_REG = 2, MENU_SPRITES_IN_VRAM = 0x0F2C, NUMBER_SPRITES_IN_VRAM = 0x0F00,
    MPR6_BIT = 0x40, CARD_BANK_1 = 0x01, STACK_TOP = 0xFF, REPEAT_SECONDS = 3,
    DRIVE_ERROR_0D = 0x0D, DRIVE_ERROR_0B = 0x0B, DRIVE_ERROR_1C = 0x1C, DRIVE_ERROR_04 = 0x04, DRIVE_ERROR_21 = 0x21
};

/* LDX #$FF, TXS: the stack emptied before the CD player is started. */
static void empty_stack_shim(void)
{
    cpu.x = STACK_TOP;
    cpu.s = STACK_TOP;
}

/* SEI before the CD player is started. */
static void stop_interrupts_shim(void)
{
    sei();
}

/* A digit of a packed decimal byte as a sprite pattern: the low digit's ASL and ADC #$80. */
static uint8_t low_digit_pattern(uint8_t value)
{
    return (uint8_t)(((value & 0x0F) << 1) + DIGIT_PATTERNS);
}

/* The high digit's: AND #$F0, three LSRs and ADC #$80. */
static uint8_t high_digit_pattern(uint8_t value)
{
    return (uint8_t)(((value & 0xF0) >> 3) + DIGIT_PATTERNS);
}

/* One number sprite: its pattern and X, then sat_put_sprite with the value in Y. */
static void put_digit(uint16_t ret, uint8_t pattern, uint16_t x, uint8_t y)
{
    WR8(CRAM->sprite_pattern, pattern);
    WR8(CRAM->sprite_x, (uint8_t)x);
    WR8(CRAM->sprite_x_hi, (uint8_t)(x >> 8));
    CALL(ret, (void)sat_put_sprite(y));
}

/* The row of number sprites: their Y and attribute, and the first entry of the sprite table they go to. */
static void start_digits(uint8_t entry)
{
    WR8(CRAM->sprite, NUMBERS_Y);
    WR8(CRAM->sprite_y_hi, 0);
    WR8(CRAM->sprite_attribute_hi, 0);
    WR8(CRAM->sat_flag, entry);
}

/*
 * @card 17:566D cdg_frame
 * WHAT IT DOES: Once a frame: watches the subcode, acts on the pad, and follows the play.
 * HOW: Only after a vertical blank (CardCdgFrame, cleared). The subcode byte the same as the frame before for 128
 * frames: cdg_restart. A button: cdg_pad_act, then cdg_channel_if_shown, which it runs into (the JSR at $569E lies
 * in cdg_numbers_if_shown's block). Else, playing and not paused: cdg_check_end, the track from CardCdgSubq shown,
 * and cdg_numbers_if_shown, which it runs into.
 * WAITS: as what it calls.
 * Entry: nothing. Exit: as the path leaves them.
 */
void cdg_frame(void)
{
    uint8_t value;

    if (RD8(CGZP->frame) == 0) {
        return;
    }
    WR8(CGZP->frame, 0);
    value = RD8(CGZP->subcode_last);
    if (value == RD8(CGZP->subcode_before)) {
        if ((INC8(CGZP->same_frames) & SAME_FRAMES_LIMIT) != 0) {
            cdg_restart();
            return;
        }
    } else {
        WR8(CGZP->subcode_before, value);
        WR8(CGZP->same_frames, 0);
    }
    value = RD8(CPLAYER->pad_keys[0]);
    if (value != 0) {
        CALL(0x56A1, cdg_pad_act(value));
        cdg_channel_if_shown();
        return;
    }
    if ((RD8(CGZP->playing) & BIT0) == 0) {
        return;
    }
    if ((RD8(CGZP->paused) & BIT0) != 0) {
        return;
    }
    CALL(0x5692, cdg_check_end());
    value = RD8(CCDG->subq[1]);
    WR8(CCDG->track, value);
    cdg_numbers_if_shown();
}

void abi_cdg_frame(void)
{
    cdg_frame();
}

/*
 * @card 17:5698 cdg_numbers_if_shown
 * WHAT IT DOES: Shows the track and the time, if they are shown.
 * HOW: Bit 0 of CardCdgTimeShown: a JMP to cdg_show_numbers. (Its block holds cdg_frame's JSR to cdg_pad_act at
 * $569E, which runs into cdg_channel_if_shown.)
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_show_numbers, or the test.
 */
void cdg_numbers_if_shown(void)
{
    if ((RD8(CGZP->time_shown) & BIT0) == 0) {
        return;
    }
    cdg_show_numbers();
}

void abi_cdg_numbers_if_shown(void)
{
    cdg_numbers_if_shown();
}

/*
 * @card 17:56A1 cdg_channel_if_shown
 * WHAT IT DOES: Shows the channel, the track and the time, if they are shown.
 * HOW: Bit 0 of CardCdgTimeShown: cdg_show_channel.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_show_channel, or the test.
 */
void cdg_channel_if_shown(void)
{
    if ((RD8(CGZP->time_shown) & BIT0) == 0) {
        return;
    }
    CALL(0x56A7, cdg_show_channel());
}

void abi_cdg_channel_if_shown(void)
{
    cdg_channel_if_shown();
}

/*
 * @card 17:56A8 cdg_item_play
 * WHAT IT DOES: The menu's play: plays from the pause, or plays the chosen track from its start.
 * HOW: Paused: cdg_ring_reset, not paused, playing; the menu's lights and ex_sprdma while it shows; cdg_resume.
 * Else, unless already playing: the same, then CardCdgPlayAfterSeek 1 and cdg_seek_track. Then cdg_subcode_start.
 * WAITS: on the drive.
 * Entry: nothing. Exit: A $10, or the test.
 */
void cdg_item_play(void)
{
    if ((RD8(CGZP->paused) & BIT0) != 0) {
        CALL(0x56CD, cdg_ring_reset());
        WR8(CGZP->paused, 0);
        (void)SMB(CGZP->playing, 0);
        if (RD8(CCDG->menu_shown) != 0) {
            CALL(0x56D9, cdg_menu_lights());
            CALL(0x56DC, (void)ex_sprdma());
        }
        CALL(0x56DF, cdg_resume());
    } else {
        if ((RD8(CGZP->playing) & BIT0) != 0) {
            return;
        }
        CALL(0x56B1, cdg_ring_reset());
        WR8(CGZP->paused, 0);
        (void)SMB(CGZP->playing, 0);
        if (RD8(CCDG->menu_shown) != 0) {
            CALL(0x56BD, cdg_menu_lights());
            CALL(0x56C0, (void)ex_sprdma());
        }
        WR8(CCDG->play_after_seek, 1);
        CALL(0x56C8, cdg_seek_track());
    }
    CALL(0x56E2, cdg_subcode_start());
}

void abi_cdg_item_play(void)
{
    cdg_item_play();
}

/*
 * @card 17:56E3 cdg_item_pause
 * WHAT IT DOES: The menu's pause.
 * HOW: Only playing and not paused: cdg_ring_reset, cd_pause (X only pushed: 0), cdg_check_drive with its answer
 * (A as it was, 2, where cd_pause leaves A alone), paused, and the menu's lights.
 * WAITS: on the drive.
 * Entry: A 2, the item doubled (cdg_menu_dispatch). Exit: as cdg_menu_lights, or the test.
 */
void cdg_item_pause(void)
{
    CdPause pause;

    if ((RD8(CGZP->playing) & BIT0) == 0) {
        return;
    }
    if ((RD8(CGZP->paused) & BIT0) != 0) {
        return;
    }
    CALL(0x56EC, cdg_ring_reset());
    CALL(0x56EF, pause = cd_pause(0));
    CALL(0x56F2, cdg_check_drive(cdg_exit_a(pause, ITEM_PAUSE_DOUBLED)));
    (void)SMB(CGZP->paused, 0);
    CALL(0x56F7, cdg_menu_lights());
}

void abi_cdg_item_pause(void)
{
    cdg_item_pause();
}

/*
 * @card 17:56F8 cdg_item_stop
 * WHAT IT DOES: The menu's stop: goes back to the first track, paused at its start, and blanks the picture.
 * HOW: Only playing: cdg_ring_reset, not playing nor paused; the menu's lights while it shows; cdg_seek_first and
 * cdg_subcode_start; cdg_decode_pack until the subcode's track is the disc's first; cdg_ring_reset, that track
 * chosen, cdg_track_start_time, cdg_numbers_if_shown and cdg_blank.
 * WAITS: on the drive and the subcode.
 * Entry: nothing. Exit: as cdg_blank, or the test.
 */
void cdg_item_stop(void)
{
    uint8_t track;

    if ((RD8(CGZP->playing) & BIT0) == 0) {
        return;
    }
    CALL(0x56FE, cdg_ring_reset());
    WR8(CGZP->playing, 0);
    WR8(CGZP->paused, 0);
    if (RD8(CCDG->menu_shown) != 0) {
        CALL(0x570A, cdg_menu_lights());
    }
    CALL(0x570D, cdg_seek_first());
    CALL(0x5710, cdg_subcode_start());
    do {
        CALL(0x5713, cdg_decode_pack());
        track = RD8(CCDG->subq[1]);
    } while (track != RD8(CRAM->disc_first_track[0]));
    CALL(0x571E, cdg_ring_reset());
    WR8(CCDG->track, track);
    CALL(0x5724, cdg_track_start_time());
    CALL(0x5727, cdg_numbers_if_shown());
    CALL(0x572A, cdg_blank());
}

void abi_cdg_item_stop(void)
{
    cdg_item_stop();
}

/*
 * @card 17:572B cdg_item_back
 * WHAT IT DOES: The menu's back: the track before, or the start of this one.
 * HOW: Stopped: the track before (none before the first) chosen, cdg_track_start_time and a JMP to
 * cdg_numbers_if_shown. Playing: CardCdgPlayAfterSeek 1, 0 when paused; within the track's first three seconds the
 * track before (at the first, nothing more is done), else this one again; cdg_ring_reset, the back icon lit at
 * once, cdg_seek_track, cdg_subcode_start unless paused, and the icon unlit.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as the path's last call.
 */
void cdg_item_back(void)
{
    uint8_t track = RD8(CCDG->track);

    if ((RD8(CGZP->playing) & BIT0) == 0) {
        if (track != RD8(CRAM->disc_first_track[0])) {
            CALL(0x5775, track = player_bcd_decrement(track).value);
        }
        WR8(CCDG->track, track);
        CALL(0x577B, cdg_track_start_time());
        cdg_numbers_if_shown();
        return;
    }
    WR8(CCDG->play_after_seek, 1);
    if ((RD8(CGZP->paused) & BIT0) != 0) {
        WR8(CCDG->play_after_seek, 0);
    }
    if (RD8(CCDG->subq[3]) == 0 && RD8(CCDG->subq[4]) < REPEAT_SECONDS) {
        track = RD8(CCDG->track);
        if (track == RD8(CRAM->disc_first_track[0])) {
            return;
        }
        CALL(0x5753, track = player_bcd_decrement(track).value);
        WR8(CCDG->track, track);
    }
    CALL(0x5759, cdg_ring_reset());
    CALL(0x575E, cdg_light_at_once(ICON_BACK));
    CALL(0x5761, cdg_seek_track());
    if ((RD8(CGZP->paused) & BIT0) == 0) {
        CALL(0x5767, cdg_subcode_start());
    }
    CALL(0x576C, cdg_light_off(ICON_BACK));
}

void abi_cdg_item_back(void)
{
    cdg_item_back();
}

/*
 * @card 17:577E cdg_item_forward
 * WHAT IT DOES: The menu's forward: the next track; after the last, the first when repeating.
 * HOW: Stopped: the next track (at the last, the first when repeating, else the last again) chosen,
 * cdg_track_start_time and a JMP to cdg_numbers_if_shown. Playing: the next track (at the last and not repeating,
 * nothing is done); cdg_ring_reset, the forward icon lit at once, CardCdgPlayAfterSeek 1 (0 when paused),
 * cdg_seek_track, cdg_subcode_start unless paused, and the icon unlit.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as the path's last call.
 */
void cdg_item_forward(void)
{
    uint8_t track = RD8(CCDG->track);

    if ((RD8(CGZP->playing) & BIT0) == 0) {
        if (track != RD8(CRAM->disc_first_track[1])) {
            CALL(0x57C4, track = player_bcd_increment(track));
        } else if ((RD8(CGZP->repeat) & BIT0) != 0) {
            track = RD8(CRAM->disc_first_track[0]);
        }
        WR8(CCDG->track, track);
        CALL(0x57D2, cdg_track_start_time());
        cdg_numbers_if_shown();
        return;
    }
    track = RD8(CCDG->track);
    if (track == RD8(CRAM->disc_first_track[1])) {
        if ((RD8(CGZP->repeat) & BIT0) == 0) {
            return;
        }
        track = RD8(CRAM->disc_first_track[0]);
    } else {
        CALL(0x5797, track = player_bcd_increment(track));
    }
    WR8(CCDG->track, track);
    CALL(0x579D, cdg_ring_reset());
    CALL(0x57A2, cdg_light_at_once(ICON_FORWARD));
    WR8(CCDG->play_after_seek, 1);
    if ((RD8(CGZP->paused) & BIT0) != 0) {
        WR8(CCDG->play_after_seek, 0);
    }
    CALL(0x57B0, cdg_seek_track());
    if ((RD8(CGZP->paused) & BIT0) == 0) {
        CALL(0x57B6, cdg_subcode_start());
    }
    CALL(0x57BB, cdg_light_off(ICON_FORWARD));
}

void abi_cdg_item_forward(void)
{
    cdg_item_forward();
}

/*
 * @card 17:57D5 cdg_item_channel_up
 * WHAT IT DOES: The menu's channel up, to 15 at most.
 * HOW: CardCdgChannel's channel plus one in four bits; 0 (past 15) becomes 15; then a JMP to cdg_channel_if_shown.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_channel_if_shown.
 */
void cdg_item_channel_up(void)
{
    uint8_t channel = (uint8_t)(((RD8(CGZP->channel) >> 2) + 1) & CHANNEL_DIGITS);

    if (channel == 0) {
        channel = CHANNEL_DIGITS;
    }
    WR8(CGZP->channel, (uint8_t)(channel << 2));
    cdg_channel_if_shown();
}

void abi_cdg_item_channel_up(void)
{
    cdg_item_channel_up();
}

/*
 * @card 17:57E2 cdg_item_channel_down
 * WHAT IT DOES: The menu's channel down, to 1 at least.
 * HOW: CardCdgChannel's channel less one in four bits; 0 becomes 1; then a JMP to cdg_channel_if_shown.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_channel_if_shown.
 */
void cdg_item_channel_down(void)
{
    uint8_t channel = (uint8_t)(((RD8(CGZP->channel) >> 2) - 1) & CHANNEL_DIGITS);

    if (channel == 0) {
        channel = 1;
    }
    WR8(CGZP->channel, (uint8_t)(channel << 2));
    cdg_channel_if_shown();
}

void abi_cdg_item_channel_down(void)
{
    cdg_item_channel_down();
}

/*
 * @card 17:57F4 cdg_item_time
 * WHAT IT DOES: The menu's time: on a new press, the time shown goes from none to the track's to the disc's and back.
 * HOW: No new press of the first pad: a JMP to cdg_numbers_if_shown. CardCdgTimeChoice past 3 (bit 2): back to 0
 * and a JMP to cdg_menu_lights. Else plus 3 with bit 0 set (0, 3, 7), into CardCdgTimeChoice and
 * CardCdgTimeShown; the menu's lights; then TXA: cdg_numbers_reset when the X the lights leave (CardCdgRepeat,
 * not the choice kept before them) is 0; and a JMP to cdg_numbers_if_shown.
 * WAITS: no.
 * Entry: nothing. Exit: as the path's last call.
 */
void cdg_item_time(void)
{
    uint8_t x;
    uint8_t choice;

    if (RD8(CRAM->pad_pressed[0]) == 0) {
        cdg_numbers_if_shown();
        return;
    }
    if ((RD8(CGZP->time_choice) & TIME_NOT_SHOWN) != 0) {
        WR8(CGZP->time_choice, 0);
        cdg_menu_lights();
        return;
    }
    choice = (uint8_t)((RD8(CGZP->time_choice) + TIME_STEP) | BIT0);
    WR8(CGZP->time_choice, choice);
    WR8(CGZP->time_shown, choice);
    CALL(0x580B, x = cdg_menu_lights());
    if (x == 0) {
        CALL(0x5811, cdg_numbers_reset());
    }
    cdg_numbers_if_shown();
}

void abi_cdg_item_time(void)
{
    cdg_item_time();
}

/*
 * @card 17:5819 cdg_item_repeat
 * WHAT IT DOES: The menu's repeat: on a new press, turns it on or off.
 * HOW: A new press of the first pad: bit 0 of CardCdgRepeat flipped and the menu's lights. Then a JMP to
 * cdg_numbers_if_shown.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_numbers_if_shown.
 */
void cdg_item_repeat(void)
{
    if (RD8(CRAM->pad_pressed[0]) != 0) {
        (void)RMW8(CGZP->repeat, old_, old_ ^ BIT0);
        CALL(0x5827, cdg_menu_lights());
    }
    cdg_numbers_if_shown();
}

void abi_cdg_item_repeat(void)
{
    cdg_item_repeat();
}

/*
 * @card 17:582A cdg_item_disc
 * WHAT IT DOES: The menu's disc item, also where a drive error or a stopped subcode leads: waits for a disc and
 * button I, then starts again; a disc with a data track goes to the card's reset.
 * HOW: The subcode watch cleared, cdg_ring_reset, channel 1, track 1 chosen and in CardCdgSubq, the subcode's track
 * and disc times cleared; cdg_show_channel, cdg_lights_clear, cdg_blank, the disc icon lit (palette 3),
 * cdg_cursor_put and ex_sprdma. Then: cd_reset, the first pad's new presses cleared and waited on until they are I
 * alone; cd_stat 1 (X the try, pushed around it) up to 255 times 16 frames apart until it answers 0, else cd_reset
 * again. cd_contnts; cd_dinfo 2 of each track from the first to the last into CardCdgTrackInfo: a data track goes to
 * vec_cd_boot ($E000); none, cdg_seek_first and a JMP to cdg_start ($4000).
 * WAITS: on the user and the drive.
 * Entry: nothing. Exit: does not return. The X and Y the calls are given after cd_stat are those the calls before
 * leave (only pushed).
 */
void cdg_item_disc(void)
{
    CdStat stat;
    CardExit e;
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t track;

    WR8(CGZP->same_frames, 0);
    WR8(CGZP->subcode_last, 0);
    WR8(CGZP->subcode_before, 0);
    CALL(0x5833, cdg_ring_reset());
    WR8(CGZP->channel, CHANNEL_START);
    WR8(CCDG->track, 1);
    WR8(CCDG->subq[1], 1);
    WR8(CCDG->subq[3], 0);
    WR8(CCDG->subq[4], 0);
    WR8(CCDG->subq[5], 0);
    WR8(CCDG->subq[7], 0);
    WR8(CCDG->subq[8], 0);
    WR8(CCDG->subq[9], 0);
    CALL(0x5854, cdg_show_channel());
    CALL(0x5857, cdg_lights_clear());
    CALL(0x585A, cdg_blank());
    CALL(0x5861, cdg_light(ICON_DISC, LIT_DISC));
    CALL(0x5864, cdg_cursor_put());
    CALL(0x5867, (void)ex_sprdma());
    for (;;) {
        bool ready = false;

        CALL(0x586A, (void)cd_reset());
        WR8(CRAM->pad_pressed[0], 0);
        while (RD8(CRAM->pad_pressed[0]) != PAD_I_ALONE) {
        }
        x = 0;
        for (;;) {
            x++;
            push8(x);
            CALL(0x587C, stat = cd_stat(STAT_TEST, x));
            x = pull8();
            if (cdg_exit_a(stat, STAT_TEST) == 0) {
                ready = true;
                break;
            }
            if (x == 0) {
                break;
            }
            CALL(0x588A, cdg_wait_frames(WAIT_RETRY_FRAMES));
        }
        if (ready) {
            break;
        }
    }
    CALL(0x588F, e = cd_contnts(0, x));
    if (e.set_x) {
        x = e.x;
    }
    if (e.set_y) {
        y = e.y;
    }
    track = RD8(CRAM->disc_first_track[0]);
    for (;;) {
        push8(track);
        WR8(CZP->a.hi, track);
        WR8(CZP->a.lo, DINFO_TRACK);
        WR8(CZP->b.lo, (uint8_t)COL(CCDG->track_info));
        WR8(CZP->b.hi, (uint8_t)(COL(CCDG->track_info) >> 8));
        CALL(0x58A4, e = cd_dinfo((uint8_t)(COL(CCDG->track_info) >> 8), x));
        if (e.set_x) {
            x = e.x;
        }
        if (e.set_y) {
            y = e.y;
        }
        track = pull8();
        if ((RD8(CCDG->track_info[3]) & DATA_TRACK) != 0) {
            vec_cd_boot(y);
            return;
        }
        if (track >= RD8(CRAM->disc_first_track[1])) {
            break;
        }
        track = bcd_add(track, 1, false).value;
    }
    CALL(0x58BA, cdg_seek_first());
    cdg_start();
}

void abi_cdg_item_disc(void)
{
    cdg_item_disc();
}

/*
 * @card 17:58C0 cdg_item_leave
 * WHAT IT DOES: The menu's last item: back to the CD player.
 * HOW: cdg_lights_clear, its icon lit at once, and cdg_leave, which it runs into.
 * WAITS: as cdg_leave.
 * Entry: nothing. Exit: does not return.
 */
void cdg_item_leave(void)
{
    CALL(0x58C3, cdg_lights_clear());
    CALL(0x58C8, cdg_light_at_once(ICON_LEAVE));
    cdg_leave();
}

void abi_cdg_item_leave(void)
{
    cdg_item_leave();
}

/*
 * @card 17:58C8 cdg_leave
 * WHAT IT DOES: Leaves for the CD player, the disc at the start of its first track, paused.
 * HOW: cdg_ring_reset, cdg_blank, the first track chosen and cdg_seek_track without play; SEI, the CD unit's
 * interrupts off, the scroll 0; bank 1 at MPR6, init_card_vectors (X and Y only pushed by its block move: 0) and
 * init_card_hardware; the stack emptied and a JMP to card_start_player ($E12C), the reset's start of the CD player.
 * WAITS: on the drive.
 * Entry: nothing (cdg_check_end branches here at the disc's end when not repeating). Exit: does not return.
 */
void cdg_leave(void)
{
    uint8_t track;

    CALL(0x58CB, cdg_ring_reset());
    CALL(0x58CE, cdg_blank());
    track = RD8(CRAM->disc_first_track[0]);
    WR8(CCDG->track, track);
    WR8(CCDG->play_after_seek, 0);
    CALL(0x58DA, cdg_seek_track());
    stop_interrupts_shim();
    WR8(CCDU->irq_control, 0);
    WR8(CRAM->scroll_x.lo, 0);
    WR8(CRAM->scroll_x.hi, 0);
    WR8(CRAM->scroll_y.lo, 0);
    WR8(CRAM->scroll_y.hi, 0);
    tam(MPR6_BIT, CARD_BANK_1);
    CALL(0x58F1, (void)init_card_vectors(0, 0));
    CALL(0x58F4, (void)init_card_hardware());
    empty_stack_shim();
    card_start_player();
}

void abi_cdg_leave(void)
{
    cdg_leave();
}

/*
 * @card 17:58FA cdg_check_end
 * WHAT IT DOES: At the disc's end: plays it again from the first track when repeating, else leaves for the CD player.
 * HOW: The subcode's disc time against CardCdgDiscLast, minutes, seconds and frames, each at least its own. At the
 * end: not repeating, a branch to cdg_leave; repeating, cdg_item_stop and cdg_item_play.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as the path leaves them.
 */
void cdg_check_end(void)
{
    for (uint8_t i = 0; i < 3; i++) {
        uint8_t now = RD8(CCDG->subq[7 + i]);

        if (now < RD8(CCDG->disc_last[i])) {
            return;
        }
    }
    if ((RD8(CGZP->repeat) & BIT0) == 0) {
        cdg_leave();
        return;
    }
    CALL(0x5918, cdg_item_stop());
    CALL(0x591B, cdg_item_play());
}

void abi_cdg_check_end(void)
{
    cdg_check_end();
}

/*
 * @card 17:5928 cdg_resume
 * WHAT IT DOES: Plays on from where the disc is, to the end of the disc.
 * HOW: _BH $C0, _DH $C3 and cd_play (A $C3; X only pushed: 0); a JMP to cdg_check_drive with its answer.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as cdg_check_drive.
 */
void cdg_resume(void)
{
    CdPlay play;

    WR8(CZP->b.hi, PLAY_TO_DISC_END);
    WR8(CZP->d.hi, PLAY_MODE);
    CALL(0x5933, play = cd_play(PLAY_MODE, 0));
    cdg_check_drive(cdg_exit_a(play, PLAY_MODE));
}

void abi_cdg_resume(void)
{
    cdg_resume();
}

/*
 * @card 17:5936 cdg_seek_track
 * WHAT IT DOES: Seeks to the chosen track, and plays or pauses there; then the times from its start.
 * HOW: _BH $80 (by track) with CardCdgPlayAfterSeek in bit 1, _AL the track; cd_search (A the track; X only
 * pushed: 0), cdg_check_drive with its answer; then cdg_track_start_time, which it runs into.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as cdg_track_start_time.
 */
void cdg_seek_track(void)
{
    CdSearch search;
    uint8_t track;

    WR8(CZP->b.hi, (uint8_t)((RD8(CCDG->play_after_seek) << 1) | SEARCH_BY_TRACK));
    track = RD8(CCDG->track);
    WR8(CZP->a.lo, track);
    CALL(0x5946, search = cd_search(track, 0));
    CALL(0x5949, cdg_check_drive(cdg_exit_a(search, track)));
    cdg_track_start_time();
}

void abi_cdg_seek_track(void)
{
    cdg_seek_track();
}

/*
 * @card 17:5949 cdg_track_start_time
 * WHAT IT DOES: Sets the times shown to the chosen track's start.
 * HOW: The subcode's track time cleared; cd_dinfo 2 for the track (A $3C; X only pushed: 0) writes its start into
 * the subcode's disc time; a JMP to cdg_check_drive with its answer.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as cdg_check_drive.
 */
void cdg_track_start_time(void)
{
    CardExit info;
    uint8_t track;

    WR8(CCDG->subq[3], 0);
    WR8(CCDG->subq[4], 0);
    WR8(CCDG->subq[5], 0);
    WR8(CZP->a.lo, DINFO_TRACK);
    track = RD8(CCDG->track);
    WR8(CZP->a.hi, track);
    WR8(CZP->b.lo, (uint8_t)ADDR_OF(CCDG->subq[7]));
    WR8(CZP->b.hi, (uint8_t)(ADDR_OF(CCDG->subq[7]) >> 8));
    CALL(0x5966, info = cd_dinfo((uint8_t)(ADDR_OF(CCDG->subq[7]) >> 8), 0));
    cdg_check_drive(cdg_exit_a(info, (uint8_t)(ADDR_OF(CCDG->subq[7]) >> 8)));
}

void abi_cdg_track_start_time(void)
{
    cdg_track_start_time();
}

/*
 * @card 17:5969 cdg_wait_disc
 * WHAT IT DOES: Waits for the drive to be ready, then stops there with the first track chosen.
 * HOW: cd_test_unit (X only pushed: 0) until it answers well; an answer of 4 tries again, any other failure
 * returns. Ready: not playing nor paused, CardCdgPlayAfterSeek 0, cd_contnts, the first track chosen, and a JMP to
 * cdg_track_start_time.
 * WAITS: on the drive.
 * Entry: nothing. Exit: failed: C 1, A the answer. Else as cdg_track_start_time.
 */
void cdg_wait_disc(void)
{
    CardExit test;
    uint8_t track;

    for (;;) {
        CALL(0x596C, test = cd_test_unit(0));
        if (!test.c) {
            break;
        }
        if (cdg_exit_a(test, 0) != NOT_READY_RETRY) {
            return;
        }
    }
    WR8(CGZP->playing, 0);
    WR8(CGZP->paused, 0);
    WR8(CCDG->play_after_seek, 0);
    CALL(0x597D, (void)cd_contnts(cdg_exit_a(test, 0), 0));
    track = RD8(CRAM->disc_first_track[0]);
    WR8(CCDG->track, track);
    cdg_track_start_time();
}

void abi_cdg_wait_disc(void)
{
    cdg_wait_disc();
}

/*
 * @card 17:5986 cdg_menu_start
 * WHAT IT DOES: Starts the menu: the disc's end worked out, the drive waited on, the numbers and the menu shown.
 * HOW: The subcode watch cleared; cdg_disc_last, ex_sproff, channel 1, ex_satclr, cdg_wait_disc, ex_spron; nothing
 * shown, cdg_numbers_reset; item 0 and the cursor at $118, $54; cdg_menu_toggle, then cdg_show_channel, which it
 * runs into.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as cdg_show_channel.
 */
void cdg_menu_start(void)
{
    WR8(CGZP->same_frames, 0);
    WR8(CGZP->subcode_last, 0);
    WR8(CGZP->subcode_before, 0);
    CALL(0x598F, cdg_disc_last());
    CALL(0x5992, ex_sproff());
    WR8(CGZP->channel, CHANNEL_START);
    CALL(0x5999, (void)ex_satclr());
    CALL(0x599C, cdg_wait_disc());
    CALL(0x599F, ex_spron());
    WR8(CGZP->time_shown, 0);
    CALL(0x59A4, cdg_numbers_reset());
    WR8(CCDG->menu_item, 0);
    WR8(CCDG->cursor_x.lo, (uint8_t)CURSOR_START_X);
    WR8(CCDG->cursor_x.hi, (uint8_t)(CURSOR_START_X >> 8));
    WR8(CCDG->cursor_y.lo, (uint8_t)CURSOR_START_Y);
    WR8(CCDG->cursor_y.hi, (uint8_t)(CURSOR_START_Y >> 8));
    CALL(0x59BC, cdg_menu_toggle());
    cdg_show_channel();
}

void abi_cdg_menu_start(void)
{
    cdg_menu_start();
}

/*
 * @card 17:59BC cdg_show_channel
 * WHAT IT DOES: Shows the channel's two digits, then the track and the time.
 * HOW: The number sprites' Y and attribute, from sprite table entry 1; the channel made packed decimal by
 * ex_binbcd (X only pushed: 0) and kept in Y; its low digit at X $E0 and its high at $D8 by sat_put_sprite; then
 * cdg_show_numbers, which it runs into.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_show_numbers.
 */
void cdg_show_channel(void)
{
    uint8_t digits;

    start_digits(CHANNEL_SPRITE);
    CALL(0x59D3, digits = ex_binbcd((uint8_t)(RD8(CGZP->channel) >> 2), 0).value);
    put_digit(0x59E8, low_digit_pattern(digits), 0x00E0, digits);
    put_digit(0x59FF, high_digit_pattern(digits), 0x00D8, digits);
    cdg_show_numbers();
}

void abi_cdg_show_channel(void)
{
    cdg_show_channel();
}

/*
 * @card 17:59FF cdg_show_numbers
 * WHAT IT DOES: Shows the chosen track and the time chosen.
 * HOW: From sprite table entry 4: the track's two digits at X $108 and $100; the byte CardCdgTimeShown on in
 * CardCdgSubq (the seconds) at $138 and $130; an entry skipped; the byte before it (the minutes) at $120 and $118;
 * each by sat_put_sprite with the byte in Y. A JMP to ex_sprdma.
 * WAITS: no.
 * Entry: nothing. Exit: as ex_sprdma.
 */
void cdg_show_numbers(void)
{
    uint8_t value;
    uint8_t shown;

    start_digits(NUMBERS_SPRITE);
    value = RD8(CCDG->track);
    put_digit(0x5A29, low_digit_pattern(value), 0x0108, value);
    put_digit(0x5A42, high_digit_pattern(value), 0x0100, value);
    shown = RD8(CGZP->time_shown);
    value = RD8_IDX(COL(CCDG->subq), (uint8_t)(shown + 1));
    put_digit(0x5A5E, low_digit_pattern(value), 0x0138, value);
    put_digit(0x5A77, high_digit_pattern(value), 0x0130, value);
    (void)INC8(CRAM->sat_flag);
    value = RD8_IDX(COL(CCDG->subq), shown);
    put_digit(0x5A94, low_digit_pattern(value), 0x0120, value);
    put_digit(0x5AAD, high_digit_pattern(value), 0x0118, value);
    (void)ex_sprdma();
}

void abi_cdg_show_numbers(void)
{
    cdg_show_numbers();
}

/*
 * @card 17:5AB0 cdg_menu_run
 * WHAT IT DOES: Runs a menu item.
 * HOW: The item doubled into X and cdg_menu_dispatch.
 * WAITS: as the item.
 * Entry: A the item (cdg_pad_act jumps here). Exit: as the item.
 */
void cdg_menu_run(uint8_t item)
{
    CALL(0x5AB5, cdg_menu_dispatch((uint8_t)(item << 1)));
}

void abi_cdg_menu_run(void)
{
    cdg_menu_run(cpu.a);
}

/*
 * @card 17:5AB6 cdg_menu_dispatch
 * WHAT IT DOES: Jumps to a menu item's routine.
 * HOW: JMP through CardCdgMenuItems at X: the C reads the word, low byte first, and dispatches on it; the table is
 * the card's ROM, so its last entry is the default.
 * WAITS: as the item.
 * Entry: X the item doubled. Exit: as the item.
 */
void cdg_menu_dispatch(uint8_t x)
{
    uint8_t low = RD8_IDX(COL(CCDGT->menu_items), x);
    uint8_t high = RD8_IDX(COL(CCDGT->menu_items), (uint8_t)(x + 1));

    switch ((uint16_t)(low | (high << 8))) {
    case 0x56A8:
        cdg_item_play();
        break;
    case 0x56E3:
        cdg_item_pause();
        break;
    case 0x56F8:
        cdg_item_stop();
        break;
    case 0x572B:
        cdg_item_back();
        break;
    case 0x577E:
        cdg_item_forward();
        break;
    case 0x57E2:
        cdg_item_channel_down();
        break;
    case 0x57D5:
        cdg_item_channel_up();
        break;
    case 0x57F4:
        cdg_item_time();
        break;
    case 0x5819:
        cdg_item_repeat();
        break;
    case 0x582A:
        cdg_item_disc();
        break;
    default:
        cdg_item_leave();
        break;
    }
}

void abi_cdg_menu_dispatch(void)
{
    cdg_menu_dispatch(cpu.x);
}

/*
 * @card 17:5ACF cdg_pad_act
 * WHAT IT DOES: Acts on the pad's buttons: I runs the item, SELECT shows or hides the menu, a direction moves the
 * cursor.
 * HOW: I: with the menu shown, a JMP to cdg_menu_run with the item ($5AB0). SELECT: a JMP to
 * cdg_menu_toggle_on_press. Else, the menu shown: the first of left, down, right and up held, as 3, 2, 1 or 0, in
 * CardCdgDirection; the item four times plus it indexes CardCdgMenuMoves; an item there is the cursor's, put in
 * place by cdg_cursor_place and cdg_cursor_put.
 * WAITS: as what it runs.
 * Entry: A the buttons. Exit: as the path leaves them.
 */
void cdg_pad_act(uint8_t buttons)
{
    uint8_t direction;
    uint8_t item;

    if ((buttons & KEY_I) != 0) {
        if (RD8(CCDG->menu_shown) == 0) {
            return;
        }
        item = RD8(CCDG->menu_item);
        cdg_menu_run(item);
        return;
    }
    if ((buttons & KEY_SELECT) != 0) {
        cdg_menu_toggle_on_press();
        return;
    }
    if (RD8(CCDG->menu_shown) == 0) {
        return;
    }
    if ((buttons & KEY_DIRECTIONS) == 0) {
        return;
    }
    WR8(CGZP->direction, (uint8_t)(buttons & KEY_DIRECTIONS));
    if ((RD8(CGZP->direction) & 0x80) != 0) {
        direction = 3;
    } else if ((RD8(CGZP->direction) & 0x40) != 0) {
        direction = 2;
    } else if ((RD8(CGZP->direction) & 0x20) != 0) {
        direction = 1;
    } else if ((RD8(CGZP->direction) & 0x10) != 0) {
        direction = 0;
    } else {
        return;
    }
    WR8(CGZP->direction, direction);
    item = (uint8_t)(RD8(CCDG->menu_item) << 2);
    item = (uint8_t)(item + RD8(CGZP->direction));
    item = RD8_IDX(COL(CCDGT->menu_moves), item);
    if (item == NO_ITEM) {
        return;
    }
    WR8(CCDG->menu_item, item);
    CALL(0x5B21, cdg_cursor_place(item));
    CALL(0x5B24, cdg_cursor_put());
}

void abi_cdg_pad_act(void)
{
    cdg_pad_act(cpu.a);
}

/*
 * @card 17:5B25 cdg_cursor_put
 * WHAT IT DOES: Puts the menu's cursor sprite, and sends the sprites unless the numbers will.
 * HOW: The sprite from CardCdgCursorY and CardCdgCursorX, its pattern and attribute from the first of
 * CardCdgMenuSpritesStart; put by sat_put_sprite at entry 11 (Y only pushed and pulled by it: 0). Unless bit 0 of
 * CardCdgTimeShown, a JMP to ex_sprdma.
 * WAITS: no.
 * Entry: nothing. Exit: as ex_sprdma, or the test.
 */
void cdg_cursor_put(void)
{
    uint8_t value = RD8(CCDG->cursor_y.lo);

    WR8(CRAM->sprite, value);
    value = RD8(CCDG->cursor_y.hi);
    WR8(CRAM->sprite_y_hi, value);
    value = RD8(CCDG->cursor_x.lo);
    WR8(CRAM->sprite_x, value);
    value = RD8(CCDG->cursor_x.hi);
    WR8(CRAM->sprite_x_hi, value);
    value = RD8(CCDGT->menu_sprites_start[4]);
    WR8(CRAM->sprite_pattern, value);
    value = RD8(CCDGT->menu_sprites_start[5]);
    WR8(CRAM->sprite_pattern_hi, value);
    value = RD8(CCDGT->menu_sprites_start[6]);
    WR8(CRAM->sprite_attribute, value);
    value = RD8(CCDGT->menu_sprites_start[7]);
    WR8(CRAM->sprite_attribute_hi, value);
    WR8(CRAM->sat_flag, CURSOR_SPRITE);
    CALL(0x5B5D, (void)sat_put_sprite(0));
    if ((RD8(CGZP->time_shown) & BIT0) != 0) {
        return;
    }
    (void)ex_sprdma();
}

void abi_cdg_cursor_put(void)
{
    cdg_cursor_put();
}

/*
 * @card 17:5B64 cdg_cursor_place
 * WHAT IT DOES: Puts the cursor where an item's is.
 * HOW: The item times four indexes CardCdgCursorPlaces: X low and high to CardCdgCursorX, then Y to CardCdgCursorY.
 * WAITS: no.
 * Entry: A the item. Exit: A the last byte, Y its offset.
 */
void cdg_cursor_place(uint8_t item)
{
    uint8_t y = (uint8_t)(item << 2);

    WR8(CCDG->cursor_x.lo, RD8_IDX(COL(CCDGT->cursor_places), y));
    y++;
    WR8(CCDG->cursor_x.hi, RD8_IDX(COL(CCDGT->cursor_places), y));
    y++;
    WR8(CCDG->cursor_y.lo, RD8_IDX(COL(CCDGT->cursor_places), y));
    y++;
    WR8(CCDG->cursor_y.hi, RD8_IDX(COL(CCDGT->cursor_places), y));
}

void abi_cdg_cursor_place(void)
{
    cdg_cursor_place(cpu.a);
}

/*
 * @card 17:5B83 cdg_menu_toggle_on_press
 * WHAT IT DOES: Shows or hides the menu on a new press.
 * HOW: A new press of the first pad: cdg_menu_toggle, which it runs into.
 * WAITS: no.
 * Entry: nothing (cdg_pad_act jumps here). Exit: as cdg_menu_toggle, or the test.
 */
void cdg_menu_toggle_on_press(void)
{
    if (RD8(CRAM->pad_pressed[0]) == 0) {
        return;
    }
    cdg_menu_toggle();
}

void abi_cdg_menu_toggle_on_press(void)
{
    cdg_menu_toggle_on_press();
}

/*
 * @card 17:5B88 cdg_menu_toggle
 * WHAT IT DOES: Shows the menu if it is hidden, hides it if it shows.
 * HOW: CardCdgMenuShown flipped; shown, cdg_menu_show, which it runs into. Hidden (at $5BAC, in cdg_menu_show's
 * block): the menu sprites' Y words zeroed and sent by cdg_menu_sprites_out; the time chosen shown again; unless it
 * is shown, cdg_numbers_hide and a JMP to ex_sprdma.
 * WAITS: no.
 * Entry: nothing. Exit: as the path leaves them.
 */
void cdg_menu_toggle(void)
{
    uint8_t shown = (uint8_t)(RD8(CCDG->menu_shown) ^ 1);
    uint8_t choice;

    WR8(CCDG->menu_shown, shown);
    if (shown != 0) {
        cdg_menu_show();
        return;
    }
    for (uint8_t y = 0; y != MENU_SPRITE_BYTES; y = (uint8_t)(y + SPRITE_BYTES)) {
        WR8_IDX(COL(CCDG->menu_sprites), y, 0);
        WR8_IDX(COL(CCDG->menu_sprites), (uint8_t)(y + 1), 0);
    }
    CALL(0x5BC1, cdg_menu_sprites_out());
    choice = RD8(CGZP->time_choice);
    WR8(CGZP->time_shown, choice);
    if ((RD8(CGZP->time_shown) & BIT0) != 0) {
        return;
    }
    CALL(0x5BCB, cdg_numbers_hide());
    (void)ex_sprdma();
}

void abi_cdg_menu_toggle(void)
{
    cdg_menu_toggle();
}

/*
 * @card 17:5B92 cdg_menu_show
 * WHAT IT DOES: Shows the menu, with at least the track's time.
 * HOW: CardCdgTimeShown kept in CardCdgTimeChoice and shown with bits 0 and 1 set; cdg_numbers_reset; the menu's
 * sprites from CardCdgMenuSpritesStart, and a JMP to cdg_menu_lights.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_menu_lights.
 */
void cdg_menu_show(void)
{
    uint8_t shown = RD8(CGZP->time_shown);

    WR8(CGZP->time_choice, shown);
    WR8(CGZP->time_shown, (uint8_t)(shown | 0x03));
    CALL(0x5B9D, cdg_numbers_reset());
    for (uint8_t y = 0; y != MENU_SPRITE_BYTES; y++) {
        WR8_IDX(COL(CCDG->menu_sprites), y, RD8_IDX(COL(CCDGT->menu_sprites_start), y));
    }
    cdg_menu_lights();
}

void abi_cdg_menu_show(void)
{
    cdg_menu_show();
}

/*
 * @card 17:5BCF cdg_menu_sprites_out
 * WHAT IT DOES: Writes the menu's 13 sprites to the sprite table, from entry 11.
 * HOW: The VRAM write address $0F2C (chosen through CardVdcReg with ST0), then CardCdgMenuSprites a word at a time.
 * WAITS: no.
 * Entry: nothing. Exit: A the last byte, Y $68.
 */
void cdg_menu_sprites_out(void)
{
    WR8(CZP->vdc_reg, VDC_MAWR_REG);
    st0(VDC_MAWR_REG);
    WR8(CVDC->data_lo, (uint8_t)MENU_SPRITES_IN_VRAM);
    WR8(CVDC->data_hi, (uint8_t)(MENU_SPRITES_IN_VRAM >> 8));
    WR8(CZP->vdc_reg, VDC_DATA_REG);
    st0(VDC_DATA_REG);
    for (uint8_t y = 0; y != MENU_SPRITE_BYTES; y = (uint8_t)(y + 2)) {
        uint8_t value = RD8_IDX(COL(CCDG->menu_sprites), y);

        WR8(CVDC->data_lo, value);
        value = RD8_IDX(COL(CCDG->menu_sprites), (uint8_t)(y + 1));
        WR8(CVDC->data_hi, value);
    }
}

void abi_cdg_menu_sprites_out(void)
{
    cdg_menu_sprites_out();
}

/*
 * @card 17:5BF9 cdg_menu_lights
 * WHAT IT DOES: Lights the menu's icons as the player stands: play, pause, the time chosen and repeat.
 * HOW: Icon 0 with palette playing EOR paused, icon 2 with paused, icon 8 with the time chosen (0, 1 for the
 * track's, 2 for the disc's), icon 9 with repeat, each by cdg_light; a JMP to cdg_cursor_put.
 * WAITS: no.
 * Entry: nothing. Exit: X CardCdgRepeat, loaded for its icon (cdg_item_time tests it); the rest as
 * cdg_cursor_put.
 */
uint8_t cdg_menu_lights(void)
{
    uint8_t palette = RD8(CGZP->playing);
    uint8_t choice;

    palette = (uint8_t)(palette ^ RD8(CGZP->paused));
    CALL(0x5C02, cdg_light(ICON_PLAY, palette));
    palette = RD8(CGZP->paused);
    CALL(0x5C09, cdg_light(ICON_PAUSE, palette));
    choice = RD8(CGZP->time_choice);
    if (choice != 0) {
        choice = (uint8_t)((uint8_t)(choice + 1) >> 2);
    }
    CALL(0x5C18, cdg_light(ICON_TIME, choice));
    palette = RD8(CGZP->repeat);
    CALL(0x5C1F, cdg_light(ICON_REPEAT, palette));
    cdg_cursor_put();
    return palette;                                     /* X, kept by the cursor's put and the DMA */
}

void abi_cdg_menu_lights(void)
{
    cpu.x = cdg_menu_lights();
}

/*
 * @card 17:5C22 cdg_light
 * WHAT IT DOES: Gives a menu icon a palette, and sends the menu's sprites.
 * HOW: The icon times 8 indexes the attribute byte of CardCdgMenuSprites' next sprite; the palette with bit 7 (in
 * front) stored there, and for icon 0 in the sprite after too (play is two sprites); a branch to
 * cdg_menu_sprites_out.
 * WAITS: no.
 * Entry: A the icon, X the palette. Exit: as cdg_menu_sprites_out.
 */
void cdg_light(uint8_t icon, uint8_t palette)
{
    uint8_t y = (uint8_t)(icon << 3);

    WR8_IDX(COL(CCDG->menu_sprites), ICON_ATTRIBUTE + y, (uint8_t)(palette | IN_FRONT));
    if (y == 0) {
        y = (uint8_t)(y + SPRITE_BYTES);
        WR8_IDX(COL(CCDG->menu_sprites), ICON_ATTRIBUTE + y, (uint8_t)(palette | IN_FRONT));
    }
    cdg_menu_sprites_out();
}

void abi_cdg_light(void)
{
    cdg_light(cpu.a, cpu.x);
}

/*
 * @card 17:5C3D cdg_light_at_once
 * WHAT IT DOES: Lights a menu icon and sends the sprites at once, whether or not the numbers show.
 * HOW: cdg_light with palette 1; cdg_cursor_put with CardCdgTimeShown 0 for the time (pushed and pulled back).
 * WAITS: no.
 * Entry: A the icon. Exit: A CardCdgTimeShown.
 */
void cdg_light_at_once(uint8_t icon)
{
    uint8_t shown;

    CALL(0x5C42, cdg_light(icon, LIT));
    shown = RD8(CGZP->time_shown);
    push8(shown);
    WR8(CGZP->time_shown, 0);
    CALL(0x5C4A, cdg_cursor_put());
    shown = pull8();
    WR8(CGZP->time_shown, shown);
}

void abi_cdg_light_at_once(void)
{
    cdg_light_at_once(cpu.a);
}

/*
 * @card 17:5C4E cdg_light_off
 * WHAT IT DOES: Unlights a menu icon.
 * HOW: cdg_light with palette 0, and a JMP to cdg_cursor_put.
 * WAITS: no.
 * Entry: A the icon. Exit: as cdg_cursor_put.
 */
void cdg_light_off(uint8_t icon)
{
    CALL(0x5C52, cdg_light(icon, 0));
    cdg_cursor_put();
}

void abi_cdg_light_off(void)
{
    cdg_light_off(cpu.a);
}

/*
 * @card 17:5C55 cdg_lights_clear
 * WHAT IT DOES: Stops everything the menu lights: not playing, paused or repeating, no time chosen.
 * HOW: CardCdgPlaying, CardCdgPaused, CardCdgRepeat and CardCdgTimeChoice cleared, and cdg_menu_lights.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_menu_lights.
 */
void cdg_lights_clear(void)
{
    WR8(CGZP->playing, 0);
    WR8(CGZP->paused, 0);
    WR8(CGZP->repeat, 0);
    WR8(CGZP->time_choice, 0);
    CALL(0x5C60, cdg_menu_lights());
}

void abi_cdg_lights_clear(void)
{
    cdg_lights_clear();
}

/*
 * @card 17:5C61 cdg_numbers_reset
 * WHAT IT DOES: Puts the number sprites back as they start, and sends them.
 * HOW: CardCdgNumberSpritesStart copied to CardCdgNumberSprites; a branch to cdg_number_sprites_out.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_number_sprites_out.
 */
void cdg_numbers_reset(void)
{
    for (uint8_t y = 0; y != NUMBER_SPRITE_BYTES; y++) {
        WR8_IDX(COL(CCDG->number_sprites), y, RD8_IDX(COL(CCDGT->number_sprites_start), y));
    }
    cdg_number_sprites_out();
}

void abi_cdg_numbers_reset(void)
{
    cdg_numbers_reset();
}

/*
 * @card 17:5C6F cdg_numbers_hide
 * WHAT IT DOES: Hides the number sprites.
 * HOW: Their Y words zeroed; then cdg_number_sprites_out, which it runs into.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_number_sprites_out.
 */
void cdg_numbers_hide(void)
{
    for (uint8_t y = 0; y != NUMBER_SPRITE_BYTES; y = (uint8_t)(y + SPRITE_BYTES)) {
        WR8_IDX(COL(CCDG->number_sprites), y, 0);
        WR8_IDX(COL(CCDG->number_sprites), (uint8_t)(y + 1), 0);
    }
    cdg_number_sprites_out();
}

void abi_cdg_numbers_hide(void)
{
    cdg_numbers_hide();
}

/*
 * @card 17:5C81 cdg_number_sprites_out
 * WHAT IT DOES: Writes the 11 number sprites to the sprite table's first entries.
 * HOW: The VRAM write address $0F00 (chosen through CardVdcReg with ST0), then CardCdgNumberSprites a word at a time.
 * WAITS: no.
 * Entry: nothing (cdg_numbers_reset branches here). Exit: A the last byte, Y $58.
 */
void cdg_number_sprites_out(void)
{
    WR8(CZP->vdc_reg, VDC_MAWR_REG);
    st0(VDC_MAWR_REG);
    WR8(CVDC->data_lo, (uint8_t)NUMBER_SPRITES_IN_VRAM);
    WR8(CVDC->data_hi, (uint8_t)(NUMBER_SPRITES_IN_VRAM >> 8));
    WR8(CZP->vdc_reg, VDC_DATA_REG);
    st0(VDC_DATA_REG);
    for (uint8_t y = 0; y != NUMBER_SPRITE_BYTES; y = (uint8_t)(y + 2)) {
        uint8_t value = RD8_IDX(COL(CCDG->number_sprites), y);

        WR8(CVDC->data_lo, value);
        value = RD8_IDX(COL(CCDG->number_sprites), (uint8_t)(y + 1));
        WR8(CVDC->data_hi, value);
    }
}

void abi_cdg_number_sprites_out(void)
{
    cdg_number_sprites_out();
}

/*
 * @card 17:5CAB cdg_blank
 * WHAT IT DOES: Blanks the picture.
 * HOW: cdg_wait_frame, cdg_set_colors and cdg_fill_screen 0.
 * WAITS: for a vertical blank.
 * Entry: nothing. Exit: as cdg_fill_screen.
 */
void cdg_blank(void)
{
    CALL(0x5CAE, cdg_wait_frame());
    CALL(0x5CB1, cdg_set_colors());
    CALL(0x5CB5, cdg_fill_screen(0));
}

void abi_cdg_blank(void)
{
    cdg_blank();
}

/*
 * @card 17:5CB6 cdg_wait_frames
 * WHAT IT DOES: Waits for a number of vertical blanks.
 * HOW: cdg_wait_frame Y times (256 for 0).
 * WAITS: yes, for the vertical blanks.
 * Entry: Y the frames. Exit: Y 0, Z 1.
 */
void cdg_wait_frames(uint8_t frames)
{
    do {
        CALL(0x5CB9, cdg_wait_frame());
        frames--;
    } while (frames != 0);
}

void abi_cdg_wait_frames(void)
{
    cdg_wait_frames(cpu.y);
}

/*
 * @card 17:5CBD cdg_disc_last
 * WHAT IT DOES: Works out the disc's last frame: its length less one frame.
 * HOW: CardDiscLength's minutes and seconds copied to CardCdgDiscLast; in decimal, its frames less one; past $74
 * (a borrow), $74 and the seconds less one; past $59, $59 and the minutes less one.
 * WAITS: no.
 * Entry: nothing. Exit: A the last byte worked out, C from its compare.
 */
void cdg_disc_last(void)
{
    uint8_t value = RD8(CRAM->disc_length[0]);
    Bcd less;

    WR8(CCDG->disc_last[0], value);
    value = RD8(CRAM->disc_length[1]);
    WR8(CCDG->disc_last[1], value);
    less = bcd_sub(RD8(CRAM->disc_length[2]), 1, true);
    WR8(CCDG->disc_last[2], less.value);
    if (less.value < FRAMES_AND_ONE) {
        return;
    }
    WR8(CCDG->disc_last[2], LAST_FRAME);
    less = bcd_sub(RD8(CRAM->disc_length[1]), 1, true);
    WR8(CCDG->disc_last[1], less.value);
    if (less.value < SECONDS_AND_ONE) {
        return;
    }
    WR8(CCDG->disc_last[1], LAST_SECOND);
    less = bcd_sub(RD8(CRAM->disc_length[0]), 1, true);
    WR8(CCDG->disc_last[0], less.value);
}

void abi_cdg_disc_last(void)
{
    cdg_disc_last();
}

/*
 * @card 17:5CF9 cdg_check_drive
 * WHAT IT DOES: Starts the player again after an answer of the drive that means the disc has gone or cannot be read.
 * HOW: The answer $0D, $0B, $1C, $04 or $21: cdg_restart ($5D0E). Else nothing.
 * WAITS: as cdg_restart.
 * Entry: A the drive's answer. Exit: A kept, Z and C from the last compare; or does not return.
 */
void cdg_check_drive(uint8_t result)
{
    if (result == DRIVE_ERROR_0D || result == DRIVE_ERROR_0B || result == DRIVE_ERROR_1C ||
        result == DRIVE_ERROR_04 || result == DRIVE_ERROR_21) {
        cdg_restart();
    }
}

void abi_cdg_check_drive(void)
{
    cdg_check_drive(cpu.a);
}

/*
 * @card 17:5D0E cdg_restart
 * WHAT IT DOES: Shows the menu with the cursor on the disc item, and runs it.
 * HOW: cdg_menu_show, item 9, cdg_cursor_place and cdg_cursor_put; a JMP to cdg_item_disc.
 * WAITS: as cdg_item_disc.
 * Entry: nothing (cdg_frame and cdg_check_drive go here). Exit: does not return.
 */
void cdg_restart(void)
{
    CALL(0x5D11, cdg_menu_show());
    WR8(CCDG->menu_item, ITEM_DISC);
    CALL(0x5D19, cdg_cursor_place(ITEM_DISC));
    CALL(0x5D1C, cdg_cursor_put());
    cdg_item_disc();
}

void abi_cdg_restart(void)
{
    cdg_restart();
}

/*
 * @card 17:5D1F cdg_seek_first
 * WHAT IT DOES: Seeks to the disc's first track and pauses there.
 * HOW: The first track chosen, CardCdgPlayAfterSeek 0, and a JMP to cdg_seek_track.
 * WAITS: on the drive.
 * Entry: nothing. Exit: as cdg_seek_track.
 */
void cdg_seek_first(void)
{
    uint8_t track = RD8(CRAM->disc_first_track[0]);

    WR8(CCDG->track, track);
    WR8(CCDG->play_after_seek, 0);
    cdg_seek_track();
}

void abi_cdg_seek_first(void)
{
    cdg_seek_first();
}
