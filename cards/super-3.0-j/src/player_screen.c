/*
 * The card's CD player: its screen.
 *
 * The screen is built of widgets, each a rectangle of the background painted in one of three palettes of
 * its style (plain, lit, marked) by changing the palette bits of the words already in VRAM. Numbers are
 * sprites. The VDC's selected register is kept at CardVdcReg for the interrupt handlers.
 */
#include "player.h"

enum {
    STYLE_BYTES = 7, STYLE_OFFSET_BITS = 0x38, COLUMN_BITS = 0x1F, PAINT_COLUMN_BITS = 0x3F, SCREEN_CELLS = 0x40,
    PATTERN_BITS = 0x0F, ROW_CELLS = 0x20,
    SCREEN_ROWS_WRITTEN = 0x27, ROW_BYTES = 0x80, SCREEN_COPY_BYTES = 0x2FA0, SPRITE_BYTES_COPIED = 0x06C0,
    SCREEN_AT = 0x2000, BLANK_TILES_AT = 0x4000, SPRITE_PATTERNS_AT = 0x0020,
    SPRITES_AT = 0x1000, PANEL_PUT = 0x38, PANEL_STEP = 0x10, PANEL_END = 0xC0, SPRITE_BYTES = 8,
    PALETTES = 7, PALETTE_STEP_LOW = 0x20, BACKGROUND_LOW = 0x1B, BACKGROUND_HIGH = 0x9C, SPRITES_LOW = 0xFB,
    SPRITES_HIGH = 0xA3, BACKGROUND_SETS = 9, SPRITES_SETS = 2, BLANK_LOW = 0x34, BLANK_HIGH = 0x82,
    ZERO_PAGE_CLEARED = 0x92, PROGRAM_STATE_BYTES = 0x20A, DISC_INFO_BYTES = 5,
    STUB_TIA = 0xE3, STUB_RTS = 0x60, STUB_AT = 0x3FB0, TIMER_RELOAD = 0x70,
    TIMER_HANDLER = 0x4FC1, VSYNC_HANDLER = 0x5008,
    WIDGET_TRACK_FIRST = 0x25, WIDGET_TRACK_END = 0x3E, WIDGET_BEFORE_TRACKS = 0x24, TRACKS_SHOWN = 0x1A,
    TRACK_SPRITE_PUT = 0x0A, TRACK_SPRITE_SECOND = 0x26, TRACK_SPRITE_HIGH_ATTRIBUTE = 0x81,
    COLON_PUT = 0x09, DIGIT_BLANK = 0x16, DIGIT_Y = 0x90, DIGIT_ATTRIBUTE = 0x80, DIGIT_STEP = 8,
    LEADING_B = 0xB0, LEADING_A = 0xA0, INDEX_DIGITS = 0x20, SECOND_FIELD_UNPADDED = 0x22
};

/* A zero page pointer moved on, its low byte and then its high byte with the carry. */
static void advance_pointer(uint16_t pointer, uint8_t by)
{
    Sum low = add8(rd8(pointer), by, false);
    Sum high;

    wr8(pointer, low.value);
    high = add8(rd8((uint16_t)(pointer + 1)), 0, low.carry);
    wr8((uint16_t)(pointer + 1), high.value);
}

/* From $54B8: CardSprite put as sprite 0. */
static Held put_cursor(Held held)
{
    WR8(CRAM->sat_flag, 0);
    jsr_push(0x54BE);
    held = held_after(held, ex_sprput(held.y));
    jsr_pop();
    return held;
}

/* From $4F9A: the sprite in CardSprite made the track's, and put as sprite $0A. */
static Held put_track_sprite(Held held)
{
    held.a = RD8(CZP->track);
    if (held.a >= TRACK_SPRITE_SECOND) {
        WR8(CRAM->sprite_attribute, TRACK_SPRITE_HIGH_ATTRIBUTE);
    }
    held.a = TRACK_SPRITE_PUT;
    WR8(CRAM->sat_flag, held.a);
    jsr_push(0x4FAD);
    held = held_after(held, ex_sprput(held.y));
    jsr_pop();
    return held;
}

/* From $5257: a widget painted plain, the tail of the program flag's routines. */
static Held flag_plain(uint8_t widget)
{
    Held held;

    jsr_push(0x525A);
    held = player_widget_plain(widget);
    jsr_pop();
    return held;
}

/* From $5253: a widget painted lit. */
static Held flag_light(uint8_t widget)
{
    Held held;

    jsr_push(0x5256);
    held = player_widget_light(widget);
    jsr_pop();
    return held;
}

/*
 * @card 04:50AB player_widget_load
 * WHAT IT DOES: Reads a widget's place and its style.
 * HOW: Two bytes a widget in CardPlayerWidgets: the first has the style's offset (bits 5-7) and the column
 * (bits 0-4), the second the row. Seven bytes of the style go to CardPlayerWidgetWidth and after.
 * WAITS: no.
 * Entry: A the widget. Exit: A the style's last byte, X the widget's first byte, Y past the style, N and Z from
 * Y; C from the shifts.
 */
