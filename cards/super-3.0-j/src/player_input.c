/*
 * The card's CD player: the pad, the cursor and its interrupt handlers.
 *
 * The cursor is a sprite over one of the screen's buttons. Pad direction moves it by a table, button I
 * runs the button's command (CardPlayerCommand), II shows or hides the number buttons and SELECT changes
 * the colours. All of this runs from the vertical sync handler; the timer handler counts seconds.
 */
#include "player.h"

enum {
    VDC_MAWR = 0, VDC_DATA = 2, SPRITE_BYTES = 8, TICK_BIT = 0x01, TIMER_IRQ_BIT = 0x04, TICKS_HALF = 0x1E,
    TICKS_SECOND = 0x3C, KEY_I = 0x01, KEY_II = 0x02, KEY_SELECT = 0x04, KEY_DIRECTIONS = 0xF0, NO_MOVE = 0xFF,
    NUMBER_SPRITES_AT = 0x10D4, NUMBER_SPRITE_BYTES = 0x18, NUMBER_SPRITE_WORDS = 0x0C, NUMBERS_FIRST_CURSOR = 0x17,
    CURSOR_X_ORIGIN = 0x20, CURSOR_Y_ORIGIN = 0x40, PADS = 5, REPEAT_FIRST_WAIT = 0x1C, REPEAT_WAIT = 4
};

/*
 * @card 04:4FC1 player_timer_irq
 * WHAT IT DOES: The player's timer interrupt handler.
 * HOW: A, X, Y pushed; the timer interrupt acknowledged and masked, interrupts let in, a tick marked owed and
 * player_tick run; the mask lifted, the registers pulled, RTI.
 * WAITS: no.
 * Entry: interrupt, through CardUserTimerVector. Exit: RTI, every register as it was.
 */
void player_timer_irq(uint8_t a, uint8_t x, uint8_t y)
{
    Regs r = { a, x, y, false, false, false, false };

    pha(&r);
    phx(&r);
    phy(&r);
    WR8(CIRQP->status, r.a);
    lda(&r, TIMER_IRQ_BIT);
    WR8(CIRQP->disable, r.a);
    cli();
    lda(&r, TICK_BIT);
    bit_flags(&r, r.a, TSB8(CZP->tick_owed, r.a));
    jsr_push(0x4FD4);
    r = player_tick(r);
    jsr_pop();
    WR8(CIRQP->disable, 0);
    ply(&r);
    plx(&r);
    pla(&r);
}

