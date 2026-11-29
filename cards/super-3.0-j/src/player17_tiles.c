/*
 * The card's CD+G player: the instructions that colour and draw, the border preset, the two colour loads and the
 * tile blocks.
 *
 * The CD+G screen is 50 columns of 6 dots by 18 rows of 12. In VRAM it is 8-dot tiles from $3E00 (cdg_make_map), so
 * a column's six dots lie in one tile or across two (CardCdgShiftKind, CardCdgMasks), and a row's twelve lines in one
 * and a half tile rows (an odd row starts four lines down a tile). A tile block reads the one or two tiles across and
 * the tiles below into CardCdgTileBuffer, puts its twelve rows of dots in, and writes them back.
 */
#include "player17.h"

enum {
    COLORS_OWED = 1, COLOR_BYTES = 0x10, HIGH_RED = 0x38, GREEN_BLUE = 0x07, LOW_BITS = 0xC0, SET_HIGH = 0x10,
    CHANNEL_BITS = 0x30, LAST_ROW_AND_ONE = 0x12, LAST_COLUMN_AND_ONE = 0x32, COLUMNS = 0x34, ROWS = 0x12,
    VDC_MAWR_REG = 0, VDC_MARR_REG = 1, VDC_DATA_REG = 2, TWO_TILES_WORDS = 0x20, ONE_TILE_WORDS = 0x10,
    TILE_ROW_LOW = 0x70, TILE_ROW_HIGH = 0x02, LOWER_HALF = 0x40, BLOCK_ROWS = 0x0C,
    PLANE_23 = 0x10, RIGHT_TILE = 0x20, RIGHT_PLANE_23 = 0x30
};

/* A byte of CardCdgPalette by its offset, as zp,X reaches it: the offset wraps in the page. */
static uint16_t palette_at(uint8_t offset)
{
    return zp_at((uint8_t)(COL(CGZP->palette) + offset));
}

/*
 * @card 17:4402 cdg_border_preset
 * WHAT IT DOES: The CD+G instruction 2, border preset: the border takes a colour.
 * HOW: The pack's symbol 4 to CardCdgBorderColor, and the colours owed.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: A 1.
 */
void cdg_border_preset(void)
{
    uint8_t color = RD8(CGZP->pack[4]);

    WR8(CGZP->border_color, color);
    WR8(CGZP->colors_owed, COLORS_OWED);
}

void abi_cdg_border_preset(void)
{
    cdg_border_preset();
}

/*
 * @card 17:440B cdg_load_colors_low
 * WHAT IT DOES: The CD+G instruction $1E: loads colours 0 to 7.
 * HOW: X 0, and cdg_load_colors, which it runs into.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_load_colors.
 */
void cdg_load_colors_low(void)
{
    cdg_load_colors(0);
}

void abi_cdg_load_colors_low(void)
{
    cdg_load_colors_low();
}

/*
 * @card 17:440C cdg_load_colors
 * WHAT IT DOES: Loads eight colours from the pack into CardCdgPalette, from the offset in X.
 * HOW: For each two symbols (the first RRRRGG, the second GGBBBB): the VCE's low byte of the high three bits of red,
 * of the green's top bit and of the blue's high three (through CardCdgColorFirst, CardCdgColorLow and
 * CardCdgColorSecond), and its high byte the red's bottom bit shifted out of CardCdgColorFirst. Then the colours
 * owed. The palette's offset is as zp,X reaches it.
 * WAITS: no.
 * Entry: X 0 or 16, the pack in CardCdgPack. Exit: A 1, Y 16, X 16 on.
 */
void cdg_load_colors(uint8_t x)
{
    uint8_t y = 0;

    do {
        uint8_t value = RD8_IDX(COL(CGZP->pack) + 4, y);
        uint8_t first;

        y++;
        WR8(CGZP->color_first, value);
        WR8(CGZP->color_low, (uint8_t)(value & HIGH_RED));
        value = RD8_IDX(COL(CGZP->pack) + 4, y);
        y++;
        WR8(CGZP->color_second, value);
        value = (uint8_t)((value >> 1) & GREEN_BLUE);
        value = (uint8_t)(value | RD8(CGZP->color_low));
        WR8(CGZP->color_low, value);
        value = (uint8_t)(RD8(CGZP->color_second) << 2);
        first = RD8(CGZP->color_first);
        WR8(CGZP->color_first, (uint8_t)(first >> 1));
        value = (uint8_t)((value >> 1) | ((first & 1) << 7));
        value = (uint8_t)((value & LOW_BITS) | RD8(CGZP->color_low));
        wr8(palette_at(x), value);
        x++;
        value = (uint8_t)(RD8(CGZP->color_first) & 1);
        wr8(palette_at(x), value);
        x++;
    } while (y < COLOR_BYTES);
    WR8(CGZP->colors_owed, COLORS_OWED);
}

