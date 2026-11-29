/*
 * The card's CD+G player: a pack put right and its instruction run.
 *
 * The parity is a Reed-Solomon code over the field of 64 six-bit symbols: CardCdgLog and CardCdgExp turn symbols to
 * powers of alpha and back, and CardCdgTimesAlpha (and its square and cube) multiply by alpha. Logs are kept from 0
 * to 62; a sum or difference of two is brought back with an ADC or SBC of $3F or $C0. The tables' indexes are not
 * bounded: a log of 0 is $7F, and an index past a table's end reads the ROM after it, as the original does.
 */
#include "player17.h"

enum {
    TAKING_BIT = 0x01, CDG_COMMAND = 0x09, LIST_END_BIT = 0x80, INSTRUCTION_BYTES = 3,
    COLOR_BITS = 0x0F, PLANE_BYTES = 4, TILE_ROWS = 8, VDC_MAWR_REG = 0, VDC_DATA_REG = 2,
    TILES_IN_VRAM_HIGH = 0x3E, SCREEN_ROWS = 0x1C, SCREEN_COLUMNS = 0x27,
    PACK_SYMBOLS = 24, SYMBOL_BITS = 0x3F, LOG_SPAN = 0x3F, LOG_WRAP = 0xC0, LAST_PLACE_AND_ONE = 0x18,
    CD_SUBCODE_IRQ = 0x10, RING_SLOTS_MASK = 0x3F, RING_LOW = 0xD0, RING_HIGH = 0x24, GROUP_BYTES = 0x60,
    NEWEST_GROUP = 0xC0, WINDOW_KEPT = 0xC0, Q_BYTES = 12, Q_CHECKED = 10, Q_BIT = 0x40, CRC_HIGH_TAPS = 0x10,
    CRC_LOW_TAPS = 0x21, Q_ADDRESS_NOT_PLACE = 0x02, PACKS_OF_GROUP = 0x03, PACK_STRIDE = 0x18
};

/* The ROM tables of the field, read at an index as LDA table,X does. */
static uint8_t times_alpha(uint8_t x)
{
    return RD8_IDX(COL(CCDGT->times_alpha), x);
}

static uint8_t log_of(uint8_t x)
{
    return RD8_IDX(COL(CCDGT->log), x);
}

static uint8_t exp_of(uint8_t x)
{
    return RD8_IDX(COL(CCDGT->exp), x);
}

/* A table's byte, then a byte of zero page EORed with it, read in that order. */
static uint8_t exp_xor(uint8_t x, uint16_t at)
{
    uint8_t value = exp_of(x);

    return (uint8_t)(value ^ rd8(at));
}

static uint8_t times_xor(uint8_t x, uint16_t at)
{
    uint8_t value = times_alpha(x);

    return (uint8_t)(value ^ rd8(at));
}

/* A symbol of the pack by its place, as zp,X reaches it: the place wraps in the page. */
static uint16_t pack_at(uint8_t place)
{
    return zp_at((uint8_t)(COL(CGZP->pack) + place));
}

/* A difference of logs brought back into 0 to 62: SBC #$C0 after a SEC and SBC that left it negative. */
static uint8_t log_difference(uint8_t a, uint8_t b)
{
    Sum r = sub8(a, b, true);

    if ((r.value & 0x80) != 0) {
        r = sub8(r.value, LOG_WRAP, r.carry);
    }
    return r.value;
}

/* CMP #$3F and BMI: from $3F on (as a signed compare), SBC #$3F with the compare's carry. */
static uint8_t log_wrapped(uint8_t a)
{
    if (((uint8_t)(a - LOG_SPAN) & 0x80) != 0) {
        return a;
    }
    return sub8(a, LOG_SPAN, a >= LOG_SPAN).value;
}

/* EOR #$FF, CLC, ADC #$18: 23 less a locator's log, the place of the symbol it names. */
static uint8_t place_of(uint8_t log)
{
    return (uint8_t)((log ^ 0xFF) + LAST_PLACE_AND_ONE);
}

/* The pack's symbols weighted by the powers of a multiplier, by Horner's rule: the first symbol multiplied 23 times. */
static uint8_t weighted_syndrome(uint16_t times)
{
    uint8_t x = RD8(CGZP->pack[0]);
    uint8_t a = x;

    for (uint8_t i = 1; i < PACK_SYMBOLS; i++) {
        a = RD8_IDX(times, x);
        a = (uint8_t)(a ^ RD8(CGZP->pack[i]));
        x = a;
    }
    return (uint8_t)(a & SYMBOL_BITS);
}

