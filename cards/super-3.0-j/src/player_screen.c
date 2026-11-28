/*
 * The card's CD player: its screen.
 *
 * The screen is built of widgets, each a rectangle of the background painted in one of three palettes of
 * its style (plain, lit, marked) by changing the palette bits of the words already in VRAM. Numbers are
 * sprites. The VDC's selected register is kept at CardVdcReg for the interrupt handlers.
 */
#include "player.h"

enum {
    VDC_MAWR = 0, VDC_MARR = 1, VDC_DATA = 2, STYLE_BYTES = 7, STYLE_OFFSET_BITS = 0x38, COLUMN_BITS = 0x1F,
    PAINT_COLUMN_BITS = 0x3F, SCREEN_CELLS = 0x40, PATTERN_BITS = 0x0F,
    SCREEN_ROWS_WRITTEN = 0x27, ROW_BYTES = 0x80, SCREEN_COPY_BYTES = 0x2FA0, SPRITE_BYTES_COPIED = 0x06C0,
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

/*
 * @card 04:50AB player_widget_load
 * WHAT IT DOES: Reads a widget's place and its style.
 * HOW: Two bytes a widget in CardPlayerWidgets: the first has the style's offset (bits 5-7) and the column
 * (bits 0-4), the second the row. Seven bytes of the style go to CardPlayerWidgetWidth and after.
 * WAITS: no.
 * Entry: A the widget. Exit: A the style's last byte, X the widget's first byte, Y past the style, N and Z from
 * Y; C from the shifts.
 */
Regs player_widget_load(Regs r)
{
    asl_a(&r);
    ldy(&r, r.a);
    lda(&r, rd8((uint16_t)(ADDR_OF(CARDPLAYERWIDGETTABLE->at[0]) + r.y)));
    ldy(&r, (uint8_t)(r.y + 1));
    ldx(&r, r.a);
    lsr_a(&r);
    lsr_a(&r);
    lda(&r, (uint8_t)(r.a & STYLE_OFFSET_BITS));
    WR8(CZP->style_at, r.a);
    lda(&r, r.x);
    lda(&r, (uint8_t)(r.a & COLUMN_BITS));
    WR8(CZP->widget_column, r.a);
    lda(&r, rd8((uint16_t)(ADDR_OF(CARDPLAYERWIDGETTABLE->at[0]) + r.y)));
    WR8(CZP->widget_row, r.a);
    ldy(&r, RD8(CZP->style_at));
    for (unsigned i = 0; i < STYLE_BYTES; i++) {
        lda(&r, rd8((uint16_t)(ADDR_OF(CARDPLAYERSTYLETABLE->at[0]) + r.y)));
        ldy(&r, (uint8_t)(r.y + 1));
        wr8((uint16_t)(ADDR_OF(CZP->widget_width) + i), r.a);
    }
    return r;
}

PLAYER_ABI(player_widget_load)

/*
 * @card 04:52BB player_widget_paint_index
 * WHAT IT DOES: Paints a widget in the palette of its style that X picks: 0 plain, 1 lit, 2 marked.
 * HOW: Interrupts off; the widget loaded, the palette taken from CardPlayerWidgetPlain,X, and painted.
 * WAITS: no.
 * Entry: A the widget, X the palette's number. Exit: as player_widget_paint's; interrupts on.
 */
Regs player_widget_paint_index(Regs r)
{
    sei();
    phx(&r);
    jsr_push(0x52C0);
    r = player_widget_load(r);
    jsr_pop();
    plx(&r);
    lda(&r, rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->widget_plain) + r.x))));
    WR8(CZP->paint_palette, r.a);
    jsr_push(0x52C7);
    r = player_widget_paint(r);
    jsr_pop();
    cli();
    return r;
}

PLAYER_ABI(player_widget_paint_index)

/*
 * @card 04:52C9 player_widget_light
 * WHAT IT DOES: Paints a widget lit.
 * HOW: Interrupts off; the widget loaded and painted with CardPlayerWidgetLit.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
Regs player_widget_light(Regs r)
{
    sei();
    pha(&r);
    jsr_push(0x52CE);
    r = player_widget_load(r);
    jsr_pop();
    lda(&r, RD8(CZP->widget_lit));
    WR8(CZP->paint_palette, r.a);
    jsr_push(0x52D4);
    r = player_widget_paint(r);
    jsr_pop();
    pla(&r);
    cli();
    return r;
}

PLAYER_ABI(player_widget_light)

/*
 * @card 04:52D7 player_widget_plain
 * WHAT IT DOES: Paints a widget plain.
 * HOW: As player_widget_light, with CardPlayerWidgetPlain.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
Regs player_widget_plain(Regs r)
{
    sei();
    pha(&r);
    jsr_push(0x52DC);
    r = player_widget_load(r);
    jsr_pop();
    lda(&r, RD8(CZP->widget_plain));
    WR8(CZP->paint_palette, r.a);
    jsr_push(0x52E2);
    r = player_widget_paint(r);
    jsr_pop();
    pla(&r);
    cli();
    return r;
}

PLAYER_ABI(player_widget_plain)

/*
 * @card 04:52E5 player_widget_mark
 * WHAT IT DOES: Paints a widget marked.
 * HOW: As player_widget_light, with CardPlayerWidgetMarked.
 * WAITS: no.
 * Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
 */
