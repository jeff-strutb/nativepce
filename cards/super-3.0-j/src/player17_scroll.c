/*
 * The card's CD+G player: the scroll instructions, preset ($14) and copy ($18).
 *
 * The dots within a column or a row are the VDC's scroll (CardScrollX, CardScrollY and the offsets the vertical
 * blank adds). A whole column or row is moved in the background map: the map row or column leaving the screen is
 * copied to where the one coming in is, so the picture's tiles stay where they are in VRAM, and CardCdgColumnShift
 * and CardCdgRowShift keep count. A preset then fills the column or row coming in with the pack's colour; a copy
 * leaves it as it came round, and for a column moves its dots across the tiles.
 */
#include "player17.h"

enum {
    OFFSET_X_BITS = 0x07, OFFSET_Y_BITS = 0x0F, SCROLL_BITS = 0x30, SCROLL_ONE = 0x10, COLUMN_DOTS = 6, ROW_DOTS = 12,
    LAST_ROW = 0x11, ROWS = 0x12, LAST_COLUMN = 0x33, COLUMNS = 0x34, STEP = 3, MAP_ROWS_ACROSS = 0x1B,
    MAP_COLUMNS_ACROSS = 0x27, MAP_COLUMN_BITS = 0x3F, MAP_ROW_BITS = 0x1F, ROW_WORDS = 0x40, COLUMN_WORDS = 0x20,
    VDC_MAWR_REG = 0, VDC_MARR_REG = 1, VDC_DATA_REG = 2, TILE_ROW_LOW = 0x70, TILE_ROW_HIGH = 0x02,
    ODD_ROW_LOW = 0x04, ODD_ROW_REST_LOW = 0x6C, NEXT_TILE = 0x10, TILES_ACROSS = 0x27, TILE_ROWS_DOWN = 0x1B,
    TILES_FROM_HIGH = 0x3E, WORDS_TWO = 0x20, WORDS_ONE = 0x10, SHIFT_ROWS = 0x10, LOWER_HALF = 0x40, BUFFER_B = 0x60,
    BUFFER_C = 0x50, BUFFER_D = 0x70, PLANE_23 = 0x10, RIGHT_TILE = 0x20
};

/* SEI and CLI around the scroll's new values, so that the vertical blank takes them all at once. */
static void interrupts_off_shim(void)
{
    sei();
}

static void interrupts_on_shim(void)
{
    cli();
}

/* A two-byte zero page value moved by a byte, low first, the carry from the low byte into the high. */
static void add_to_pair(uint16_t low_at, uint8_t low_add, uint8_t high_add)
{
    Sum low = add8(rd8(low_at), low_add, false);
    Sum high;

    wr8(low_at, low.value);
    high = add8(rd8((uint16_t)(low_at + 1)), high_add, low.carry);
    wr8((uint16_t)(low_at + 1), high.value);
}

static void subtract_from_pair(uint16_t low_at, uint8_t low_sub)
{
    Sum low = sub8(rd8(low_at), low_sub, true);
    Sum high;

    wr8(low_at, low.value);
    high = sub8(rd8((uint16_t)(low_at + 1)), 0, low.carry);
    wr8((uint16_t)(low_at + 1), high.value);
}

/* A VDC address register set from a pair of zero page bytes, through CardVdcReg. */
static void aim_vdc(uint8_t reg, uint16_t low_at)
{
    uint8_t value;

    WR8(CZP->vdc_reg, reg);
    st0(reg);
    value = rd8(low_at);
    WR8(CVDC->data_lo, value);
    value = rd8((uint16_t)(low_at + 1));
    WR8(CVDC->data_hi, value);
}

static void choose_data(void)
{
    WR8(CZP->vdc_reg, VDC_DATA_REG);
    st0(VDC_DATA_REG);
}

/*
 * @card 17:44B6 cdg_scroll_preset
 * WHAT IT DOES: The CD+G instruction $14, scroll preset: scrolls, filling what comes in with the pack's colour.
 * HOW: CardCdgScrollCopy 0, and cdg_scroll, which it runs into.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_scroll.
 */
void cdg_scroll_preset(void)
{
    WR8(CGZP->scroll_copy, 0);
    cdg_scroll();
}

void abi_cdg_scroll_preset(void)
{
    cdg_scroll_preset();
}

/*
 * @card 17:44B8 cdg_scroll
 * WHAT IT DOES: Scrolls the picture as the pack says.
 * HOW: cdg_scroll_offsets, and a JMP to cdg_scroll_tiles.
 * WAITS: no.
 * Entry: CardCdgScrollCopy, the pack in CardCdgPack. Exit: as cdg_scroll_tiles.
 */
void cdg_scroll(void)
{
    CALL(0x44BB, cdg_scroll_offsets());
    cdg_scroll_tiles();
}

void abi_cdg_scroll(void)
{
    cdg_scroll();
}