/*
 * @card 17:42C2 cdg_decode_pack
 * WHAT IT DOES: Decodes the next pack of the subcode, if there is one, and runs its CD+G instruction.
 * HOW: Only while CardCdgTaking. cdg_next_pack into CardCdgPack (none: done); cdg_unscramble and cdg_correct_pack;
 * then for command 9 and an instruction not 0, CardCdgInstructions is looked through to $FF and, where the number
 * is the pack's instruction, cdg_run_instruction.
 * WAITS: no.
 * Entry: nothing. Exit: as the path leaves them.
 */
void cdg_decode_pack(void)
{
    bool none;

    if ((RD8(CGZP->taking) & TAKING_BIT) == 0) {
        return;
    }
    WR8(CGZP->pack_to[0], (uint8_t)COL(CGZP->pack));
    WR8(CGZP->pack_to_hi, (uint8_t)(COL(CGZP->pack) >> 8));
    CALL(0x42D0, none = cdg_next_pack());
    if (none) {
        return;
    }
    CALL(0x42D5, cdg_unscramble());
    CALL(0x42D8, cdg_correct_pack());
    if (RD8(CGZP->pack[0]) != CDG_COMMAND) {
        return;
    }
    if (RD8(CGZP->pack[1]) == 0) {
        return;
    }
    for (uint8_t y = 0;; y = (uint8_t)(y + INSTRUCTION_BYTES)) {
        uint8_t number = RD8_IDX(COL(CCDGT->instructions), y);

        if ((number & LIST_END_BIT) != 0) {
            return;
        }
        if (number == RD8(CGZP->pack[1])) {
            CALL(0x42EF, cdg_run_instruction(y));
            return;
        }
    }
}

void abi_cdg_decode_pack(void)
{
    cdg_decode_pack();
}

/* One swap of cdg_unscramble: the first symbol's value held in Y while the second's is stored over it. */
static void swap_symbols(uint8_t first, uint8_t second)
{
    uint8_t held = RD8(CGZP->pack[first]);
    uint8_t value = RD8(CGZP->pack[second]);

    WR8(CGZP->pack[first], value);
    WR8(CGZP->pack[second], held);
}

/*
 * @card 17:42F7 cdg_unscramble
 * WHAT IT DOES: Puts back the three symbols of the pack that the disc's interleave moved.
 * HOW: Symbols 1 and 18, 2 and 5, and 3 and 23 swapped.
 * WAITS: no.
 * Entry: nothing. Exit: A and Y the old symbol 3.
 */
void cdg_unscramble(void)
{
    swap_symbols(1, 18);
    swap_symbols(2, 5);
    swap_symbols(3, 23);
}

void abi_cdg_unscramble(void)
{
    cdg_unscramble();
}

/*
 * @card 17:4316 cdg_run_instruction
 * WHAT IT DOES: Runs the routine of a CD+G instruction.
 * HOW: Its word from the entry of CardCdgInstructions at Y into CardCdgHandler, and a JMP through it: the C
 * dispatches on the word, low byte read first; the table is the card's ROM, so its last entry ($448A, tile block
 * XOR) is the default.
 * WAITS: as the routine.
 * Entry: Y the entry's offset. Exit: as the routine.
 */
void cdg_run_instruction(uint8_t y)
{
    uint8_t low = RD8_IDX(COL(CCDGT->instructions), (uint8_t)(y + 1));
    uint8_t high;
    uint16_t routine;

    WR8(CGZP->handler, low);
    high = RD8_IDX(COL(CCDGT->instructions), (uint8_t)(y + 2));
    WR8(CGZP->handler_hi, high);
    low = RD8(CGZP->handler);
    high = RD8(CGZP->handler_hi);
    routine = (uint16_t)(low | (high << 8));
    switch (routine) {
    case 0x43EA:
        cdg_memory_preset();
        break;
    case 0x4402:
        cdg_border_preset();
        break;
    case 0x4446:
        cdg_tile_block();
        break;
    case 0x44B6:
        cdg_scroll_preset();
        break;
    case 0x44BE:
        cdg_scroll_copy();
        break;
    case 0x440B:
        cdg_load_colors_low();
        break;
    case 0x4442:
        cdg_load_colors_high();
        break;
    default:
        cdg_tile_block_xor();
        break;
    }
}

void abi_cdg_run_instruction(void)
{
    cdg_run_instruction(cpu.y);
}