Regs player_widget_mark(Regs r)
{
    sei();
    pha(&r);
    jsr_push(0x52EA);
    r = player_widget_load(r);
    jsr_pop();
    lda(&r, RD8(CZP->widget_marked));
    WR8(CZP->paint_palette, r.a);
    jsr_push(0x52F0);
    r = player_widget_paint(r);
    jsr_pop();
    pla(&r);
    cli();
    return r;
}

PLAYER_ABI(player_widget_mark)

/*
 * @card 04:52F3 player_widget_paint
 * WHAT IT DOES: Gives the loaded widget's cells the palette at CardPlayerPaintPalette.
 * HOW: The VRAM address is the row times 32 with the column. Each row is read into CardPlayerCells, the top
 * four bits of each word replaced, and written back; the address then goes down 32 cells.
 * WAITS: no.
 * Entry: the widget loaded. Exit: A the address's high byte, X twice the width, N and Z from the rows' count
 * (0), Y the row; C from the address step.
 */
Regs player_widget_paint(Regs r)
{
    ldy(&r, RD8(CZP->widget_row));
    WR8(CZP->paint_at.lo, 0);
    WR8(CZP->paint_at.hi, r.y);
    for (unsigned i = 0; i < 3; i++) {
        uint8_t held;
        uint8_t carried;

        RMW8(CZP->paint_at.hi, old_, (held = old_) >> 1);
        carried = (held & 0x01) != 0 ? 0x80 : 0;
        RMW8(CZP->paint_at.lo, old_, ((held = old_) >> 1) | carried);
        r.c = (held & 0x01) != 0;
    }
    lda(&r, RD8(CZP->widget_column));
    lda(&r, (uint8_t)(r.a & PAINT_COLUMN_BITS));
    bit_flags(&r, r.a, TSB8(CZP->paint_at.lo, r.a));
    lda(&r, RD8(CZP->widget_height));
    WR8(CZP->paint_rows, r.a);
    do {
        lda(&r, RD8(CZP->widget_width));
        WR8(CZP->paint_cells, r.a);
        jsr_push(0x5315);
        r = player_row_read(r);
        jsr_pop();
        ldx(&r, 0);
        do {
            lda(&r, rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells[1]) + r.x))));
            lda(&r, (uint8_t)(r.a & PATTERN_BITS));
            lda(&r, (uint8_t)(r.a | RD8(CZP->paint_palette)));
            wr8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells[1]) + r.x)), r.a);
            ldx(&r, (uint8_t)(r.x + 1));
            ldx(&r, (uint8_t)(r.x + 1));
            set_nz(&r, DEC8(CZP->paint_cells));
        } while (!r.z);
        lda(&r, RD8(CZP->widget_width));
        jsr_push(0x5328);
        r = player_row_write(r);
        jsr_pop();
        lda(&r, 0x20);
        r.c = false;
        adc(&r, RD8(CZP->paint_at.lo));
        WR8(CZP->paint_at.lo, r.a);
        lda(&r, 0);
        adc(&r, RD8(CZP->paint_at.hi));
        WR8(CZP->paint_at.hi, r.a);
        set_nz(&r, DEC8(CZP->paint_rows));
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_widget_paint)

/*
 * @card 04:5339 player_row_write
 * WHAT IT DOES: Writes A words from CardPlayerCells to VRAM at CardPlayerPaintAt.
 * HOW: MAWR set, then the words low byte first, X going on through the buffer. CardPlayerVramBusy's bit 0
 * is set the while, so the vertical sync handler leaves the VDC alone.
 * WAITS: no.
 * Entry: A the count. Exit: A the last byte, X twice the count, N 0, Z 1.
 */
Regs player_row_write(Regs r)
{
    SMB(CZP->vram_busy, 0);
    WR8(CZP->paint_words, r.a);
    select_vdc(&r, VDC_MAWR);
    lda(&r, RD8(CZP->paint_at.lo));
    WR8(CVDC->data_lo, r.a);
    lda(&r, RD8(CZP->paint_at.hi));
    WR8(CVDC->data_hi, r.a);
    select_vdc(&r, VDC_DATA);
    ldx(&r, 0);
    do {
        lda(&r, rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + r.x))));
        ldx(&r, (uint8_t)(r.x + 1));
        WR8(CVDC->data_lo, r.a);
        lda(&r, rd8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + r.x))));
        ldx(&r, (uint8_t)(r.x + 1));
        WR8(CVDC->data_hi, r.a);
        set_nz(&r, DEC8(CZP->paint_words));
    } while (!r.z);
    WR8(CZP->vram_busy, 0);
    return r;
}

PLAYER_ABI(player_row_write)