WidgetLoaded player_widget_load(uint8_t widget)
{
    uint8_t at = (uint8_t)(widget << 1);
    uint8_t first = rd8((uint16_t)(ADDR_OF(CARDPLAYERWIDGETTABLE->at[0]) + at));
    uint8_t row;
    WidgetLoaded loaded;

    at++;
    WR8(CZP->style_at, (uint8_t)((first >> 2) & STYLE_OFFSET_BITS));
    WR8(CZP->widget_column, (uint8_t)(first & COLUMN_BITS));
    row = rd8((uint16_t)(ADDR_OF(CARDPLAYERWIDGETTABLE->at[0]) + at));
    WR8(CZP->widget_row, row);
    at = RD8(CZP->style_at);
    for (unsigned i = 0; i < STYLE_BYTES; i++) {
        uint8_t byte = rd8((uint16_t)(ADDR_OF(CARDPLAYERSTYLETABLE->at[0]) + at));

        at++;
        wr8((uint16_t)(ADDR_OF(CZP->widget_width) + i), byte);
    }
    loaded.x = first;
    loaded.y = at;
    return loaded;
}

void abi_player_widget_load(void)
{
    WidgetLoaded loaded = player_widget_load(cpu.a);

    cpu.x = loaded.x;
    cpu.y = loaded.y;
}

/*
 * @card 04:52BB player_widget_paint_index
 * WHAT IT DOES: Paints a widget in the palette of its style that X picks: 0 plain, 1 lit, 2 marked.
 * HOW: Interrupts off; the widget loaded, the palette taken from CardPlayerWidgetPlain,X, and painted.
 * WAITS: no.
 * Entry: A the widget, X the palette's number. Exit: as player_widget_paint's; interrupts on.
 */
Held player_widget_paint_index(uint8_t widget, uint8_t palette)
{
    uint8_t colour;
    Held held;

    sei();
    push8(palette);
    jsr_push(0x52C0);
    (void)player_widget_load(widget);
    jsr_pop();
    palette = pull8();
    colour = rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->widget_plain) + palette)));
    WR8(CZP->paint_palette, colour);
    jsr_push(0x52C7);
    held = player_widget_paint();
    jsr_pop();
    cli();
    return held;
}

void abi_player_widget_paint_index(void)
{
    abi_leave(player_widget_paint_index(cpu.a, cpu.x));
}

/*
 * @card 04:52C9 player_widget_light
 * WHAT IT DOES: Paints a widget lit.
 * HOW: Interrupts off; the widget loaded and painted with CardPlayerWidgetLit.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
/* A widget painted in one palette of its style, A kept on the stack meanwhile. */
static Held paint_widget(uint8_t widget, uint16_t colour_at, uint16_t after_load, uint16_t after_paint)
{
    Held held;

    sei();
    push8(widget);
    jsr_push(after_load);
    (void)player_widget_load(widget);
    jsr_pop();
    WR8(CZP->paint_palette, rd8(colour_at));
    jsr_push(after_paint);
    held = player_widget_paint();
    jsr_pop();
    held.a = pull8();
    cli();
    return held;
}

Held player_widget_light(uint8_t widget)
{
    return paint_widget(widget, ADDR_OF8(CZP->widget_lit), 0x52CE, 0x52D4);
}

void abi_player_widget_light(void)
{
    abi_leave(player_widget_light(cpu.a));
}

/*
 * @card 04:52D7 player_widget_plain
 * WHAT IT DOES: Paints a widget plain.
 * HOW: As player_widget_light, with CardPlayerWidgetPlain.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
Held player_widget_plain(uint8_t widget)
{
    return paint_widget(widget, ADDR_OF8(CZP->widget_plain), 0x52DC, 0x52E2);
}

void abi_player_widget_plain(void)
{
    abi_leave(player_widget_plain(cpu.a));
}

/*
 * @card 04:52E5 player_widget_mark
 * WHAT IT DOES: Paints a widget marked.
 * HOW: As player_widget_light, with CardPlayerWidgetMarked.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
Held player_widget_mark(uint8_t widget)
{
    return paint_widget(widget, ADDR_OF8(CZP->widget_marked), 0x52EA, 0x52F0);
}

void abi_player_widget_mark(void)
{
    abi_leave(player_widget_mark(cpu.a));
}

/*
 * @card 04:52F3 player_widget_paint
 * WHAT IT DOES: Gives the loaded widget's cells the palette at CardPlayerPaintPalette.
 * HOW: The VRAM address is the row times 32 with the column. Each row is read into CardPlayerCells, the top
 * four bits of each word replaced, and written back; the address then goes down 32 cells.
 * WAITS: no.
 * Entry: the widget loaded. Exit: A the address's high byte, X twice the width, N and Z from the rows' count
 * (0), Y the row; C from the address step.
 */
