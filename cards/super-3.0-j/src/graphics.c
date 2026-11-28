/*
 * The card's graphics routines, in bank 3 at $C000: a bitmap drawn through the background's tiles in VRAM. The entry at
 * $FE57 (bank 0) runs the function _DH names through its table at $FE70.
 *
 * A dot is _AL its row and _AH its column, 0 to 255 each. The bitmap is tiles of 8 by 8 dots from CardGrpBase, 32 tiles a
 * row: a tile's first eight words hold planes 0 and 1 and its next eight planes 2 and 3, one word a row. _DL is the colour,
 * a bit a plane.
 *
 * The entry puts the caller's bank back with a PLA, so A, N and Z do not reach a caller; X, Y, C and V do, and the routines
 * give them back as CardExit.
 */
#include "card.h"
#include "card_access.h"
#include "card_exit.h"
#include "syscard.h"

enum {
    VDC_REG_MAWR = 0x00, VDC_REG_MARR = 0x01, VDC_REG_VWR = 0x02, NO_DOT = 0xFF, TILE_COLUMN_BITS = 0xF8, DOT_BITS = 0x07,
    PLANE_PAIR_BYTES = 8, ROWS_PER_TILE = 8, COLOR_BITS = 0x0F, SEED_FLAG = 0x80, EDGE = 0xFF, BASE_LOW_BITS = 0xE0,
    CLEAR_PAGES = 0x40, GLYPH_BYTES = 0x20, GLYPH_BYTES_12 = 0x18, BORDER_COLORS = 0x10, MODE_WIDTH_BITS = 0x03,
    MODE_OWN_GLYPH = 0x04, NO_FOREGROUND = 0x80, NO_BACKGROUND = 0x40, DOTS_16 = 16, DOTS_12 = 12,
    GLYPH_BUFFER_ADDRESS = 0x2619, FONT_12_DOT = 1, NEXT_TILE_ROW = 0x1F9, MAP_ROW_STEP = 0x20, MAP_WIDTH_BITS = 0x30,
    TEXT_BANK = 0x1F, MPR5_BIT = 0x20, TEXT_ADDRESS = 0xBAE1, TEXT_NEWLINE = 0x00, TEXT_END = 0xFF
};

static void select_register(uint8_t reg)
{
    WR8(CZP->vdc_reg, reg);
    st0(reg);
}

/* A 16-bit add to the VRAM address in CardFileLo: CLC, ADC the low byte, ADC the high. Gives the high byte's add. */
static Sum move_address(uint16_t amount)
{
    uint8_t value = RD8(CZP->file.lo);
    Sum low = add8((uint8_t)amount, value, false);
    Sum high;

    WR8(CZP->file.lo, low.value);
    value = RD8(CZP->file.hi);
    high = add8((uint8_t)(amount >> 8), value, low.carry);
    WR8(CZP->file.hi, high.value);
    return high;
}

/* Where a dot is: the code the card repeats wherever it needs a dot's word. */
typedef struct {
    uint8_t bit;    /* the column within its tile */
    uint8_t mask;   /* that column's bit */
    Sum high;       /* the last add, for C and V */
} Dot;

static Dot dot_address(void)
{
    Dot dot;
    uint8_t row = RD8(CZP->a.lo);
    uint8_t tile_row = (uint8_t)(row >> 3);
    uint8_t value;
    uint8_t other;
    uint8_t across;
    bool carry;
    Sum low;
    Sum high;

    row = RD8(CZP->a.lo);
    value = RD8(CGRP->base.lo);
    low = add8((uint8_t)(row & DOT_BITS), value, false);
    WR8(CZP->file.lo, low.value);
    value = RD8_IDX(COL(CGRPT->row_high), tile_row);
    other = RD8(CGRP->base.hi);
    high = add8(value, other, low.carry);
    WR8(CZP->file.hi, high.value);
    value = RD8(CZP->a.hi);
    across = (uint8_t)((value & TILE_COLUMN_BITS) << 1);
    carry = (value & 0x80) != 0;
    WR8(CZP->pointer.lo, 0);
    value = RD8(CZP->pointer.lo);
    WR8(CZP->pointer.lo, (uint8_t)((value << 1) | (carry ? 1 : 0)));
    value = RD8(CZP->file.lo);
    low = add8(across, value, false);
    WR8(CZP->file.lo, low.value);
    value = RD8(CZP->file.hi);
    other = RD8(CZP->pointer.lo);
    dot.high = add8(value, other, low.carry);
    WR8(CZP->file.hi, dot.high.value);
    value = RD8(CZP->a.hi);
    dot.bit = (uint8_t)(value & DOT_BITS);
    WR8(CGRP->bit, dot.bit);
    dot.mask = RD8_IDX(COL(CGRPT->bits), dot.bit);
    return dot;
}

/* One plane's byte with the dots of CardGrpMask given the colour's bit for the plane. */
static uint8_t paint_plane(uint8_t value, unsigned plane)
{
    uint8_t keep = RD8(CZP->grp_mask_inverse);

    value &= keep;
    if (RD8(CZP->d.lo) & (1u << plane)) {
        uint8_t mask = RD8(CZP->grp_mask);

        value |= mask;
    }
    return value;
}

/* The VRAM word at CardFileLo read, two planes painted, written back. Gives the two bytes written. */
typedef struct {
    uint8_t low;
    uint8_t high;
} Word;

static Word paint_word(unsigned plane)
{
    Word word;
    uint8_t at_low;
    uint8_t at_high;
    uint8_t value;

    select_register(VDC_REG_MAWR);
    at_low = RD8(CZP->file.lo);
    WR8(CVDC->data_lo, at_low);
    at_high = RD8(CZP->file.hi);
    WR8(CVDC->data_hi, at_high);
    select_register(VDC_REG_MARR);
    WR8(CVDC->data_lo, at_low);
    WR8(CVDC->data_hi, at_high);
    select_register(VDC_REG_VWR);
    value = RD8(CVDC->data_lo);
    word.low = paint_plane(value, plane);
    value = RD8(CVDC->data_hi);
    word.high = paint_plane(value, plane + 1);
    select_register(VDC_REG_VWR);
    return word;
}

static void set_mask(uint8_t mask)
{
    WR8(CZP->grp_mask, mask);
    WR8(CZP->grp_mask_inverse, (uint8_t)~mask);
}

/*
 * @card 03:C03C grp_box
 * WHAT IT DOES: Draws the outline of the box with corners _AX (row _AL, column _AH) and _BX in colour _DL.
 * HOW: The corners put in order, a horizontal line along each of the two rows, then a vertical line down each column.
 * WAITS: no.
 * Entry: _AX, _BX, _DL. Exit: X, Y, V as the last drawing leaves them; C 1 from the last line's end.
 */
CardExit grp_box(void)
{
    uint8_t row;
    uint8_t x0;
    uint8_t x1;
    uint8_t value;
    CardExit e;

    jsr_push(0xC03F);
    e = grp_order_columns();
    jsr_pop();
    jsr_push(0xC042);
    e = card_exit_over(e, grp_order_rows());
    jsr_pop();
    x0 = RD8(CZP->a.hi);
    x1 = RD8(CZP->b.hi);
    jsr_push(0xC049);
    e = card_exit_over(e, grp_hline(x0, x1));
    jsr_pop();
    row = RD8(CZP->a.lo);
    push8(row);
    value = RD8(CZP->b.lo);
    WR8(CZP->a.lo, value);
    x0 = RD8(CZP->a.hi);
    x1 = RD8(CZP->b.hi);
    jsr_push(0xC057);
    e = card_exit_over(e, grp_hline(x0, x1));
    jsr_pop();
    row = pull8();
    WR8(CZP->a.lo, row);
    push8(row);
    jsr_push(0xC05E);
    e = card_exit_over(e, grp_vline());
    jsr_pop();
    value = RD8(CZP->b.hi);
    WR8(CZP->a.hi, value);
    row = pull8();
    WR8(CZP->a.lo, row);
    return card_exit_over(e, grp_vline());
}

void abi_grp_box(void)
{
    card_exit_apply(grp_box());
}

/*
 * @card 03:C067 grp_fill_box
 * WHAT IT DOES: Fills the box with corners _AX and _BX in colour _DL.
 * HOW: The corners put in order, then falls into grp_fill_rows.
 * WAITS: no.
 * Entry: _AX, _BX, _DL. Exit: as grp_fill_rows.
 */
CardExit grp_fill_box(void)
{
    CardExit e;

    jsr_push(0xC06A);
    e = grp_order_columns();
    jsr_pop();
    jsr_push(0xC06D);
    e = card_exit_over(e, grp_order_rows());
    jsr_pop();
    return card_exit_over(e, grp_fill_rows());
}

void abi_grp_fill_box(void)
{
    card_exit_apply(grp_fill_box());
}

/*
 * @card 03:C06D grp_fill_rows
 * WHAT IT DOES: Draws a horizontal line from column _AH to _BH on every row from _AL to _BL.
 * HOW: grp_hline for each row, _AL counting up to _BL and then put back.
 * WAITS: no.
 * Entry: _AX, _BX, _DL. Exit: C 1; X, Y, V as the last line leaves them.
 */