/*
 * @card 17:44BE cdg_scroll_copy
 * WHAT IT DOES: The CD+G instruction $18, scroll copy: scrolls, what leaves on one side coming in on the other.
 * HOW: CardCdgScrollCopy 1, and a branch to cdg_scroll.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as cdg_scroll.
 */
void cdg_scroll_copy(void)
{
    WR8(CGZP->scroll_copy, 1);
    cdg_scroll();
}

void abi_cdg_scroll_copy(void)
{
    cdg_scroll_copy();
}

/*
 * @card 17:44C4 cdg_scroll_offsets
 * WHAT IT DOES: Sets the VDC's scroll for the pack's scroll: the dots within a column and a row, and a column's 6
 * dots or a row's 12 moved.
 * HOW: CardScrollX and CardScrollY into CardCdgNewScrollX and CardCdgNewScrollY; the offsets from symbol 5 (low three
 * bits) and symbol 6 (low four) into CardCdgNewOffsetX and Y; bits 4 and 5 of each: 1 less 6 (or 12), 2 plus 6 (or
 * 12). Then with interrupts off, all six stored where the vertical blank takes them.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: A CardCdgNewScrollYHi.
 */
void cdg_scroll_offsets(void)
{
    uint8_t value = RD8(CRAM->scroll_x.lo);
    uint8_t command;

    WR8(CGZP->new_scroll_x, value);
    value = RD8(CRAM->scroll_x.hi);
    WR8(CGZP->new_scroll_x_hi, value);
    value = RD8(CRAM->scroll_y.lo);
    WR8(CGZP->new_scroll_y, value);
    value = RD8(CRAM->scroll_y.hi);
    WR8(CGZP->new_scroll_y_hi, value);
    WR8(CGZP->new_offset_x, (uint8_t)(RD8(CGZP->pack[5]) & OFFSET_X_BITS));
    WR8(CGZP->new_offset_y, (uint8_t)(RD8(CGZP->pack[6]) & OFFSET_Y_BITS));
    command = (uint8_t)(RD8(CGZP->pack[5]) & SCROLL_BITS);
    if (command != 0) {
        if (command == SCROLL_ONE) {
            subtract_from_pair(ADDR_OF(CGZP->new_scroll_x), COLUMN_DOTS);
        } else {
            add_to_pair(ADDR_OF(CGZP->new_scroll_x), COLUMN_DOTS, 0);
        }
    }
    command = (uint8_t)(RD8(CGZP->pack[6]) & SCROLL_BITS);
    if (command != 0) {
        if (command == SCROLL_ONE) {
            subtract_from_pair(ADDR_OF(CGZP->new_scroll_y), ROW_DOTS);
        } else {
            add_to_pair(ADDR_OF(CGZP->new_scroll_y), ROW_DOTS, 0);
        }
    }
    interrupts_off_shim();
    WR8(CGZP->offset_x, RD8(CGZP->new_offset_x));
    WR8(CGZP->offset_y, RD8(CGZP->new_offset_y));
    WR8(CRAM->scroll_x.lo, RD8(CGZP->new_scroll_x));
    WR8(CRAM->scroll_x.hi, RD8(CGZP->new_scroll_x_hi));
    WR8(CRAM->scroll_y.lo, RD8(CGZP->new_scroll_y));
    WR8(CRAM->scroll_y.hi, RD8(CGZP->new_scroll_y_hi));
    interrupts_on_shim();
}

void abi_cdg_scroll_offsets(void)
{
    cdg_scroll_offsets();
}

/*
 * @card 17:454F cdg_scroll_tiles
 * WHAT IT DOES: Moves the map a column or a row, as the pack's scroll commands say.
 * HOW: Symbol 5's bits 4 and 5: 1 cdg_shift_columns_back, 2 cdg_shift_columns_on. Symbol 6's: 2 cdg_shift_rows_on;
 * 1 a JMP to cdg_shift_rows_back.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as the path's last call.
 */
void cdg_scroll_tiles(void)
{
    uint8_t command = (uint8_t)(RD8(CGZP->pack[5]) & SCROLL_BITS);

    if (command != 0) {
        if (command == SCROLL_ONE) {
            CALL(0x4561, cdg_shift_columns_back());
        } else {
            CALL(0x455C, cdg_shift_columns_on());
        }
    }
    command = (uint8_t)(RD8(CGZP->pack[6]) & SCROLL_BITS);
    if (command != 0) {
        if (command == SCROLL_ONE) {
            cdg_shift_rows_back();
            return;
        }
        CALL(0x456E, cdg_shift_rows_on());
    }
}

void abi_cdg_scroll_tiles(void)
{
    cdg_scroll_tiles();
}

/*
 * @card 17:4574 cdg_shift_rows_back
 * WHAT IT DOES: Moves the map a row back (the scroll command 1 of symbol 6).
 * HOW: CardCdgRowShift one less, from 0 to 17; CardCdgScrolledY less 3, halved, the map row R; the rows R+27 and
 * R+28 copied to R and R+1 (cdg_map_row_to, cdg_map_row_from, cdg_copy_map_row, the rows pushed between); then a
 * JMP to cdg_fill_row with row 0.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_fill_row.
 */
