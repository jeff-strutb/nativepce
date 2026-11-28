/*
 * The card's CD player: the two level meters.
 *
 * A sample of each channel is latched from the CD's PCM port, its size turned into 0 to 80 cells by a
 * table of thresholds, and drawn as a row of 16 tiles: whole tiles for each 8 cells, and edge tiles made
 * on the spot for the rest of the level and of the peak.
 */
#include "player.h"

enum {
    METER_STEPS = 0x80, METER_LIMIT = 0x50, METER_ROW_CELLS = 0x10, METER_ROW_FIRST = 0x05, METER_COLUMN = 0x04,
    TILE_LEVEL = 0x63, TILE_PEAK = 0x64, TILE_EMPTY = 0x65, TILE_PIXELS = 8, EDGE_TILES_HIGH = 0x30,
    BAT_PALETTE = 0x20, BAT_TILE_PAGE = 0x03, COLUMN_MASK = 0x3F
};

/*
 * @card 04:50EF player_level_meter
 * WHAT IT DOES: Samples both channels of the CD's sound and draws their level meters.
 * HOW: For channel 0 then 1: cd_pcmrd until it answers for the channel wanted; the sample's size (a negative
 * one negated) looked up in CardPlayerLevelSteps, the cells at most 80 (the peak the unlimited count);
 * player_meter_row draws row 5 or 7.
 * WAITS: until the PCM port has latched the channel wanted.
 * Entry: A (the first latch). Exit: A 0, N 0, Z 1; X, Y, C, V as the last row leaves them.
 */
/* The size of a channel's sample at CardPlayerMeterLevel as 0 to $80 cells, by the table of thresholds. */
static uint8_t level_cells(void)
{
    uint8_t at = 0;
    uint8_t cells = 0;

    do {
        uint8_t step = rd8((uint16_t)(CardPlayerLevelSteps + at));
        Sum difference;

        at++;
        difference = sub8(step, RD8(CZP->meter_level.lo), true);
        step = rd8((uint16_t)(CardPlayerLevelSteps + at));
        difference = sub8(step, RD8(CZP->meter_level.hi), difference.carry);
        if (difference.carry) {
            break;
        }
        at++;
        cells++;
    } while (cells != METER_STEPS);
    return cells;
}

void player_level_meter(uint8_t latch)
{
    WR8(CZP->meter_side, 0);
    for (;;) {
        CdPcmRead sample;
        uint8_t cells;
        uint8_t side;
        uint8_t row;

        do {
            jsr_push(0x50F4);
            sample = cd_pcmrd(latch);
            jsr_pop();
            latch = sample.more;
        } while (latch != RD8(CZP->meter_side));
        WR8(CZP->pcm_side, latch);
        WR8(CZP->meter_level.lo, sample.low);
        WR8(CZP->meter_level.hi, sample.high);
        if (sample.high >= 0x80) {
            Sum low;
            Sum high;

            WR8(CZP->meter_level.hi, (uint8_t)(sample.high ^ 0xFF));
            low = add8((uint8_t)(sample.low ^ 0xFF), 1, false);
            WR8(CZP->meter_level.lo, low.value);
            high = add8(0, RD8(CZP->meter_level.hi), low.carry);
            WR8(CZP->meter_level.hi, high.value);
        }
        cells = level_cells();
        WR8(CZP->meter_peak, cells);
        WR8(CZP->meter_level.lo, cells);
        if (cells >= METER_LIMIT) {
            WR8(CZP->meter_level.lo, METER_LIMIT);
        }
        side = RD8(CZP->pcm_side);
        row = (uint8_t)(((side ^ 0x01) << 1) + METER_ROW_FIRST);
        side = RD8(CZP->pcm_side);
        jsr_push(0x5146);
        player_meter_row(side, METER_COLUMN, row);
        jsr_pop();
        latch = (uint8_t)(RD8(CZP->meter_side) ^ 0x01);
        if (latch == 0) {
            return;
        }
        WR8(CZP->meter_side, latch);
    }
}

void abi_player_level_meter(void)
{
    player_level_meter(cpu.a);
}

/*
 * @card 04:5615 player_meter_row
 * WHAT IT DOES: Draws one meter's row of 16 cells.
 * HOW: Whole level tiles for each 8 of the level, then the edge tile for the rest of the level joined to the
 * peak's pixels; then whole peak tiles and an edge tile for the rest of the peak; empty tiles to the row's end.
 * player_meter_step takes 8 pixels off both counts for each tile.
 * WAITS: no.
 * Entry: A the side, X the column, Y the row; the level and peak. Exit: A 0 and Z 1 when the row's count is
 * done, X the edge pair; Y 0 or as left on the way.
 */