CardExit grp_fill_rows(void)
{
    CardExit e = { 0 };
    uint8_t row = RD8(CZP->a.lo);

    push8(row);
    for (;;) {
        uint8_t x0 = RD8(CZP->a.hi);
        uint8_t x1 = RD8(CZP->b.hi);
        uint8_t last;

        jsr_push(0xC077);
        e = card_exit_over(e, grp_hline(x0, x1));
        jsr_pop();
        row = RD8(CZP->a.lo);
        last = RD8(CZP->b.lo);
        if (row == last) {
            break;
        }
        (void)INC8(CZP->a.lo);
    }
    row = pull8();
    WR8(CZP->a.lo, row);
    return with_c(e, true);
}

void abi_grp_fill_rows(void)
{
    card_exit_apply(grp_fill_rows());
}

/*
 * @card 03:C085 grp_line
 * WHAT IT DOES: Draws a line from _AX to _BX in colour _DL.
 * HOW: Equal rows: the columns put in order and grp_hline. Else unequal columns: grp_line_sloped. Else the rows put in order
 * and falls into grp_vline.
 * WAITS: no.
 * Entry: _AX, _BX, _DL. Exit: as the routine that draws leaves X, Y, C, V.
 */
CardExit grp_line(void)
{
    CardExit e;
    uint8_t value = RD8(CZP->a.lo);
    uint8_t other = RD8(CZP->b.lo);

    if (value == other) {
        uint8_t x0;
        uint8_t x1;

        jsr_push(0xC08E);
        e = grp_order_columns();
        jsr_pop();
        x0 = RD8(CZP->a.hi);
        x1 = RD8(CZP->b.hi);
        return card_exit_over(e, grp_hline(x0, x1));
    }
    value = RD8(CZP->a.hi);
    other = RD8(CZP->b.hi);
    if (value != other) {
        return grp_line_sloped();
    }
    jsr_push(0xC09E);
    e = grp_order_rows();
    jsr_pop();
    return card_exit_over(e, grp_vline());
}

void abi_grp_line(void)
{
    card_exit_apply(grp_line());
}

/*
 * @card 03:C09E grp_vline
 * WHAT IT DOES: Draws the dots of column _AH from row _AL up to the row before _BL.
 * HOW: grp_dot_read for each row, _AL counting up until it is _BL.
 * WAITS: no.
 * Entry: _AX, _BL, _DL. Exit: C 1; X, Y, V as the last dot leaves them, kept if there was none. _AL is _BL.
 */
CardExit grp_vline(void)
{
    CardExit e = { 0 };

    for (;;) {
        uint8_t last = RD8(CZP->b.lo);
        uint8_t row = RD8(CZP->a.lo);

        if (last == row) {
            break;
        }
        jsr_push(0xC0A8);
        e = card_exit_over(e, grp_dot_read());
        jsr_pop();
        (void)INC8(CZP->a.lo);
    }
    return with_c(e, true);
}

void abi_grp_vline(void)
{
    card_exit_apply(grp_vline());
}

/* The direction from one coordinate to another, as a step: 0, 1 or $FF. */
static void set_step(uint16_t step, uint16_t from, uint16_t to)
{
    uint8_t end;
    uint8_t start;

    wr8(step, 0);
    end = rd8(to);
    start = rd8(from);
    if (end == start) {
        return;
    }
    if (end < start) {
        uint8_t value = rd8(step);

        wr8(step, (uint8_t)(value - 1));
    } else {
        uint8_t value = rd8(step);

        wr8(step, (uint8_t)(value + 1));
    }
}

/* The distance between two coordinates. */
static uint8_t distance(uint16_t from, uint16_t to)
{
    uint8_t end = rd8(to);
    uint8_t start = rd8(from);

    if (end >= start) {
        return (uint8_t)(end - start);
    }
    end = rd8(from);
    start = rd8(to);
    return (uint8_t)(end - start);
}

/*
 * @card 03:C0AC grp_line_sloped
 * WHAT IT DOES: Draws a sloped line from _AX to _BX.
 * HOW: Bresenham: the longer distance and the shorter, a step each way, an error of twice the shorter less the longer. A dot,
 * then steps across while the error is above zero, then a step along; the last dot by a jump to grp_dot.
 * WAITS: no.
 * Entry: _AX, _BX, _DL. Exit: as grp_dot. _AX moves along the line.
 */
CardExit grp_line_sloped(void)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t other;
    uint8_t minor;
    uint8_t major;
    Sum low;
    Sum high;

    value = distance(ADDR_OF8(CZP->a.hi), ADDR_OF8(CZP->b.hi));
    WR8(CGRP->major, value);
    value = distance(ADDR_OF8(CZP->a.lo), ADDR_OF8(CZP->b.lo));
    WR8(CGRP->minor, value);
    set_step(ADDR_OF8(CGRP->across), ADDR_OF8(CZP->a.hi), ADDR_OF8(CZP->b.hi));
    set_step(ADDR_OF8(CGRP->down), ADDR_OF8(CZP->a.lo), ADDR_OF8(CZP->b.lo));
    WR8(CGRP->steep, 0);
    minor = RD8(CGRP->minor);
    major = RD8(CGRP->major);
    if (minor >= major) {
        value = RD8(CGRP->major);
        WR8(CGRP->minor, value);
        WR8(CGRP->major, minor);
        (void)INC8(CGRP->steep);
    }
    /* the error: twice the minor distance less the major */
    WR8(CGRP->error.lo, 0);
    WR8(CGRP->error.hi, 0);
    value = RD8(CGRP->minor);
    other = RD8(CGRP->error.hi);
    WR8(CGRP->error.hi, (uint8_t)((other << 1) | (value >> 7)));
    other = RD8(CGRP->major);
    low = sub8((uint8_t)(value << 1), other, true);
    WR8(CGRP->error.lo, low.value);
    value = RD8(CGRP->error.hi);
    high = sub8(value, 0, low.carry);
    WR8(CGRP->error.hi, high.value);
    WR8(CGRP->line_count, 0);
    for (;;) {
        value = RD8(CGRP->line_count);
        other = RD8(CGRP->major);
        if (value == other) {
            return grp_dot();
        }
        (void)INC8(CGRP->line_count);
        jsr_push(0xC139);
        e = card_exit_over(e, grp_dot());
        jsr_pop();
        /* while the error is above zero, a step across and twice the major distance off it */
        for (;;) {
            value = RD8(CGRP->error.hi);
            if (value & 0x80) {
                break;
            }
            other = RD8(CGRP->error.lo);
            if ((uint8_t)(value | other) == 0) {
                break;
            }
            if (RD8(CGRP->steep) != 0) {
                value = RD8(CGRP->across);
                other = RD8(CZP->a.hi);
                WR8(CZP->a.hi, (uint8_t)(value + other));
            } else {
                value = RD8(CGRP->down);
                other = RD8(CZP->a.lo);
                WR8(CZP->a.lo, (uint8_t)(value + other));
            }
            WR8(CZP->copy.hi, 0);
            value = RD8(CGRP->major);
            other = RD8(CZP->copy.hi);
            WR8(CZP->copy.hi, (uint8_t)((other << 1) | (value >> 7)));
            WR8(CZP->copy.lo, (uint8_t)(value << 1));
            value = RD8(CGRP->error.lo);
            other = RD8(CZP->copy.lo);
            low = sub8(value, other, true);
            WR8(CGRP->error.lo, low.value);
            value = RD8(CGRP->error.hi);
            other = RD8(CZP->copy.hi);
            high = sub8(value, other, low.carry);
            WR8(CGRP->error.hi, high.value);
        }
        /* a step along, and twice the minor distance back on the error */
        if (RD8(CGRP->steep) != 0) {
            value = RD8(CGRP->down);
            other = RD8(CZP->a.lo);
            WR8(CZP->a.lo, (uint8_t)(value + other));
        } else {
            value = RD8(CGRP->across);
            other = RD8(CZP->a.hi);
            WR8(CZP->a.hi, (uint8_t)(value + other));
        }
        value = RD8(CGRP->minor);
        WR8(CZP->copy.hi, 0);
        other = RD8(CZP->copy.hi);
        WR8(CZP->copy.hi, (uint8_t)((other << 1) | (value >> 7)));
        other = RD8(CGRP->error.lo);
        low = add8((uint8_t)(value << 1), other, false);
        WR8(CGRP->error.lo, low.value);
        value = RD8(CZP->copy.hi);
        other = RD8(CGRP->error.hi);
        high = add8(value, other, low.carry);
        WR8(CGRP->error.hi, high.value);
    }
}

void abi_grp_line_sloped(void)
{
    card_exit_apply(grp_line_sloped());
}

/*
 * @card 03:C1A8 grp_dot
 * WHAT IT DOES: Draws the dot at _AX in colour _DL.
 * HOW: When its word's planes are the ones held, grp_dot_cached; else grp_dot_read.
 * WAITS: no.
 * Entry: _AX, _DL. Exit: as the routine jumped to.
 */
CardExit grp_dot(void)
{
    uint8_t value = RD8(CZP->a.lo);
    uint8_t other = RD8(CZP->grp_dot_row);

    if (value != other) {
        return grp_dot_read();
    }
    value = (uint8_t)(RD8(CZP->a.hi) & TILE_COLUMN_BITS);
    other = RD8(CZP->grp_dot_column);
    if (value != other) {
        return grp_dot_read();
    }
    return grp_dot_cached();
}

void abi_grp_dot(void)
{
    card_exit_apply(grp_dot());
}

/* The tile column and the row of the dot whose planes CardGrpPlanes holds. */
static void remember_dot(void)
{
    uint8_t value = RD8(CZP->a.hi);

    WR8(CZP->grp_dot_column, (uint8_t)(value & TILE_COLUMN_BITS));
    value = RD8(CZP->a.lo);
    WR8(CZP->grp_dot_row, value);
}