void cdg_shift_rows_back(void)
{
    uint8_t row;
    uint8_t other;

    if ((DEC8(CGZP->row_shift) & 0x80) != 0) {
        WR8(CGZP->row_shift, LAST_ROW);
    }
    row = sub8(RD8(CGZP->scrolled_y), STEP, true).value;
    WR8(CGZP->scrolled_y, row);
    row = (uint8_t)(row >> 1);
    push8(row);
    CALL(0x4589, cdg_map_row_to(row));
    other = (uint8_t)(row + MAP_ROWS_ACROSS);
    push8(other);
    CALL(0x4591, cdg_map_row_from(other));
    CALL(0x4594, cdg_copy_map_row());
    other = (uint8_t)(pull8() + 1);
    CALL(0x4599, cdg_map_row_from(other));
    row = (uint8_t)(pull8() + 1);
    CALL(0x459E, cdg_map_row_to(row));
    CALL(0x45A1, cdg_copy_map_row());
    cdg_fill_row(0);
}

void abi_cdg_shift_rows_back(void)
{
    cdg_shift_rows_back();
}

/*
 * @card 17:45A5 cdg_shift_rows_on
 * WHAT IT DOES: Moves the map a row on (the scroll command 2 of symbol 6).
 * HOW: CardCdgRowShift one more, from 17 to 0; CardCdgScrolledY plus 3, its old value halved the map row R; the rows
 * R and R+1 copied to R+27 and R+28; then a JMP to cdg_fill_row with row 17.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_fill_row.
 */
void cdg_shift_rows_on(void)
{
    uint8_t row;
    uint8_t other;

    (void)INC8(CGZP->row_shift);
    if (RD8(CGZP->row_shift) >= ROWS) {
        WR8(CGZP->row_shift, 0);
    }
    row = RD8(CGZP->scrolled_y);
    WR8(CGZP->scrolled_y, (uint8_t)(row + STEP));
    row = (uint8_t)(row >> 1);
    push8(row);
    CALL(0x45BE, cdg_map_row_from(row));
    other = (uint8_t)(row + MAP_ROWS_ACROSS);
    push8(other);
    CALL(0x45C6, cdg_map_row_to(other));
    CALL(0x45C9, cdg_copy_map_row());
    other = (uint8_t)(pull8() + 1);
    CALL(0x45CE, cdg_map_row_to(other));
    row = (uint8_t)(pull8() + 1);
    CALL(0x45D3, cdg_map_row_from(row));
    CALL(0x45D6, cdg_copy_map_row());
    cdg_fill_row(LAST_ROW);
}

void abi_cdg_shift_rows_on(void)
{
    cdg_shift_rows_on();
}

/*
 * @card 17:45DB cdg_shift_columns_back
 * WHAT IT DOES: Moves the map a column back (the scroll command 1 of symbol 5).
 * HOW: CardCdgColumnShift one less, from 0 to 51; CardCdgScrolledX less 3, over four, the map column C; the map
 * column C+39 (in 64) copied to C by cdg_copy_map_column; then a JMP to cdg_fill_column with column 0 and Y $32.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_fill_column.
 */
void cdg_shift_columns_back(void)
{
    uint8_t column;

    if ((DEC8(CGZP->column_shift) & 0x80) != 0) {
        WR8(CGZP->column_shift, LAST_COLUMN);
    }
    WR8(CGZP->vram_to_hi, 0);
    WR8(CGZP->vram_from_hi, 0);
    column = sub8(RD8(CGZP->scrolled_x), STEP, true).value;
    WR8(CGZP->scrolled_x, column);
    column = (uint8_t)(column >> 2);
    WR8(CGZP->vram_to, column);
    WR8(CGZP->vram_from, (uint8_t)((column + MAP_COLUMNS_ACROSS) & MAP_COLUMN_BITS));
    CALL(0x45FC, cdg_copy_map_column());
    cdg_fill_column(0, 0x32);
}

void abi_cdg_shift_columns_back(void)
{
    cdg_shift_columns_back();
}

/*
 * @card 17:4602 cdg_shift_columns_on
 * WHAT IT DOES: Moves the map a column on (the scroll command 2 of symbol 5).
 * HOW: CardCdgColumnShift one more, from 51 to 0; CardCdgScrolledX plus 3, its old value over four the map column C;
 * C copied to C+39 (in 64) by cdg_copy_map_column; then a JMP to cdg_fill_column with column $31 and Y $FF.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_fill_column.
 */