/*
 * @card 04:5369 player_row_read
 * WHAT IT DOES: Reads A words of VRAM at CardPlayerPaintAt into CardPlayerCells.
 * HOW: As player_row_write, through MARR.
 * WAITS: no.
 * Entry: A the count. Exit: A the last byte read, X twice the count, N 0, Z 1.
 */
Regs player_row_read(Regs r)
{
    SMB(CZP->vram_busy, 0);
    WR8(CZP->paint_words, r.a);
    select_vdc(&r, VDC_MARR);
    lda(&r, RD8(CZP->paint_at.lo));
    WR8(CVDC->data_lo, r.a);
    lda(&r, RD8(CZP->paint_at.hi));
    WR8(CVDC->data_hi, r.a);
    select_vdc(&r, VDC_DATA);
    ldx(&r, 0);
    do {
        lda(&r, RD8(CVDC->data_lo));
        wr8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + r.x)), r.a);
        ldx(&r, (uint8_t)(r.x + 1));
        lda(&r, RD8(CVDC->data_hi));
        wr8(zp_at((uint8_t)((uint8_t)ADDR_OF(CZP->cells) + r.x)), r.a);
        ldx(&r, (uint8_t)(r.x + 1));
        set_nz(&r, DEC8(CZP->paint_words));
    } while (!r.z);
    WR8(CZP->vram_busy, 0);
    return r;
}

PLAYER_ABI(player_row_read)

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
Regs player_screen_init(Regs r)
{
    jsr_push(0x539C);
    ex_dspoff();
    jsr_pop();
    jsr_push(0x539F);
    take(&r, ex_vsync());
    jsr_pop();
    select_vdc(&r, VDC_MAWR);
    st1(0x00);
    st2(0x20);
    select_vdc(&r, VDC_DATA);
    tia(&r, CardPlayerBackgroundTiles, ADDR_OF(CVDC->data_lo), SCREEN_COPY_BYTES);
    select_vdc(&r, VDC_MAWR);
    st1(0x00);
    st2(0x40);
    select_vdc(&r, VDC_DATA);
    ldy(&r, 0x10);
    do {
        ldx(&r, 0);
        do {
            st1(0x00);
            st2(0x00);
            ldx(&r, (uint8_t)(r.x - 1));
        } while (!r.z);
        ldy(&r, (uint8_t)(r.y - 1));
    } while (!r.z);
    lda(&r, (uint8_t)CardPlayerRowData);
    WR8(CZP->a.lo, r.a);
    lda(&r, (uint8_t)(CardPlayerRowData >> 8));
    WR8(CZP->a.hi, r.a);
    lda(&r, SCREEN_ROWS_WRITTEN);
    WR8(CZP->c.lo, r.a);
    do {
        ldy(&r, 0);
        lda(&r, RD8_PTR_Y(CZP->a.lo, r.y));
        WR8(CZP->b.lo, r.a);
        ldy(&r, (uint8_t)(r.y + 1));
        lda(&r, RD8_PTR_Y(CZP->a.lo, r.y));
        WR8(CZP->b.hi, r.a);
        r.c = false;
        lda(&r, RD8(CZP->a.lo));
        adc(&r, 2);
        WR8(CZP->a.lo, r.a);
        lda(&r, RD8(CZP->a.hi));
        adc(&r, 0);
        WR8(CZP->a.hi, r.a);
        jsr_push(0x53FD);
        r = player_copy_to_vram(r);
        jsr_pop();
        r.c = false;
        lda(&r, RD8(CZP->a.lo));
        adc(&r, ROW_BYTES);
        WR8(CZP->a.lo, r.a);
        lda(&r, RD8(CZP->a.hi));
        adc(&r, 0);
        WR8(CZP->a.hi, r.a);
        set_nz(&r, DEC8(CZP->c.lo));
    } while (!r.z);
    r.a = 0;
    jsr_push(0x5412);
    take(&r, ex_scrsiz(r.a));
    jsr_pop();
    lda(&r, 0x10);
    jsr_push(0x5417);
    take(&r, ex_dmamod(r.a));
    jsr_pop();
    lda(&r, (uint8_t)SPRITES_AT);
    WR8(CRAM->sat_address.lo, r.a);
    lda(&r, (uint8_t)(SPRITES_AT >> 8));
    WR8(CRAM->sat_address.hi, r.a);
    jsr_push(0x5424);
    take(&r, ex_satclr());
    jsr_pop();
    jsr_push(0x5427);
    r = player_fill_background(r);
    jsr_pop();
    jsr_push(0x5429);
    r = player_panel_sprites(r);
    jsr_pop();
    select_vdc(&r, VDC_MAWR);
    st1(0x20);
    st2(0x00);
    select_vdc(&r, VDC_DATA);
    tia(&r, CardPlayerSpriteTiles, ADDR_OF(CVDC->data_lo), SPRITE_BYTES_COPIED);
    lda(&r, (uint8_t)TIMER_HANDLER);
    wr8(CardUserTimerVector, r.a);
    lda(&r, (uint8_t)(TIMER_HANDLER >> 8));
    wr8(CardUserTimerVector + 1, r.a);
    SMB(CZP->irq_flags, 2);
    lda(&r, TIMER_RELOAD);
    WR8(CTIMER->counter, r.a);
    lda(&r, 0x01);
    WR8(CTIMER->control, r.a);
    WR8(CIRQP->disable, 0);
    jsr_push(0x545E);
    r = player_set_palette(r);
    jsr_pop();
    jsr_push(0x5461);
    ex_dspon();
    jsr_pop();
    lda(&r, (uint8_t)VSYNC_HANDLER);
    wr8(CardUserVsyncVector, r.a);
    lda(&r, (uint8_t)(VSYNC_HANDLER >> 8));
    wr8(CardUserVsyncVector + 1, r.a);
    SMB(CZP->irq_flags, 4);
    return r;
}