/*
 * @card 03:C1B9 grp_dot_read
 * WHAT IT DOES: Draws the dot at _AX, reading its word from VRAM.
 * HOW: The word's place kept in CardGrpDotColumn and CardGrpDotRow, its address made, then a jump to grp_plot_mask.
 * WAITS: no.
 * Entry: _AX, _DL. Exit: as grp_plot_mask.
 */
CardExit grp_dot_read(void)
{
    Dot dot;

    remember_dot();
    dot = dot_address();
    return grp_plot_mask(dot.mask);
}

void abi_grp_dot_read(void)
{
    card_exit_apply(grp_dot_read());
}

/*
 * @card 03:C1FC grp_dot_cached
 * WHAT IT DOES: Draws the dot at _AX from the plane bytes held in CardGrpPlanes, without reading VRAM.
 * HOW: The address and the dot's mask; each plane byte given the colour's bit, kept and written, planes 0 and 1 and then,
 * eight words on, 2 and 3.
 * WAITS: no.
 * Entry: _AX, _DL, CardGrpPlanes. Exit: Y and X the low and high bytes of the second pair's address, C and V from its add.
 */
CardExit grp_dot_cached(void)
{
    Dot dot = dot_address();
    uint8_t value;
    uint8_t at_low;
    uint8_t at_high;
    Sum low;
    Sum high;
    CardExit e = { 0 };

    set_mask(dot.mask);
    select_register(VDC_REG_MAWR);
    at_low = RD8(CZP->file.lo);
    WR8(CVDC->data_lo, at_low);
    at_high = RD8(CZP->file.hi);
    WR8(CVDC->data_hi, at_high);
    select_register(VDC_REG_VWR);
    value = RD8(CZP->grp_planes[0]);
    value = paint_plane(value, 0);
    WR8(CZP->grp_planes[0], value);
    WR8(CVDC->data_lo, value);
    value = RD8(CZP->grp_planes[1]);
    value = paint_plane(value, 1);
    WR8(CZP->grp_planes[1], value);
    WR8(CVDC->data_hi, value);
    low = add8(at_low, PLANE_PAIR_BYTES, false);
    high = add8(at_high, 0, low.carry);
    select_register(VDC_REG_MAWR);
    WR8(CVDC->data_lo, low.value);
    WR8(CVDC->data_hi, high.value);
    select_register(VDC_REG_VWR);
    value = RD8(CZP->grp_planes[2]);
    value = paint_plane(value, 2);
    WR8(CZP->grp_planes[2], value);
    WR8(CVDC->data_lo, value);
    value = RD8(CZP->grp_planes[3]);
    value = paint_plane(value, 3);
    WR8(CZP->grp_planes[3], value);
    WR8(CVDC->data_hi, value);
    e = with_y(with_x(e, high.value), low.value);
    return with_v(with_c(e, high.carry), high.overflow);
}

void abi_grp_dot_cached(void)
{
    card_exit_apply(grp_dot_cached());
}

/* The colour of the dot CardGrpMask picks out of the two planes given, gathered in CardPointerHi's low four bits. */
static void gather_plane(uint8_t value, unsigned plane)
{
    uint8_t mask = RD8(CZP->grp_mask);

    if (value & mask) {
        uint8_t color = RD8(CZP->pointer.hi);

        WR8(CZP->pointer.hi, (uint8_t)(color | (1u << plane)));
    }
}

/*
 * @card 03:C2A2 grp_point
 * WHAT IT DOES: Gives the colour of the dot at _AX.
 * HOW: Gathered into CardPointerHi's low four bits, bit 7 kept, from CardGrpPlanes when they hold the dot's word, else from
 * the four planes read from VRAM into CardGrpPlanes.
 * WAITS: no.
 * Entry: _AX. Exit: A the colour, X the dot's column in its tile. Held: C 1, V kept. Read: C and V from the address's add.
 */
CardExit grp_point(void)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t other;
    Dot dot;
    Sum high;
    bool cached = false;

    value = RD8(CZP->pointer.hi);
    WR8(CZP->pointer.hi, (uint8_t)(value & SEED_FLAG));
    value = RD8(CZP->a.lo);
    other = RD8(CZP->grp_dot_row);
    if (value == other) {
        value = (uint8_t)(RD8(CZP->a.hi) & TILE_COLUMN_BITS);
        other = RD8(CZP->grp_dot_column);
        cached = value == other;
    }
    if (cached) {
        uint8_t bit = (uint8_t)(RD8(CZP->a.hi) & DOT_BITS);

        value = RD8_IDX(COL(CGRPT->bits), bit);
        WR8(CZP->grp_mask, value);
        for (unsigned plane = 0; plane < 4; plane++) {
            value = RD8(CZP->grp_planes[plane]);
            gather_plane(value, plane);
        }
        e = with_c(with_x(e, bit), true);
    } else {
        remember_dot();
        dot = dot_address();
        WR8(CZP->grp_mask, dot.mask);
        for (unsigned plane = 0; plane < 4; plane += 2) {
            if (plane != 0) {
                high = move_address(PLANE_PAIR_BYTES);
            }
            select_register(VDC_REG_MARR);
            value = RD8(CZP->file.lo);
            WR8(CVDC->data_lo, value);
            value = RD8(CZP->file.hi);
            WR8(CVDC->data_hi, value);
            select_register(VDC_REG_VWR);
            value = RD8(CVDC->data_lo);
            WR8(CZP->grp_planes[plane], value);
            gather_plane(value, plane);
            value = RD8(CVDC->data_hi);
            WR8(CZP->grp_planes[plane + 1], value);
            gather_plane(value, plane + 1);
        }
        e = with_v(with_c(with_x(e, dot.bit), high.carry), high.overflow);
    }
    e.a = (uint8_t)(RD8(CZP->pointer.hi) & COLOR_BITS);
    e.set_a = true;
    return e;
}

void abi_grp_point(void)
{
    card_exit_apply(grp_point());
}

/* The dot at _AH, _AL put on the fill's stack of seeds, through CardGrpStack. */
static uint8_t push_seed(void)
{
    uint8_t column = RD8(CZP->a.hi);
    uint8_t top = RD8(CGRP->stack_top);
    uint8_t row;

    WR8_PTR_Y(CZP->grp_stack.lo, top, column);
    top++;
    row = RD8(CZP->a.lo);
    WR8_PTR_Y(CZP->grp_stack.lo, top, row);
    top++;
    WR8(CGRP->stack_top, top);
    return top;
}

/* The last seed taken off: its row to _AL and CardGrpSeedRow, its column to _AH and onto the stack. */
static void pop_seed(void)
{
    uint8_t top = RD8(CGRP->stack_top);
    uint8_t value;

    top--;
    value = RD8_PTR_Y(CZP->grp_stack.lo, top);
    WR8(CGRP->seed_row, value);
    WR8(CZP->a.lo, value);
    top--;
    value = RD8_PTR_Y(CZP->grp_stack.lo, top);
    WR8(CZP->a.hi, value);
    push8(value);
    WR8(CGRP->stack_top, top);
}

/*
 * @card 03:C390 grp_paint
 * WHAT IT DOES: Flood fills from the dot at _AX with colour _DL, over the dots of that dot's colour.
 * HOW: Nothing if the dot has the colour already. Seeds on a stack at CardGrpStack: each is widened left and right with
 * grp_point, drawn with grp_hline, and the rows above and below scanned for new seeds with grp_paint_scan.
 * The card's bugs: a span on row 0 leaves its two ends on the stack, so the RTS returns through them; the scan of the
 * row below starts at the column that is that row's number.
 * WAITS: no.
 * Entry: _AX, _DL, CardGrpStack. Exit: X, Y, C, V as the last instructions leave them. _AX, CardPointerLo changed.
 */
CardExit grp_paint(void)
{
    CardExit e;
    CardExit step;
    uint8_t color;
    uint8_t value;
    unsigned left_behind = 0;

    jsr_push(0xC393);
    e = grp_point();
    jsr_pop();
    WR8(CGRP->seed_color, e.a);
    value = RD8(CZP->d.lo);
    if (e.a == value) {
        return with_c(e, true);
    }
    WR8(CGRP->stack_top, 0);
    e = with_y(e, push_seed());
    do {
        uint8_t left;
        uint8_t right;
        uint8_t from;

        pop_seed();
        /* left while the colour is the seed's */
        for (;;) {
            jsr_push(0xC3C5);
            step = grp_point();
            jsr_pop();
            e = card_exit_over(e, step);
            color = RD8(CGRP->seed_color);
            e = with_c(e, step.a >= color);
            if (step.a != color) {
                break;
            }
            (void)DEC8(CZP->a.hi);
            value = RD8(CZP->a.hi);
            e = with_c(e, value >= EDGE);
            if (value == EDGE) {
                break;
            }
        }
        left = (uint8_t)(RD8(CZP->a.hi) + 1);
        value = pull8();
        WR8(CZP->a.hi, value);
        push8(left);
        /* and right */
        for (;;) {
            (void)INC8(CZP->a.hi);
            jsr_push(0xC3DF);
            step = grp_point();
            jsr_pop();
            e = card_exit_over(e, step);
            color = RD8(CGRP->seed_color);
            e = with_c(e, step.a >= color);
            if (step.a != color) {
                break;
            }
            if (RD8(CZP->a.hi) == 0) {
                break;
            }
        }
        right = (uint8_t)(RD8(CZP->a.hi) - 1);
        left = pull8();
        WR8(CZP->pointer.lo, left);
        value = RD8(CZP->pointer.lo);
        e = with_c(with_y(e, right), right >= value);
        if (right >= value) {
            push8(right);
            push8(left);
            jsr_push(0xC3F8);
            e = card_exit_over(e, grp_hline(left, right));
            jsr_pop();
            value = RD8(CGRP->seed_row);
            if (value != 0) {
                WR8(CZP->a.lo, (uint8_t)(value - 1));
                from = pull8();
                right = pull8();
                jsr_push(0xC405);
                e = card_exit_over(e, grp_paint_scan(from, right));
                jsr_pop();
            } else {
                left_behind++;  /* the span's two ends stay on the stack */
            }
            value = RD8(CGRP->seed_row);
            e = with_c(e, value >= EDGE);
            if (value != EDGE) {
                from = (uint8_t)(value + 1);
                WR8(CZP->a.lo, from);
                jsr_push(0xC412);
                e = card_exit_over(e, grp_paint_scan(from, e.y));
                jsr_pop();
            }
        }
    } while (RD8(CGRP->stack_top) != 0);
    if (left_behind != 0) {
        /* the RTS takes the last span's ends for its return address */
        uint8_t low = pull8();
        uint8_t high = pull8();

        call_original_at(0xC417, (uint16_t)((low | (high << 8)) + 1));
    }
    return e;
}