/*
 * @card 17:4323 cdg_fill_screen
 * WHAT IT DOES: Fills the picture's tiles with one colour.
 * HOW: The colour's low four bits to CardCdgColor0, cdg_color_planes; the VRAM write address $3E00, the first
 * tile's (chosen through CardVdcReg with ST0), and cdg_fill_tile 28 times 39 times.
 * WAITS: no.
 * Entry: A the colour. Exit: X 0, Y 0, Z 1.
 */
void cdg_fill_screen(uint8_t color)
{
    WR8(CGZP->color0, (uint8_t)(color & COLOR_BITS));
    CALL(0x432A, (void)cdg_color_planes());
    WR8(CZP->vdc_reg, VDC_MAWR_REG);
    st0(VDC_MAWR_REG);
    st1(0);
    st2(TILES_IN_VRAM_HIGH);
    WR8(CZP->vdc_reg, VDC_DATA_REG);
    st0(VDC_DATA_REG);
    for (unsigned row = 0; row < SCREEN_ROWS; row++) {
        for (unsigned column = 0; column < SCREEN_COLUMNS; column++) {
            CALL(0x4342, cdg_fill_tile());
        }
    }
}

void abi_cdg_fill_screen(void)
{
    cdg_fill_screen(cpu.a);
}

/*
 * @card 17:4349 cdg_fill_tile
 * WHAT IT DOES: Writes one tile of CardCdgColor0 to VRAM.
 * HOW: Eight words of its planes 0 and 1, then eight of planes 2 and 3, each byte read for each write.
 * WAITS: no.
 * Entry: the VDC's data register chosen. Exit: A plane 3's byte.
 */
void cdg_fill_tile(void)
{
    for (unsigned half = 0; half < 2; half++) {
        for (unsigned row = 0; row < TILE_ROWS; row++) {
            uint8_t value = RD8(CGZP->color0_planes[half * 2]);

            WR8(CVDC->data_lo, value);
            value = RD8(CGZP->color0_planes[half * 2 + 1]);
            WR8(CVDC->data_hi, value);
        }
    }
}

void abi_cdg_fill_tile(void)
{
    cdg_fill_tile();
}

/*
 * @card 17:43EA cdg_memory_preset
 * WHAT IT DOES: The CD+G instruction 1, memory preset: clears the picture to one colour.
 * HOW: Only when the pack's repeat count (symbol 5) is 0: cdg_fill_screen with symbol 4's colour, cdg_make_map and
 * cdg_scroll_home; the shifts and scrolls the scroll routines keep, cleared.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: A 0 (the repeat count) or as cdg_scroll_home.
 */
void cdg_memory_preset(void)
{
    uint8_t color;

    if (RD8(CGZP->pack[5]) != 0) {
        return;
    }
    color = RD8(CGZP->pack[4]);
    CALL(0x43F3, cdg_fill_screen(color));
    CALL(0x43F6, cdg_make_map());
    CALL(0x43F9, cdg_scroll_home());
    WR8(CGZP->column_shift, 0);
    WR8(CGZP->row_shift, 0);
    WR8(CGZP->scrolled_x, 0);
    WR8(CGZP->scrolled_y, 0);
}

void abi_cdg_memory_preset(void)
{
    cdg_memory_preset();
}

/*
 * @card 17:477D cdg_color_planes
 * WHAT IT DOES: Makes the plane bytes of the two colours, CardCdgColor0 and CardCdgColor1.
 * HOW: Each colour's low four bits times four index CardCdgColorPlanes; its four bytes go to CardCdgColor0Planes or
 * CardCdgColor1Planes.
 * WAITS: no.
 * Entry: nothing. Exit: A the last plane byte, CardCdgColor1's plane 3 (cdg_column_mask_fill ANDs it into plane 0),
 * X its offset.
 */
uint8_t cdg_color_planes(void)
{
    uint8_t x = (uint8_t)((RD8(CGZP->color0) & COLOR_BITS) << 2);
    uint8_t value = 0;

    for (uint8_t i = 0; i < PLANE_BYTES; i++) {
        value = RD8_IDX(COL(CCDGT->color_planes), (uint8_t)(x + i));
        WR8(CGZP->color0_planes[i], value);
    }
    x = (uint8_t)((RD8(CGZP->color1) & COLOR_BITS) << 2);
    for (uint8_t i = 0; i < PLANE_BYTES; i++) {
        value = RD8_IDX(COL(CCDGT->color_planes), (uint8_t)(x + i));
        WR8(CGZP->color1_planes[i], value);
    }
    return value;
}