Held player_widget_paint(void)
{
    uint8_t row = RD8(CZP->widget_row);
    Held held;

    row_to_address(ADDR_OF(CZP->paint_at.lo), ADDR_OF(CZP->paint_at.hi), row);
    (void)TSB8(CZP->paint_at.lo, (uint8_t)(RD8(CZP->widget_column) & PAINT_COLUMN_BITS));
    WR8(CZP->paint_rows, RD8(CZP->widget_height));
    do {
        uint8_t cell = 0;
        uint8_t width;
        Sum low;
        Sum high;

        width = RD8(CZP->widget_width);
        WR8(CZP->paint_cells, width);
        jsr_push(0x5315);
        (void)player_row_read(width);
        jsr_pop();
        do {
            uint16_t at = zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells[1]) + cell));
            uint8_t byte = (uint8_t)(rd8(at) & PATTERN_BITS);

            byte |= RD8(CZP->paint_palette);
            wr8(at, byte);
            cell = (uint8_t)(cell + 2);
        } while (DEC8(CZP->paint_cells) != 0);
        width = RD8(CZP->widget_width);
        jsr_push(0x5328);
        held.x = player_row_write(width);
        jsr_pop();
        low = add8(ROW_CELLS, RD8(CZP->paint_at.lo), false);
        WR8(CZP->paint_at.lo, low.value);
        high = add8(0, RD8(CZP->paint_at.hi), low.carry);
        WR8(CZP->paint_at.hi, high.value);
        held.a = high.value;
    } while (DEC8(CZP->paint_rows) != 0);
    held.y = row;
    return held;
}

void abi_player_widget_paint(void)
{
    abi_leave(player_widget_paint());
}

/*
 * @card 04:5339 player_row_write
 * WHAT IT DOES: Writes A words from CardPlayerCells to VRAM at CardPlayerPaintAt.
 * HOW: MAWR set, then the words low byte first, X going on through the buffer. CardPlayerVramBusy's bit 0
 * is set the while, so the vertical sync handler leaves the VDC alone.
 * WAITS: no.
 * Entry: A the count. Exit: A the last byte, X twice the count, N 0, Z 1.
 */
uint8_t player_row_write(uint8_t words)
{
    uint8_t at = 0;

    (void)SMB(CZP->vram_busy, 0);
    WR8(CZP->paint_words, words);
    select_vdc(VDC_MAWR);
    WR8(CVDC->data_lo, RD8(CZP->paint_at.lo));
    WR8(CVDC->data_hi, RD8(CZP->paint_at.hi));
    select_vdc(VDC_DATA);
    do {
        uint8_t byte = rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + at)));

        at++;
        WR8(CVDC->data_lo, byte);
        byte = rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + at)));
        at++;
        WR8(CVDC->data_hi, byte);
    } while (DEC8(CZP->paint_words) != 0);
    WR8(CZP->vram_busy, 0);
    return at;
}

void abi_player_row_write(void)
{
    cpu.x = player_row_write(cpu.a);
}

/*
 * @card 04:5369 player_row_read
 * WHAT IT DOES: Reads A words of VRAM at CardPlayerPaintAt into CardPlayerCells.
 * HOW: As player_row_write, through MARR.
 * WAITS: no.
 * Entry: A the count. Exit: A the last byte read, X twice the count, N 0, Z 1.
 */
uint8_t player_row_read(uint8_t words)
{
    uint8_t at = 0;

    (void)SMB(CZP->vram_busy, 0);
    WR8(CZP->paint_words, words);
    select_vdc(VDC_MARR);
    WR8(CVDC->data_lo, RD8(CZP->paint_at.lo));
    WR8(CVDC->data_hi, RD8(CZP->paint_at.hi));
    select_vdc(VDC_DATA);
    do {
        uint8_t byte = RD8(CVDC->data_lo);

        wr8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + at)), byte);
        at++;
        byte = RD8(CVDC->data_hi);
        wr8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + at)), byte);
        at++;
    } while (DEC8(CZP->paint_words) != 0);
    WR8(CZP->vram_busy, 0);
    return at;
}

void abi_player_row_read(void)
{
    cpu.x = player_row_read(cpu.a);
}

/*
 * @card 04:5399 player_screen_init
 * WHAT IT DOES: Builds the player's screen and sets its interrupt handlers going.
 * HOW: Display off; VRAM from $2000 copied from CardPlayerBackgroundTiles and 4096 words zeroed at $4000;
 * 39 rows from CardPlayerRowData, each an address and 64 words, copied by player_copy_to_vram; the screen
 * 32 by 32, DMA mode $10, the sprite table at $1000 and cleared; the background filled and the panel's
 * sprites put; the sprite patterns copied to VRAM $0020; the timer handler set at $2204 and the timer
 * started; the palettes set, the display on and the vertical sync handler set at $2208.
 * WAITS: through ex_vsync, and ex_satclr's.
 * Entry: A, X, Y (pushed by the block moves). Exit: as ex_dspon leaves the registers, then A the high byte of
 * the vertical sync handler's address.
 */