void abi_grp_paint(void)
{
    card_exit_apply(grp_paint());
}

/*
 * @card 03:C418 grp_paint_scan
 * WHAT IT DOES: Scans row _AL from column A to column Y for seeds of a flood fill.
 * HOW: A dot of the seed's colour that follows one that was not (CardPointerHi bit 7) is pushed on the fill's stack.
 * WAITS: no.
 * Entry: A first column, Y last, _AL the row. Exit: C 1, Y the last column, X the column's bit or the stack's top.
 */
CardExit grp_paint_scan(uint8_t from, uint8_t last)
{
    CardExit e = { 0 };
    uint8_t value;

    WR8(CZP->a.hi, from);
    value = RD8(CZP->pointer.hi);
    WR8(CZP->pointer.hi, (uint8_t)(value | SEED_FLAG));
    for (;;) {
        CardExit step;
        uint8_t color;

        jsr_push(0xC41F);
        step = grp_point();
        jsr_pop();
        e = card_exit_over(e, step);
        color = RD8(CGRP->seed_color);
        if (step.a != color) {
            value = RD8(CZP->pointer.hi);
            WR8(CZP->pointer.hi, (uint8_t)(value | SEED_FLAG));
        } else if (RD8(CZP->pointer.hi) & SEED_FLAG) {
            e = with_x(e, push_seed());
            value = RD8(CZP->pointer.hi);
            WR8(CZP->pointer.hi, (uint8_t)(value & ~SEED_FLAG));
        }
        value = RD8(CZP->a.hi);
        if (last == value) {
            break;
        }
        (void)INC8(CZP->a.hi);
    }
    return with_c(with_y(e, last), true);
}

void abi_grp_paint_scan(void)
{
    card_exit_apply(grp_paint_scan(cpu.a, cpu.y));
}

/* A dot's colour and its place in the border table: whether the fill stops there. */
static uint8_t border_at(uint16_t ret, CardExit *e)
{
    CardExit step;
    uint8_t stop;

    jsr_push(ret);
    step = grp_point();
    jsr_pop();
    stop = RD8_IDX(COL(CGRP->glyph), step.a);
    *e = card_exit_over(*e, with_x(step, step.a));
    return stop;
}

/*
 * @card 03:C448 grp_paint_border
 * WHAT IT DOES: Flood fills from the dot at _AX with colour _DL, up to the colours of _BX's set bits and _DL.
 * HOW: Nothing if the dot has colour _DL. grp_border_colors marks the borders in CardGrpGlyph; then as grp_paint, with a
 * dot's mark deciding, and both neighbouring rows scanned over the whole span.
 * WAITS: no.
 * Entry: _AX, _BX, _DL, CardGrpStack. Exit: X, Y, C, V as the last instructions leave them. _AX, _BX changed.
 */
CardExit grp_paint_border(void)
{
    CardExit e;
    uint8_t value;

    jsr_push(0xC44B);
    e = grp_point();
    jsr_pop();
    value = RD8(CZP->d.lo);
    if (e.a == value) {
        return with_c(e, true);
    }
    e = with_c(e, e.a >= value);
    jsr_push(0xC453);
    e = card_exit_over(e, grp_border_colors());
    jsr_pop();
    WR8(CGRP->stack_top, 0);
    e = with_y(e, push_seed());
    do {
        uint8_t left;
        uint8_t right;
        uint8_t a;
        uint8_t y;

        pop_seed();
        for (;;) {
            if (border_at(0xC47D, &e) != 0) {
                break;
            }
            (void)DEC8(CZP->a.hi);
            value = RD8(CZP->a.hi);
            e = with_c(e, value >= EDGE);
            if (value == EDGE) {
                break;
            }
        }
        left = (uint8_t)(RD8(CZP->a.hi) + 1);
        value = pull8();
        WR8(CZP->a.hi, value);
        push8(left);
        for (;;) {
            (void)INC8(CZP->a.hi);
            if (border_at(0xC498, &e) != 0) {
                break;
            }
            if (RD8(CZP->a.hi) == 0) {
                break;
            }
        }
        right = (uint8_t)(RD8(CZP->a.hi) - 1);
        left = pull8();
        WR8(CZP->pointer.lo, left);
        push8(left);
        push8(right);
        value = RD8(CZP->pointer.lo);
        e = with_c(e, right >= value);
        if (right >= value) {
            jsr_push(0xC4B2);
            e = card_exit_over(e, grp_hline(left, right));
            jsr_pop();
            value = RD8(CGRP->seed_row);
            if (value != 0) {
                WR8(CZP->a.lo, (uint8_t)(value - 1));
                y = pull8();
                a = pull8();
                push8(a);
                push8(y);
                jsr_push(0xC4C1);
                e = card_exit_over(e, grp_paint_border_scan(a, y));
                jsr_pop();
            }
            value = RD8(CGRP->seed_row);
            e = with_c(e, value >= EDGE);
            if (value != EDGE) {
                CardExit scan;

                WR8(CZP->a.lo, (uint8_t)(value + 1));
                y = pull8();
                a = pull8();
                jsr_push(0xC4D0);
                scan = grp_paint_border_scan(a, y);
                jsr_pop();
                e = card_exit_over(e, scan);
                push8(scan.a);
                push8(scan.y);
            }
        }
        y = pull8();
        (void)pull8();
        e = with_y(e, y);
    } while (RD8(CGRP->stack_top) != 0);
    return e;
}

void abi_grp_paint_border(void)
{
    card_exit_apply(grp_paint_border());
}

/*
 * @card 03:C4DA grp_paint_border_scan
 * WHAT IT DOES: Scans row A from column A to column Y for seeds of a border fill.
 * HOW: As grp_paint_scan, a seed being a dot that is not a border after one that is.
 * WAITS: no.
 * Entry: A first column, Y last, _AL the row. Exit: A the last mark or the row of a seed pushed, C 1, Y kept.
 */
CardExit grp_paint_border_scan(uint8_t from, uint8_t last)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t a;

    WR8(CZP->a.hi, from);
    value = RD8(CZP->pointer.hi);
    WR8(CZP->pointer.hi, (uint8_t)(value | SEED_FLAG));
    for (;;) {
        a = border_at(0xC4E1, &e);
        if (a != 0) {
            value = RD8(CZP->pointer.hi);
            WR8(CZP->pointer.hi, (uint8_t)(value | SEED_FLAG));
        } else if (RD8(CZP->pointer.hi) & SEED_FLAG) {
            uint8_t top = RD8(CGRP->stack_top);

            a = RD8(CZP->a.hi);
            WR8_PTR_Y(CZP->grp_stack.lo, top, a);
            top++;
            a = RD8(CZP->a.lo);
            WR8_PTR_Y(CZP->grp_stack.lo, top, a);
            top++;
            WR8(CGRP->stack_top, top);
            e = with_x(e, top);
            value = RD8(CZP->pointer.hi);
            WR8(CZP->pointer.hi, (uint8_t)(value & ~SEED_FLAG));
        }
        value = RD8(CZP->a.hi);
        if (last == value) {
            break;
        }
        (void)INC8(CZP->a.hi);
    }
    e.a = a;
    e.set_a = true;
    return with_c(with_y(e, last), true);
}

void abi_grp_paint_border_scan(void)
{
    card_exit_apply(grp_paint_border_scan(cpu.a, cpu.y));
}

/*
 * @card 03:C50C grp_border_colors
 * WHAT IT DOES: Marks which colours stop a border fill: those of _BX's set bits, and _DL.
 * HOW: CardGrpGlyph's 32 bytes cleared; _BX shifted out a bit a colour; CardGrpGlyph at _DL counted up.
 * WAITS: no.
 * Entry: _BX, _DL. Exit: X _DL, C 1. _BX 0.
 */