void abi_cdg_load_colors(void)
{
    cdg_load_colors(cpu.x);
}

/*
 * @card 17:4442 cdg_load_colors_high
 * WHAT IT DOES: The CD+G instruction $1F: loads colours 8 to 15.
 * HOW: X 16, and a branch to cdg_load_colors.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_load_colors.
 */
void cdg_load_colors_high(void)
{
    cdg_load_colors(SET_HIGH);
}

void abi_cdg_load_colors_high(void)
{
    cdg_load_colors_high();
}

/*
 * @card 17:4446 cdg_tile_block
 * WHAT IT DOES: The CD+G instruction 6, tile block: draws a block of six by twelve dots over the picture.
 * HOW: CardCdgXor 0, and cdg_draw_tile, which it runs into.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_draw_tile.
 */
void cdg_tile_block(void)
{
    WR8(CGZP->xor, 0);
    cdg_draw_tile();
}

void abi_cdg_tile_block(void)
{
    cdg_tile_block();
}

/*
 * @card 17:4448 cdg_draw_tile
 * WHAT IT DOES: Draws the pack's tile block, if it is on the screen and in the channel shown.
 * HOW: cdg_tile_off_screen: done. The two colours (symbols 4 and 5) to CardCdgColor0 and CardCdgColor1; their bits
 * 4 and 5 make the channel (the first's in CardCdgChannelHigh, the second's shifted down by two and added): not 0
 * and not CardCdgChannel, done. Else cdg_color_planes, the row (symbol 6) and the column (symbol 7) through the
 * scroll's shifts, cdg_tile_place, cdg_tile_masks, cdg_read_tile; CardCdgPixelsAt at symbol 8, cdg_tile_rows and
 * cdg_write_tile.
 * WAITS: no.
 * Entry: CardCdgXor, the pack in CardCdgPack. Exit: as the path leaves them.
 */
void cdg_draw_tile(void)
{
    bool off;
    uint8_t value;
    uint8_t channel;

    CALL(0x444B, off = cdg_tile_off_screen());
    if (off) {
        return;
    }
    value = RD8(CGZP->pack[4]);
    WR8(CGZP->color0, value);
    WR8(CGZP->channel_high, (uint8_t)(value & CHANNEL_BITS));
    value = RD8(CGZP->pack[5]);
    WR8(CGZP->color1, value);
    channel = (uint8_t)((value & CHANNEL_BITS) >> 2);
    channel = (uint8_t)(channel + RD8(CGZP->channel_high));
    if (channel != 0 && channel != RD8(CGZP->channel)) {
        return;
    }
    CALL(0x4468, (void)cdg_color_planes());
    value = RD8(CGZP->pack[6]);
    CALL(0x446D, cdg_row_on(value));
    value = RD8(CGZP->pack[7]);
    CALL(0x4472, cdg_column_on(value));
    CALL(0x4475, cdg_tile_place());
    CALL(0x4478, cdg_tile_masks());
    CALL(0x447B, cdg_read_tile());
    WR8(CGZP->pixels_at, (uint8_t)ADDR_OF(CGZP->pack[8]));
    WR8(CGZP->pixels_at_hi, (uint8_t)(ADDR_OF(CGZP->pack[8]) >> 8));
    CALL(0x4486, cdg_tile_rows());
    CALL(0x4489, cdg_write_tile());
}

void abi_cdg_draw_tile(void)
{
    cdg_draw_tile();
}

/*
 * @card 17:448A cdg_tile_block_xor
 * WHAT IT DOES: The CD+G instruction $26, tile block XOR: XORs a block of six by twelve dots onto the picture.
 * HOW: CardCdgXor 1, and a branch to cdg_draw_tile.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_draw_tile.
 */