void abi_cdg_color_planes(void)
{
    cpu.a = cdg_color_planes();
}

/* A symbol of the pack put right: the value at its place read, the correction read, their sum written. */
static void correct_at(uint8_t place, uint16_t correction)
{
    uint8_t value = rd8(pack_at(place));

    value = (uint8_t)(value ^ rd8(correction));
    wr8(pack_at(place), value);
}

/* From $52B2: the Q parity's check of the first four symbols, which puts one of the first two right. */
static void check_q(void)
{
    uint8_t a = RD8(CGZP->pack[0]);
    uint8_t x;

    a = (uint8_t)(a ^ RD8(CGZP->pack[1]));
    a = (uint8_t)(a ^ RD8(CGZP->pack[2]));
    a = (uint8_t)(a ^ RD8(CGZP->pack[3]));
    WR8(CGZP->q_sum, a);
    WR8(CGZP->q_sum_log, log_of(a));
    x = RD8(CGZP->pack[0]);
    for (uint8_t i = 1; i < 4; i++) {
        a = times_xor(x, ADDR_OF(CGZP->pack[i]));
        x = a;
    }
    WR8(CGZP->q_weighted, a);
    a = log_of(a);
    WR8(CGZP->q_weighted_log, a);
    a = log_difference(a, RD8(CGZP->q_sum_log));
    if (a == 3) {
        correct_at(0, ADDR_OF(CGZP->q_sum));
    } else if (a == 2) {
        correct_at(1, ADDR_OF(CGZP->q_sum));
    }
}

/* From $51DC: one wrong symbol; its place from the logs of S2 over S1, put right by S0. */
static void correct_one(void)
{
    uint8_t a = RD8(CGZP->syndrome_logs[2]);
    Sum r = sub8(a, RD8(CGZP->syndrome_logs[1]), true);

    a = r.value;
    if ((a & 0x80) != 0) {
        r = sub8(a, LOG_WRAP, r.carry);
        a = r.value;
        if ((a & 0x80) != 0) {
            return;
        }
    }
    a = place_of(a);
    if ((a & 0x80) != 0) {
        return;
    }
    correct_at(a, ADDR_OF(CGZP->syndromes[0]));
}

/* From $51F8: two wrong symbols; the locator's roots from CardCdgRootLogs, the values checked against S1. */
static void correct_two(void)
{
    uint8_t a;
    uint8_t x;
    Sum s;

    for (uint8_t i = 0; i < 3; i++) {
        WR8(CGZP->error_term_logs[i], log_of(RD8(CGZP->error_terms[i])));
    }
    a = RD8(CGZP->error_term_logs[1]);
    a = log_difference(a, RD8(CGZP->error_term_logs[0]));
    WR8(CGZP->ratio_log, a);
    WR8(CGZP->ratio, exp_of(a));
    a = RD8(CGZP->error_term_logs[2]);
    a = log_difference(a, RD8(CGZP->error_term_logs[1]));
    a = (uint8_t)(a + RD8(CGZP->error_term_logs[0]));
    a = log_wrapped(a);
    a = log_difference(a, RD8(CGZP->error_term_logs[1]));
    a = RD8_IDX(COL(CCDGT->root_logs), a);
    a = (uint8_t)(a + RD8(CGZP->ratio_log));
    a = log_wrapped(a);
    WR8(CGZP->first_error_log, a);
    a = exp_xor(a, ADDR_OF(CGZP->ratio));
    WR8(CGZP->second_error_log, log_of(a));
    a = RD8(CGZP->first_error_log);
    s = add8(a, RD8(CGZP->syndrome_logs[0]), false);
    a = exp_xor(s.value, ADDR_OF(CGZP->syndromes[1]));
    a = log_of(a);
    a = log_difference(a, RD8(CGZP->ratio_log));
    a = exp_of(a);
    WR8(CGZP->second_error, a);
    a = (uint8_t)(a ^ RD8(CGZP->syndromes[0]));
    WR8(CGZP->first_error, a);
    a = log_of(a);
    s = add8(a, RD8(CGZP->first_error_log), false);
    WR8(CGZP->product, exp_of(s.value));
    a = RD8(CGZP->second_error);
    a = log_of(a);
    s = add8(a, RD8(CGZP->second_error_log), false);
    a = exp_xor(s.value, ADDR_OF(CGZP->product));
    if (a != RD8(CGZP->syndromes[1])) {
        return;
    }
    x = place_of(RD8(CGZP->first_error_log));
    if ((x & 0x80) != 0) {
        return;
    }
    correct_at(x, ADDR_OF(CGZP->first_error));
    x = place_of(RD8(CGZP->second_error_log));
    if ((x & 0x80) != 0) {
        return;
    }
    correct_at(x, ADDR_OF(CGZP->second_error));
}