CardExit grp_border_colors(void)
{
    CardExit e = { 0 };
    uint8_t x = GLYPH_BYTES - 1;
    uint8_t color;

    do {
        WR8_IDX(COL(CGRP->glyph), x, 0);
        x--;
    } while (!(x & 0x80));
    for (x = 0; x < BORDER_COLORS; x++) {
        uint8_t high = RD8(CZP->b.hi);
        uint8_t low;
        bool bit;

        WR8(CZP->b.hi, (uint8_t)(high >> 1));
        low = RD8(CZP->b.lo);
        WR8(CZP->b.lo, (uint8_t)((low >> 1) | (uint8_t)(high << 7)));
        bit = (low & 1) != 0;
        if (bit) {
            uint8_t entry = RD8_IDX(COL(CGRP->glyph), x);

            WR8_IDX(COL(CGRP->glyph), x, (uint8_t)(entry + 1));
        }
    }
    color = RD8(CZP->d.lo);
    {
        uint8_t entry = RD8_IDX(COL(CGRP->glyph), color);

        WR8_IDX(COL(CGRP->glyph), color, (uint8_t)(entry + 1));
    }
    return with_c(with_x(e, color), true);
}

void abi_grp_border_colors(void)
{
    card_exit_apply(grp_border_colors());
}

/*
 * @card 03:C529 grp_clear
 * WHAT IT DOES: Clears the bitmap: $4000 words of zero from CardGrpBase.
 * HOW: The write address, then 64 times 256 words.
 * WAITS: no.
 * Entry: CardGrpBase. Exit: X 0, Y 0; C, V kept.
 */
CardExit grp_clear(void)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t pages = CLEAR_PAGES;

    select_register(VDC_REG_MAWR);
    value = RD8(CGRP->base.lo);
    WR8(CVDC->data_lo, value);
    value = RD8(CGRP->base.hi);
    WR8(CVDC->data_hi, value);
    select_register(VDC_REG_VWR);
    do {
        for (unsigned i = 0; i < 256; i++) {
            WR8(CVDC->data_lo, 0);
            WR8(CVDC->data_hi, 0);
        }
        pages--;
    } while (pages != 0);
    return with_y(with_x(e, 0), 0);
}

void abi_grp_clear(void)
{
    card_exit_apply(grp_clear());
}

/*
 * @card 03:C551 grp_hline
 * WHAT IT DOES: Draws row _AL from column A to column Y.
 * HOW: Within one tile: the two edges' masks together, grp_plot_mask. Else the first tile from the column on, the whole
 * tiles between with grp_fill_tiles, and the last tile up to the column.
 * WAITS: no.
 * Entry: A first column (kept in _AH), Y last, _AL the row, _DL. Exit: as grp_plot_mask.
 */
CardExit grp_hline(uint8_t first, uint8_t last)
{
    uint8_t value;
    uint8_t other;
    uint8_t bit;
    uint8_t tiles;

    WR8(CZP->a.hi, first);
    WR8(CGRP->span, (uint8_t)(first & TILE_COLUMN_BITS));
    (void)dot_address();
    value = RD8(CGRP->span);
    tiles = (uint8_t)((uint8_t)((last & TILE_COLUMN_BITS) - value) >> 3);
    WR8(CGRP->span, tiles);
    if (tiles == 0) {
        bit = RD8(CGRP->bit);
        value = RD8_IDX(COL(CGRPT->from_masks), bit);
        WR8(CZP->grp_mask, value);
        bit = (uint8_t)(last & DOT_BITS);
        value = RD8_IDX(COL(CGRPT->to_masks), bit);
        other = RD8(CZP->grp_mask);
        return grp_plot_mask((uint8_t)(value & other));
    }
    bit = RD8(CGRP->bit);
    value = RD8_IDX(COL(CGRPT->from_masks), bit);
    push8(last);
    jsr_push(0xC5BB);
    (void)grp_plot_mask(value);
    jsr_pop();
    (void)move_address(PLANE_PAIR_BYTES);
    tiles = RD8(CGRP->span);
    jsr_push(0xC5CF);
    grp_fill_tiles(tiles);
    jsr_pop();
    bit = (uint8_t)(pull8() & DOT_BITS);
    value = RD8_IDX(COL(CGRPT->to_masks), bit);
    return grp_plot_mask(value);
}

void abi_grp_hline(void)
{
    card_exit_apply(grp_hline(cpu.a, cpu.y));
}

/*
 * @card 03:C5D9 grp_fill_tiles
 * WHAT IT DOES: Writes one row of X less one whole tiles in colour _DL, after the address in CardFileLo.
 * HOW: For each tile the two plane words, each byte $FF where the colour has the plane's bit.
 * WAITS: no.
 * Entry: X the count and one more, CardFileLo, _DL. Exit: nothing a caller reads.
 */
void grp_fill_tiles(uint8_t count)
{
    while (--count != 0) {
        for (unsigned plane = 0; plane < 4; plane += 2) {
            uint8_t value;

            select_register(VDC_REG_MAWR);
            value = RD8(CZP->file.lo);
            WR8(CVDC->data_lo, value);
            value = RD8(CZP->file.hi);
            WR8(CVDC->data_hi, value);
            (void)move_address(PLANE_PAIR_BYTES);
            select_register(VDC_REG_VWR);
            if (RD8(CZP->d.lo) & (1u << plane)) {
                WR8(CVDC->data_lo, 0xFF);
            } else {
                WR8(CVDC->data_lo, 0);
            }
            if (RD8(CZP->d.lo) & (2u << plane)) {
                WR8(CVDC->data_hi, 0xFF);
            } else {
                WR8(CVDC->data_hi, 0);
            }
        }
    }
}

void abi_grp_fill_tiles(void)
{
    grp_fill_tiles(cpu.x);
}

/*
 * @card 03:C64F grp_plot_mask
 * WHAT IT DOES: Gives the dots of mask A in the word at CardFileLo the colour _DL, all four planes.
 * HOW: Planes 0 and 1 read, changed and written, then those eight words on. The bytes written are kept in CardGrpPlanes.
 * WAITS: no.
 * Entry: A the mask, CardFileLo, _DL. Exit: X plane 2's byte, Y 2, C and V from the address's add. CardFileLo moved on 8.
 */
CardExit grp_plot_mask(uint8_t mask)
{
    CardExit e = { 0 };
    Word word;
    Sum high;

    set_mask(mask);
    word = paint_word(0);
    WR8(CVDC->data_lo, word.low);
    WR8(CZP->grp_planes[0], word.low);
    WR8(CVDC->data_hi, word.high);
    WR8(CZP->grp_planes[1], word.high);
    high = move_address(PLANE_PAIR_BYTES);
    word = paint_word(2);
    WR8(CVDC->data_lo, word.low);
    WR8(CZP->grp_planes[2], word.low);
    WR8(CVDC->data_hi, word.high);
    WR8(CZP->grp_planes[3], word.high);
    e = with_y(with_x(e, word.low), VDC_REG_VWR);
    return with_v(with_c(e, high.carry), high.overflow);
}

void abi_grp_plot_mask(void)
{
    card_exit_apply(grp_plot_mask(cpu.a));
}

/* The far corner of a box of a glyph's dot: the near one plus the size, held at 255. */
static void set_far(uint16_t far, uint16_t near, uint16_t size, CardExit *e)
{
    uint8_t value = rd8(near);
    uint8_t other = rd8(size);
    Sum sum = add8(value, other, false);

    wr8(far, sum.carry ? EDGE : sum.value);
    *e = with_v(*e, sum.overflow);
}

/*
 * @card 03:C6F0 grp_char_dots
 * WHAT IT DOES: Draws character _BX enlarged: each dot of its glyph a box of _CH's low nibble and one columns by its high
 * nibble and one rows, from _AX.
 * HOW: grp_load_glyph; set dots in colour _DL unless _CL bit 7, clear dots in _CL's low nibble unless bit 6, each with
 * grp_fill_rows, held within the bitmap. The 12 dot font runs a second copy of the loop.
 * WAITS: no.
 * Entry: _AX, _BX, _CX, _DL. Exit, glyph refused: as grp_load_glyph. Else C 1; X, Y, V as the loop leaves them. _DL changed.
 */
CardExit grp_char_dots(void)
{
    CardExit e;
    uint8_t value;
    uint8_t x = 0;
    uint8_t y;
    uint8_t dots;
    uint8_t bytes;

    jsr_push(0xC6F3);
    e = grp_load_glyph();
    jsr_pop();
    if (e.a != 0) {
        return e;
    }
    value = RD8(CZP->c.hi);
    WR8(CGRP->across, (uint8_t)(value & 0x0F));
    value = RD8(CZP->c.hi);
    WR8(CGRP->down, (uint8_t)(value >> 4));
    value = RD8(CZP->d.lo);
    WR8(CGRP->dot_color, value);
    value = RD8(CGRP->mode);
    if ((value & MODE_WIDTH_BITS) == 0) {
        dots = DOTS_16;
        bytes = GLYPH_BYTES;
    } else {
        dots = DOTS_12;
        bytes = GLYPH_BYTES_12;
    }
    for (;;) {
        uint8_t column = RD8(CZP->a.hi);
        uint8_t second = (uint8_t)(x + 1);

        push8(column);
        value = RD8_IDX(COL(CGRP->glyph), x);
        WR8(CGRP->row_bits_hi, value);
        value = RD8_IDX(COL(CGRP->glyph), second);
        WR8(CGRP->row_bits_lo, value);
        y = dots;
        set_far(ADDR_OF8(CZP->b.lo), ADDR_OF8(CZP->a.lo), ADDR_OF8(CGRP->down), &e);
        do {
            uint8_t low;
            uint8_t high;
            bool set;
            bool draw = false;

            set_far(ADDR_OF8(CZP->b.hi), ADDR_OF8(CZP->a.hi), ADDR_OF8(CGRP->across), &e);
            low = RD8(CGRP->row_bits_lo);
            WR8(CGRP->row_bits_lo, (uint8_t)(low << 1));
            high = RD8(CGRP->row_bits_hi);
            WR8(CGRP->row_bits_hi, (uint8_t)((high << 1) | (low >> 7)));
            set = (high & 0x80) != 0;
            if (set) {
                if (!(RD8(CZP->c.lo) & NO_FOREGROUND)) {
                    value = RD8(CGRP->dot_color);
                    WR8(CZP->d.lo, value);
                    draw = true;
                }
            } else if (!(RD8(CZP->c.lo) & NO_BACKGROUND)) {
                value = RD8(CZP->c.lo);
                WR8(CZP->d.lo, (uint8_t)(value & COLOR_BITS));
                draw = true;
            }
            if (draw) {
                push8(x);
                push8(y);
                jsr_push(dots == DOTS_16 ? 0xC763 : 0xC7D0);
                e = card_exit_over(e, grp_fill_rows());
                jsr_pop();
                y = pull8();
                x = pull8();
            }
            value = RD8(CZP->b.hi);
            if (value == EDGE) {
                break;
            }
            WR8(CZP->a.hi, (uint8_t)(value + 1));
            y--;
        } while (y != 0);
        column = pull8();
        WR8(CZP->a.hi, column);
        value = RD8(CZP->b.lo);
        if (value == EDGE) {
            break;
        }
        WR8(CZP->a.lo, (uint8_t)(value + 1));
        x = (uint8_t)(x + 2);
        if (x == bytes) {
            break;
        }
    }
    return with_c(with_y(with_x(e, x), y), true);
}

