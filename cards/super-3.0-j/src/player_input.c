/*
 * The card's CD player: the pad, the cursor and its interrupt handlers.
 *
 * The cursor is a sprite over one of the screen's buttons. Pad direction moves it by a table, button I
 * runs the button's command (CardPlayerCommand), II shows or hides the number buttons and SELECT changes
 * the colours. All of this runs from the vertical sync handler; the timer handler counts seconds.
 */
#include "player.h"

enum {
    SPRITE_BYTES = 8, TICK_BIT = 0x01, TIMER_IRQ_BIT = 0x04, TICKS_HALF = 0x1E, TICKS_SECOND = 0x3C,
    KEY_I = 0x01, KEY_II = 0x02, KEY_SELECT = 0x04, KEY_DIRECTIONS = 0xF0, NO_MOVE = 0xFF,
    NUMBER_SPRITES_AT = 0x10D4, NUMBER_SPRITE_BYTES = 0x18, NUMBER_SPRITE_WORDS = 0x0C, NUMBERS_FIRST_CURSOR = 0x17,
    CURSOR_X_ORIGIN = 0x20, CURSOR_Y_ORIGIN = 0x40, PADS = 5, REPEAT_FIRST_WAIT = 0x1C, REPEAT_WAIT = 4
};

/* From $50A7: the cursor's sprite put. */
static Held cursor_shown(Held held)
{
    jsr_push(0x50AA);
    held = player_cursor_put(held);
    jsr_pop();
    return held;
}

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
    push8(a);
    push8(x);
    push8(y);
    WR8(CIRQP->status, a);
    WR8(CIRQP->disable, TIMER_IRQ_BIT);
    cli();
    (void)TSB8(CZP->tick_owed, TICK_BIT);
    jsr_push(0x4FD4);
    player_tick();
    jsr_pop();
    WR8(CIRQP->disable, 0);
    (void)pull8();
    (void)pull8();
    (void)pull8();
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
void player_tick(void)
{
    uint8_t ticks;

    if ((RD8(CZP->tick_owed) & TICK_BIT) == 0) {
        return;
    }
    (void)TRB8(CZP->tick_owed, TICK_BIT);
    (void)INC8(CZP->ticks);
    ticks = RD8(CZP->ticks);
    if (ticks == TICKS_HALF) {
        (void)INC8(CZP->blink);
    }
    if (ticks == TICKS_SECOND) {
        (void)INC8(CZP->blink);
        (void)INC8(CZP->seconds);
        (void)INC8(CPLAYER->fade_seconds);
        WR8(CZP->ticks, 0);
        if ((RD8(CZP->playing) & 0x01) != 0) {
            if (RD8(CZP->digit_time) != 0) {
                (void)DEC8(CZP->digit_time);
            }
        }
    }
    (void)INC8(CRAM->rnd_stir);
}

void abi_player_tick(void)
{
    player_tick();
}

/*
 * @card 04:5008 player_vsync
 * WHAT IT DOES: The player's vertical sync handler: the pad acted on and the screen's moving parts drawn.
 * HOW: player_pad_repeat; then, unless the main code is writing VRAM, player_pad_act, the level meters, the
 * numbers and the two blinks.
 * WAITS: for the PCM latch, in the meters.
 * Entry: through CardUserVsyncVector. Exit: as the last part leaves them.
 */
void player_vsync(uint8_t y)
{
    Held held;

    jsr_push(0x500B);
    held.a = player_pad_repeat();
    jsr_pop();
    held.x = PADS;
    held.y = y;
    if ((RD8(CZP->vram_busy) & 0x01) != 0) {
        return;
    }
    jsr_push(0x5011);
    held = player_pad_act(held);
    jsr_pop();
    jsr_push(0x5014);
    player_level_meter(held.a);
    jsr_pop();
    jsr_push(0x5017);
    player_draw_numbers();
    jsr_pop();
    jsr_push(0x501A);
    player_blink_program_flag();
    jsr_pop();
    jsr_push(0x501D);
    player_blink_step();
    jsr_pop();
}