Held player_screen_init(Held held)
{
    jsr_push(0x539C);
    ex_dspoff();
    jsr_pop();
    jsr_push(0x539F);
    held = held_after(held, ex_vsync());
    jsr_pop();
    aim_vdc_write(SCREEN_AT);
    held.a = VDC_DATA;
    tia(held, CardPlayerBackgroundTiles, ADDR_OF(CVDC->data_lo), SCREEN_COPY_BYTES);
    aim_vdc_write(BLANK_TILES_AT);
    for (unsigned i = 0; i < 0x1000; i++) {
        st1(0x00);
        st2(0x00);
    }
    WR8(CZP->a.lo, (uint8_t)CardPlayerRowData);
    WR8(CZP->a.hi, (uint8_t)(CardPlayerRowData >> 8));
    WR8(CZP->c.lo, SCREEN_ROWS_WRITTEN);
    do {
        uint8_t byte = RD8_PTR_Y(CZP->a.lo, 0);

        WR8(CZP->b.lo, byte);
        byte = RD8_PTR_Y(CZP->a.lo, 1);
        WR8(CZP->b.hi, byte);
        advance_pointer(ADDR_OF(CZP->a.lo), 2);
        jsr_push(0x53FD);
        player_copy_to_vram(0, 1);
        jsr_pop();
        advance_pointer(ADDR_OF(CZP->a.lo), ROW_BYTES);
    } while (DEC8(CZP->c.lo) != 0);
    held.a = 0;
    held.x = 0;
    held.y = 1;
    jsr_push(0x5412);
    held = held_after(held, ex_scrsiz(held.a));
    jsr_pop();
    held.a = 0x10;
    jsr_push(0x5417);
    held = held_after(held, ex_dmamod(held.a));
    jsr_pop();
    WR8(CRAM->sat_address.lo, (uint8_t)SPRITES_AT);
    held.a = (uint8_t)(SPRITES_AT >> 8);
    WR8(CRAM->sat_address.hi, held.a);
    jsr_push(0x5424);
    held = held_after(held, ex_satclr());
    jsr_pop();
    jsr_push(0x5427);
    held = player_fill_background();
    jsr_pop();
    jsr_push(0x5429);
    held = player_panel_sprites(held);
    jsr_pop();
    aim_vdc_write(SPRITE_PATTERNS_AT);
    held.a = VDC_DATA;
    tia(held, CardPlayerSpriteTiles, ADDR_OF(CVDC->data_lo), SPRITE_BYTES_COPIED);
    wr8(CardUserTimerVector, (uint8_t)TIMER_HANDLER);
    held.a = (uint8_t)(TIMER_HANDLER >> 8);
    wr8(CardUserTimerVector + 1, held.a);
    (void)SMB(CZP->irq_flags, 2);
    WR8(CTIMER->counter, TIMER_RELOAD);
    held.a = 0x01;
    WR8(CTIMER->control, held.a);
    WR8(CIRQP->disable, 0);
    jsr_push(0x545E);
    held = player_set_palette(held);
    jsr_pop();
    jsr_push(0x5461);
    ex_dspon();
    jsr_pop();
    wr8(CardUserVsyncVector, (uint8_t)VSYNC_HANDLER);
    held.a = (uint8_t)(VSYNC_HANDLER >> 8);
    wr8(CardUserVsyncVector + 1, held.a);
    (void)SMB(CZP->irq_flags, 4);
    return held;
}

HELD_ABI(player_screen_init)

/*
 * @card 04:546E player_clear_state
 * WHAT IT DOES: Clears the player's zero page and work RAM.
 * HOW: Zeroes spread by block moves: zero page $00-$92, and $3DBC for $20B bytes; CardCdNotReady cleared and
 * the disc's tracks and length copied to CardPlayerDiscInfo.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block moves). Exit: all registers and flags kept.
 */
void player_clear_state(Held held)
{
    WR8(CZP->command, 0);
    tii(held, ADDR_OF(CZP->command), ADDR_OF(CZP->command_run), ZERO_PAGE_CLEARED);
    WR8(CPLAYER->program[0], 0);
    tii(held, ADDR_OF(CPLAYER->program), ADDR_OF(CPLAYER->program[1]), PROGRAM_STATE_BYTES);
    WR8(CRAM->cd_not_ready, 0);
    tii(held, ADDR_OF(CRAM->disc_first_track), ADDR_OF(CZP->disc_info), DISC_INFO_BYTES);
}

void abi_player_clear_state(void)
{
    player_clear_state(abi_held());
}

/*
 * @card 04:548C player_panel_sprites
 * WHAT IT DOES: Puts a row of sprites across the screen from sprite $38.
 * HOW: CardPlayerPanelSprite copied to CardSprite and put, its x moved on 16 until it is $C0.
 * WAITS: no.
 * Entry: A, X, Y. Exit: A $C0, Z 1, N 0, C 1; X kept, Y as ex_sprput leaves it.
 */