void abi_grp_char_dots(void)
{
    card_exit_apply(grp_char_dots());
}

/* A tile row's three bytes of a shifted glyph row written, a tile apart, while the columns stay on the bitmap. */
static void char_row(uint8_t first, uint16_t second, uint16_t third, const uint16_t ret[3], CardExit *e)
{
    CardExit step;
    Sum high;
    uint8_t value;

    jsr_push(ret[0]);
    step = grp_char_plane(first);
    jsr_pop();
    *e = card_exit_over(*e, step);
    if (step.a == 0) {
        return;
    }
    high = move_address(PLANE_PAIR_BYTES);
    *e = with_v(with_c(*e, high.carry), high.overflow);
    value = rd8(second);
    jsr_push(ret[1]);
    step = grp_char_plane(value);
    jsr_pop();
    *e = card_exit_over(*e, step);
    if (step.a == 0) {
        return;
    }
    high = move_address(PLANE_PAIR_BYTES);
    *e = with_v(with_c(*e, high.carry), high.overflow);
    value = rd8(third);
    jsr_push(ret[2]);
    step = grp_char_plane(value);
    jsr_pop();
    *e = card_exit_over(*e, step);
}

/*
 * @card 03:C7F4 grp_char
 * WHAT IT DOES: Draws character _BX with its top left dot at _AX: set dots in colour _DL unless _CL bit 7, the others in
 * _CL's low nibble unless bit 6.
 * HOW: grp_load_glyph; each row's bits and their inverse shifted to the column over three bytes, drawn a tile apart with
 * grp_char_plane, stopping at the bitmap's right and bottom. The 12 dot font runs a second copy of the loop.
 * WAITS: no.
 * Entry: _AX, _BX, _CL, _DL. Exit, glyph refused: as grp_load_glyph. Else C 1 after the last row, 0 at the bottom; X the
 * glyph's offset; Y, V as the loop leaves them.
 */
CardExit grp_char(void)
{
    static const uint16_t RET[2][2][3] = {
        { { 0xC880, 0xC893, 0xC8A6 }, { 0xC8C4, 0xC8D7, 0xC8EA } },
        { { 0xC968, 0xC97B, 0xC98E }, { 0xC9AC, 0xC9BF, 0xC9D2 } }
    };
    CardExit e;
    Dot dot;
    uint8_t value;
    uint8_t x = 0;
    uint8_t bytes;
    uint8_t second_mask;
    bool narrow;
    bool all_rows = false;

    jsr_push(0xC7F7);
    e = grp_load_glyph();
    jsr_pop();
    if (e.a != 0) {
        return e;
    }
    dot = dot_address();
    e = with_v(e, dot.high.overflow);
    value = RD8(CZP->a.lo);
    WR8(CGRP->down, value);
    value = RD8(CGRP->mode);
    narrow = (value & MODE_WIDTH_BITS) != 0;
    bytes = narrow ? GLYPH_BYTES_12 : GLYPH_BYTES;
    second_mask = narrow ? 0xF0 : 0xFF;
    for (;;) {
        uint8_t second = (uint8_t)(x + 1);
        uint8_t shift;
        uint8_t at_low;
        uint8_t at_high;

        /* the row's bits to CardGrpDotColumn on, their inverse to CardGrpPlanes+1 on, shifted to the dot's column */
        value = RD8_IDX(COL(CGRP->glyph), x);
        WR8(CZP->grp_dot_column, value);
        WR8(CZP->grp_planes[1], (uint8_t)~value);
        value = (uint8_t)(RD8_IDX(COL(CGRP->glyph), second) & second_mask);
        WR8(CZP->grp_dot_row, value);
        WR8(CZP->grp_planes[2], (uint8_t)(~value & second_mask));
        WR8(CZP->grp_planes[0], 0);
        WR8(CZP->grp_planes[3], 0);
        for (shift = RD8(CGRP->bit); shift != 0; shift--) {
            uint8_t a;
            uint8_t b;
            uint8_t c;

            a = RD8(CZP->grp_dot_column);
            WR8(CZP->grp_dot_column, (uint8_t)(a >> 1));
            b = RD8(CZP->grp_dot_row);
            WR8(CZP->grp_dot_row, (uint8_t)((b >> 1) | (uint8_t)(a << 7)));
            c = RD8(CZP->grp_planes[0]);
            WR8(CZP->grp_planes[0], (uint8_t)((c >> 1) | (uint8_t)(b << 7)));
            a = RD8(CZP->grp_planes[1]);
            WR8(CZP->grp_planes[1], (uint8_t)(a >> 1));
            b = RD8(CZP->grp_planes[2]);
            WR8(CZP->grp_planes[2], (uint8_t)((b >> 1) | (uint8_t)(a << 7)));
            c = RD8(CZP->grp_planes[3]);
            WR8(CZP->grp_planes[3], (uint8_t)((c >> 1) | (uint8_t)(b << 7)));
        }
        push8(x);
        at_low = RD8(CZP->file.lo);
        push8(at_low);
        at_high = RD8(CZP->file.hi);
        push8(at_high);
        if (!(RD8(CZP->c.lo) & NO_FOREGROUND)) {
            value = RD8(CZP->a.hi);
            WR8(CGRP->across, value);
            value = RD8(CZP->grp_dot_column);
            char_row(value, ADDR_OF8(CZP->grp_dot_row), ADDR_OF8(CZP->grp_planes[0]), RET[narrow][0], &e);
            /* the row's address back, and kept on the stack again */
            at_high = pull8();
            WR8(CZP->file.hi, at_high);
            at_low = pull8();
            WR8(CZP->file.lo, at_low);
            push8(at_low);
            push8(at_high);
        }
        if (!(RD8(CZP->c.lo) & NO_BACKGROUND)) {
            uint8_t color;

            value = RD8(CZP->a.hi);
            WR8(CGRP->across, value);
            color = RD8(CZP->d.lo);
            push8(color);
            value = RD8(CZP->c.lo);
            WR8(CZP->d.lo, (uint8_t)(value & COLOR_BITS));
            value = RD8(CZP->grp_planes[1]);
            char_row(value, ADDR_OF8(CZP->grp_planes[2]), ADDR_OF8(CZP->grp_planes[3]), RET[narrow][1], &e);
            color = pull8();
            WR8(CZP->d.lo, color);
        }
        value = pull8();
        WR8(CZP->file.hi, value);
        value = pull8();
        WR8(CZP->file.lo, value);
        x = pull8();
        x = (uint8_t)(x + 2);
        if (x == bytes) {
            all_rows = true;
            break;
        }
        if (INC8(CGRP->down) == 0) {
            break;
        }
        value = RD8(CGRP->down);
        if ((value & (ROWS_PER_TILE - 1)) == 0) {
            Sum high = move_address(NEXT_TILE_ROW);

            e = with_v(e, high.overflow);
        } else if (INC8(CZP->file.lo) == 0) {
            (void)INC8(CZP->file.hi);
        }
    }
    WR8(CZP->grp_dot_column, NO_DOT);
    WR8(CZP->grp_dot_row, NO_DOT);
    return with_c(with_x(e, x), all_rows);
}

void abi_grp_char(void)
{
    card_exit_apply(grp_char());
}

/*
 * @card 03:CA0E grp_char_plane
 * WHAT IT DOES: Gives the dots of mask A in the word at CardFileLo the colour _DL, for a character's row, and says whether
 * the next tile is still on the bitmap.
 * HOW: As grp_plot_mask without keeping the bytes; then CardGrpCharColumn is moved on 8.
 * WAITS: no.
 * Entry: A the mask, CardFileLo, _DL. Exit: A the column moved on, with its low bits clear: 0 past the right edge; Z from
 * it. X plane 2's byte, Y 2, C and V from the column's add.
 */