void cdg_shift_columns_on(void)
{
    uint8_t column;

    (void)INC8(CGZP->column_shift);
    if (RD8(CGZP->column_shift) >= COLUMNS) {
        WR8(CGZP->column_shift, 0);
    }
    WR8(CGZP->vram_to_hi, 0);
    WR8(CGZP->vram_from_hi, 0);
    column = RD8(CGZP->scrolled_x);
    WR8(CGZP->scrolled_x, (uint8_t)(column + STEP));
    column = (uint8_t)(column >> 2);
    WR8(CGZP->vram_from, column);
    WR8(CGZP->vram_to, (uint8_t)((column + MAP_COLUMNS_ACROSS) & MAP_COLUMN_BITS));
    CALL(0x4627, cdg_copy_map_column());
    cdg_fill_column(0x31, 0xFF);
}

void abi_cdg_shift_columns_on(void)
{
    cdg_shift_columns_on();
}

/* AND #$1F, then the row times 64 into a pair by two LSR and ROR pairs: the map row's address. */
static void map_row_address(uint16_t low_at, uint8_t row)
{
    uint8_t value = (uint8_t)(row & MAP_ROW_BITS);

    wr8(low_at, 0);
    for (unsigned i = 0; i < 2; i++) {
        bool carry = (value & 1) != 0;
        uint8_t old = rd8(low_at);

        value = (uint8_t)(value >> 1);
        wr8(low_at, (uint8_t)((old >> 1) | (carry ? 0x80 : 0)));
    }
    wr8((uint16_t)(low_at + 1), value);
}

/*
 * @card 17:462E cdg_map_row_to
 * WHAT IT DOES: Makes CardCdgVramTo the address of a row of the map.
 * HOW: The row's low five bits times 64.
 * WAITS: no.
 * Entry: A the row. Exit: A the high byte.
 */
void cdg_map_row_to(uint8_t row)
{
    map_row_address(ADDR_OF(CGZP->vram_to), row);
}

void abi_cdg_map_row_to(void)
{
    cdg_map_row_to(cpu.a);
}

/*
 * @card 17:463B cdg_map_row_from
 * WHAT IT DOES: Makes CardCdgVramFrom the address of a row of the map.
 * HOW: The row's low five bits times 64.
 * WAITS: no.
 * Entry: A the row. Exit: A the high byte.
 */
void cdg_map_row_from(uint8_t row)
{
    map_row_address(ADDR_OF(CGZP->vram_from), row);
}

void abi_cdg_map_row_from(void)
{
    cdg_map_row_from(cpu.a);
}

/*
 * @card 17:4648 cdg_copy_map_column
 * WHAT IT DOES: Copies a column of the map, 32 words down, from CardCdgVramFrom to CardCdgVramTo.
 * HOW: ex_vmode (the VRAM address steps a row), and a branch to cdg_copy_words with 32.
 * WAITS: no.
 * Entry: CardCdgVramTo, CardCdgVramFrom. Exit: as cdg_copy_words.
 */
void cdg_copy_map_column(void)
{
    CALL(0x464B, (void)ex_vmode());
    cdg_copy_words(COLUMN_WORDS);
}

void abi_cdg_copy_map_column(void)
{
    cdg_copy_map_column();
}

/*
 * @card 17:464F cdg_copy_map_row
 * WHAT IT DOES: Copies a row of the map, 64 words, from CardCdgVramFrom to CardCdgVramTo.
 * HOW: cdg_copy_words with 64, which it runs into.
 * WAITS: no.
 * Entry: CardCdgVramTo, CardCdgVramFrom. Exit: as cdg_copy_words.
 */
void cdg_copy_map_row(void)
{
    cdg_copy_words(ROW_WORDS);
}

void abi_cdg_copy_map_row(void)
{
    cdg_copy_map_row();
}

/*
 * @card 17:4651 cdg_copy_words
 * WHAT IT DOES: Copies words in VRAM from CardCdgVramFrom to CardCdgVramTo.
 * HOW: The write address CardCdgVramTo, the read address CardCdgVramFrom (each through CardVdcReg); each word read
 * and written, low byte first; then a JMP to ex_hmode (the address steps a word again).
 * WAITS: no.
 * Entry: X the words. Exit: as ex_hmode; X 0.
 */
void cdg_copy_words(uint8_t words)
{
    aim_vdc(VDC_MAWR_REG, ADDR_OF(CGZP->vram_to));
    aim_vdc(VDC_MARR_REG, ADDR_OF(CGZP->vram_from));
    choose_data();
    do {
        uint8_t low = RD8(CVDC->data_lo);
        uint8_t high = RD8(CVDC->data_hi);

        WR8(CVDC->data_lo, low);
        WR8(CVDC->data_hi, high);
        words--;
    } while (words != 0);
    (void)ex_hmode();
}

void abi_cdg_copy_words(void)
{
    cdg_copy_words(cpu.x);
}

/*
 * @card 17:4929 cdg_fill_row
 * WHAT IT DOES: For a scroll preset, fills the row of the picture that came in with the pack's colour.
 * HOW: cdg_row_on; for a copy nothing more. Column 0, cdg_tile_place, both colours the pack's symbol 4 and
 * cdg_color_planes. An even row: a tile row of whole tiles (cdg_fill_tile_row), and the next tile row's top half
 * (cdg_fill_tile_halves) $270 on. An odd row: the bottom half four lines on, then the whole tiles below. (Its
 * block holds, at $4976, cdg_fill_column's JMP to cdg_copy_column.)
 * WAITS: no.
 * Entry: A the row, 0 or 17. Exit: as the last call.
 */