Held player_panel_sprites(Held held)
{
    held.a = PANEL_PUT;
    WR8(CRAM->sat_flag, held.a);
    tii(held, CardPlayerPanelSprite, CardSprite, SPRITE_BYTES);
    do {
        jsr_push(0x549B);
        held = held_after(held, ex_sprput(held.y));
        jsr_pop();
        held.a = (uint8_t)(RD8(CRAM->sprite_x) + PANEL_STEP);
        WR8(CRAM->sprite_x, held.a);
    } while (held.a != PANEL_END);
    return held;
}

HELD_ABI(player_panel_sprites)

/*
 * @card 04:54B1 player_cursor_first
 * WHAT IT DOES: Puts the cursor's sprite where it starts.
 * HOW: CardPlayerCursorSpriteFirst copied to CardSprite and put as sprite 0.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Held player_cursor_first(Held held)
{
    tii(held, CardPlayerCursorSpriteFirst, CardSprite, SPRITE_BYTES);
    return put_cursor(held);
}

HELD_ABI(player_cursor_first)

/*
 * @card 04:54BF player_cursor_put
 * WHAT IT DOES: Puts the cursor's sprite where it stands.
 * HOW: CardPlayerCursorSprite copied to CardSprite, then as player_cursor_first.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Held player_cursor_put(Held held)
{
    tii(held, ADDR_OF(CZP->cursor_sprite), CardSprite, SPRITE_BYTES);
    return put_cursor(held);
}

HELD_ABI(player_cursor_put)

/*
 * @card 04:54D0 player_next_palette
 * WHAT IT DOES: Goes to the next of the seven colour sets.
 * HOW: CardPlayerPalette counted round 0 to 6, then player_set_palette.
 * WAITS: no.
 * Entry: nothing. Exit: as player_set_palette's.
 */
Held player_next_palette(Held held)
{
    held.a = (uint8_t)(RD8(CZP->palette) + 1);
    if (held.a == PALETTES) {
        held.a = 0;
    }
    WR8(CZP->palette, held.a);
    jsr_push(0x54DC);
    held = player_set_palette(held);
    jsr_pop();
    return held;
}

HELD_ABI(player_next_palette)

/*
 * @card 04:54DD player_set_palette
 * WHAT IT DOES: Asks for the colours of the set CardPlayerPalette numbers to be loaded.
 * HOW: The background colours' address $9C1B plus $120 a set, nine sets of sixteen; the sprites' $A3FB, two;
 * CardColorCommand 2 has the card's interrupt load them.
 * WAITS: no.
 * Entry: CardPlayerPalette. Exit: A 2, X 0 (the set counted down), N and Z from the last load; C, V from the
 * additions when the set is not 0.
 */
Held player_set_palette(Held held)
{
    WR8(CRAM->color_background, BACKGROUND_LOW);
    WR8(CRAM->color_background_hi, BACKGROUND_HIGH);
    WR8(CRAM->color_sprites, SPRITES_LOW);
    WR8(CRAM->color_sprites_hi, SPRITES_HIGH);
    for (uint8_t set = RD8(CZP->palette); set != 0; set--) {
        Sum low = add8(RD8(CRAM->color_background), PALETTE_STEP_LOW, false);
        Sum high;

        WR8(CRAM->color_background, low.value);
        high = add8(RD8(CRAM->color_background_hi), 0x01, low.carry);
        WR8(CRAM->color_background_hi, high.value);
    }
    WR8(CRAM->color_background_sets, BACKGROUND_SETS);
    WR8(CRAM->color_sprites_sets, SPRITES_SETS);
    WR8(CRAM->color_command, SPRITES_SETS);
    held.a = SPRITES_SETS;
    held.x = 0;
    return held;
}

HELD_ABI(player_set_palette)

/*
 * @card 04:5517 player_fill_background
 * WHAT IT DOES: Fills the background's 4096 cells with the blank one.
 * HOW: MAWR 0, then the word $8234 written 64 times 64.
 * WAITS: no.
 * Entry: nothing. Exit: A $82, X 0, Y 0, N 0, Z 1.
 */
Held player_fill_background(void)
{
    Held held = { BLANK_HIGH, 0, 0 };

    aim_vdc_write(0x0000);
    for (unsigned i = 0; i < SCREEN_CELLS * SCREEN_CELLS; i++) {
        WR8(CVDC->data_lo, BLANK_LOW);
        WR8(CVDC->data_hi, BLANK_HIGH);
    }
    return held;
}

void abi_player_fill_background(void)
{
    abi_leave(player_fill_background());
}

/*
 * @card 04:5554 player_copy_to_vram
 * WHAT IT DOES: Copies $80 bytes from the address at _AX to VRAM at the address in _BX.
 * HOW: A TIA to the VDC's data port and an RTS are built at CardPlayerCopyStub and called, with MAWR set and
 * interrupts off.
 * WAITS: no.
 * Entry: _AX, _BX, A, X, Y (pushed by the block move). Exit: A 2, N 0, Z 0; X, Y, C, V kept; interrupts on.
 */
