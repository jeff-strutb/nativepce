/*
 * The card's CD+G player: the subcode, from the CD unit's port into the ring and out of it into packs.
 *
 * The CD interrupt keeps the 96 bytes after each sync as a group and stores it in a ring of 64 slots. The main loop
 * takes a group at a time into the newest place of a window of three; the Q subchannel (bit 6 of each byte) is
 * kept where its CRC holds, and the four packs of 24 six-bit symbols are deinterleaved across the window, each
 * symbol from a group 24 bytes on from the one before.
 */
#include "player17.h"

enum {
    CD_SUBCODE_READY = 0x10, CD_SUBCODE_IRQ = 0x10, SUBCODE_SYNC = 0x80, GROUP_LAST = 0x5F, GROUP_BYTES = 0x60,
    RING_SLOTS_MASK = 0x3F, RING_LOW = 0xD0, RING_HIGH = 0x24, NEWEST_GROUP = 0xC0, WINDOW_KEPT = 0xC0,
    PACK_SYMBOLS = 24, SYMBOL_BITS = 0x3F, Q_BYTES = 12, Q_CHECKED = 10, Q_BIT = 0x40, CRC_HIGH_TAPS = 0x10,
    CRC_LOW_TAPS = 0x21, Q_ADDRESS_NOT_PLACE = 0x02, PACKS_OF_GROUP = 0x03, PACK_STRIDE = 0x18
};

/*
 * @card 17:54BB cdg_subcode_stop
 * WHAT IT DOES: Stops the CD unit's interrupts and empties the ring.
 * HOW: The subcode port read (a byte waiting is taken), the unit's interrupt control 0; then cdg_ring_reset, which
 * it runs into.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_ring_reset; A the byte read.
 */
void cdg_subcode_stop(void)
{
    (void)RD8(CCDU->subcode);
    WR8(CCDU->irq_control, 0);
    cdg_ring_reset();
}

void abi_cdg_subcode_stop(void)
{
    cdg_subcode_stop();
}

/*
 * @card 17:54C1 cdg_ring_reset
 * WHAT IT DOES: Empties the ring and stops keeping subcode bytes.
 * HOW: CardCdgRingIn, CardCdgRingOut, CardCdgInGroup, CardCdgGroupAt, CardCdgTaking and CardCdgPackOfGroup cleared.
 * WAITS: no.
 * Entry: nothing. Exit: every register and flag kept (cdg_item_stop stores the A it was called with).
 */
void cdg_ring_reset(void)
{
    WR8(CGZP->ring_in, 0);
    WR8(CGZP->ring_out, 0);
    WR8(CGZP->in_group, 0);
    WR8(CGZP->group_at, 0);
    WR8(CGZP->taking, 0);
    WR8(CGZP->pack_of_group, 0);
}

void abi_cdg_ring_reset(void)
{
    cdg_ring_reset();
}

/*
 * @card 17:54CE cdg_subcode_start
 * WHAT IT DOES: Starts keeping subcode bytes.
 * HOW: CardCdgTaking 1 and the CD unit's subcode interrupt on.
 * WAITS: no.
 * Entry: nothing. Exit: A $10.
 */
void cdg_subcode_start(void)
{
    WR8(CGZP->taking, 1);
    WR8(CCDU->irq_control, CD_SUBCODE_IRQ);
}

void abi_cdg_subcode_start(void)
{
    cdg_subcode_start();
}

/*
 * @card 17:54D8 cdg_cd_irq
 * WHAT IT DOES: The program's CD interrupt handler.
 * HOW: A, X and Y pushed, cdg_take_subcode, the registers pulled, RTI.
 * WAITS: no.
 * Entry: interrupt, through $2200. Exit: RTI, every register as it was.
 */