CardExit grp_char_plane(uint8_t mask)
{
    CardExit e = { 0 };
    Word word;
    uint8_t value;
    Sum column;

    set_mask(mask);
    word = paint_word(0);
    WR8(CVDC->data_lo, word.low);
    WR8(CVDC->data_hi, word.high);
    (void)move_address(PLANE_PAIR_BYTES);
    word = paint_word(2);
    WR8(CVDC->data_lo, word.low);
    WR8(CVDC->data_hi, word.high);
    value = RD8(CGRP->across);
    column = add8(value, PLANE_PAIR_BYTES, false);
    WR8(CGRP->across, column.value);
    e.a = (uint8_t)(column.value & TILE_COLUMN_BITS);
    e.set_a = true;
    e = with_y(with_x(e, word.low), VDC_REG_VWR);
    return with_v(with_c(e, column.carry), column.overflow);
}

void abi_grp_char_plane(void)
{
    card_exit_apply(grp_char_plane(cpu.a));
}

/*
 * @card 03:CAB2 grp_dot_address
 * WHAT IT DOES: Gives the VRAM address of the dot at _AX and its column in the tile.
 * HOW: The address made in CardFileLo, then moved to _AX; the column to _BH.
 * WAITS: no.
 * Entry: _AX. Exit: X the column, Y kept, C and V from the address's add.
 */
CardExit grp_dot_address(void)
{
    CardExit e = { 0 };
    Dot dot = dot_address();
    uint8_t value;

    WR8(CZP->b.hi, dot.bit);
    value = RD8(CZP->file.lo);
    WR8(CZP->a.lo, value);
    value = RD8(CZP->file.hi);
    WR8(CZP->a.hi, value);
    return with_v(with_c(with_x(e, dot.bit), dot.high.carry), dot.high.overflow);
}

void abi_grp_dot_address(void)
{
    card_exit_apply(grp_dot_address());
}

/*
 * @card 03:CAF3 grp_set_base
 * WHAT IT DOES: Sets where the bitmap is (_AX, its low five bits cleared) and where flood fills keep their stack (_BX).
 * HOW: Stores them, then falls into grp_forget_dot.
 * WAITS: no.
 * Entry: _AX, _BX. Exit: X, Y, C, V kept.
 */
void grp_set_base(void)
{
    uint8_t value = RD8(CZP->a.lo);

    WR8(CGRP->base.lo, (uint8_t)(value & BASE_LOW_BITS));
    value = RD8(CZP->a.hi);
    WR8(CGRP->base.hi, value);
    value = RD8(CZP->b.lo);
    WR8(CZP->grp_stack.lo, value);
    value = RD8(CZP->b.hi);
    WR8(CZP->grp_stack.hi, value);
    grp_forget_dot();
}

void abi_grp_set_base(void)
{
    grp_set_base();
}

/*
 * @card 03:CB07 grp_forget_dot
 * WHAT IT DOES: Forgets the word whose planes are held, so the next dot reads VRAM.
 * HOW: CardGrpDotColumn and CardGrpDotRow $FF.
 * WAITS: no.
 * Entry: nothing. Exit: X, Y, C, V kept.
 */
void grp_forget_dot(void)
{
    WR8(CZP->grp_dot_column, NO_DOT);
    WR8(CZP->grp_dot_row, NO_DOT);
}

void abi_grp_forget_dot(void)
{
    grp_forget_dot();
}

/*
 * @card 03:CB0E grp_set_mode
 * WHAT IT DOES: Sets the character mode: bits 0-1 a 12 dot font, bit 2 glyphs from the caller.
 * HOW: _AL to CardGrpMode.
 * WAITS: no.
 * Entry: _AL. Exit: X, Y, C, V kept.
 */
void grp_set_mode(void)
{
    uint8_t value = RD8(CZP->a.lo);

    WR8(CGRP->mode, value);
}

void abi_grp_set_mode(void)
{
    grp_set_mode();
}

/*
 * @card 03:CB14 grp_map_fill
 * WHAT IT DOES: Fills a rectangle of the background map, _CH wide and _CL high from _BL, _BH, with the tiles of the bitmap
 * from the dot _AX on, in palette _DL.
 * HOW: The dot's address over 16 is the first tile; the map address from _BL shifted by the map's width setting and _BH.
 * Each row counts the tile up and the next starts 32 tiles on.
 * WAITS: no.
 * Entry: _AX, _BX, _CX, _DL. Exit: X _CH, Y 0, C and V from the last map row's add. CardPointerLo, CardCopyLo changed.
 */
CardExit grp_map_fill(void)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t other;
    uint8_t width;
    uint8_t shifts;
    uint8_t high_byte;
    uint8_t x;
    uint8_t y;
    Sum sum;

    (void)dot_address();
    jsr_push(0xCB4E);
    (void)vec_ex_imode(0);
    jsr_pop();
    value = RD8(CRAM->vdc_mwr);
    width = (uint8_t)((value & MAP_WIDTH_BITS) >> 4);
    value = RD8_IDX(COL(CGRPT->map_steps), width);
    WR8(CGRP->across, value);
    WR8(CGRP->down, width);
    for (unsigned i = 0; i < 4; i++) {
        value = RD8(CZP->file.hi);
        WR8(CZP->file.hi, (uint8_t)(value >> 1));
        other = RD8(CZP->file.lo);
        WR8(CZP->file.lo, (uint8_t)((other >> 1) | (uint8_t)(value << 7)));
    }
    value = RD8(CZP->d.lo);
    other = RD8(CZP->file.hi);
    WR8(CZP->file.hi, (uint8_t)((uint8_t)(value << 4) | other));
    high_byte = (uint8_t)(RD8(CZP->b.lo) & 0x7F);
    WR8(CZP->pointer.lo, 0);
    shifts = RD8(CGRP->down);
    if (shifts != 3) {
        shifts++;
    }
    do {
        bool bit = (high_byte & 1) != 0;

        high_byte >>= 1;
        value = RD8(CZP->pointer.lo);
        WR8(CZP->pointer.lo, (uint8_t)((value >> 1) | (bit ? 0x80 : 0)));
        shifts--;
    } while (shifts != 0);
    WR8(CZP->pointer.hi, high_byte);
    value = (uint8_t)(RD8(CZP->b.hi) & 0x3F);
    other = RD8(CZP->pointer.lo);
    WR8(CZP->pointer.lo, (uint8_t)(value | other));
    x = RD8(CZP->c.hi);
    y = RD8(CZP->c.lo);
    do {
        value = RD8(CZP->file.lo);
        WR8(CZP->copy.lo, value);
        value = RD8(CZP->file.hi);
        WR8(CZP->copy.hi, value);
        select_register(VDC_REG_MAWR);
        value = RD8(CZP->pointer.lo);
        WR8(CVDC->data_lo, value);
        value = RD8(CZP->pointer.hi);
        WR8(CVDC->data_hi, value);
        select_register(VDC_REG_VWR);
        push8(x);
        do {
            value = RD8(CZP->copy.lo);
            WR8(CVDC->data_lo, value);
            value = RD8(CZP->copy.hi);
            WR8(CVDC->data_hi, value);
            if (INC8(CZP->copy.lo) == 0) {
                (void)INC8(CZP->copy.hi);
            }
            x--;
        } while (x != 0);
        x = pull8();
        (void)move_address(MAP_ROW_STEP);
        value = RD8(CGRP->across);
        other = RD8(CZP->pointer.lo);
        sum = add8(value, other, false);
        WR8(CZP->pointer.lo, sum.value);
        value = RD8(CZP->pointer.hi);
        sum = add8(0, value, sum.carry);
        WR8(CZP->pointer.hi, sum.value);
        y--;
    } while (y != 0);
    return with_v(with_c(with_y(with_x(e, x), y), sum.carry), sum.overflow);
}

void abi_grp_map_fill(void)
{
    card_exit_apply(grp_map_fill());
}

/*
 * @card 03:CBED grp_get_base
 * WHAT IT DOES: Gives back the bitmap's address in _AX and the fill stack's in _BX.
 * HOW: Four bytes moved.
 * WAITS: no.
 * Entry: nothing. Exit: X, Y, C, V kept.
 */
void grp_get_base(void)
{
    uint8_t value = RD8(CGRP->base.lo);

    WR8(CZP->a.lo, value);
    value = RD8(CGRP->base.hi);
    WR8(CZP->a.hi, value);
    value = RD8(CZP->grp_stack.lo);
    WR8(CZP->b.lo, value);
    value = RD8(CZP->grp_stack.hi);
    WR8(CZP->b.hi, value);
}

void abi_grp_get_base(void)
{
    grp_get_base();
}

/* Two coordinates put in order: LDA, CMP, and the swap through X when the first is not below. */
static CardExit order(uint16_t first, uint16_t second)
{
    CardExit e = { 0 };
    uint8_t value = rd8(first);
    uint8_t other = rd8(second);

    if (value >= other) {
        e = with_x(e, value);
        other = rd8(second);
        wr8(first, other);
        wr8(second, value);
    }
    return with_c(e, e.set_x);
}

/*
 * @card 03:CC00 grp_order_columns
 * WHAT IT DOES: Puts _AH and _BH in order, the lower in _AH.
 * HOW: Swaps them through X when _AH is not below.
 * WAITS: no.
 * Entry: _AH, _BH. Exit: swapped: X the old _AH, C 1. Else C 0, X kept.
 */
CardExit grp_order_columns(void)
{
    return order(ADDR_OF8(CZP->a.hi), ADDR_OF8(CZP->b.hi));
}

void abi_grp_order_columns(void)
{
    card_exit_apply(grp_order_columns());
}