void cdg_tile_block_xor(void)
{
    WR8(CGZP->xor, 1);
    cdg_draw_tile();
}

void abi_cdg_tile_block_xor(void)
{
    cdg_tile_block_xor();
}

/*
 * @card 17:4490 cdg_tile_off_screen
 * WHAT IT DOES: Tells whether the tile block's place is off the screen: its row 18 or more, or its column 50 or more.
 * HOW: Symbol 6 compared with $12, then symbol 7 with $32.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: C 1 off the screen, C 0 on it; A the symbol compared.
 */
bool cdg_tile_off_screen(void)
{
    if (RD8(CGZP->pack[6]) >= LAST_ROW_AND_ONE) {
        return true;
    }
    return RD8(CGZP->pack[7]) >= LAST_COLUMN_AND_ONE;
}

void abi_cdg_tile_off_screen(void)
{
    abi_flag(P_C, cdg_tile_off_screen());
}

/*
 * @card 17:449B cdg_column_on
 * WHAT IT DOES: Turns a column of the picture into the map's column, past the scroll's shift.
 * HOW: The column plus one plus CardCdgColumnShift, less 52 when it reaches 52, to CardCdgColumn.
 * WAITS: no.
 * Entry: A the column. Exit: A the column stored, X the sum.
 */
void cdg_column_on(uint8_t column)
{
    Sum sum = add8((uint8_t)(column + 1), RD8(CGZP->column_shift), false);
    Sum less = sub8(sum.value, COLUMNS, true);

    WR8(CGZP->column, less.carry ? less.value : sum.value);
}

void abi_cdg_column_on(void)
{
    cdg_column_on(cpu.a);
}

/*
 * @card 17:44A9 cdg_row_on
 * WHAT IT DOES: Turns a row of the picture into the map's row, past the scroll's shift.
 * HOW: The row plus CardCdgRowShift, less 18 when it reaches 18, to CardCdgRow.
 * WAITS: no.
 * Entry: A the row. Exit: A the row stored, X the sum.
 */
void cdg_row_on(uint8_t row)
{
    Sum sum = add8(row, RD8(CGZP->row_shift), false);
    Sum less = sub8(sum.value, ROWS, true);

    WR8(CGZP->row, less.carry ? less.value : sum.value);
}

void abi_cdg_row_on(void)
{
    cdg_row_on(cpu.a);
}

/* The VDC's read or write address set from CardCdgTileAt plus an offset, through CardVdcReg, then the data chosen. */
static void aim_at_tile(uint8_t reg, uint8_t low_add, uint8_t high_add)
{
    Sum low;
    Sum high;
    uint8_t value;

    WR8(CZP->vdc_reg, reg);
    st0(reg);
    value = RD8(CGZP->tile_at);
    if (low_add == 0 && high_add == 0) {
        WR8(CVDC->data_lo, value);
        value = RD8(CGZP->tile_at_hi);
        WR8(CVDC->data_hi, value);
    } else {
        low = add8(value, low_add, false);
        WR8(CVDC->data_lo, low.value);
        value = RD8(CGZP->tile_at_hi);
        high = add8(value, high_add, low.carry);
        WR8(CVDC->data_hi, high.value);
    }
    WR8(CZP->vdc_reg, VDC_DATA_REG);
    st0(VDC_DATA_REG);
}

/*
 * @card 17:4689 cdg_read_tile
 * WHAT IT DOES: Reads the tiles a tile block covers into CardCdgTileBuffer: one or two across, and the same below.
 * HOW: The read address CardCdgTileAt; 32 words (16 when CardCdgMaskRight is 0, the block in one tile), the count
 * pushed and pulled back; then the address a tile row on ($270) and the same count from offset $40.
 * WAITS: no.
 * Entry: CardCdgTileAt, CardCdgMaskRight. Exit: Y 0, X past the last byte.
 */