void cdg_cd_irq(uint8_t a, uint8_t x, uint8_t y)
{
    push8(a);
    push8(x);
    push8(y);
    CALL(0x54DE, cdg_take_subcode());
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

void abi_cdg_cd_irq(void)
{
    Cpu saved = cpu;

    cdg_cd_irq(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}

/*
 * @card 17:54E2 cdg_take_subcode
 * WHAT IT DOES: Takes a subcode byte from the CD unit, and keeps it in the group being read.
 * HOW: Only when the unit's interrupt status says a subcode byte is ready: it is read (which acknowledges it) into
 * CardCdgSubcodeLast. Only while CardCdgTaking: in a group, it is stored at CardCdgGroupAt in CardCdgGroupIn, and
 * after the 96th the group ends and cdg_store_group puts it in the ring; out of one, a byte with bit 7 set (a sync)
 * starts one.
 * WAITS: no.
 * Entry: nothing. Exit: as the path leaves them.
 */
void cdg_take_subcode(void)
{
    uint8_t byte;
    uint8_t at;

    if ((RD8(CCDU->irq_status) & CD_SUBCODE_READY) == 0) {
        return;
    }
    byte = RD8(CCDU->subcode);
    WR8(CGZP->subcode_last, byte);
    if (RD8(CGZP->taking) == 0) {
        return;
    }
    if (RD8(CGZP->in_group) != 0) {
        at = RD8(CGZP->group_at);
        WR8_IDX(COL(CCDG->group_in), at, byte);
        (void)INC8(CGZP->group_at);
        if (at == GROUP_LAST) {
            WR8(CGZP->in_group, 0);
            CALL(0x5507, cdg_store_group());
        }
        return;
    }
    if ((byte & SUBCODE_SYNC) != 0) {
        WR8(CGZP->group_at, 0);
        (void)INC8(CGZP->in_group);
    }
}

void abi_cdg_take_subcode(void)
{
    cdg_take_subcode();
}

/*
 * @card 17:5513 cdg_store_group
 * WHAT IT DOES: Stores the group just read in the ring, in the slot CardCdgRingIn, and moves on to the next slot.
 * HOW: The slot times 3 (read twice), shifted into CardCdgRingInAt by three LSR and ROR: the slot times 96; plus
 * CardCdgRing. The 96 bytes copied; CardCdgRingIn one on, in 0 to 63, and compared with CardCdgRingOut (a full ring
 * is not checked for: the compare is not acted on). The SEC and RTS after it, at $554A, are cdg_ring_take's way out.
 * WAITS: no.
 * Entry: nothing. Exit: A the next slot, Y 96; N, Z and C from the compare.
 */
void cdg_store_group(void)
{
    uint8_t slot = RD8(CGZP->ring_in);
    uint8_t value = (uint8_t)(slot << 1);
    Sum low;
    Sum high;

    value = (uint8_t)(value + RD8(CGZP->ring_in));
    WR8(CGZP->ring_in_at, 0);
    for (unsigned i = 0; i < 3; i++) {
        bool carry = (value & 1) != 0;

        value = (uint8_t)(value >> 1);
        (void)RMW8(CGZP->ring_in_at, old_, (old_ >> 1) | (carry ? 0x80 : 0));
    }
    WR8(CGZP->ring_in_at_hi, value);
    low = add8(RD8(CGZP->ring_in_at), RING_LOW, false);
    WR8(CGZP->ring_in_at, low.value);
    high = add8(RD8(CGZP->ring_in_at_hi), RING_HIGH, low.carry);
    WR8(CGZP->ring_in_at_hi, high.value);
    for (uint8_t y = 0; y < GROUP_BYTES; y++) {
        uint8_t byte = RD8_IDX(COL(CCDG->group_in), y);

        WR8_PTR_Y(CGZP->ring_in_at, y, byte);
    }
    value = (uint8_t)((RD8(CGZP->ring_in) + 1) & RING_SLOTS_MASK);
    WR8(CGZP->ring_in, value);
    (void)RD8(CGZP->ring_out);
}

void abi_cdg_store_group(void)
{
    cdg_store_group();
}

/*
 * @card 17:554C cdg_ring_take
 * WHAT IT DOES: Takes the next group out of the ring into the window's newest place, or says the ring is empty.
 * HOW: CardCdgRingIn equal to CardCdgRingOut: empty, C set (the SEC and RTS at $554A). Else the slot CardCdgRingOut
 * (read twice) times 96 into CardCdgRingOutAt, as cdg_store_group works it out; its 96 bytes copied to
 * CardCdgWindow+192; CardCdgRingOut one on, in 0 to 63; C clear.
 * WAITS: no.
 * Entry: nothing. Exit: C 1 empty (A the slot, Z 1); C 0 taken (A the next slot, Y 96).
 */
bool cdg_ring_take(void)
{
    uint8_t value = RD8(CGZP->ring_in);
    Sum low;
    Sum high;

    if (value == RD8(CGZP->ring_out)) {
        return true;
    }
    value = (uint8_t)(RD8(CGZP->ring_out) << 1);
    value = (uint8_t)(value + RD8(CGZP->ring_out));
    WR8(CGZP->ring_out_at, 0);
    for (unsigned i = 0; i < 3; i++) {
        bool carry = (value & 1) != 0;

        value = (uint8_t)(value >> 1);
        (void)RMW8(CGZP->ring_out_at, old_, (old_ >> 1) | (carry ? 0x80 : 0));
    }
    WR8(CGZP->ring_out_at_hi, value);
    low = add8(RD8(CGZP->ring_out_at), RING_LOW, false);
    WR8(CGZP->ring_out_at, low.value);
    high = add8(RD8(CGZP->ring_out_at_hi), RING_HIGH, low.carry);
    WR8(CGZP->ring_out_at_hi, high.value);
    for (uint8_t y = 0; y < GROUP_BYTES; y++) {
        uint8_t byte = RD8_PTR_Y(CGZP->ring_out_at, y);

        WR8_IDX(COL(CCDG->window), NEWEST_GROUP + y, byte);
    }
    value = (uint8_t)((RD8(CGZP->ring_out) + 1) & RING_SLOTS_MASK);
    WR8(CGZP->ring_out, value);
    return false;
}

void abi_cdg_ring_take(void)
{
    abi_flag(P_C, cdg_ring_take());
}

/*
 * @card 17:5586 cdg_take_q
 * WHAT IT DOES: Takes the Q subchannel out of the newest group, and keeps it if its CRC holds and it gives the place.
 * HOW: Through CardCdgQAt over the group at CardCdgWindow+192: each byte's bit 6 rotated into CardCdgQ, eight to a
 * byte, and the byte left with its six bits R to W. The CRC (x^16 + x^12 + x^5 + 1) of the first ten bytes, in
 * CardCdgCrc; when it is the inverse of the last two and the address bits (bit 1 of the first byte) do not say a
 * catalogue or ISRC number, the ten bytes are copied to CardCdgSubq.
 * WAITS: no.
 * Entry: nothing. Exit: as the path's last step.
 */
void cdg_take_q(void)
{
    uint8_t value;

    WR8(CGZP->q_at, (uint8_t)(COL(CCDG->window) + NEWEST_GROUP));
    WR8(CGZP->q_at_hi, (uint8_t)((COL(CCDG->window) + NEWEST_GROUP) >> 8));
    for (uint8_t x = 0; x < Q_BYTES; x++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            uint16_t at = (uint16_t)(COL(CCDG->q) + x);
            bool q = (RD8_PTR(CGZP->q_at) & Q_BIT) != 0;
            uint8_t old = rd8(at);

            wr8(at, (uint8_t)((old << 1) | (q ? 1 : 0)));
            value = RD8_PTR(CGZP->q_at);
            WR8_PTR(CGZP->q_at, (uint8_t)(value & SYMBOL_BITS));
            if (INC8(CGZP->q_at) == 0) {
                (void)INC8(CGZP->q_at_hi);
            }
        }
    }
    WR8(CGZP->crc, 0);
    WR8(CGZP->crc_lo, 0);
    for (uint8_t x = 0; x < Q_CHECKED; x++) {
        value = RD8_IDX(COL(CCDG->q), x);
        value = (uint8_t)(value ^ RD8(CGZP->crc));
        WR8(CGZP->crc, value);
        for (unsigned bit = 0; bit < 8; bit++) {
            uint8_t low = RD8(CGZP->crc_lo);
            uint8_t high;

            WR8(CGZP->crc_lo, (uint8_t)(low << 1));
            high = RD8(CGZP->crc);
            WR8(CGZP->crc, (uint8_t)((high << 1) | (low >> 7)));
            if ((high & 0x80) != 0) {
                value = (uint8_t)(RD8(CGZP->crc) ^ CRC_HIGH_TAPS);
                WR8(CGZP->crc, value);
                value = (uint8_t)(RD8(CGZP->crc_lo) ^ CRC_LOW_TAPS);
                WR8(CGZP->crc_lo, value);
            }
        }
    }
    value = RD8(CGZP->crc);
    value = (uint8_t)(value ^ RD8_IDX(COL(CCDG->q), Q_CHECKED));
    if ((uint8_t)(value ^ 0xFF) != 0) {
        return;
    }
    value = RD8(CGZP->crc_lo);
    value = (uint8_t)(value ^ RD8_IDX(COL(CCDG->q), Q_CHECKED + 1));
    if ((uint8_t)(value ^ 0xFF) != 0) {
        return;
    }
    if ((RD8(CCDG->q[0]) & Q_ADDRESS_NOT_PLACE) != 0) {
        return;
    }
    for (uint8_t x = 0; x < Q_CHECKED; x++) {
        WR8_IDX(COL(CCDG->subq), x, RD8_IDX(COL(CCDG->q), x));
    }
}

void abi_cdg_take_q(void)
{
    cdg_take_q();
}

/*
 * @card 17:55FA cdg_next_pack
 * WHAT IT DOES: Deinterleaves the next pack of the subcode to where CardCdgPackTo points; or says there is none.
 * HOW: CardCdgPackOfGroup kept in 0 to 3. At pack 0 a new group is wanted: unless the ring was last found empty,
 * the window is moved on a group (its newest two groups copied over the oldest two); cdg_ring_take (empty:
 * CardCdgRingWasEmpty 1, C set) and cdg_take_q. Then CardCdgRingWasEmpty 0, and the pack's 24 symbols, eight at a
 * time, each from a group of the window 24 bytes on from the one before, from the pack's start in
 * CardCdgPackStarts plus the symbol's place; CardCdgPackOfGroup one on, C clear.
 * WAITS: no.
 * Entry: CardCdgPackTo. Exit: C 1 none, C 0 deinterleaved (Y 24).
 */
bool cdg_next_pack(void)
{
    uint8_t pack = (uint8_t)(RD8(CGZP->pack_of_group) & PACKS_OF_GROUP);
    uint8_t x;
    uint8_t y;

    WR8(CGZP->pack_of_group, pack);
    if (pack == 0) {
        bool empty;

        if (RD8(CGZP->ring_was_empty) == 0) {
            for (x = 0; x < WINDOW_KEPT; x++) {
                WR8_IDX(COL(CCDG->window), x, RD8_IDX(COL(CCDG->window), GROUP_BYTES + x));
            }
        }
        CALL(0x5615, empty = cdg_ring_take());
        if (empty) {
            WR8(CGZP->ring_was_empty, 1);
            return true;
        }
        CALL(0x5620, cdg_take_q());
    }
    WR8(CGZP->ring_was_empty, 0);
    x = RD8_IDX(COL(CCDGT->pack_starts), RD8(CGZP->pack_of_group));
    y = 0;
    do {
        for (uint8_t k = 1; k <= 8; k++) {
            uint8_t symbol = RD8_IDX(COL(CCDG->window), (uint8_t)(k * PACK_STRIDE) + x);

            WR8_PTR_Y(CGZP->pack_to[0], y, symbol);
            x++;
            y++;
        }
    } while (y < PACK_SYMBOLS);
    (void)INC8(CGZP->pack_of_group);
    return false;
}

void abi_cdg_next_pack(void)
{
    abi_flag(P_C, cdg_next_pack());
}