/*
 * @card 03:CC0E grp_order_rows
 * WHAT IT DOES: Puts _AL and _BL in order, the lower in _AL.
 * HOW: Swaps them through X when _AL is not below.
 * WAITS: no.
 * Entry: _AL, _BL. Exit: swapped: X the old _AL, C 1. Else C 0, X kept.
 */
CardExit grp_order_rows(void)
{
    return order(ADDR_OF8(CZP->a.lo), ADDR_OF8(CZP->b.lo));
}

void abi_grp_order_rows(void)
{
    card_exit_apply(grp_order_rows());
}

/*
 * @card 03:CC1C grp_load_glyph
 * WHAT IT DOES: Puts character _BX's glyph in CardGrpGlyph.
 * HOW: _AX, _CX and _DL kept on the stack. Mode bit 2: 32 bytes from the address _BX. Else ex_getfnt of the code _BX, 12 dots
 * when the mode says so, into CardGrpGlyph, with _BX left pointing there.
 * WAITS: no.
 * Entry: _BX, CardGrpMode. Exit: A and X 0 or ex_getfnt's refusal; Y, C, V as ex_getfnt or the copy leaves them.
 */
CardExit grp_load_glyph(void)
{
    CardExit e = { 0 };
    uint8_t value;
    uint8_t status;

    value = RD8(CZP->a.hi);
    push8(value);
    value = RD8(CZP->a.lo);
    push8(value);
    value = RD8(CZP->d.lo);
    push8(value);
    value = RD8(CZP->c.hi);
    push8(value);
    value = RD8(CZP->c.lo);
    push8(value);
    WR8(CZP->d.hi, 0);
    value = RD8(CGRP->mode);
    if (!(value & MODE_OWN_GLYPH)) {
        value = RD8(CGRP->mode);
        if (value & MODE_WIDTH_BITS) {
            (void)INC8(CZP->d.hi);
        }
        value = RD8(CZP->b.hi);
        WR8(CZP->a.hi, value);
        value = RD8(CZP->b.lo);
        WR8(CZP->a.lo, value);
        WR8(CZP->b.lo, (uint8_t)GLYPH_BUFFER_ADDRESS);
        WR8(CZP->b.hi, (uint8_t)(GLYPH_BUFFER_ADDRESS >> 8));
        jsr_push(0xCC50);
        e = vec_ex_getfnt();
        jsr_pop();
        status = e.a;
    } else {
        uint8_t y;

        for (y = 0; y < GLYPH_BYTES; y++) {
            value = RD8_PTR_Y(CZP->b.lo, y);
            WR8_IDX(COL(CGRP->glyph), y, value);
        }
        e = with_y(e, y);
        status = 0;
    }
    value = pull8();
    WR8(CZP->c.lo, value);
    value = pull8();
    WR8(CZP->c.hi, value);
    value = pull8();
    WR8(CZP->d.lo, value);
    value = pull8();
    WR8(CZP->a.lo, value);
    value = pull8();
    WR8(CZP->a.hi, value);
    e.a = status;
    e.set_a = true;
    return with_x(e, status);
}

void abi_grp_load_glyph(void)
{
    card_exit_apply(grp_load_glyph());
}

/*
 * @card 03:CC71 grp_show_text
 * WHAT IT DOES: Sets a bitmap up at VRAM $1000 and draws on it the text in bank $1F at $BAE1: the card's own function 16.
 * HOW: grp_set_base, ex_imode 0, grp_map_fill of 32 by 32, grp_clear, mode 0; then characters 16 columns apart and lines 32
 * rows apart from row 32, colour 15. A zero ends a line, $FF the text. MPR5 is put back.
 * WAITS: no.
 * Entry: nothing. Exit: C 1, V 0, Y the text's end; X as the calls left it.
 */
CardExit grp_show_text(void)
{
    CardExit e = { 0 };
    uint8_t saved;
    uint8_t y = 0;

    WR8(CZP->a.lo, 0x00);
    WR8(CZP->a.hi, 0x10);
    WR8(CZP->b.lo, 0x00);
    WR8(CZP->b.hi, 0x3F);
    jsr_push(0xCC84);
    grp_set_base();
    jsr_pop();
    jsr_push(0xCC88);
    (void)vec_ex_imode(0);
    jsr_pop();
    WR8(CZP->a.hi, 0);
    WR8(CZP->a.lo, 0);
    WR8(CZP->b.hi, 0);
    WR8(CZP->b.lo, 0);
    WR8(CZP->d.lo, 0);
    WR8(CZP->c.hi, 0x20);
    WR8(CZP->c.lo, 0x20);
    jsr_push(0xCCA9);
    e = card_exit_over(e, grp_map_fill());
    jsr_pop();
    jsr_push(0xCCAC);
    e = card_exit_over(e, grp_clear());
    jsr_pop();
    saved = tma(MPR5_BIT);
    push8(saved);
    tam(MPR5_BIT, TEXT_BANK);
    WR8(CZP->a.lo, 0);
    jsr_push(0xCCBA);
    grp_set_mode();
    jsr_pop();
    WR8(CRAM->text_row, 0x20);
    for (;;) {
        uint8_t value;

        WR8(CRAM->text_column, 0);
        for (;;) {
            Sum sum;

            WR8(CZP->pointer.lo, (uint8_t)TEXT_ADDRESS);
            WR8(CZP->pointer.hi, (uint8_t)(TEXT_ADDRESS >> 8));
            value = RD8(CRAM->text_column);
            WR8(CZP->a.hi, value);
            value = RD8(CRAM->text_row);
            WR8(CZP->a.lo, value);
            WR8(CZP->d.lo, 0x0F);
            WR8(CZP->c.lo, 0x00);
            value = RD8_PTR_Y(CZP->pointer.lo, y);
            if (value == TEXT_NEWLINE || value == TEXT_END) {
                break;
            }
            y++;
            WR8(CZP->b.hi, value);
            value = RD8_PTR_Y(CZP->pointer.lo, y);
            WR8(CZP->b.lo, value);
            y++;
            push8(y);
            jsr_push(0xCCF4);
            e = card_exit_over(e, grp_char());
            jsr_pop();
            y = pull8();
            value = RD8(CRAM->text_column);
            sum = add8(value, 0x10, false);
            WR8(CRAM->text_column, sum.value);
            e = with_v(e, sum.overflow);
        }
        if (value == TEXT_END) {
            break;
        }
        y++;
        {
            Sum sum;

            value = RD8(CRAM->text_row);
            sum = add8(value, 0x20, false);
            WR8(CRAM->text_row, sum.value);
            e = with_v(e, sum.overflow);
        }
    }
    saved = pull8();
    tam(MPR5_BIT, saved);
    /* V is 0 from the SBC that makes the text's address, the last before the end is found */
    return with_v(with_c(with_y(e, y), true), false);
}

void abi_grp_show_text(void)
{
    card_exit_apply(grp_show_text());
}

/* The function at an address of the entry's table. */
static CardExit grp_function(uint16_t target)
{
    CardExit none = { 0 };

    switch (target) {
    case 0xCAF3:
        grp_set_base();
        return none;
    case 0xCB07:
        grp_forget_dot();
        return none;
    case 0xCBED:
        grp_get_base();
        return none;
    case 0xCAB2:
        return grp_dot_address();
    case 0xC529:
        return grp_clear();
    case 0xC1A8:
        return grp_dot();
    case 0xC2A2:
        return grp_point();
    case 0xC085:
        return grp_line();
    case 0xC03C:
        return grp_box();
    case 0xC067:
        return grp_fill_box();
    case 0xC390:
        return grp_paint();
    case 0xC448:
        return grp_paint_border();
    case 0xCB14:
        return grp_map_fill();
    case 0xCB0E:
        grp_set_mode();
        return none;
    case 0xC7F4:
        return grp_char();
    case 0xC6F0:
        return grp_char_dots();
    default: /* $CC71, the table's last: the entry runs nothing past it */
        return grp_show_text();
    }
}

/*
 * @card 00:FE57 grp_bios
 * WHAT IT DOES: The graphics entry: runs the function _DH names, 0 to 16; a number of 17 or more runs nothing.
 * HOW: MPR6 kept on the stack and set to bank 3; below 17 the number doubled indexes CardGrpEntries, through a JMP (table,X)
 * that is called with a JSR; MPR6 pulled back.
 * WAITS: as the function.
 * Entry: _DH the function, and its arguments. Exit: A the bank pulled, N and Z from it; X, Y, V as the function left them,
 * C too; a function that leaves them: X the number doubled, C 0, Y and V kept. 17 or more: C 1, X, Y, V kept.
 */
CardExit grp_bios(void)
{
    CardExit e = { 0 };
    uint8_t value = tma(MPR6);
    uint8_t function;
    bool carry = true;

    push8(value);
    tam(MPR6, 3);
    function = RD8(CZP->d.hi);
    if (function < GRP_FUNCTIONS) {
        uint8_t index = (uint8_t)(function << 1);
        uint8_t low;
        uint8_t high;

        jsr_push(0xFE69);
        low = RD8_IDX(COL(CGRPE->list), index);
        high = RD8_IDX((uint16_t)(COL(CGRPE->list) + 1), index);
        e = card_exit_over(with_c(with_x(e, index), false), grp_function((uint16_t)(low | (high << 8))));
        jsr_pop();
        carry = false;
    } else {
        e = with_c(e, carry);
    }
    value = pull8();
    tam(MPR6, value);
    return card_exit_over(e, exit_a(value));
}

void abi_grp_bios(void)
{
    card_exit_apply(grp_bios());
}