/*
 * @card 17:4F8E cdg_correct_pack
 * WHAT IT DOES: Puts right up to two wrong symbols of the pack by its P parity, then one of its first two by its Q
 * parity.
 * HOW: The four syndromes: the plain sum of the 24 symbols, and their sums weighted by the powers of alpha, alpha
 * squared and alpha cubed (Horner's rule through CardCdgTimesAlpha, CardCdgTimesAlpha2 and CardCdgTimesAlpha3).
 * All 0: no error. Else their logs, and the three error terms S1 S1 + S0 S2, S1 S2 + S0 S3, S2 S2 + S1 S3. All 0:
 * one error, at 23 less log S2 over S1, put right by S0. Else two: their locators' logs from the terms (a root of
 * y y + y = c through CardCdgRootLogs), and their values; if they give back S1, each in place is put right. Then
 * the Q check: the sum of the first four symbols and their sum weighted by alpha; the log of the second over the
 * first, 3 or 2, puts symbol 0 or 1 right. Every carry is as the ADCs and SBCs chain it: the ASL before an ADC
 * gives it bit 7 of a log.
 * WAITS: no.
 * Entry: the pack in CardCdgPack. Exit: as the Q check's last step.
 */
void cdg_correct_pack(void)
{
    uint8_t a = RD8(CGZP->pack[0]);
    uint8_t s3;
    uint8_t x;
    bool carry;
    Sum s;

    for (uint8_t i = 1; i < PACK_SYMBOLS; i++) {
        a = (uint8_t)(a ^ RD8(CGZP->pack[i]));
    }
    WR8(CGZP->syndromes[0], (uint8_t)(a & SYMBOL_BITS));
    WR8(CGZP->syndromes[1], weighted_syndrome(COL(CCDGT->times_alpha)));
    WR8(CGZP->syndromes[2], weighted_syndrome(COL(CCDGT->times_alpha2)));
    s3 = weighted_syndrome(COL(CCDGT->times_alpha3));
    WR8(CGZP->syndromes[3], s3);
    a = (uint8_t)(s3 | RD8(CGZP->syndromes[0]));
    a = (uint8_t)(a | RD8(CGZP->syndromes[1]));
    a = (uint8_t)(a | RD8(CGZP->syndromes[2]));
    if (a == 0) {
        check_q();
        return;
    }
    for (uint8_t i = 0; i < 4; i++) {
        WR8(CGZP->syndrome_logs[i], log_of(RD8(CGZP->syndromes[i])));
    }
    a = RD8(CGZP->syndrome_logs[1]);
    carry = (a & 0x80) != 0;
    WR8(CGZP->product, exp_of((uint8_t)(a << 1)));
    a = RD8(CGZP->syndrome_logs[0]);
    s = add8(a, RD8(CGZP->syndrome_logs[2]), carry);
    WR8(CGZP->error_terms[0], exp_xor(s.value, ADDR_OF(CGZP->product)));
    a = RD8(CGZP->syndrome_logs[1]);
    s = add8(a, RD8(CGZP->syndrome_logs[2]), s.carry);
    WR8(CGZP->product, exp_of(s.value));
    a = RD8(CGZP->syndrome_logs[0]);
    s = add8(a, RD8(CGZP->syndrome_logs[3]), s.carry);
    WR8(CGZP->error_terms[1], exp_xor(s.value, ADDR_OF(CGZP->product)));
    a = RD8(CGZP->syndrome_logs[2]);
    carry = (a & 0x80) != 0;
    WR8(CGZP->product, exp_of((uint8_t)(a << 1)));
    a = RD8(CGZP->syndrome_logs[1]);
    s = add8(a, RD8(CGZP->syndrome_logs[3]), carry);
    x = exp_xor(s.value, ADDR_OF(CGZP->product));
    WR8(CGZP->error_terms[2], x);
    a = (uint8_t)(x | RD8(CGZP->error_terms[0]));
    a = (uint8_t)(a | RD8(CGZP->error_terms[1]));
    if (a == 0) {
        correct_one();
    } else {
        correct_two();
    }
    check_q();
}

void abi_cdg_correct_pack(void)
{
    cdg_correct_pack();
}