PLAYER_ABI(player_screen_init)

/*
 * @card 04:546E player_clear_state
 * WHAT IT DOES: Clears the player's zero page and work RAM.
 * HOW: Zeroes spread by block moves: zero page $00-$92, and $3DBC for $20B bytes; CardCdNotReady cleared and
 * the disc's tracks and length copied to CardPlayerDiscInfo.
 * WAITS: no.
 * Entry: A, X, Y (pushed by the block moves). Exit: all registers and flags kept.
 */
Regs player_clear_state(Regs r)
{
    WR8(CZP->command, 0);
    tii(&r, ADDR_OF(CZP->command), ADDR_OF(CZP->command_run), ZERO_PAGE_CLEARED);
    WR8(CPLAYER->program[0], 0);
    tii(&r, ADDR_OF(CPLAYER->program), ADDR_OF(CPLAYER->program[1]), PROGRAM_STATE_BYTES);
    WR8(CRAM->cd_not_ready, 0);
    tii(&r, ADDR_OF(CRAM->disc_first_track), ADDR_OF(CZP->disc_info), DISC_INFO_BYTES);
    return r;
}

PLAYER_ABI(player_clear_state)

/*
 * @card 04:548C player_panel_sprites
 * WHAT IT DOES: Puts a row of sprites across the screen from sprite $38.
 * HOW: CardPlayerPanelSprite copied to CardSprite and put, its x moved on 16 until it is $C0.
 * WAITS: no.
 * Entry: A, X, Y. Exit: A $C0, Z 1, N 0, C 1; X kept, Y as ex_sprput leaves it.
 */
