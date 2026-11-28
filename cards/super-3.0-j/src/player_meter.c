/*
 * The card's CD player: the two level meters.
 *
 * A sample of each channel is latched from the CD's PCM port, its size turned into 0 to 80 cells by a
 * table of thresholds, and drawn as a row of 16 tiles: whole tiles for each 8 cells, and edge tiles made
 * on the spot for the rest of the level and of the peak.
 */
#include "player.h"

enum {
    VDC_MAWR = 0, VDC_DATA = 2, METER_STEPS = 0x80, METER_LIMIT = 0x50, METER_ROW_CELLS = 0x10,
    METER_ROW_FIRST = 0x05, METER_COLUMN = 0x04, TILE_LEVEL = 0x63, TILE_PEAK = 0x64, TILE_EMPTY = 0x65,
    TILE_PIXELS = 8, EDGE_TILES_HIGH = 0x30, BAT_PALETTE = 0x20, BAT_TILE_PAGE = 0x03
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
Regs player_level_meter(Regs r)
{
    WR8(CZP->meter_side, 0);
    for (;;) {
        do {
            CdPcmRead sample;

            jsr_push(0x50F4);
            sample = cd_pcmrd(r.a);
            jsr_pop();
            r.x = sample.low;
            r.y = sample.high;
            lda(&r, sample.more);
            r.c = false;
            compare(&r, r.a, RD8(CZP->meter_side));
        } while (!r.z);
        WR8(CZP->pcm_side, r.a);
        WR8(CZP->meter_level.lo, r.x);
        WR8(CZP->meter_level.hi, r.y);
        lda(&r, r.y);
        compare(&r, r.a, 0x80);
        if (r.c) {
            lda(&r, (uint8_t)(r.a ^ 0xFF));
            WR8(CZP->meter_level.hi, r.a);
            lda(&r, r.x);
            lda(&r, (uint8_t)(r.a ^ 0xFF));
            r.c = false;
            adc(&r, 1);
            WR8(CZP->meter_level.lo, r.a);
            r.a = 0;
            adc(&r, RD8(CZP->meter_level.hi));
            WR8(CZP->meter_level.hi, r.a);
        }
        ldy(&r, 0);
        ldx(&r, 0);
        do {
            lda(&r, rd8((uint16_t)(CardPlayerLevelSteps + r.y)));
            ldy(&r, (uint8_t)(r.y + 1));
            r.c = true;
            sbc(&r, RD8(CZP->meter_level.lo));
            lda(&r, rd8((uint16_t)(CardPlayerLevelSteps + r.y)));
            sbc(&r, RD8(CZP->meter_level.hi));
            if (r.c) {
                break;
            }
            ldy(&r, (uint8_t)(r.y + 1));
            ldx(&r, (uint8_t)(r.x + 1));
            compare(&r, r.x, METER_STEPS);
        } while (!r.z);
        WR8(CZP->meter_peak, r.x);
        WR8(CZP->meter_level.lo, r.x);
        compare(&r, r.x, METER_LIMIT);
        if (r.c) {
            lda(&r, METER_LIMIT);
            WR8(CZP->meter_level.lo, r.a);
        }
        ldx(&r, METER_COLUMN);
        lda(&r, RD8(CZP->pcm_side));
        lda(&r, (uint8_t)(r.a ^ 0x01));
        asl_a(&r);
        r.c = false;
        adc(&r, METER_ROW_FIRST);
        ldy(&r, r.a);
        lda(&r, RD8(CZP->pcm_side));
        jsr_push(0x5146);
        r = player_meter_row(r);
        jsr_pop();
        lda(&r, RD8(CZP->meter_side));
        lda(&r, (uint8_t)(r.a ^ 0x01));
        if (r.z) {
            return r;
        }
        WR8(CZP->meter_side, r.a);
    }
}

PLAYER_ABI(player_level_meter)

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
Regs player_meter_row(Regs r)
{
    asl_a(&r);
    WR8(CZP->meter_edge, r.a);
    jsr_push(0x561B);
    r = player_meter_address(r);
    jsr_pop();
    lda(&r, METER_ROW_CELLS);
    WR8(CZP->meter_cells, r.a);
    lda(&r, RD8(CZP->meter_level.lo));
    if (!r.z) {
        lsr_a(&r);
        lsr_a(&r);
        lsr_a(&r);
        ldy(&r, r.a);
        while (!r.z) {
            lda(&r, TILE_LEVEL);
            jsr_push(0x562E);
            r = player_meter_cell(r);
            jsr_pop();
            jsr_push(0x5631);
            r = player_meter_step(r);
            jsr_pop();
            ldy(&r, (uint8_t)(r.y - 1));
        }
        lda(&r, RD8(CZP->meter_level.lo));
        if (!r.z) {
            WR8(CZP->meter_left, r.a);
            lda(&r, RD8(CZP->meter_peak));
            compare(&r, r.a, TILE_PIXELS);
            if (r.c) {
                lda(&r, TILE_PIXELS);
            }
            WR8(CZP->meter_right, r.a);
            ldx(&r, RD8(CZP->meter_edge));
            lda(&r, rd8((uint16_t)(CardPlayerMeterEdgeTiles + r.x)));
            jsr_push(0x564C);
            r = player_meter_edge_tile(r);
            jsr_pop();
            jsr_push(0x564F);
            r = player_meter_cell(r);
            jsr_pop();
            WR8(CZP->meter_level.lo, 0);
            jsr_push(0x5654);
            r = player_meter_step(r);
            jsr_pop();
        }
    }
    lda(&r, RD8(CZP->meter_peak));
    if (!r.z) {
        lsr_a(&r);
        lsr_a(&r);
        lsr_a(&r);
        ldy(&r, r.a);
        while (!r.z) {
            lda(&r, TILE_PEAK);
            jsr_push(0x5663);
            r = player_meter_cell(r);
            jsr_pop();
            jsr_push(0x5666);
            r = player_meter_step(r);
            jsr_pop();
            ldy(&r, (uint8_t)(r.y - 1));
        }
        lda(&r, RD8(CZP->meter_peak));
        if (!r.z) {
            WR8(CZP->meter_right, r.a);
            WR8(CZP->meter_left, 0);
            ldx(&r, RD8(CZP->meter_edge));
            lda(&r, rd8((uint16_t)(CardPlayerMeterEdgeTiles + 1 + r.x)));
            jsr_push(0x5679);
            r = player_meter_edge_tile(r);
            jsr_pop();
            jsr_push(0x567C);
            r = player_meter_cell(r);
            jsr_pop();
        }
    }
    for (;;) {
        lda(&r, RD8(CZP->meter_cells));
        if (r.z) {
            return r;
        }
        ldx(&r, RD8(CZP->meter_edge));
        lda(&r, TILE_EMPTY);
        jsr_push(0x5687);
        r = player_meter_cell(r);
        jsr_pop();
    }
}

PLAYER_ABI(player_meter_row)

/*
 * @card 04:568A player_meter_step
 * WHAT IT DOES: Takes a tile's 8 pixels off the level and the peak.
 * HOW: The level, when not 0, less 8; the peak less 8, 0 when that is negative.
 * WAITS: no.
 * Entry: nothing. Exit: A the peak's result before the floor, N and Z from it, C no borrow, V from it.
 */
Regs player_meter_step(Regs r)
{
    lda(&r, RD8(CZP->meter_level.lo));
    if (!r.z) {
        r.c = true;
        sbc(&r, TILE_PIXELS);
        WR8(CZP->meter_level.lo, r.a);
    }
    lda(&r, RD8(CZP->meter_peak));
    r.c = true;
    sbc(&r, TILE_PIXELS);
    WR8(CZP->meter_peak, r.a);
    if (r.n) {
        WR8(CZP->meter_peak, 0);
    }
    return r;
}

PLAYER_ABI(player_meter_step)

/*
 * @card 04:56A3 player_meter_edge_tile
 * WHAT IT DOES: Builds the pattern of an edge tile from the pixel counts.
 * HOW: MAWR at $3000 plus the tile times 16, then player_meter_edge_rows writes its words.
 * WAITS: no.
 * Entry: A the tile, CardPlayerMeterLeft and Right the pixel counts. Exit: A the tile and N and Z from it;
 * X 0, Y 4, C 1.
 */
Regs player_meter_edge_tile(Regs r)
{
    pha(&r);
    WR8(CZP->meter_plane0, 0);
    for (unsigned i = 0; i < 4; i++) {
        asl_a(&r);
        {
            uint8_t carried = r.c ? 0x01 : 0;
            uint8_t held;

            RMW8(CZP->meter_plane0, old_, (uint8_t)((held = old_) << 1) | carried);
            r.c = (held & 0x80) != 0;
        }
    }
    pha(&r);
    select_vdc(&r, VDC_MAWR);
    pla(&r);
    r.c = false;
    adc(&r, 0);
    WR8(CVDC->data_lo, r.a);
    lda(&r, RD8(CZP->meter_plane0));
    adc(&r, EDGE_TILES_HIGH);
    WR8(CVDC->data_hi, r.a);
    select_vdc(&r, VDC_DATA);
    jsr_push(0x56D2);
    r = player_meter_edge_rows(r);
    jsr_pop();
    pla(&r);
    return r;
}

PLAYER_ABI(player_meter_edge_tile)

/*
 * @card 04:56D4 player_meter_edge_rows
 * WHAT IT DOES: Writes an edge tile's 16 words: two planes pairs of eight equal rows.
 * HOW: Each pixel count becomes a row mask by CardPlayerMeterMasks, the second without the first's pixels;
 * for each pair of planes CardPlayerMeterPlanes picks which masks each plane takes, and the word is written
 * eight times.
 * WAITS: no.
 * Entry: the counts. Exit: A the last high byte, X 0, Y 4, C 1, N 0, Z 1.
 */
Regs player_meter_edge_rows(Regs r)
{
    ldx(&r, RD8(CZP->meter_right));
    lda(&r, rd8((uint16_t)(CardPlayerMeterMasks + r.x)));
    WR8(CZP->meter_right, r.a);
    ldx(&r, RD8(CZP->meter_left));
    lda(&r, rd8((uint16_t)(CardPlayerMeterMasks + r.x)));
    WR8(CZP->meter_left, r.a);
    lda(&r, (uint8_t)(r.a ^ RD8(CZP->meter_right)));
    WR8(CZP->meter_right, r.a);
    ldy(&r, 0);
    do {
        WR8(CZP->meter_plane0, 0);
        WR8(CZP->meter_plane1, 0);
        lda(&r, rd8((uint16_t)(CardPlayerMeterPlanes + r.y)));
        if (!r.z) {
            lda(&r, RD8(CZP->meter_left));
            WR8(CZP->meter_plane0, r.a);
        }
        lda(&r, rd8((uint16_t)(CardPlayerMeterPlanes + 1 + r.y)));
        if (!r.z) {
            lda(&r, RD8(CZP->meter_left));
            WR8(CZP->meter_plane1, r.a);
        }
        lda(&r, rd8((uint16_t)(CardPlayerMeterPlanes + 4 + r.y)));
        if (!r.z) {
            lda(&r, RD8(CZP->meter_right));
            bit_flags(&r, r.a, TSB8(CZP->meter_plane0, r.a));
        }
        lda(&r, rd8((uint16_t)(CardPlayerMeterPlanes + 5 + r.y)));
        if (!r.z) {
            lda(&r, RD8(CZP->meter_right));
            bit_flags(&r, r.a, TSB8(CZP->meter_plane1, r.a));
        }
        ldx(&r, TILE_PIXELS);
        do {
            lda(&r, RD8(CZP->meter_plane0));
            WR8(CVDC->data_lo, r.a);
            lda(&r, RD8(CZP->meter_plane1));
            WR8(CVDC->data_hi, r.a);
            ldx(&r, (uint8_t)(r.x - 1));
        } while (!r.z);
        ldy(&r, (uint8_t)(r.y + 1));
        ldy(&r, (uint8_t)(r.y + 1));
        compare(&r, r.y, 4);
    } while (!r.z);
    return r;
}

PLAYER_ABI(player_meter_edge_rows)

/*
 * @card 04:5737 player_meter_cell
 * WHAT IT DOES: Writes the next cell of a meter's row.
 * HOW: The background word of tile $300 plus A in palette 2 at CardPlayerMeterAt, which goes on one; one off
 * CardPlayerMeterCells.
 * WAITS: no.
 * Entry: A the tile. Exit: A the word's high byte, N and Z from the count left, C and V from the addition.
 */
Regs player_meter_cell(Regs r)
{
    pha(&r);
    select_vdc(&r, VDC_MAWR);
    lda(&r, RD8(CZP->meter_at.lo));
    WR8(CVDC->data_lo, r.a);
    lda(&r, RD8(CZP->meter_at.hi));
    WR8(CVDC->data_hi, r.a);
    select_vdc(&r, VDC_DATA);
    pla(&r);
    r.c = false;
    adc(&r, 0);
    WR8(CVDC->data_lo, r.a);
    lda(&r, BAT_TILE_PAGE);
    adc(&r, 0);
    lda(&r, (uint8_t)(r.a & 0x0F));
    lda(&r, (uint8_t)(r.a | BAT_PALETTE));
    WR8(CVDC->data_hi, r.a);
    set_nz(&r, INC8(CZP->meter_at.lo));
    if (r.z) {
        set_nz(&r, INC8(CZP->meter_at.hi));
    }
    set_nz(&r, DEC8(CZP->meter_cells));
    return r;
}

PLAYER_ABI(player_meter_cell)

/*
 * @card 04:576B player_meter_address
 * WHAT IT DOES: Makes the VRAM address of column X, row Y.
 * HOW: Y shifted down into a pair (times 32), the column's six bits set in the low byte.
 * WAITS: no.
 * Entry: X, Y. Exit: the address at CardPlayerMeterAt; A the column's bits; C from the last shift; N and V from
 * the low byte before the bits were set, Z from its AND with them.
 */
Regs player_meter_address(Regs r)
{
    WR8(CZP->meter_at.lo, 0);
    WR8(CZP->meter_at.hi, r.y);
    for (unsigned i = 0; i < 3; i++) {
        uint8_t held;
        uint8_t carried;

        RMW8(CZP->meter_at.hi, old_, (held = old_) >> 1);
        carried = (held & 0x01) != 0 ? 0x80 : 0;
        RMW8(CZP->meter_at.lo, old_, ((held = old_) >> 1) | carried);
        r.c = (held & 0x01) != 0;
    }
    lda(&r, r.x);
    lda(&r, (uint8_t)(r.a & 0x3F));
    bit_flags(&r, r.a, TSB8(CZP->meter_at.lo, r.a));
    return r;
}

PLAYER_ABI(player_meter_address)