void abi_player_vsync(void)
{
    player_vsync(cpu.y);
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
Held player_pad_act(Held held)
{
    uint8_t move;

    if ((RD8(CZP->pad_off) & 0x01) != 0) {
        return cursor_shown(held);
    }
    held.a = RD8(CPLAYER->pad_keys[0]);
    if (held.a == 0) {
        return cursor_shown(held);
    }
    held.x = held.a;
    if (held.x & KEY_I) {
        WR8(CPLAYER->pressed, 0x01);
        held.a = RD8(CZP->cursor);
        WR8(CZP->command, held.a);
        return cursor_shown(held);
    }
    if (held.x & KEY_II) {
        held.a = (uint8_t)(RD8(CZP->number_pad) ^ 0x01);
        WR8(CZP->number_pad, held.a);
        if (held.a != 0) {
            return player_numbers_show(held);
        }
        return player_numbers_hide();
    }
    held.a = (uint8_t)(held.x & KEY_SELECT);
    if (held.a != 0) {
        jsr_push(0x5051);
        held = player_next_palette(held);
        jsr_pop();
        return cursor_shown(held);
    }
    held.a = (uint8_t)(held.x & KEY_DIRECTIONS);
    if (held.a == 0) {
        return cursor_shown(held);
    }
    WR8(CZP->direction, held.a);
    held.a = 3;
    if ((RD8(CZP->direction) & 0x80) == 0) {
        held.a = 2;
        if ((RD8(CZP->direction) & 0x40) == 0) {
            held.a = 1;
            if ((RD8(CZP->direction) & 0x20) == 0) {
                if ((RD8(CZP->direction) & 0x10) == 0) {
                    return cursor_shown(held);
                }
                held.a = 0;
            }
        }
    }
    WR8(CZP->direction, held.a);
    held.y = (uint8_t)(RD8(CZP->cursor) << 2);
    held.y = (uint8_t)(held.y + RD8(CZP->direction));
    move = rd8((uint16_t)(CardPlayerCursorMoves + held.y));
    held.a = move;
    if (move == NO_MOVE) {
        return cursor_shown(held);
    }
    return player_cursor_move(move);
}

HELD_ABI(player_pad_act)

/*
 * @card 04:507F player_cursor_move
 * WHAT IT DOES: Moves the cursor to button A.
 * HOW: The button's widget loaded; the sprite's x is eight times the column plus the style's cursor column,
 * from $20, its y the same of the row from $40; then the sprite put.
 * WAITS: no.
 * Entry: A the button. Exit: as player_cursor_put's.
 */
Held player_cursor_move(uint8_t button)
{
    WidgetLoaded widget;
    uint8_t cells;
    Sum y;
    Held held;

    WR8(CZP->cursor, button);
    jsr_push(0x5083);
    widget = player_widget_load(button);
    jsr_pop();
    WR8(CZP->cursor_sprite[3], 0);
    WR8(CZP->cursor_sprite[1], 0);
    cells = RD8(CZP->widget_cursor_x);
    cells = (uint8_t)(cells + RD8(CZP->widget_column));
    WR8(CZP->cursor_sprite[2], (uint8_t)((uint8_t)(cells << 3) + CURSOR_X_ORIGIN));
    cells = RD8(CZP->widget_cursor_y);
    cells = (uint8_t)(cells + RD8(CZP->widget_row));
    y = add8((uint8_t)(cells << 3), CURSOR_Y_ORIGIN, false);
    WR8(CZP->cursor_sprite[0], y.value);
    held.a = y.value;
    if (y.carry) {
        held.a = 0x01;
        WR8(CZP->cursor_sprite[1], held.a);
    }
    held.x = widget.x;
    held.y = widget.y;
    return cursor_shown(held);
}

void abi_player_cursor_move(void)
{
    abi_leave(player_cursor_move(cpu.a));
}

/*
 * @card 04:525B player_numbers_show
 * WHAT IT DOES: Shows the number buttons and puts the cursor on them.
 * HOW: Their three sprites copied into the sprite table in VRAM, CardPlayerNumberPad's bit 0 set, the cursor's
 * button kept, and the cursor moved to button $17.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block move). Exit: as player_cursor_move's.
 */
Held player_numbers_show(Held held)
{
    aim_vdc_write(NUMBER_SPRITES_AT);
    held.a = VDC_DATA;
    tia(held, CardPlayerNumberPadSprites, ADDR_OF(CVDC->data_lo), NUMBER_SPRITE_BYTES);
    (void)SMB(CZP->number_pad, 0);
    WR8(CZP->pad_return, RD8(CZP->cursor));
    return player_cursor_move(NUMBERS_FIRST_CURSOR);
}

HELD_ABI(player_numbers_show)

/*
 * @card 04:5297 player_numbers_hide
 * WHAT IT DOES: Puts the number buttons away and the cursor back where it was.
 * HOW: Their twelve words of the sprite table zeroed, CardPlayerNumberPad cleared, the cursor moved to the
 * button kept.
 * WAITS: no.
 * Entry: nothing. Exit: as player_cursor_move's.
 */
Held player_numbers_hide(void)
{
    uint8_t button;

    aim_vdc_write(NUMBER_SPRITES_AT);
    for (unsigned i = 0; i < NUMBER_SPRITE_WORDS; i++) {
        st1(0x00);
        st2(0x00);
    }
    WR8(CZP->number_pad, 0);
    button = RD8(CZP->pad_return);
    WR8(CZP->cursor, button);
    return player_cursor_move(button);
}

void abi_player_numbers_hide(void)
{
    abi_leave(player_numbers_hide());
}

/*
 * @card 04:5596 player_pad_repeat
 * WHAT IT DOES: Makes each pad's keys repeat while held.
 * HOW: Per pad, the buttons now held go to CardPlayerPadKeys. Nothing held: the wait cleared. First held: the
 * keys stand and the wait is 28. Waiting: the keys are cleared until the wait runs out, then they stand
 * again and the wait is 4.
 * WAITS: no.
 * Entry: nothing. Exit: X 5, C 1, Z 1, N 0; A the last value loaded.
 */
uint8_t player_pad_repeat(void)
{
    uint8_t last = 0;

    for (unsigned pad = 0; pad < PADS; pad++) {
        bool stands = false;

        last = RD8_IDX(COL(CRAM->pad_now), pad);
        WR8_IDX(COL(CPLAYER->pad_keys), pad, last);
        if (last == 0) {
            WR8_IDX(COL(CPLAYER->pad_wait), pad, 0);
        } else {
            last = RD8_IDX(COL(CPLAYER->pad_wait), pad);
            if (last == 0) {
                last = REPEAT_FIRST_WAIT;
                WR8_IDX(COL(CPLAYER->pad_wait), pad, last);
                stands = true;
            } else {
                uint8_t left = (uint8_t)(RD8_IDX(COL(CPLAYER->pad_wait), pad) - 1);

                WR8_IDX(COL(CPLAYER->pad_wait), pad, left);
                if (left == 0) {
                    last = REPEAT_WAIT;
                    WR8_IDX(COL(CPLAYER->pad_wait), pad, last);
                    stands = true;
                }
            }
        }
        if (!stands) {
            WR8_IDX(COL(CPLAYER->pad_keys), pad, 0);
        }
    }
    return last;
}

void abi_player_pad_repeat(void)
{
    cpu.a = player_pad_repeat();
    cpu.x = PADS;
}

/*
 * @card 04:553E player_wait_press
 * WHAT IT DOES: Waits until a button of pad 1 is newly pressed, or A seconds have gone.
 * HOW: The pressed byte and CardPlayerSeconds cleared; both polled.
 * WAITS: up to A seconds, on the interrupts.
 * Entry: A the seconds. Exit: X the buttons and N, Z from it when pressed; else C 0 and the compare's N, Z.
 */
Held player_wait_press(Held held)
{
    WR8(CRAM->pad_pressed[0], 0);
    WR8(CZP->seconds, 0);
    do {
        held.x = RD8(CRAM->pad_pressed[0]);
        if (held.x != 0) {
            break;
        }
    } while (held.a >= RD8(CZP->seconds));
    return held;
}

HELD_ABI(player_wait_press)

/*
 * @card 04:554D player_wait_frames
 * WHAT IT DOES: Waits Y frames.
 * HOW: ex_vsync Y times.
 * WAITS: for Y vertical syncs.
 * Entry: Y (0 means 256). Exit: Y 0, Z 1, N 0; the rest as ex_vsync leaves them.
 */
Held player_wait_frames(Held held)
{
    do {
        jsr_push(0x5550);
        held = held_after(held, ex_vsync());
        jsr_pop();
        held.y--;
    } while (held.y != 0);
    return held;
}

HELD_ABI(player_wait_frames)