void cdg_read_tile(void)
{
    uint8_t x = 0;
    uint8_t words;

    aim_at_tile(VDC_MARR_REG, 0, 0);
    words = TWO_TILES_WORDS;
    if (RD8(CGZP->mask_right) == 0) {
        words = ONE_TILE_WORDS;
    }
    push8(words);
    for (uint8_t y = words; y != 0; y--) {
        WR8_IDX(COL(CCDGTB->tile_buffer), x, RD8(CVDC->data_lo));
        x++;
        WR8_IDX(COL(CCDGTB->tile_buffer), x, RD8(CVDC->data_hi));
        x++;
    }
    aim_at_tile(VDC_MARR_REG, TILE_ROW_LOW, TILE_ROW_HIGH);
    x = LOWER_HALF;
    words = pull8();
    for (uint8_t y = words; y != 0; y--) {
        WR8_IDX(COL(CCDGTB->tile_buffer), x, RD8(CVDC->data_lo));
        x++;
        WR8_IDX(COL(CCDGTB->tile_buffer), x, RD8(CVDC->data_hi));
        x++;
    }
}

void abi_cdg_read_tile(void)
{
    cdg_read_tile();
}

/*
 * @card 17:46EA cdg_tile_place
 * WHAT IT DOES: Works out where the block's tile is and how its column lies in the tiles.
 * HOW: CardCdgRowHalf bit 0 of the row; CardCdgShiftKind from CardCdgShiftKinds by the column's low two bits;
 * CardCdgTileAt the row's address from CardCdgRowsAt plus the column's offset from CardCdgColumnsAt.
 * WAITS: no.
 * Entry: CardCdgRow, CardCdgColumn. Exit: A the high byte, X the column doubled.
 */
void cdg_tile_place(void)
{
    uint8_t x;
    uint8_t value;
    Sum low;
    Sum high;

    WR8(CGZP->row_half, (uint8_t)(RD8(CGZP->row) & 1));
    x = (uint8_t)(RD8(CGZP->column) & 3);
    WR8(CGZP->shift_kind, RD8_IDX(COL(CCDGT->shift_kinds), x));
    x = (uint8_t)(RD8(CGZP->row) << 1);
    WR8(CGZP->tile_at, RD8_IDX(COL(CCDGT->rows_at), x));
    WR8(CGZP->tile_at_hi, RD8_IDX(COL(CCDGT->rows_at), (uint8_t)(x + 1)));
    x = (uint8_t)(RD8(CGZP->column) << 1);
    value = RD8_IDX(COL(CCDGT->columns_at), x);
    low = add8(value, RD8(CGZP->tile_at), false);
    WR8(CGZP->tile_at, low.value);
    value = RD8_IDX(COL(CCDGT->columns_at), (uint8_t)(x + 1));
    high = add8(value, RD8(CGZP->tile_at_hi), low.carry);
    WR8(CGZP->tile_at_hi, high.value);
}

void abi_cdg_tile_place(void)
{
    cdg_tile_place();
}

/*
 * @card 17:471C cdg_write_tile
 * WHAT IT DOES: Writes CardCdgTileBuffer back to the tiles cdg_read_tile read.
 * HOW: As cdg_read_tile, with the write address and the buffer written to the data port.
 * WAITS: no.
 * Entry: CardCdgTileAt, CardCdgMaskRight. Exit: Y 0, X past the last byte.
 */
void cdg_write_tile(void)
{
    uint8_t x = 0;
    uint8_t words;
    uint8_t value;

    aim_at_tile(VDC_MAWR_REG, 0, 0);
    words = TWO_TILES_WORDS;
    if (RD8(CGZP->mask_right) == 0) {
        words = ONE_TILE_WORDS;
    }
    push8(words);
    for (uint8_t y = words; y != 0; y--) {
        value = RD8_IDX(COL(CCDGTB->tile_buffer), x);
        WR8(CVDC->data_lo, value);
        x++;
        value = RD8_IDX(COL(CCDGTB->tile_buffer), x);
        WR8(CVDC->data_hi, value);
        x++;
    }
    aim_at_tile(VDC_MAWR_REG, TILE_ROW_LOW, TILE_ROW_HIGH);
    x = LOWER_HALF;
    words = pull8();
    for (uint8_t y = words; y != 0; y--) {
        value = RD8_IDX(COL(CCDGTB->tile_buffer), x);
        WR8(CVDC->data_lo, value);
        x++;
        value = RD8_IDX(COL(CCDGTB->tile_buffer), x);
        WR8(CVDC->data_hi, value);
        x++;
    }
}