void cdg_fill_row(uint8_t row)
{
    uint8_t color;

    CALL(0x492C, cdg_row_on(row));
    if (RD8(CGZP->scroll_copy) != 0) {
        return;
    }
    WR8(CGZP->column, 0);
    CALL(0x4935, cdg_tile_place());
    color = RD8(CGZP->pack[4]);
    WR8(CGZP->color0, color);
    WR8(CGZP->color1, color);
    CALL(0x493E, (void)cdg_color_planes());
    if (RD8(CGZP->row_half) == 0) {
        CALL(0x4945, cdg_fill_tile_row());
        add_to_pair(ADDR_OF(CGZP->tile_at), TILE_ROW_LOW, TILE_ROW_HIGH);
        cdg_fill_tile_halves();
        return;
    }
    add_to_pair(ADDR_OF(CGZP->tile_at), ODD_ROW_LOW, 0);
    CALL(0x4965, cdg_fill_tile_halves());
    add_to_pair(ADDR_OF(CGZP->tile_at), ODD_ROW_REST_LOW, TILE_ROW_HIGH);
    cdg_fill_tile_row();
}

void abi_cdg_fill_row(void)
{
    cdg_fill_row(cpu.a);
}

/*
 * @card 17:4979 cdg_fill_column
 * WHAT IT DOES: Fills the column of the picture that came in: with the pack's colour for a preset, by moving the
 * dots for a copy.
 * HOW: cdg_column_on; a copy: a JMP (at $4976) to cdg_copy_column with Y. Else row 0, cdg_tile_place and
 * cdg_tile_masks, both colours symbol 4, cdg_color_planes; cdg_column_mask_fill with CardCdgMask, CardCdgTileAt a
 * tile on, and with CardCdgMaskRight unless it is 0 (cdg_column_mask_fill, which it runs into).
 * WAITS: no.
 * Entry: A the column, Y the column a copy takes its dots from. Exit: as the path's last step.
 */
void cdg_fill_column(uint8_t column, uint8_t y)
{
    uint8_t color;
    uint8_t mask;

    CALL(0x497C, cdg_column_on(column));
    if (RD8(CGZP->scroll_copy) != 0) {
        cdg_copy_column(y);
        return;
    }
    WR8(CGZP->row, 0);
    CALL(0x4985, cdg_tile_place());
    CALL(0x4988, cdg_tile_masks());
    color = RD8(CGZP->pack[4]);
    WR8(CGZP->color0, color);
    WR8(CGZP->color1, color);
    CALL(0x4991, (void)cdg_color_planes());
    mask = RD8(CGZP->mask);
    CALL(0x4996, cdg_column_mask_fill(mask));
    add_to_pair(ADDR_OF(CGZP->tile_at), NEXT_TILE, 0);
    mask = RD8(CGZP->mask_right);
    if (mask == 0) {
        return;
    }
    cdg_column_mask_fill(mask);
}

void abi_cdg_fill_column(void)
{
    cdg_fill_column(cpu.a, cpu.y);
}

/*
 * @card 17:49A7 cdg_column_mask_fill
 * WHAT IT DOES: Fills the dots of a mask in a column of tiles, 27 down, with CardCdgColor0.
 * HOW: Nothing for a mask of 0. cdg_color_planes; the planes cut to the mask (plane 0 cut to the A it leaves, colour
 * 1's plane 3, as the AND finds it); from CardCdgTileAt through CardCdgVramTo, each tile's read and write address
 * set and cdg_mask_tile with the mask inverted, a tile row ($270) on each time.
 * WAITS: no.
 * Entry: A the mask. Exit: X 0, Z 1; or A 0.
 */
void cdg_column_mask_fill(uint8_t mask)
{
    uint8_t y = mask;
    uint8_t value;

    if (y == 0) {
        return;
    }
    CALL(0x49AD, value = cdg_color_planes());
    WR8(CGZP->color0_planes[0], (uint8_t)(value & RD8(CGZP->color0_planes[0])));
    WR8(CGZP->color0_planes[1], (uint8_t)(y & RD8(CGZP->color0_planes[1])));
    WR8(CGZP->color0_planes[2], (uint8_t)(y & RD8(CGZP->color0_planes[2])));
    WR8(CGZP->color0_planes[3], (uint8_t)(y & RD8(CGZP->color0_planes[3])));
    y = (uint8_t)(y ^ 0xFF);
    WR8(CGZP->vram_to, RD8(CGZP->tile_at));
    WR8(CGZP->vram_to_hi, RD8(CGZP->tile_at_hi));
    for (uint8_t x = TILE_ROWS_DOWN; x != 0; x--) {
        aim_vdc(VDC_MARR_REG, ADDR_OF(CGZP->vram_to));
        aim_vdc(VDC_MAWR_REG, ADDR_OF(CGZP->vram_to));
        choose_data();
        CALL(0x49F7, cdg_mask_tile(y));
        add_to_pair(ADDR_OF(CGZP->vram_to), TILE_ROW_LOW, TILE_ROW_HIGH);
    }
}