Regs player_panel_sprites(Regs r)
{
    lda(&r, PANEL_PUT);
    WR8(CRAM->sat_flag, r.a);
    tii(&r, CardPlayerPanelSprite, CardSprite, SPRITE_BYTES);
    do {
        jsr_push(0x549B);
        take(&r, ex_sprput(r.y));
        jsr_pop();
        lda(&r, RD8(CRAM->sprite_x));
        r.c = false;
        adc(&r, PANEL_STEP);
        WR8(CRAM->sprite_x, r.a);
        compare(&r, r.a, PANEL_END);
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_panel_sprites)

/* From $54B8: CardSprite put as sprite 0. */
static Regs put_cursor(Regs r)
{
    WR8(CRAM->sat_flag, 0);
    jsr_push(0x54BE);
    take(&r, ex_sprput(r.y));
    jsr_pop();
    return r;
}

/*
 * @card 04:54B1 player_cursor_first
 * WHAT IT DOES: Puts the cursor's sprite where it starts.
 * HOW: CardPlayerCursorSpriteFirst copied to CardSprite and put as sprite 0.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Regs player_cursor_first(Regs r)
{
    tii(&r, CardPlayerCursorSpriteFirst, CardSprite, SPRITE_BYTES);
    return put_cursor(r);
}

PLAYER_ABI(player_cursor_first)

/*
 * @card 04:54BF player_cursor_put
 * WHAT IT DOES: Puts the cursor's sprite where it stands.
 * HOW: CardPlayerCursorSprite copied to CardSprite, then as player_cursor_first.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Regs player_cursor_put(Regs r)
{
    tii(&r, ADDR_OF(CZP->cursor_sprite), CardSprite, SPRITE_BYTES);
    return put_cursor(r);
}

PLAYER_ABI(player_cursor_put)

/*
 * @card 04:54D0 player_next_palette
 * WHAT IT DOES: Goes to the next of the seven colour sets.
 * HOW: CardPlayerPalette counted round 0 to 6, then player_set_palette.
 * WAITS: no.
 * Entry: nothing. Exit: as player_set_palette's.
 */
Regs player_next_palette(Regs r)
{
    lda(&r, RD8(CZP->palette));
    lda(&r, (uint8_t)(r.a + 1));
    compare(&r, r.a, PALETTES);
    if (r.z) {
        r.a = 0;
    }
    WR8(CZP->palette, r.a);
    jsr_push(0x54DC);
    r = player_set_palette(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_next_palette)

/*
 * @card 04:54DD player_set_palette
 * WHAT IT DOES: Asks for the colours of the set CardPlayerPalette numbers to be loaded.
 * HOW: The background colours' address $9C1B plus $120 a set, nine sets of sixteen; the sprites' $A3FB, two;
 * CardColorCommand 2 has the card's interrupt load them.
 * WAITS: no.
 * Entry: CardPlayerPalette. Exit: A 2, X 0 (the set counted down), N and Z from the last load; C, V from the
 * additions when the set is not 0.
 */
Regs player_set_palette(Regs r)
{
    lda(&r, BACKGROUND_LOW);
    WR8(CRAM->color_background, r.a);
    lda(&r, BACKGROUND_HIGH);
    WR8(CRAM->color_background_hi, r.a);
    lda(&r, SPRITES_LOW);
    WR8(CRAM->color_sprites, r.a);
    lda(&r, SPRITES_HIGH);
    WR8(CRAM->color_sprites_hi, r.a);
    ldx(&r, RD8(CZP->palette));
    while (!r.z) {
        r.c = false;
        lda(&r, RD8(CRAM->color_background));
        adc(&r, PALETTE_STEP_LOW);
        WR8(CRAM->color_background, r.a);
        lda(&r, RD8(CRAM->color_background_hi));
        adc(&r, 0x01);
        WR8(CRAM->color_background_hi, r.a);
        ldx(&r, (uint8_t)(r.x - 1));
    }
    lda(&r, BACKGROUND_SETS);
    WR8(CRAM->color_background_sets, r.a);
    lda(&r, SPRITES_SETS);
    WR8(CRAM->color_sprites_sets, r.a);
    WR8(CRAM->color_command, r.a);
    return r;
}

PLAYER_ABI(player_set_palette)

/*
 * @card 04:5517 player_fill_background
 * WHAT IT DOES: Fills the background's 4096 cells with the blank one.
 * HOW: MAWR 0, then the word $8234 written 64 times 64.
 * WAITS: no.
 * Entry: nothing. Exit: A $82, X 0, Y 0, N 0, Z 1.
 */
Regs player_fill_background(Regs r)
{
    select_vdc(&r, VDC_MAWR);
    st1(0x00);
    st2(0x00);
    select_vdc(&r, VDC_DATA);
    ldy(&r, SCREEN_CELLS);
    do {
        ldx(&r, SCREEN_CELLS);
        do {
            lda(&r, BLANK_LOW);
            WR8(CVDC->data_lo, r.a);
            lda(&r, BLANK_HIGH);
            WR8(CVDC->data_hi, r.a);
            ldx(&r, (uint8_t)(r.x - 1));
        } while (!r.z);
        ldy(&r, (uint8_t)(r.y - 1));
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_fill_background)

/*
 * @card 04:5554 player_copy_to_vram
 * WHAT IT DOES: Copies $80 bytes from the address at _AX to VRAM at the address in _BX.
 * HOW: A TIA to the VDC's data port and an RTS are built at CardPlayerCopyStub and called, with MAWR set and
 * interrupts off.
 * WAITS: no.
 * Entry: _AX, _BX, A, X, Y (pushed by the block move). Exit: A 2, N 0, Z 0; X, Y, C, V kept; interrupts on.
 */
Regs player_copy_to_vram(Regs r)
{
    uint8_t low;
    uint8_t high;

    lda(&r, STUB_TIA);
    WR8(CPLAYER->copy_stub[0], r.a);
    lda(&r, RD8(CZP->a.lo));
    low = r.a;
    WR8(CPLAYER->copy_stub[1], r.a);
    lda(&r, RD8(CZP->a.hi));
    high = r.a;
    WR8(CPLAYER->copy_stub[2], r.a);
    lda(&r, (uint8_t)ADDR_OF(CVDC->data_lo));
    WR8(CPLAYER->copy_stub[3], r.a);
    WR8(CPLAYER->copy_stub[4], 0);
    lda(&r, ROW_BYTES);
    WR8(CPLAYER->copy_stub[5], r.a);
    WR8(CPLAYER->copy_stub[6], 0);
    lda(&r, STUB_RTS);
    WR8(CPLAYER->copy_stub[7], r.a);
    sei();
    select_vdc(&r, VDC_MAWR);
    lda(&r, RD8(CZP->b.lo));
    WR8(CVDC->data_lo, r.a);
    lda(&r, RD8(CZP->b.hi));
    WR8(CVDC->data_hi, r.a);
    select_vdc(&r, VDC_DATA);
    jsr_push(0x5594);
    tia(&r, (uint16_t)(low | (high << 8)), ADDR_OF(CVDC->data_lo), ROW_BYTES);     /* the stub at STUB_AT */
    jsr_pop();
    cli();
    return r;
}

PLAYER_ABI(player_copy_to_vram)

/*
 * @card 04:4F24 player_clear_program_display
 * WHAT IT DOES: Paints every track's square plain and puts the track sprite away.
 * HOW: After a vertical sync, player_widget_plain for widgets $25 to $3D, then player_track_sprite_off.
 * WAITS: for the vertical sync.
 * Entry: X, Y. Exit: as player_track_sprite_off's.
 */
Regs player_clear_program_display(Regs r)
{
    jsr_push(0x4F27);
    take(&r, ex_vsync());
    jsr_pop();
    lda(&r, WIDGET_TRACK_FIRST);
    do {
        jsr_push(0x4F2C);
        r = player_widget_plain(r);
        jsr_pop();
        lda(&r, (uint8_t)(r.a + 1));
        compare(&r, r.a, WIDGET_TRACK_END);
    } while (!r.c);
    jsr_push(0x4F34);
    r = player_track_sprite_off(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_clear_program_display)

/*
 * @card 04:4F45 player_mark_program
 * WHAT IT DOES: Marks the squares of the tracks in the program from the place CardPlayerProgramAt to its last.
 * HOW: Each entry's number made binary: below $1A its widget ($24 plus the number) is marked, else
 * player_track_sprite shows it. The place goes up while it is not above CardPlayerProgramLast.
 * WAITS: no.
 * Entry: CardPlayerProgramAt. Exit: Y past the last place, N and Z and C from its compare with the last.
 */
Regs player_mark_program(Regs r)
{
    ldy(&r, RD8(CZP->program_at));
    do {
        phy(&r);
        lda(&r, RD8_IDX(COL(CPLAYER->program), r.y));
        jsr_push(0x4F4E);
        bcd_to_binary(&r);
        jsr_pop();
        compare(&r, r.a, TRACKS_SHOWN);
        if (r.c) {
            jsr_push(0x4F54);
            r = player_track_sprite(r);
            jsr_pop();
        } else {
            r.c = false;
            adc(&r, WIDGET_BEFORE_TRACKS);
            jsr_push(0x4F5C);
            r = player_widget_mark(r);
            jsr_pop();
        }
        ply(&r);
        ldy(&r, (uint8_t)(r.y + 1));
        compare(&r, r.y, RD8(CZP->program_last));
    } while (!r.c || r.z);
    return r;
}

PLAYER_ABI(player_mark_program)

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
Regs player_mark_disc_tracks(Regs r)
{
    lda(&r, rd8(CardDiscFirstTrack + 1));
    if ((RD8(CZP->span) & 0x02) != 0) {
        lda(&r, RD8(CZP->repeat_to));
    }
    jsr_push(0x4F70);
    bcd_to_binary(&r);
    jsr_pop();
    r.c = false;
    adc(&r, WIDGET_TRACK_FIRST);
    WR8(CZP->scratch, r.a);
    lda(&r, RD8(CZP->track));
    if ((RD8(CZP->span) & 0x02) != 0) {
        compare(&r, r.a, RD8(CZP->repeat_from));
        if (!r.c) {
            lda(&r, RD8(CZP->repeat_from));
        }
    }
    jsr_push(0x4F83);
    bcd_to_binary(&r);
    jsr_pop();
    r.c = false;
    adc(&r, WIDGET_BEFORE_TRACKS);
    do {
        compare(&r, r.a, WIDGET_TRACK_END);
        if (r.c) {
            return player_track_sprite(r);
        }
        jsr_push(0x4F8D);
        r = player_widget_mark(r);
        jsr_pop();
        lda(&r, (uint8_t)(r.a + 1));
        compare(&r, r.a, RD8(CZP->scratch));
    } while (!r.c);
    return r;
}

PLAYER_ABI(player_mark_disc_tracks)

/* From $4F9A: the sprite in CardSprite made the track's, and put as sprite $0A. */
static Regs put_track_sprite(Regs r)
{
    lda(&r, RD8(CZP->track));
    compare(&r, r.a, TRACK_SPRITE_SECOND);
    if (r.c) {
        lda(&r, TRACK_SPRITE_HIGH_ATTRIBUTE);
        WR8(CRAM->sprite_attribute, r.a);
    }
    lda(&r, TRACK_SPRITE_PUT);
    WR8(CRAM->sat_flag, r.a);
    jsr_push(0x4FAD);
    take(&r, ex_sprput(r.y));
    jsr_pop();
    return r;
}

/*
 * @card 04:4F93 player_track_sprite
 * WHAT IT DOES: Shows the sprite that marks a track past the squares.
 * HOW: CardPlayerMarkSprite copied to CardSprite; from track $26 its attribute is $81; put as sprite $0A.
 * WAITS: no.
 * Entry: A, X, Y. Exit: as ex_sprput's.
 */
Regs player_track_sprite(Regs r)
{
    tii(&r, CardPlayerMarkSprite, CardSprite, SPRITE_BYTES);
    return put_track_sprite(r);
}

PLAYER_ABI(player_track_sprite)

/*
 * @card 04:4FAE player_track_sprite_off
 * WHAT IT DOES: Puts the track sprite away.
 * HOW: Its y zeroed, then put as player_track_sprite puts it.
 * WAITS: no.
 * Entry: Y. Exit: as ex_sprput's.
 */
Regs player_track_sprite_off(Regs r)
{
    WR8(CRAM->sprite, 0);
    WR8(CRAM->sprite_y_hi, 0);
    return put_track_sprite(r);
}

PLAYER_ABI(player_track_sprite_off)

/*
 * @card 04:51CA player_draw_number
 * WHAT IT DOES: Draws a two-digit packed decimal number as two sprites.
 * HOW: The first sprite shows the high digit, the second the low one 8 pixels on, their patterns the digit times
 * two with CardPlayerDigitPattern; while bits 0-3 of CardPlayerBlinkThis are set and the blink is on, both
 * show the blank pattern.
 * WAITS: no.
 * Entry: A the number, X the x of the first digit, Y the sprite's number. Exit: as ex_sprput's after the second.
 */
Regs player_draw_number(Regs r)
{
    bool blank = false;

    pha(&r);
    bit_flags(&r, 0x0F, RD8(CZP->blink_this));
    if (!r.z) {
        blank = (RD8(CZP->blink) & 0x01) != 0;
    }
    if (blank) {
        lda(&r, DIGIT_BLANK);
    } else {
        lda(&r, (uint8_t)(r.a & 0xF0));
        lsr_a(&r);
        lsr_a(&r);
        lsr_a(&r);
        lda(&r, (uint8_t)(r.a | RD8(CZP->digit_pattern)));
    }
    WR8(CRAM->sprite_pattern, r.a);
    lda(&r, 0x02);
    WR8(CRAM->sprite_pattern_hi, r.a);
    lda(&r, DIGIT_Y);
    WR8(CRAM->sprite, r.a);
    WR8(CRAM->sprite_y_hi, 0);
    WR8(CRAM->sprite_x, r.x);
    WR8(CRAM->sprite_x_hi, 0);
    lda(&r, DIGIT_ATTRIBUTE);
    WR8(CRAM->sprite_attribute, r.a);
    WR8(CRAM->sprite_attribute_hi, 0);
    WR8(CRAM->sat_flag, r.y);
    jsr_push(0x5202);
    take(&r, ex_sprput(r.y));
    jsr_pop();
    pla(&r);
    blank = false;
    bit_flags(&r, 0x0F, RD8(CZP->blink_this));
    if (!r.z && (RD8(CZP->blink) & 0x01) != 0) {
        ldy(&r, RD8(CRAM->sprite_pattern));
        compare(&r, r.y, DIGIT_BLANK);
        blank = r.z;
    }
    if (!blank) {
        lda(&r, (uint8_t)(r.a & 0x0F));
        asl_a(&r);
        lda(&r, (uint8_t)(r.a | RD8(CZP->digit_pattern)));
        WR8(CRAM->sprite_pattern, r.a);
    }
    lda(&r, RD8(CRAM->sprite_x));
    r.c = false;
    adc(&r, DIGIT_STEP);
    WR8(CRAM->sprite_x, r.a);
    jsr_push(0x5226);
    take(&r, ex_sprput(r.y));
    jsr_pop();
    return r;
}

PLAYER_ABI(player_draw_number)

/*
 * @card 04:5151 player_draw_numbers
 * WHAT IT DOES: Draws the track, index, minutes and seconds, and the clock's colon.
 * HOW: Each two-digit field by player_draw_number, a number below $10 shown with a blank or small first
 * digit (the minutes not while CardPlayerBlinkWidget is $22), each blinking on its bit of
 * CardPlayerBlinkFields; the colon is sprite 9, its y zeroed while CardPlayerColonShown's bit 0 is clear.
 * WAITS: no.
 * Entry: the fields. Exit: as player_draw_number's after the seconds.
 */
Regs player_draw_numbers(Regs r)
{
    WR8(CZP->digit_pattern, 0);
    lda(&r, RD8(CZP->blink_fields));
    lda(&r, (uint8_t)(r.a & 0x01));
    WR8(CZP->blink_this, r.a);
    ldx(&r, 0x38);
    ldy(&r, 0x01);
    lda(&r, RD8(CZP->shown_track));
    compare(&r, r.a, 0x10);
    if (!r.c) {
        lda(&r, (uint8_t)(r.a | LEADING_B));
    }
    jsr_push(0x5167);
    r = player_draw_number(r);
    jsr_pop();
    lda(&r, INDEX_DIGITS);
    WR8(CZP->digit_pattern, r.a);
    lda(&r, RD8(CZP->blink_fields));
    lda(&r, (uint8_t)(r.a & 0x02));
    WR8(CZP->blink_this, r.a);
    ldx(&r, 0x4C);
    ldy(&r, 0x03);
    lda(&r, RD8(CZP->shown_index));
    compare(&r, r.a, 0x10);
    if (!r.c) {
        lda(&r, (uint8_t)(r.a | LEADING_A));
    }
    jsr_push(0x517F);
    r = player_draw_number(r);
    jsr_pop();
    lda(&r, COLON_PUT);
    WR8(CRAM->sat_flag, r.a);
    tii(&r, CardPlayerColonSprite, CardSprite, SPRITE_BYTES);
    if ((RD8(CZP->colon_shown) & 0x01) == 0) {
        WR8(CRAM->sprite, 0);
        WR8(CRAM->sprite_y_hi, 0);
    }
    jsr_push(0x5197);
    take(&r, ex_sprput(r.y));
    jsr_pop();
    WR8(CZP->digit_pattern, 0);
    lda(&r, RD8(CZP->blink_fields));
    lda(&r, (uint8_t)(r.a & 0x04));
    WR8(CZP->blink_this, r.a);
    lda(&r, RD8(CZP->shown_minutes));
    compare(&r, r.a, 0x10);
    if (!r.c) {
        ldx(&r, RD8(CZP->blink_widget));
        compare(&r, r.x, SECOND_FIELD_UNPADDED);
        if (!r.z) {
            lda(&r, (uint8_t)(r.a | LEADING_B));
        }
    }
    ldx(&r, 0x6C);
    ldy(&r, 0x05);
    jsr_push(0x51B3);
    r = player_draw_number(r);
    jsr_pop();
    lda(&r, RD8(CZP->blink_fields));
    lda(&r, (uint8_t)(r.a & 0x08));
    WR8(CZP->blink_this, r.a);
    ldx(&r, 0x80);
    ldy(&r, 0x07);
    lda(&r, RD8(CZP->shown_seconds));
    jsr_push(0x51C1);
    r = player_draw_number(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_draw_numbers)

/*
 * @card 04:5227 player_blink_stop
 * WHAT IT DOES: Stops the blinking widget, leaving it plain.
 * HOW: CardPlayerBlinkWidget taken and zeroed, then that widget painted plain.
 * WAITS: no.
 * Entry: CardPlayerBlinkWidget. Exit: as player_widget_plain's.
 */
Regs player_blink_stop(Regs r)
{
    lda(&r, RD8(CZP->blink_widget));
    WR8(CZP->blink_widget, 0);
    jsr_push(0x5237);
    r = player_widget_plain(r);
    jsr_pop();
    return r;
}

PLAYER_ABI(player_blink_stop)

/*
 * @card 04:522D player_blink_step
 * WHAT IT DOES: Paints the blinking widget lit or plain, by the blink's phase.
 * HOW: Nothing when there is none; bit 0 of CardPlayerBlink lights it.
 * WAITS: no.
 * Entry: nothing. Exit: A the widget (0 when none), N and Z from it; else as the paint leaves them.
 */
Regs player_blink_step(Regs r)
{
    lda(&r, RD8(CZP->blink_widget));
    if (!r.z) {
        if ((RD8(CZP->blink) & 0x01) != 0) {
            jsr_push(0x523B);
            r = player_widget_light(r);
            jsr_pop();
        } else {
            jsr_push(0x5237);
            r = player_widget_plain(r);
            jsr_pop();
        }
    }
    return r;
}

PLAYER_ABI(player_blink_step)

/* From $5257: widget A plain. */
static Regs flag_plain(Regs r)
{
    jsr_push(0x525A);
    r = player_widget_plain(r);
    jsr_pop();
    return r;
}

/* From $5253: widget A lit. */
static Regs flag_light(Regs r)
{
    jsr_push(0x5256);
    r = player_widget_light(r);
    jsr_pop();
    return r;
}

/*
 * @card 04:523C player_end_program_flag
 * WHAT IT DOES: Ends the blinking of widget 0 (the play button's), leaving it lit while playing.
 * HOW: Nothing unless CardPlayerProgramShown's bit 0 is set; it is cleared, and widget 0 lit if
 * CardPlayerPlaying's bit 0 is set, else plain.
 * WAITS: no.
 * Entry: nothing. Exit: kept when nothing is done; else A 0, and the paint's.
 */
Regs player_end_program_flag(Regs r)
{
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        return r;
    }
    WR8(CZP->program_shown, 0);
    lda(&r, 0x00);
    if ((RD8(CZP->playing) & 0x01) != 0) {
        return flag_light(r);
    }
    return flag_plain(r);
}

PLAYER_ABI(player_end_program_flag)

/*
 * @card 04:5248 player_blink_program_flag
 * WHAT IT DOES: While CardPlayerProgramShown's bit 0 is set, blinks widget 0, or widget 1 while paused.
 * HOW: Widget CardPlayerPaused (0 or 1) is lit or plain by bit 0 of CardPlayerBlink.
 * WAITS: no.
 * Entry: nothing. Exit: kept when nothing is done; else A the widget, and the paint's.
 */
Regs player_blink_program_flag(Regs r)
{
    if ((RD8(CZP->program_shown) & 0x01) == 0) {
        return r;
    }
    lda(&r, 0x00);
    r.c = false;
    adc(&r, RD8(CZP->paused));
    if ((RD8(CZP->blink) & 0x01) != 0) {
        return flag_plain(r);
    }
    return flag_light(r);
}

PLAYER_ABI(player_blink_program_flag)