void abi_cdg_write_tile(void)
{
    cdg_write_tile();
}

/*
 * @card 17:47B4 cdg_tile_rows
 * WHAT IT DOES: Puts the tile block's twelve rows of dots into CardCdgTileBuffer.
 * HOW: CardCdgRowAt from CardCdgRowHalf times four, twelve rows: each byte through CardCdgPixelsAt (moved on),
 * cdg_row_bits, cdg_row_planes and cdg_row_merge.
 * WAITS: no.
 * Entry: CardCdgPixelsAt. Exit: as cdg_row_merge; Z 1.
 */
void cdg_tile_rows(void)
{
    WR8(CGZP->row_at, (uint8_t)(RD8(CGZP->row_half) << 2));
    WR8(CGZP->rows_left, BLOCK_ROWS);
    do {
        uint8_t dots = RD8_PTR(CGZP->pixels_at);

        if (INC8(CGZP->pixels_at) == 0) {
            (void)INC8(CGZP->pixels_at_hi);
        }
        CALL(0x47C9, cdg_row_bits(dots));
        CALL(0x47CC, cdg_row_planes());
        CALL(0x47CF, cdg_row_merge());
    } while (DEC8(CGZP->rows_left) != 0);
}

void abi_cdg_tile_rows(void)
{
    cdg_tile_rows();
}

/* LSR of CardCdgRowBits into ROR of CardCdgRowBitsRight: one read and one write of each. */
static void shift_row_right(void)
{
    uint8_t left = RD8(CGZP->row_bits);
    uint8_t right;

    WR8(CGZP->row_bits, (uint8_t)(left >> 1));
    right = RD8(CGZP->row_bits_right);
    WR8(CGZP->row_bits_right, (uint8_t)((right >> 1) | ((left & 1) << 7)));
}

/*
 * @card 17:47D4 cdg_row_bits
 * WHAT IT DOES: Places a row's six dots for the tiles: CardCdgRowBits for the left, CardCdgRowBitsRight for the right.
 * HOW: The dots to CardCdgRowBits, CardCdgRowBitsRight 0; by CardCdgShiftKind: 0 two left (two ASLs), 1 as they are,
 * 2 two right, 3 four right (LSR and ROR pairs).
 * WAITS: no.
 * Entry: A the row's dots. Exit: as the last step.
 */
void cdg_row_bits(uint8_t dots)
{
    uint8_t kind;

    WR8(CGZP->row_bits, dots);
    WR8(CGZP->row_bits_right, 0);
    kind = RD8(CGZP->shift_kind);
    if (kind == 0) {
        (void)RMW8(CGZP->row_bits, old_, old_ << 1);
        (void)RMW8(CGZP->row_bits, old_, old_ << 1);
        return;
    }
    if (kind < 2) {
        return;
    }
    if (kind != 2) {
        shift_row_right();
        shift_row_right();
    }
    shift_row_right();
    shift_row_right();
}

void abi_cdg_row_bits(void)
{
    cdg_row_bits(cpu.a);
}

/* A tile's four plane bytes of a row: the colour 0 planes where the mask is and the dots are not, or'd with colour 1's
 * where the dots are. */
static void row_planes(uint8_t dots_field_value, uint8_t mask, uint16_t planes)
{
    uint8_t x = (uint8_t)((dots_field_value ^ 0xFF) & mask);

    for (uint8_t i = 0; i < 4; i++) {
        wr8((uint16_t)(planes + i), (uint8_t)(x & RD8(CGZP->color0_planes[i])));
    }
}

static void row_planes_add(uint8_t dots, uint16_t planes)
{
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t value = (uint8_t)(dots & RD8(CGZP->color1_planes[i]));

        wr8((uint16_t)(planes + i), (uint8_t)(value | rd8((uint16_t)(planes + i))));
    }
}

/*
 * @card 17:47F9 cdg_row_planes
 * WHAT IT DOES: Makes a row's plane bytes for the left tile, and for the right one when the column spans two.
 * HOW: For the left: colour 0's planes where CardCdgMask is and the dots are not, or'd with colour 1's where the dots
 * are, into CardCdgLeftPlanes; then, unless CardCdgMaskRight is 0, the same with it and CardCdgRowBitsRight into
 * CardCdgRightPlanes.
 * WAITS: no.
 * Entry: CardCdgRowBits, CardCdgRowBitsRight. Exit: A the last plane byte, or 0.
 */