void abi_cdg_column_mask_fill(void)
{
    cdg_column_mask_fill(cpu.a);
}

/*
 * @card 17:4A08 cdg_copy_column
 * WHAT IT DOES: For a scroll copy, moves the dots of the column that came round into place in the column coming in.
 * HOW: cdg_column_masks for the column come in, kept: its tile address in CardCdgVramFrom, its masks in
 * CardCdgMaskKept and CardCdgMaskRightKept; cdg_column_on with Y and cdg_column_masks for the other, whose masks are
 * inverted. 32 words read from the first and 16 from the second (the other way round when the kept right mask is 0)
 * into CardCdgWordsFrom and CardCdgWordsTo; then 27 tile rows of cdg_shift_column, both addresses $270 on each time.
 * WAITS: no.
 * Entry: Y the column the dots come from. Exit: A 0, Z 1.
 */
void cdg_copy_column(uint8_t y)
{
    uint8_t words_from = WORDS_TWO;
    uint8_t words_to = WORDS_ONE;
    uint8_t rows;

    CALL(0x4A0B, cdg_column_masks());
    WR8(CGZP->vram_from, RD8(CGZP->vram_to));
    WR8(CGZP->vram_from_hi, RD8(CGZP->vram_to_hi));
    WR8(CGZP->mask_kept, RD8(CGZP->mask));
    WR8(CGZP->mask_right_kept, RD8(CGZP->mask_right));
    CALL(0x4A1F, cdg_column_on(y));
    CALL(0x4A22, cdg_column_masks());
    WR8(CGZP->mask, (uint8_t)(RD8(CGZP->mask_kept) ^ 0xFF));
    WR8(CGZP->mask_right, (uint8_t)(RD8(CGZP->mask_right_kept) ^ 0xFF));
    if (RD8(CGZP->mask_right_kept) == 0) {
        words_from = WORDS_ONE;
        words_to = WORDS_TWO;
    }
    WR8(CGZP->words_from, words_from);
    WR8(CGZP->words_to, words_to);
    rows = TILE_ROWS_DOWN;
    do {
        push8(rows);
        CALL(0x4A41, cdg_shift_column());
        add_to_pair(ADDR_OF(CGZP->vram_to), TILE_ROW_LOW, TILE_ROW_HIGH);
        add_to_pair(ADDR_OF(CGZP->vram_from), TILE_ROW_LOW, TILE_ROW_HIGH);
        rows = (uint8_t)(pull8() - 1);
    } while (rows != 0);
}

void abi_cdg_copy_column(void)
{
    cdg_copy_column(cpu.y);
}

/* Words of VRAM from the data port into the buffer from an offset, as the read address steps. */
static void read_words(uint8_t at, uint8_t words)
{
    for (uint8_t y = words; y != 0; y--) {
        WR8_IDX(COL(CCDGTB->tile_buffer), at, RD8(CVDC->data_lo));
        at++;
        WR8_IDX(COL(CCDGTB->tile_buffer), at, RD8(CVDC->data_hi));
        at++;
    }
}

/*
 * @card 17:4A60 cdg_shift_column
 * WHAT IT DOES: Moves one tile row of a column's dots from the tiles at CardCdgVramTo into those at CardCdgVramFrom.
 * HOW: CardCdgWordsFrom words read from CardCdgVramFrom into CardCdgTileBuffer, CardCdgWordsTo from CardCdgVramTo
 * into its second half ($40 on); cdg_shift_word for each of the 16 bytes' pairs, Y 0 to 14; the first part written
 * back to CardCdgVramFrom.
 * WAITS: no.
 * Entry: the two addresses and counts. Exit: Y 0, X past the last byte.
 */
void cdg_shift_column(void)
{
    uint8_t x = 0;

    aim_vdc(VDC_MARR_REG, ADDR_OF(CGZP->vram_from));
    choose_data();
    read_words(0, RD8(CGZP->words_from));
    aim_vdc(VDC_MARR_REG, ADDR_OF(CGZP->vram_to));
    choose_data();
    read_words(LOWER_HALF, RD8(CGZP->words_to));
    for (uint8_t y = 0; y != SHIFT_ROWS; y = (uint8_t)(y + 2)) {
        CALL(0x4AB8, cdg_shift_word(y));
    }
    aim_vdc(VDC_MAWR_REG, ADDR_OF(CGZP->vram_from));
    choose_data();
    for (uint8_t y = RD8(CGZP->words_from); y != 0; y--) {
        uint8_t value = RD8_IDX(COL(CCDGTB->tile_buffer), x);

        WR8(CVDC->data_lo, value);
        x++;
        value = RD8_IDX(COL(CCDGTB->tile_buffer), x);
        WR8(CVDC->data_hi, value);
        x++;
    }
}