void player_copy_to_vram(uint8_t x, uint8_t y)
{
    uint8_t low;
    uint8_t high;
    Held held = { VDC_DATA, x, y };

    WR8(CPLAYER->copy_stub[0], STUB_TIA);
    low = RD8(CZP->a.lo);
    WR8(CPLAYER->copy_stub[1], low);
    high = RD8(CZP->a.hi);
    WR8(CPLAYER->copy_stub[2], high);
    WR8(CPLAYER->copy_stub[3], (uint8_t)ADDR_OF(CVDC->data_lo));
    WR8(CPLAYER->copy_stub[4], 0);
    WR8(CPLAYER->copy_stub[5], ROW_BYTES);
    WR8(CPLAYER->copy_stub[6], 0);
    WR8(CPLAYER->copy_stub[7], STUB_RTS);
    sei();
    select_vdc(VDC_MAWR);
    WR8(CVDC->data_lo, RD8(CZP->b.lo));
    WR8(CVDC->data_hi, RD8(CZP->b.hi));
    select_vdc(VDC_DATA);
    jsr_push(0x5594);
    tia(held, (uint16_t)(low | (high << 8)), ADDR_OF(CVDC->data_lo), ROW_BYTES);     /* the stub at STUB_AT */
    jsr_pop();
    cli();
}

void abi_player_copy_to_vram(void)
{
    player_copy_to_vram(cpu.x, cpu.y);
}

/*
 * @card 04:4F24 player_clear_program_display
 * WHAT IT DOES: Paints every track's square plain and puts the track sprite away.
 * HOW: After a vertical sync, player_widget_plain for widgets $25 to $3D, then player_track_sprite_off.
 * WAITS: for the vertical sync.
 * Entry: X, Y. Exit: as player_track_sprite_off's.
 */
Held player_clear_program_display(void)
{
    uint8_t widget = WIDGET_TRACK_FIRST;
    Held held;

    jsr_push(0x4F27);
    (void)ex_vsync();
    jsr_pop();
    do {
        jsr_push(0x4F2C);
        held = player_widget_plain(widget);
        jsr_pop();
        widget = (uint8_t)(held.a + 1);
    } while (widget < WIDGET_TRACK_END);
    held.a = widget;
    jsr_push(0x4F34);
    held = player_track_sprite_off(held);
    jsr_pop();
    return held;
}

void abi_player_clear_program_display(void)
{
    abi_leave(player_clear_program_display());
}

/*
 * @card 04:4F45 player_mark_program
 * WHAT IT DOES: Marks the squares of the tracks in the program from the place CardPlayerProgramAt to its last.
 * HOW: Each entry's number made binary: below $1A its widget ($24 plus the number) is marked, else
 * player_track_sprite shows it. The place goes up while it is not above CardPlayerProgramLast.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: Y past the last place, N and Z and C from its compare with the last.
 */
Held player_mark_program(Held held)
{
    held.y = RD8(CZP->program_at);
    do {
        push8(held.y);
        held.a = RD8_IDX(COL(CPLAYER->program), held.y);
        jsr_push(0x4F4E);
        held.a = bcd_to_binary(held.a, held.x);
        jsr_pop();
        if (held.a >= TRACKS_SHOWN) {
            jsr_push(0x4F54);
            held = player_track_sprite(held);
            jsr_pop();
        } else {
            jsr_push(0x4F5C);
            held = player_widget_mark((uint8_t)(held.a + WIDGET_BEFORE_TRACKS));
            jsr_pop();
        }
        held.y = (uint8_t)(pull8() + 1);
    } while (held.y <= RD8(CZP->program_last));
    return held;
}

HELD_ABI(player_mark_program)

/*
 * @card 04:4F65 player_mark_disc_tracks
 * WHAT IT DOES: Marks the squares of the tracks that are to be played: from the current one to the last, or,
 * while a span is repeated, within the span.
 * HOW: The first widget past the end is $25 plus the last track (or CardPlayerRepeatTo with bit 1 of
 * CardPlayerSpan set); widgets from $24 plus the current track (at least the span's first) are marked up to it,
 * player_track_sprite taking over at widget $3E.
 * WAITS: no.
 * Entry: nothing. Exit: A the widget reached, N, Z, C from its last compare; at $3E as player_track_sprite
 * leaves them.
 */
Held player_mark_disc_tracks(Held held)
{
    held.a = rd8(CardDiscFirstTrack + 1);
    if ((RD8(CZP->span) & 0x02) != 0) {
        held.a = RD8(CZP->repeat_to);
    }
    jsr_push(0x4F70);
    held.a = bcd_to_binary(held.a, held.x);
    jsr_pop();
    WR8(CZP->scratch, (uint8_t)(held.a + WIDGET_TRACK_FIRST));
    held.a = RD8(CZP->track);
    if ((RD8(CZP->span) & 0x02) != 0) {
        if (held.a < RD8(CZP->repeat_from)) {
            held.a = RD8(CZP->repeat_from);
        }
    }
    jsr_push(0x4F83);
    held.a = bcd_to_binary(held.a, held.x);
    jsr_pop();
    held.a = (uint8_t)(held.a + WIDGET_BEFORE_TRACKS);
    do {
        if (held.a >= WIDGET_TRACK_END) {
            return player_track_sprite(held);
        }
        jsr_push(0x4F8D);
        held = player_widget_mark(held.a);
        jsr_pop();
        held.a++;
    } while (held.a < RD8(CZP->scratch));
    return held;
}