void cdg_row_planes(void)
{
    uint8_t dots = RD8(CGZP->row_bits);
    uint8_t mask = RD8(CGZP->mask);

    row_planes(dots, mask, COL(CGZP->left_planes));
    dots = RD8(CGZP->row_bits);
    row_planes_add(dots, COL(CGZP->left_planes));
    mask = RD8(CGZP->mask_right);
    if (mask == 0) {
        return;
    }
    dots = RD8(CGZP->row_bits_right);
    mask = RD8(CGZP->mask_right);
    row_planes(dots, mask, COL(CGZP->right_planes));
    dots = RD8(CGZP->row_bits_right);
    row_planes_add(dots, COL(CGZP->right_planes));
}

void abi_cdg_row_planes(void)
{
    cdg_row_planes();
}

/*
 * @card 17:486E cdg_tile_masks
 * WHAT IT DOES: Takes the column's two masks.
 * HOW: CardCdgShiftKind doubled indexes CardCdgMasks: CardCdgMask and CardCdgMaskRight.
 * WAITS: no.
 * Entry: CardCdgShiftKind. Exit: A CardCdgMaskRight, X the offset.
 */
void cdg_tile_masks(void)
{
    uint8_t x = (uint8_t)(RD8(CGZP->shift_kind) << 1);

    WR8(CGZP->mask, RD8_IDX(COL(CCDGT->masks), x));
    WR8(CGZP->mask_right, RD8_IDX(COL(CCDGT->masks), (uint8_t)(x + 1)));
}

void abi_cdg_tile_masks(void)
{
    cdg_tile_masks();
}

/* One plane byte of the buffer: kept where the mask is clear, the new byte or'd in; or the new byte XORed on. */
static void merge_byte(uint8_t at, uint8_t keep, uint16_t plane, bool xor)
{
    uint8_t value = RD8_IDX(COL(CCDGTB->tile_buffer), at);

    if (xor) {
        value = (uint8_t)(value ^ rd8(plane));
    } else {
        value = (uint8_t)((keep & value) | rd8(plane));
    }
    WR8_IDX(COL(CCDGTB->tile_buffer), at, value);
}

/*
 * @card 17:487D cdg_row_merge
 * WHAT IT DOES: Puts a row's plane bytes into CardCdgTileBuffer, over what is there or XORed onto it.
 * HOW: The row's offset from CardCdgRowOffsets at CardCdgRowAt (moved on). Drawn (CardCdgXor 0): each plane byte
 * kept outside CardCdgMask and CardCdgLeftPlanes or'd in, at the offset, +1, +$10 and +$11; with CardCdgMaskRight,
 * the right tile's at +$20, +$21, +$30 and +$31. XOR: the same bytes XORed with the planes.
 * WAITS: no.
 * Entry: CardCdgRowAt, the planes. Exit: as the last step.
 */
void cdg_row_merge(void)
{
    static const uint8_t offsets[4] = { 0, 1, PLANE_23, PLANE_23 + 1 };
    bool xor = RD8(CGZP->xor) != 0;
    uint8_t place = RD8(CGZP->row_at);
    uint8_t keep = 0;
    uint8_t right;

    (void)INC8(CGZP->row_at);
    place = RD8_IDX(COL(CCDGT->row_offsets), place);
    if (!xor) {
        keep = (uint8_t)(RD8(CGZP->mask) ^ 0xFF);
    }
    for (uint8_t i = 0; i < 4; i++) {
        merge_byte((uint8_t)(place + offsets[i]), keep, ADDR_OF(CGZP->left_planes[i]), xor);
    }
    right = RD8(CGZP->mask_right);
    if (right == 0) {
        return;
    }
    keep = (uint8_t)(right ^ 0xFF);
    for (uint8_t i = 0; i < 4; i++) {
        merge_byte((uint8_t)(place + RIGHT_TILE + offsets[i]), keep, ADDR_OF(CGZP->right_planes[i]), xor);
    }
}

void abi_cdg_row_merge(void)
{
    cdg_row_merge();
}
