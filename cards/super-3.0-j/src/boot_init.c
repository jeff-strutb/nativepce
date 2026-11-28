/*
 * The card's start of day, from bank 1: the RAM cleared, the vectors and the drive set, the hardware put in its first state.
 *
 */
#include "card.h"
#include "card_access.h"
#include "syscard.h"

enum {
    ZERO_PAGE_LEFT = 0x00FF, CARD_RAM_LEFT = 0x1DFF, MEMORY_WIDTH_START = 0x10, SAT_ADDRESS_LOW = 0x00, SAT_ADDRESS_HIGH = 0x10,
    SCREEN_COLUMNS = 0x20, SCREEN_ROWS = 0x1E, PADS_ASKED_ALL = 0x1F
};

/* TII: Y, A and X pushed, the bytes moved up one at a time, X, A and Y pulled. */
static void block_move_tii(uint16_t src, uint16_t dst, uint16_t length, uint8_t a, uint8_t x, uint8_t y)
{
    push8(y);
    push8(a);
    push8(x);
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(src + i));

        wr8((uint16_t)(dst + i), byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/*
 * @card 01:CB64 init_card_hardware
 * WHAT IT DOES: Puts the machine in its first state: the PSG, timer and pad port written to zero, the interrupts off, the
 * display set to 32 columns by 30 rows, the sprite table's address chosen, the pads read twice and the sprite table cleared.
 * HOW: Zeros to the ports, a few of the card's bytes set, then the card's own entries called in turn: ex_hmode,
 * ex_irqoff, ex_scrmod, ex_scrsiz, ex_dmamod, ex_joysns twice with every pad asked for, ex_satclr and ex_sprdma.
 * WAITS: no.
 * Entry: nothing. Exit: as ex_sprdma.
 */
CardExit init_card_hardware(void)
{
    CardExit e = { 0 };

    WR8(CZP->vdc_reg, 0);
    WR8(CPSGP->select, 0);
    WR8(CPSGP->main_balance, 0);
    WR8(CTIMER->counter, 0);
    WR8(CTIMER->control, 0);
    WR8(CIRQP->status, 0);
    WR8(CPADP->port, 0);
    WR8(CIRQP->disable, 0);
    WR8(CZP->irq_flags, 0);
    WR8(CRAM->color_command, 0);
    WR8(CRAM->vdc_mwr, MEMORY_WIDTH_START);
    WR8(CZP->vdc_cr.lo, 0);
    WR8(CZP->vdc_cr.hi, 0);
    jsr_push(0xCB8C);
    e = card_exit_over(e, ex_hmode());
    jsr_pop();
    jsr_push(0xCB8F);
    e = card_exit_over(e, ex_irqoff());
    jsr_pop();
    jsr_push(0xCB97);
    e = card_exit_over(e, ex_scrmod(0, SCREEN_COLUMNS, SCREEN_ROWS));
    jsr_pop();
    jsr_push(0xCB9C);
    e = card_exit_over(e, ex_scrsiz(0));
    jsr_pop();
    jsr_push(0xCBA1);
    e = card_exit_over(e, ex_dmamod(0));
    jsr_pop();
    WR8(CRAM->sat_address.lo, SAT_ADDRESS_LOW);
    WR8(CRAM->sat_address.hi, SAT_ADDRESS_HIGH);
    WR8(CRAM->unused_26, 0);
    WR8(CRAM->pad_asked, 0);
    jsr_push(0xCBB4);
    e = card_exit_over(e, ex_joysns());
    jsr_pop();
    jsr_push(0xCBB7);
    e = card_exit_over(e, ex_joysns());
    jsr_pop();
    WR8(CRAM->pad_asked, PADS_ASKED_ALL);
    jsr_push(0xCBBF);
    e = card_exit_over(e, ex_satclr());
    jsr_pop();
    jsr_push(0xCBC2);
    e = card_exit_over(e, ex_sprdma());
    jsr_pop();
    return e;
}

void abi_init_card_hardware(void)
{
    card_exit_apply(init_card_hardware());
}

/*
 * @card 01:CB0F card_boot_init
 * WHAT IT DOES: Clears the card's RAM and starts it: the zero page and $2200 to $3FFF zeroed, the vectors set, the drive
 * reset, interrupts allowed, the hardware put in its first state, the display set up.
 * HOW: Two block moves that copy a zero upward, then init_card_vectors, reset_cd_unit, CLI, init_card_hardware, ex_irqon
 * and boot_display.
 * WAITS: through boot_display's frame.
 * Entry: A, X, Y (pushed by the block moves). Exit: as boot_display.
 */
CardExit card_boot_init(uint8_t a, uint8_t x, uint8_t y)
{
    CardExit e;
    CdSubcodeRead read;

    wr8(CardZeroPage_BASE, 0);
    block_move_tii(CardZeroPage_BASE, (uint16_t)(CardZeroPage_BASE + 1), ZERO_PAGE_LEFT, a, x, y);
    wr8(CardRam_BASE, 0);
    block_move_tii(CardRam_BASE, (uint16_t)(CardRam_BASE + 1), CARD_RAM_LEFT, a, x, y);
    jsr_push(0xCB24);
    (void)init_card_vectors(x, y);
    jsr_pop();
    jsr_push(0xCB26);
    read = reset_cd_unit();
    jsr_pop();
    (void)read;
    cli();
    jsr_push(0xCB29);
    (void)init_card_hardware();
    jsr_pop();
    jsr_push(0xCB2C);
    (void)ex_irqon();
    jsr_pop();
    jsr_push(0xCB2F);
    e = boot_display();
    jsr_pop();
    return e;
}

void abi_card_boot_init(void)
{
    card_exit_apply(card_boot_init(cpu.a, cpu.x, cpu.y));
}