void player_meter_row(uint8_t side, uint8_t column, uint8_t row)
{
    uint8_t level;
    uint8_t peak;

    WR8(CZP->meter_edge, (uint8_t)(side << 1));
    jsr_push(0x561B);
    player_meter_address(column, row);
    jsr_pop();
    WR8(CZP->meter_cells, METER_ROW_CELLS);
    level = RD8(CZP->meter_level.lo);
    if (level != 0) {
        for (unsigned whole = level / TILE_PIXELS; whole != 0; whole--) {
            jsr_push(0x562E);
            player_meter_cell(TILE_LEVEL);
            jsr_pop();
            jsr_push(0x5631);
            player_meter_step();
            jsr_pop();
        }
        level = RD8(CZP->meter_level.lo);
        if (level != 0) {
            uint8_t edge;
            uint8_t tile;

            WR8(CZP->meter_left, level);
            peak = RD8(CZP->meter_peak);
            if (peak >= TILE_PIXELS) {
                peak = TILE_PIXELS;
            }
            WR8(CZP->meter_right, peak);
            edge = RD8(CZP->meter_edge);
            tile = rd8((uint16_t)(CardPlayerMeterEdgeTiles + edge));
            jsr_push(0x564C);
            tile = player_meter_edge_tile(tile);
            jsr_pop();
            jsr_push(0x564F);
            player_meter_cell(tile);
            jsr_pop();
            WR8(CZP->meter_level.lo, 0);
            jsr_push(0x5654);
            player_meter_step();
            jsr_pop();
        }
    }
    peak = RD8(CZP->meter_peak);
    if (peak != 0) {
        for (unsigned whole = peak / TILE_PIXELS; whole != 0; whole--) {
            jsr_push(0x5663);
            player_meter_cell(TILE_PEAK);
            jsr_pop();
            jsr_push(0x5666);
            player_meter_step();
            jsr_pop();
        }
        peak = RD8(CZP->meter_peak);
        if (peak != 0) {
            uint8_t edge;
            uint8_t tile;

            WR8(CZP->meter_right, peak);
            WR8(CZP->meter_left, 0);
            edge = RD8(CZP->meter_edge);
            tile = rd8((uint16_t)(CardPlayerMeterEdgeTiles + 1 + edge));
            jsr_push(0x5679);
            tile = player_meter_edge_tile(tile);
            jsr_pop();
            jsr_push(0x567C);
            player_meter_cell(tile);
            jsr_pop();
        }
    }
    while (RD8(CZP->meter_cells) != 0) {
        (void)RD8(CZP->meter_edge);
        jsr_push(0x5687);
        player_meter_cell(TILE_EMPTY);
        jsr_pop();
    }
}