void abi_cdg_shift_column(void)
{
    cdg_shift_column();
}

/* From $4AF0: one byte of the left tile from the next tile's two, four ASLs of CardCdgShiftIn into ROLs of A. */
static void shift_in_left(uint8_t y, uint8_t low_at, uint8_t high_at, uint8_t to)
{
    uint8_t value;

    WR8(CGZP->shift_in, RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(high_at + y)));
    value = RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(low_at + y));
    for (unsigned i = 0; i < 4; i++) {
        uint8_t in = RD8(CGZP->shift_in);

        WR8(CGZP->shift_in, (uint8_t)(in << 1));
        value = (uint8_t)((value << 1) | (in >> 7));
    }
    WR8(CGZP->shift_in, (uint8_t)(value & RD8(CGZP->mask_kept)));
    value = RD8(CGZP->mask);
    value = (uint8_t)(value & RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(to + y)));
    value = (uint8_t)(value | RD8(CGZP->shift_in));
    WR8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(to + y), value);
}

/* From $4B79: one byte across two tiles, four LSRs of A into RORs of CardCdgShiftIn. */
static void shift_in_both(uint8_t y, uint8_t from, uint8_t left, uint8_t right)
{
    uint8_t value = RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(from + y));

    for (unsigned i = 0; i < 4; i++) {
        bool carry = (value & 1) != 0;
        uint8_t in;

        value = (uint8_t)(value >> 1);
        in = RD8(CGZP->shift_in);
        WR8(CGZP->shift_in, (uint8_t)((in >> 1) | (carry ? 0x80 : 0)));
    }
    WR8(CGZP->shift_out, (uint8_t)(value & RD8(CGZP->mask_kept)));
    value = RD8(CGZP->mask);
    value = (uint8_t)(value & RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(left + y)));
    value = (uint8_t)(value | RD8(CGZP->shift_out));
    WR8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(left + y), value);
    value = RD8(CGZP->shift_in);
    value = (uint8_t)(value & RD8(CGZP->mask_right_kept));
    WR8(CGZP->shift_in, value);
    value = RD8(CGZP->mask_right);
    value = (uint8_t)(value & RD8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(right + y)));
    value = (uint8_t)(value | RD8(CGZP->shift_in));
    WR8_IDX(COL(CCDGTB->tile_buffer), (uint8_t)(right + y), value);
}

/*
 * @card 17:4AE9 cdg_shift_word
 * WHAT IT DOES: Moves a row's dots, its four plane bytes, by four dots between the tiles in CardCdgTileBuffer.
 * HOW: CardCdgMaskRightKept 0 (at $4AF0): each plane byte of the left tile made of the next tile's byte and the one
 * after it shifted four left, cut to CardCdgMaskKept, put in where CardCdgMask keeps the rest. Else (at $4B79): each
 * of the second part's bytes shifted four right, the high bits cut to CardCdgMaskKept into the left tile and the low
 * bits through CardCdgShiftIn, cut to CardCdgMaskRightKept, into the right tile, each kept outside its mask.
 * WAITS: no.
 * Entry: Y the row's offset (even, 0 to 14). Exit: as the last step.
 */
void cdg_shift_word(uint8_t y)
{
    if (RD8(CGZP->mask_right_kept) == 0) {
        shift_in_left(y, LOWER_HALF, BUFFER_B, 0);
        shift_in_left(y, LOWER_HALF + 1, BUFFER_B + 1, 1);
        shift_in_left(y, BUFFER_C, BUFFER_D, PLANE_23);
        shift_in_left(y, BUFFER_C + 1, BUFFER_D + 1, PLANE_23 + 1);
        return;
    }
    shift_in_both(y, LOWER_HALF, 0, RIGHT_TILE);
    shift_in_both(y, LOWER_HALF + 1, 1, RIGHT_TILE + 1);
    shift_in_both(y, BUFFER_C, PLANE_23, RIGHT_TILE + PLANE_23);
    shift_in_both(y, BUFFER_C + 1, PLANE_23 + 1, RIGHT_TILE + PLANE_23 + 1);
}

void abi_cdg_shift_word(void)
{
    cdg_shift_word(cpu.y);
}

/*
 * @card 17:4C2E cdg_column_masks
 * WHAT IT DOES: Takes a column's first tile in the top tile row, and the masks of the dots a copy moves.
 * HOW: CardCdgVramTo $3E00 plus the column's offset from CardCdgColumnsAt; CardCdgMask and CardCdgMaskRight from
 * CardCdgMasks by the column's negative in two bits.
 * WAITS: no.
 * Entry: CardCdgColumn. Exit: A CardCdgMaskRight, X its offset.
 */