HELD_ABI(player_mark_disc_tracks)

/*
 * @card 04:4F93 player_track_sprite
 * WHAT IT DOES: Shows the sprite that marks a track past the squares.
 * HOW: CardPlayerMarkSprite copied to CardSprite; from track $26 its attribute is $81; put as sprite $0A.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Held player_track_sprite(Held held)
{
    tii(held, CardPlayerMarkSprite, CardSprite, SPRITE_BYTES);
    return put_track_sprite(held);
}

HELD_ABI(player_track_sprite)

/*
 * @card 04:4FAE player_track_sprite_off
 * WHAT IT DOES: Puts the track sprite away.
 * HOW: Its y zeroed, then put as player_track_sprite puts it.
 * WAITS: no.
 * Entry: Y. Exit: as ex_sprput's.
 */
Held player_track_sprite_off(Held held)
{
    WR8(CRAM->sprite, 0);
    WR8(CRAM->sprite_y_hi, 0);
    return put_track_sprite(held);
}

HELD_ABI(player_track_sprite_off)

/*
 * @card 04:51CA player_draw_number
 * WHAT IT DOES: Draws a two-digit packed decimal number as two sprites.
 * HOW: The first sprite shows the high digit, the second the low one 8 pixels on, their patterns the digit times
 * two with CardPlayerDigitPattern; while bits 0-3 of CardPlayerBlinkThis are set and the blink is on, both
 * show the blank pattern.
 * WAITS: no.
 * Entry: A the number, X the x of the first digit, Y the sprite's number. Exit: as ex_sprput's after the second.
 */
Held player_draw_number(uint8_t number, uint8_t x, uint8_t sprite)
{
    bool blank = false;
    bool stays_blank = false;
    Held held = { number, x, sprite };

    push8(number);
    if ((RD8(CZP->blink_this) & 0x0F) != 0) {
        blank = (RD8(CZP->blink) & 0x01) != 0;
    }
    if (blank) {
        WR8(CRAM->sprite_pattern, DIGIT_BLANK);
    } else {
        uint8_t high_digit = (uint8_t)((number & 0xF0) >> 3);

        high_digit |= RD8(CZP->digit_pattern);
        WR8(CRAM->sprite_pattern, high_digit);
    }
    WR8(CRAM->sprite_pattern_hi, 0x02);
    WR8(CRAM->sprite, DIGIT_Y);
    WR8(CRAM->sprite_y_hi, 0);
    WR8(CRAM->sprite_x, x);
    WR8(CRAM->sprite_x_hi, 0);
    WR8(CRAM->sprite_attribute, DIGIT_ATTRIBUTE);
    WR8(CRAM->sprite_attribute_hi, 0);
    WR8(CRAM->sat_flag, sprite);
    held.a = DIGIT_ATTRIBUTE;
    jsr_push(0x5202);
    held = held_after(held, ex_sprput(held.y));
    jsr_pop();
    held.a = pull8();
    if ((RD8(CZP->blink_this) & 0x0F) != 0 && (RD8(CZP->blink) & 0x01) != 0) {
        held.y = RD8(CRAM->sprite_pattern);
        stays_blank = held.y == DIGIT_BLANK;
    }
    if (!stays_blank) {
        held.a = (uint8_t)((held.a & 0x0F) << 1);
        held.a |= RD8(CZP->digit_pattern);
        WR8(CRAM->sprite_pattern, held.a);
    }
    held.a = (uint8_t)(RD8(CRAM->sprite_x) + DIGIT_STEP);
    WR8(CRAM->sprite_x, held.a);
    jsr_push(0x5226);
    held = held_after(held, ex_sprput(held.y));
    jsr_pop();
    return held;
}

void abi_player_draw_number(void)
{
    abi_leave(player_draw_number(cpu.a, cpu.x, cpu.y));
}

/*
 * @card 04:5151 player_draw_numbers
 * WHAT IT DOES: Draws the track, index, minutes and seconds, and the clock's colon.
 * HOW: Each two-digit field by player_draw_number, a number below $10 shown with a blank or small first
 * digit (the minutes not while CardPlayerBlinkWidget is $22), each blinking on its bit of
 * CardPlayerBlinkFields; the colon is sprite 9, its y zeroed while CardPlayerColonShown's bit 0 is clear.
 * WAITS: no.
 * Entry: the fields. Exit: as player_draw_number's after the seconds.
 */