void abi_player_timer_irq(void)
{
    Cpu saved = cpu;

    player_timer_irq(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}

/*
 * @card 04:4FDB player_tick
 * WHAT IT DOES: Counts a timer tick into halves and whole seconds.
 * HOW: Only when a tick is owed (cleared here). At 30 ticks CardPlayerBlink goes up; at 60 it goes up again,
 * with CardPlayerSeconds and CardPlayerFadeSeconds, the ticks restart, and while playing CardPlayerDigitTime
 * counts down to 0. CardRndStir goes up every tick.
 * WAITS: no.
 * Entry: nothing. Exit: as the flags of its last step; A the ticks (or CardPlayerDigitTime).
 */
Regs player_tick(Regs r)
{
    bit_flags(&r, TICK_BIT, RD8(CZP->tick_owed));
    if (r.z) {
        return r;
    }
    lda(&r, TICK_BIT);
    bit_flags(&r, r.a, TRB8(CZP->tick_owed, r.a));
    (void)INC8(CZP->ticks);
    lda(&r, RD8(CZP->ticks));
    compare(&r, r.a, TICKS_HALF);
    if (r.z) {
        set_nz(&r, INC8(CZP->blink));
    }
    compare(&r, r.a, TICKS_SECOND);
    if (r.z) {
        set_nz(&r, INC8(CZP->blink));
        set_nz(&r, INC8(CZP->seconds));
        set_nz(&r, INC8(CPLAYER->fade_seconds));
        WR8(CZP->ticks, 0);
        if ((RD8(CZP->playing) & 0x01) != 0) {
            lda(&r, RD8(CZP->digit_time));
            if (!r.z) {
                set_nz(&r, DEC8(CZP->digit_time));
            }
        }
    }
    set_nz(&r, INC8(CRAM->rnd_stir));
    return r;
}

PLAYER_ABI(player_tick)

/*
 * @card 04:5008 player_vsync
 * WHAT IT DOES: The player's vertical sync handler: the pad acted on and the screen's moving parts drawn.
 * HOW: player_pad_repeat; then, unless the main code is writing VRAM, player_pad_act, the level meters, the
 * numbers and the two blinks.
 * WAITS: for the PCM latch, in the meters.
 * Entry: through CardUserVsyncVector. Exit: as the last part leaves them.
 */
Regs player_vsync(Regs r)
{
    jsr_push(0x500B);
    r = player_pad_repeat(r);
    jsr_pop();
    if ((RD8(CZP->vram_busy) & 0x01) != 0) {
        return r;
    }
    jsr_push(0x5011);
    r = player_pad_act(r);
    jsr_pop();
    jsr_push(0x5014);
    r = player_level_meter(r);
    jsr_pop();
    jsr_push(0x5017);
    r = player_draw_numbers(r);
    jsr_pop();
    jsr_push(0x501A);
    r = player_blink_program_flag(r);
    jsr_pop();
    jsr_push(0x501D);
    r = player_blink_step(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_vsync)

/* From $50A7: the cursor's sprite put. */
static Regs cursor_shown(Regs r)
{
    jsr_push(0x50AA);
    r = player_cursor_put(r);
    jsr_pop();
    return r;
}

/*
 * @card 04:501E player_pad_act
 * WHAT IT DOES: Acts on the pad's keys and puts the cursor's sprite.
 * HOW: Unless the pad is off: I stores the cursor's button as the command and sets CardPlayerPressed; else II
 * turns the number buttons on or off; else SELECT goes to the next colours; else a direction (left, down,
 * right or up by bit, tried from bit 7) looks up the button it leads to in CardPlayerCursorMoves.
 * WAITS: no.
 * Entry: nothing. Exit: as the path taken leaves them.
 */
Regs player_pad_act(Regs r)
{
    if ((RD8(CZP->pad_off) & 0x01) != 0) {
        return cursor_shown(r);
    }
    lda(&r, RD8(CPLAYER->pad_keys[0]));
    if (r.z) {
        return cursor_shown(r);
    }
    ldx(&r, r.a);
    lda(&r, (uint8_t)(r.a & KEY_I));
    if (!r.z) {
        lda(&r, 0x01);
        WR8(CPLAYER->pressed, r.a);
        lda(&r, RD8(CZP->cursor));
        WR8(CZP->command, r.a);
        return cursor_shown(r);
    }
    lda(&r, r.x);
    lda(&r, (uint8_t)(r.a & KEY_II));
    if (!r.z) {
        lda(&r, RD8(CZP->number_pad));
        lda(&r, (uint8_t)(r.a ^ 0x01));
        WR8(CZP->number_pad, r.a);
        if (!r.z) {
            return player_numbers_show(r);
        }
        return player_numbers_hide(r);
    }
    lda(&r, r.x);
    lda(&r, (uint8_t)(r.a & KEY_SELECT));
    if (!r.z) {
        jsr_push(0x5051);
        r = player_next_palette(r);
        jsr_pop();
        return cursor_shown(r);
    }
    lda(&r, r.x);
    lda(&r, (uint8_t)(r.a & KEY_DIRECTIONS));
    if (r.z) {
        return cursor_shown(r);
    }
    WR8(CZP->direction, r.a);
    lda(&r, 3);
    if ((RD8(CZP->direction) & 0x80) == 0) {
        lda(&r, 2);
        if ((RD8(CZP->direction) & 0x40) == 0) {
            lda(&r, 1);
            if ((RD8(CZP->direction) & 0x20) == 0) {
                if ((RD8(CZP->direction) & 0x10) == 0) {
                    return cursor_shown(r);
                }
                r.a = 0;
            }
        }
    }
    WR8(CZP->direction, r.a);
    lda(&r, RD8(CZP->cursor));
    asl_a(&r);
    asl_a(&r);
    r.c = false;
    adc(&r, RD8(CZP->direction));
    ldy(&r, r.a);
    lda(&r, rd8((uint16_t)(CardPlayerCursorMoves + r.y)));
    compare(&r, r.a, NO_MOVE);
    if (r.z) {
        return cursor_shown(r);
    }
    return player_cursor_move(r);
}

PLAYER_ABI(player_pad_act)

/*
 * @card 04:507F player_cursor_move
 * WHAT IT DOES: Moves the cursor to button A.
 * HOW: The button's widget loaded; the sprite's x is eight times the column plus the style's cursor column,
 * from $20, its y the same of the row from $40; then the sprite put.
 * WAITS: no.
 * Entry: A the button. Exit: as player_cursor_put's.
 */
Regs player_cursor_move(Regs r)
{
    WR8(CZP->cursor, r.a);
    jsr_push(0x5083);
    r = player_widget_load(r);
    jsr_pop();
    WR8(CZP->cursor_sprite[3], 0);
    WR8(CZP->cursor_sprite[1], 0);
    lda(&r, RD8(CZP->widget_cursor_x));
    r.c = false;
    adc(&r, RD8(CZP->widget_column));
    asl_a(&r);
    asl_a(&r);
    asl_a(&r);
    r.c = false;
    adc(&r, CURSOR_X_ORIGIN);
    WR8(CZP->cursor_sprite[2], r.a);
    lda(&r, RD8(CZP->widget_cursor_y));
    r.c = false;
    adc(&r, RD8(CZP->widget_row));
    asl_a(&r);
    asl_a(&r);
    asl_a(&r);
    r.c = false;
    adc(&r, CURSOR_Y_ORIGIN);
    WR8(CZP->cursor_sprite[0], r.a);
    if (r.c) {
        lda(&r, 0x01);
        WR8(CZP->cursor_sprite[1], r.a);
    }
    return cursor_shown(r);
}

PLAYER_ABI(player_cursor_move)

/*
 * @card 04:525B player_numbers_show
 * WHAT IT DOES: Shows the number buttons and puts the cursor on them.
 * HOW: Their three sprites copied into the sprite table in VRAM, CardPlayerNumberPad's bit 0 set, the cursor's
 * button kept, and the cursor moved to button $17.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: as player_cursor_move's.
 */
Regs player_numbers_show(Regs r)
{
    select_vdc(&r, VDC_MAWR);
    st1((uint8_t)NUMBER_SPRITES_AT);
    st2((uint8_t)(NUMBER_SPRITES_AT >> 8));
    select_vdc(&r, VDC_DATA);
    tia(&r, CardPlayerNumberPadSprites, ADDR_OF(CVDC->data_lo), NUMBER_SPRITE_BYTES);
    SMB(CZP->number_pad, 0);
    lda(&r, RD8(CZP->cursor));
    WR8(CZP->pad_return, r.a);
    lda(&r, NUMBERS_FIRST_CURSOR);
    return player_cursor_move(r);
}

PLAYER_ABI(player_numbers_show)

/*
 * @card 04:5297 player_numbers_hide
 * WHAT IT DOES: Puts the number buttons away and the cursor back where it was.
 * HOW: Their twelve words of the sprite table zeroed, CardPlayerNumberPad cleared, the cursor moved to the
 * button kept.
 * WAITS: no.
 * Entry: nothing. Exit: as player_cursor_move's.
 */
Regs player_numbers_hide(Regs r)
{
    select_vdc(&r, VDC_MAWR);
    st1((uint8_t)NUMBER_SPRITES_AT);
    st2((uint8_t)(NUMBER_SPRITES_AT >> 8));
    select_vdc(&r, VDC_DATA);
    ldx(&r, NUMBER_SPRITE_WORDS);
    do {
        st1(0x00);
        st2(0x00);
        ldx(&r, (uint8_t)(r.x - 1));
    } while (!r.z);
    WR8(CZP->number_pad, 0);
    lda(&r, RD8(CZP->pad_return));
    WR8(CZP->cursor, r.a);
    return player_cursor_move(r);
}

PLAYER_ABI(player_numbers_hide)

/*
 * @card 04:5596 player_pad_repeat
 * WHAT IT DOES: Makes each pad's keys repeat while held.
 * HOW: Per pad, the buttons now held go to CardPlayerPadKeys. Nothing held: the wait cleared. First held: the
 * keys stand and the wait is 28. Waiting: the keys are cleared until the wait runs out, then they stand
 * again and the wait is 4.
 * WAITS: no.
 * Entry: nothing. Exit: X 5, C 1, Z 1, N 0; A the last value loaded.
 */
Regs player_pad_repeat(Regs r)
{
    ldx(&r, 0);
    do {
        bool stands = true;

        lda(&r, RD8_IDX(COL(CRAM->pad_now), r.x));
        WR8_IDX(COL(CPLAYER->pad_keys), r.x, r.a);
        if (r.z) {
            WR8_IDX(COL(CPLAYER->pad_wait), r.x, 0);
            stands = false;
        } else {
            lda(&r, RD8_IDX(COL(CPLAYER->pad_wait), r.x));
            if (r.z) {
                lda(&r, REPEAT_FIRST_WAIT);
                WR8_IDX(COL(CPLAYER->pad_wait), r.x, r.a);
            } else {
                uint16_t wait = (uint16_t)(COL(CPLAYER->pad_wait) + r.x);
                uint8_t left = (uint8_t)(rd8(wait) - 1);

                wr8(wait, left);
                set_nz(&r, left);
                if (r.z) {
                    lda(&r, REPEAT_WAIT);
                    WR8_IDX(COL(CPLAYER->pad_wait), r.x, r.a);
                } else {
                    stands = false;
                }
            }
        }
        if (!stands) {
            WR8_IDX(COL(CPLAYER->pad_keys), r.x, 0);
        }
        ldx(&r, (uint8_t)(r.x + 1));
        compare(&r, r.x, PADS);
    } while (!r.c);
    return r;
}

PLAYER_ABI(player_pad_repeat)

/*
 * @card 04:553E player_wait_press
 * WHAT IT DOES: Waits until a button of pad 1 is newly pressed, or A seconds have gone.
 * HOW: The pressed byte and CardPlayerSeconds cleared; both polled.
 * WAITS: up to A seconds, on the interrupts.
 * Entry: A the seconds. Exit: X the buttons and N, Z from it when pressed; else C 0 and the compare's N, Z.
 */
Regs player_wait_press(Regs r)
{
    WR8(CRAM->pad_pressed[0], 0);
    WR8(CZP->seconds, 0);
    do {
        ldx(&r, RD8(CRAM->pad_pressed[0]));
        if (!r.z) {
            return r;
        }
        compare(&r, r.a, RD8(CZP->seconds));
    } while (r.c);
    return r;
}

PLAYER_ABI(player_wait_press)

/*
 * @card 04:554D player_wait_frames
 * WHAT IT DOES: Waits Y frames.
 * HOW: ex_vsync Y times.
 * WAITS: for Y vertical syncs.
 * Entry: Y (0 means 256). Exit: Y 0, Z 1, N 0; the rest as ex_vsync leaves them.
 */
Regs player_wait_frames(Regs r)
{
    do {
        jsr_push(0x5550);
        take(&r, ex_vsync());
        jsr_pop();
        ldy(&r, (uint8_t)(r.y - 1));
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_wait_frames)
