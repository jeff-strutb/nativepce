/*
 * The card's CD+G player: the VDC's interrupt handler, each frame, with the colours and the pad it sees to. The
 * card's own handler jumps to it through $2202 (cdg_set_vectors); the CD unit's is in player17_subcode.c.
 */
#include "player17.h"

enum {
    VDC_VBLANK = 0x20, VDC_BUSY = 0x40, VDC_CR = 0x05, VDC_BXR = 0x07, VDC_BYR = 0x08, BYR_DOWN = 0x01,
    PALETTE_BYTES = 0x20, BORDER_COLOR_AT = 0x0100, CD_SUBCODE_READY = 0x10, SUBCODE_SYNC = 0x80,
    GROUP_LAST = 0x5F, GROUP_BYTES = 0x60, RING_SLOTS_MASK = 0x3F, RING_LOW = 0xD0, RING_HIGH = 0x24,
    PAD_FIRST_WAIT = 0x1C, PAD_REPEAT_WAIT = 4
};

/* A byte of CardCdgPalette by its offset, as zp,X reaches it: the offset wraps in the page. */
static uint8_t palette_byte(uint8_t offset)
{
    return rd8(zp_at((uint8_t)(COL(CGZP->palette) + offset)));
}

/*
 * @card 17:4202 cdg_vdc_irq
 * WHAT IT DOES: The program's VDC interrupt handler: at each vertical blank, the scroll, the colours and the pad,
 * and the frame counted.
 * HOW: A, X and Y pushed; the VDC's status read into CardVdcStatus, interrupts let in. At the vertical blank: the
 * control register's low byte from CardVdcCrLo; BYR CardScrollY plus CardCdgOffsetY plus 256, BXR CardScrollX plus
 * CardCdgOffsetX (each chosen with ST0, CardVdcReg left alone); cdg_colors_out, ex_joysns and cdg_pad_repeat; the
 * status read until the VDC is not busy; CardFrameTick counted and CardCdgFrame set. Then the register CardVdcReg
 * names chosen again, the registers pulled, RTI.
 * WAITS: for the VDC to finish what it is busy with.
 * Entry: interrupt, through $2202. Exit: RTI, every register as it was.
 */
void cdg_vdc_irq(uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t status;
    uint8_t value;
    Sum low;
    Sum high;

    push8(a);
    push8(x);
    push8(y);
    status = RD8(CVDC->addr);
    cli();
    WR8(CZP->vdc_status, status);
    if ((status & VDC_VBLANK) != 0) {
        st0(VDC_CR);
        value = RD8(CZP->vdc_cr.lo);
        WR8(CVDC->data_lo, value);
        st0(VDC_BYR);
        value = RD8(CRAM->scroll_y.lo);
        low = add8(value, RD8(CGZP->offset_y), false);
        WR8(CVDC->data_lo, low.value);
        value = RD8(CRAM->scroll_y.hi);
        high = add8(value, BYR_DOWN, low.carry);
        WR8(CVDC->data_hi, high.value);
        st0(VDC_BXR);
        value = RD8(CRAM->scroll_x.lo);
        low = add8(value, RD8(CGZP->offset_x), false);
        WR8(CVDC->data_lo, low.value);
        value = RD8(CRAM->scroll_x.hi);
        high = add8(value, 0, low.carry);
        WR8(CVDC->data_hi, high.value);
        CALL(0x423F, cdg_colors_out());
        CALL(0x4242, (void)ex_joysns());
        CALL(0x4245, cdg_pad_repeat());
        (void)RD8(CVDC->addr);
        do {
            status = RD8(CVDC->addr);
        } while ((status & VDC_BUSY) != 0);
        (void)INC8(CRAM->frame_tick);
        WR8(CGZP->frame, 1);
    }
    value = RD8(CZP->vdc_reg);
    WR8(CVDC->addr, value);
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

void abi_cdg_vdc_irq(void)
{
    Cpu saved = cpu;

    cdg_vdc_irq(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}

/*
 * @card 17:425F cdg_colors_out
 * WHAT IT DOES: Writes the picture's colours and the border's to the VCE, when they are owed.
 * HOW: Only when CardCdgColorsOwed is set: the VCE's address 0 and the 16 colours of CardCdgPalette; the address
 * $100, the border, and the colour CardCdgBorderColor names (its offset doubled, as zp,X, wrapping in the page);
 * CardCdgColorsOwed cleared.
 * WAITS: no.
 * Entry: nothing. Exit: as its last load or the test.
 */
void cdg_colors_out(void)
{
    uint8_t at;
    uint8_t value;

    if (RD8(CGZP->colors_owed) == 0) {
        return;
    }
    WR8(CVCE->addr_lo, 0);
    WR8(CVCE->addr_hi, 0);
    for (at = 0; at < PALETTE_BYTES; at += 2) {
        value = palette_byte(at);
        WR8(CVCE->data_lo, value);
        value = palette_byte((uint8_t)(at + 1));
        WR8(CVCE->data_hi, value);
    }
    WR8(CVCE->addr_lo, (uint8_t)BORDER_COLOR_AT);
    WR8(CVCE->addr_hi, (uint8_t)(BORDER_COLOR_AT >> 8));
    at = (uint8_t)(RD8(CGZP->border_color) << 1);
    value = palette_byte(at);
    WR8(CVCE->data_lo, value);
    value = palette_byte((uint8_t)(at + 1));
    WR8(CVCE->data_hi, value);
    WR8(CGZP->colors_owed, 0);
}

void abi_cdg_colors_out(void)
{
    cdg_colors_out();
}

/*
 * @card 17:4299 cdg_pad_repeat
 * WHAT IT DOES: Makes the first pad's buttons repeat while held.
 * HOW: The buttons now held go to CardPlayerPadKeys. Nothing held: the wait and the keys cleared. First held: the
 * keys stand and the wait is 28. Waiting: the keys are cleared until the wait runs out, then they stand again and
 * the wait is 4. (Bank 4's player_pad_repeat does the same for five pads.)
 * WAITS: no.
 * Entry: nothing. Exit: as the path's last load.
 */
void cdg_pad_repeat(void)
{
    uint8_t held = RD8(CRAM->pad_now[0]);

    WR8(CPLAYER->pad_keys[0], held);
    if (held == 0) {
        WR8(CPLAYER->pad_wait[0], 0);
        WR8(CPLAYER->pad_keys[0], 0);
        return;
    }
    if (RD8(CPLAYER->pad_wait[0]) == 0) {
        WR8(CPLAYER->pad_wait[0], PAD_FIRST_WAIT);
        return;
    }
    if (DEC8(CPLAYER->pad_wait[0]) == 0) {
        WR8(CPLAYER->pad_wait[0], PAD_REPEAT_WAIT);
        return;
    }
    WR8(CPLAYER->pad_keys[0], 0);
}

void abi_cdg_pad_repeat(void)
{
    cdg_pad_repeat();
}