void player_draw_numbers(void)
{
    uint8_t number;
    Held held;

    WR8(CZP->digit_pattern, 0);
    WR8(CZP->blink_this, (uint8_t)(RD8(CZP->blink_fields) & 0x01));
    number = RD8(CZP->shown_track);
    if (number < 0x10) {
        number |= LEADING_B;
    }
    jsr_push(0x5167);
    (void)player_draw_number(number, 0x38, 0x01);
    jsr_pop();
    WR8(CZP->digit_pattern, INDEX_DIGITS);
    WR8(CZP->blink_this, (uint8_t)(RD8(CZP->blink_fields) & 0x02));
    number = RD8(CZP->shown_index);
    if (number < 0x10) {
        number |= LEADING_A;
    }
    jsr_push(0x517F);
    held = player_draw_number(number, 0x4C, 0x03);
    jsr_pop();
    held.a = COLON_PUT;
    WR8(CRAM->sat_flag, held.a);
    tii(held, CardPlayerColonSprite, CardSprite, SPRITE_BYTES);
    if ((RD8(CZP->colon_shown) & 0x01) == 0) {
        WR8(CRAM->sprite, 0);
        WR8(CRAM->sprite_y_hi, 0);
    }
    jsr_push(0x5197);
    (void)ex_sprput(held.y);
    jsr_pop();
    WR8(CZP->digit_pattern, 0);
    WR8(CZP->blink_this, (uint8_t)(RD8(CZP->blink_fields) & 0x04));
    number = RD8(CZP->shown_minutes);
    if (number < 0x10) {
        if (RD8(CZP->blink_widget) != SECOND_FIELD_UNPADDED) {
            number |= LEADING_B;
        }
    }
    jsr_push(0x51B3);
    (void)player_draw_number(number, 0x6C, 0x05);
    jsr_pop();
    WR8(CZP->blink_this, (uint8_t)(RD8(CZP->blink_fields) & 0x08));
    number = RD8(CZP->shown_seconds);
    jsr_push(0x51C1);
    (void)player_draw_number(number, 0x80, 0x07);
    jsr_pop();
}

void abi_player_draw_numbers(void)
{
    player_draw_numbers();
}

/*
 * @card 04:5227 player_blink_stop
 * WHAT IT DOES: Stops the blinking widget, leaving it plain.
 * HOW: CardPlayerBlinkWidget taken and zeroed, then that widget painted plain.
 * WAITS: no.
 * Entry: CardPlayerBlinkWidget. Exit: as player_widget_plain's.
 */
Held player_blink_stop(void)
{
    uint8_t widget = RD8(CZP->blink_widget);
    Held held;

    WR8(CZP->blink_widget, 0);
    jsr_push(0x5237);
    held = player_widget_plain(widget);
    jsr_pop();
    return held;
}

void abi_player_blink_stop(void)
{
    abi_leave(player_blink_stop());
}

/*
 * @card 04:522D player_blink_step
 * WHAT IT DOES: Paints the blinking widget lit or plain, by the blink's phase.
 * HOW: Nothing when there is none; bit 0 of CardPlayerBlink lights it.
 * WAITS: no.
 * Entry: nothing. Exit: A the widget (0 when none), N and Z from it; else as the paint leaves them.
 */
void player_blink_step(void)
{
    uint8_t widget = RD8(CZP->blink_widget);

    if (widget == 0) {
        return;
    }
    if ((RD8(CZP->blink) & 0x01) != 0) {
        jsr_push(0x523B);
        (void)player_widget_light(widget);
        jsr_pop();
    } else {
        jsr_push(0x5237);
        (void)player_widget_plain(widget);
        jsr_pop();
    }
}

void abi_player_blink_step(void)
{
    player_blink_step();
}

/*
 * @card 04:523C player_end_program_flag
 * WHAT IT DOES: Ends the blinking of widget 0 (the play button's), leaving it lit while playing.
 * HOW: Nothing unless CardPlayerProgramShown's bit 0 is set; it is cleared, and widget 0 lit if
 * CardPlayerPlaying's bit 0 is set, else plain.
 * WAITS: no.
 * Entry: nothing. Exit: kept when nothing is done; else A 0, and the paint's.
 */
Held player_end_program_flag(Held held)
{
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        return held;
    }
    WR8(CZP->program_shown, 0);
    if ((RD8(CZP->playing) & 0x01) != 0) {
        return flag_light(0);
    }
    return flag_plain(0);
}

HELD_ABI(player_end_program_flag)

/*
 * @card 04:5248 player_blink_program_flag
 * WHAT IT DOES: While CardPlayerProgramShown's bit 0 is set, blinks widget 0, or widget 1 while paused.
 * HOW: Widget CardPlayerPaused (0 or 1) is lit or plain by bit 0 of CardPlayerBlink.
 * WAITS: no.
 * Entry: nothing. Exit: kept when nothing is done; else A the widget, and the paint's.
 */
void player_blink_program_flag(void)
{
    uint8_t widget;

    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        return;
    }
    widget = RD8(CZP->paused);
    if ((RD8(CZP->blink) & 0x01) != 0) {
        (void)flag_plain(widget);
    } else {
        (void)flag_light(widget);
    }
}

void abi_player_blink_program_flag(void)
{
    player_blink_program_flag();
}