void abi_player_meter_row(void)
{
    player_meter_row(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 04:568A player_meter_step
 * WHAT IT DOES: Takes a tile's 8 pixels off the level and the peak.
 * HOW: The level, when not 0, less 8; the peak less 8, 0 when that is negative.
 * WAITS: no.
 * Entry: nothing. Exit: A the peak's result before the floor, N and Z from it, C no borrow, V from it.
 */
void player_meter_step(void)
{
    uint8_t level = RD8(CZP->meter_level.lo);
    uint8_t peak;

    if (level != 0) {
        WR8(CZP->meter_level.lo, (uint8_t)(level - TILE_PIXELS));
    }
    peak = (uint8_t)(RD8(CZP->meter_peak) - TILE_PIXELS);
    WR8(CZP->meter_peak, peak);
    if (peak & 0x80) {
        WR8(CZP->meter_peak, 0);
    }
}

void abi_player_meter_step(void)
{
    player_meter_step();
}

/*
 * @card 04:56A3 player_meter_edge_tile
 * WHAT IT DOES: Builds the pattern of an edge tile from the pixel counts.
 * HOW: MAWR at $3000 plus the tile times 16, then player_meter_edge_rows writes its words.
 * WAITS: no.
 * Entry: A the tile, CardPlayerMeterLeft and Right the pixel counts. Exit: A the tile and N and Z from it;
 * X 0, Y 4, C 1.
 */
uint8_t player_meter_edge_tile(uint8_t tile)
{
    uint8_t shifted = tile;

    push8(tile);
    WR8(CZP->meter_plane0, 0);
    for (unsigned i = 0; i < 4; i++) {
        uint8_t out = (uint8_t)(shifted >> 7);

        shifted = (uint8_t)(shifted << 1);
        RMW8(CZP->meter_plane0, old_, (uint8_t)(old_ << 1) | out);
    }
    push8(shifted);
    select_vdc(VDC_MAWR);
    shifted = pull8();
    WR8(CVDC->data_lo, shifted);
    WR8(CVDC->data_hi, (uint8_t)(RD8(CZP->meter_plane0) + EDGE_TILES_HIGH));
    select_vdc(VDC_DATA);
    jsr_push(0x56D2);
    player_meter_edge_rows();
    jsr_pop();
    return pull8();
}

void abi_player_meter_edge_tile(void)
{
    cpu.a = player_meter_edge_tile(cpu.a);
}

/*
 * @card 04:56D4 player_meter_edge_rows
 * WHAT IT DOES: Writes an edge tile's 16 words: two planes pairs of eight equal rows.
 * HOW: Each pixel count becomes a row mask by CardPlayerMeterMasks, the second without the first's pixels;
 * for each pair of planes CardPlayerMeterPlanes picks which masks each plane takes, and the word is written
 * eight times.
 * WAITS: no.
 * Entry: the counts. Exit: A the last high byte, X 0, Y 4, C 1, N 0, Z 1.
 */
void player_meter_edge_rows(void)
{
    uint8_t count = RD8(CZP->meter_right);
    uint8_t mask = rd8((uint16_t)(CardPlayerMeterMasks + count));

    WR8(CZP->meter_right, mask);
    count = RD8(CZP->meter_left);
    mask = rd8((uint16_t)(CardPlayerMeterMasks + count));
    WR8(CZP->meter_left, mask);
    mask = (uint8_t)(mask ^ RD8(CZP->meter_right));
    WR8(CZP->meter_right, mask);
    for (unsigned pair = 0; pair < 4; pair += 2) {
        WR8(CZP->meter_plane0, 0);
        WR8(CZP->meter_plane1, 0);
        if (rd8((uint16_t)(CardPlayerMeterPlanes + pair)) != 0) {
            mask = RD8(CZP->meter_left);
            WR8(CZP->meter_plane0, mask);
        }
        if (rd8((uint16_t)(CardPlayerMeterPlanes + 1 + pair)) != 0) {
            mask = RD8(CZP->meter_left);
            WR8(CZP->meter_plane1, mask);
        }
        if (rd8((uint16_t)(CardPlayerMeterPlanes + 4 + pair)) != 0) {
            mask = RD8(CZP->meter_right);
            (void)TSB8(CZP->meter_plane0, mask);
        }
        if (rd8((uint16_t)(CardPlayerMeterPlanes + 5 + pair)) != 0) {
            mask = RD8(CZP->meter_right);
            (void)TSB8(CZP->meter_plane1, mask);
        }
        for (unsigned line = 0; line < TILE_PIXELS; line++) {
            WR8(CVDC->data_lo, RD8(CZP->meter_plane0));
            WR8(CVDC->data_hi, RD8(CZP->meter_plane1));
        }
    }
}

void abi_player_meter_edge_rows(void)
{
    player_meter_edge_rows();
}

/*
 * @card 04:5737 player_meter_cell
 * WHAT IT DOES: Writes the next cell of a meter's row.
 * HOW: The background word of tile $300 plus A in palette 2 at CardPlayerMeterAt, which goes on one; one off
 * CardPlayerMeterCells.
 * WAITS: no.
 * Entry: A the tile. Exit: A the word's high byte, N and Z from the count left, C and V from the addition.
 */
void player_meter_cell(uint8_t tile)
{
    push8(tile);
    select_vdc(VDC_MAWR);
    WR8(CVDC->data_lo, RD8(CZP->meter_at.lo));
    WR8(CVDC->data_hi, RD8(CZP->meter_at.hi));
    select_vdc(VDC_DATA);
    tile = pull8();
    WR8(CVDC->data_lo, tile);
    WR8(CVDC->data_hi, (uint8_t)((BAT_TILE_PAGE & 0x0F) | BAT_PALETTE));
    if (INC8(CZP->meter_at.lo) == 0) {
        (void)INC8(CZP->meter_at.hi);
    }
    (void)DEC8(CZP->meter_cells);
}

void abi_player_meter_cell(void)
{
    player_meter_cell(cpu.a);
}

/*
 * @card 04:576B player_meter_address
 * WHAT IT DOES: Makes the VRAM address of column X, row Y.
 * HOW: Y shifted down into a pair (times 32), the column's six bits set in the low byte.
 * WAITS: no.
 * Entry: X, Y. Exit: the address at CardPlayerMeterAt; A the column's bits; C from the last shift; N and V from
 * the low byte before the bits were set, Z from its AND with them.
 */
void player_meter_address(uint8_t column, uint8_t row)
{
    row_to_address(ADDR_OF(CZP->meter_at.lo), ADDR_OF(CZP->meter_at.hi), row);
    (void)TSB8(CZP->meter_at.lo, (uint8_t)(column & COLUMN_MASK));
}

void abi_player_meter_address(void)
{
    player_meter_address(cpu.x, cpu.y);
}