void cdg_column_masks(void)
{
    uint8_t x = (uint8_t)(RD8(CGZP->column) << 1);
    Sum low = add8(RD8_IDX(COL(CCDGT->columns_at), x), 0, false);
    Sum high;

    WR8(CGZP->vram_to, low.value);
    high = add8(RD8_IDX(COL(CCDGT->columns_at), (uint8_t)(x + 1)), TILES_FROM_HIGH, low.carry);
    WR8(CGZP->vram_to_hi, high.value);
    x = (uint8_t)((((uint8_t)(RD8(CGZP->column) ^ 0xFF) + 1) & 3) << 1);
    WR8(CGZP->mask, RD8_IDX(COL(CCDGT->masks), x));
    WR8(CGZP->mask_right, RD8_IDX(COL(CCDGT->masks), (uint8_t)(x + 1)));
}

void abi_cdg_column_masks(void)
{
    cdg_column_masks();
}

/*
 * @card 17:4C55 cdg_fill_tile_row
 * WHAT IT DOES: Fills a tile row, 39 tiles, with CardCdgColor0.
 * HOW: The write address CardCdgTileAt and cdg_fill_tile 39 times.
 * WAITS: no.
 * Entry: CardCdgTileAt. Exit: X 0, Z 1.
 */
void cdg_fill_tile_row(void)
{
    aim_vdc(VDC_MAWR_REG, ADDR_OF(CGZP->tile_at));
    choose_data();
    for (uint8_t x = TILES_ACROSS; x != 0; x--) {
        CALL(0x4C70, cdg_fill_tile());
    }
}

void abi_cdg_fill_tile_row(void)
{
    cdg_fill_tile_row();
}

/*
 * @card 17:4C74 cdg_fill_tile_halves
 * WHAT IT DOES: Fills four lines of each of a tile row's 39 tiles with CardCdgColor0, keeping the other four.
 * HOW: The write and the read address both CardCdgTileAt, and cdg_fill_half_tile 39 times.
 * WAITS: no.
 * Entry: CardCdgTileAt. Exit: X 0, Z 1.
 */
void cdg_fill_tile_halves(void)
{
    aim_vdc(VDC_MAWR_REG, ADDR_OF(CGZP->tile_at));
    aim_vdc(VDC_MARR_REG, ADDR_OF(CGZP->tile_at));
    choose_data();
    for (uint8_t x = TILES_ACROSS; x != 0; x--) {
        CALL(0x4C9F, cdg_fill_half_tile());
    }
}

void abi_cdg_fill_tile_halves(void)
{
    cdg_fill_tile_halves();
}

/*
 * @card 17:4CA3 cdg_fill_half_tile
 * WHAT IT DOES: Fills the first four lines of a tile with CardCdgColor0 and writes its other four back as they are.
 * HOW: For planes 0 and 1, then 2 and 3: four words of the colour's planes, each followed by a read of the high
 * byte (the read address steps with the write); then four words read and written back.
 * WAITS: no.
 * Entry: the read and write address on the tile. Exit: A the last byte.
 */
void cdg_fill_half_tile(void)
{
    for (unsigned half = 0; half < 2; half++) {
        uint8_t value;

        for (unsigned line = 0; line < 4; line++) {
            value = RD8(CGZP->color0_planes[half * 2]);
            WR8(CVDC->data_lo, value);
            value = RD8(CGZP->color0_planes[half * 2 + 1]);
            WR8(CVDC->data_hi, value);
            (void)RD8(CVDC->data_hi);
        }
        for (unsigned line = 0; line < 4; line++) {
            value = RD8(CVDC->data_lo);
            WR8(CVDC->data_lo, value);
            value = RD8(CVDC->data_hi);
            WR8(CVDC->data_hi, value);
        }
    }
}

void abi_cdg_fill_half_tile(void)
{
    cdg_fill_half_tile();
}

/*
 * @card 17:4D6C cdg_mask_tile
 * WHAT IT DOES: Puts CardCdgColor0 into a tile's dots outside a mask, keeping the rest.
 * HOW: For each of its 16 words: the word read, the bits of Y kept and the colour's planes or'd in (0 and 1 for the
 * first eight, 2 and 3 for the last), written back.
 * WAITS: no.
 * Entry: Y the bits kept; the read and write address on the tile. Exit: A the last byte.
 */
void cdg_mask_tile(uint8_t y)
{
    for (unsigned half = 0; half < 2; half++) {
        for (unsigned line = 0; line < 8; line++) {
            uint8_t value = (uint8_t)(y & RD8(CVDC->data_lo));

            value = (uint8_t)(value | RD8(CGZP->color0_planes[half * 2]));
            WR8(CVDC->data_lo, value);
            value = (uint8_t)(y & RD8(CVDC->data_hi));
            value = (uint8_t)(value | RD8(CGZP->color0_planes[half * 2 + 1]));
            WR8(CVDC->data_hi, value);
        }
    }
}

void abi_cdg_mask_tile(void)
{
    cdg_mask_tile(cpu.y);
}
