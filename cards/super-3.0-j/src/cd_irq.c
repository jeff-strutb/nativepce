/*
 * The card's interrupt handlers: the CD unit's (IRQ2) and the VDC's (IRQ1), and the jumps through the vectors a program sets.
 *
 * The user vectors at $2200 to $220B are read by their addresses: CardIrqVectors is one byte in the records.
 */
#include "card.h"
#include "card_access.h"
#include "syscard.h"
#include "card_exit.h"

enum {
    VECTOR_IRQ2 = 0x2200, VECTOR_IRQ1 = 0x2202, VECTOR_VSYNC = 0x2208,
    VECTOR_HSYNC = 0x220A, VECTOR_TIMER = 0x2204, VECTOR_NMI = 0x2206,
    CD_ACK = 0x80, CD_REQUEST = 0x40, CD_BUSY = 0x80, PHASE_BITS = 0xF8, PHASE_MESSAGE = 0xF8,
    IRQ_SECTOR_DONE = 0x04, IRQ_DATA_READY = 0x20, IRQ_PCM = 0x10, IRQ_ADPCM = 0x08, IRQ_HALF_AND_END = 0x0C,
    IRQ_PLAY_BITS = 0x60, IRQ_DMA_STARTED = 0x40, IRQ_ADPCM_ENDED = 0x08,
    CD_COMMAND_READ = 0x08, SECTORS_AT_ONCE = 0x10, ADPCM_DMA_START = 0x02, STATUS_READ = 0x80,
    OWED_DONE = 0x04, OWED_DMA = 0x40, OWED_DATA = 0x20, OWED_SUBCODE = 0x10, OWED_ADPCM = 0x08,
    ADPCM_BUSY = 0x08, PSG_BY_VSYNC = 0x01, VDC_RASTER = 0x20, VDC_REG_CR = 0x05, VDC_REG_BXR = 0x07, VDC_REG_BYR = 0x08,
    F5_USER_IRQ2 = 0x01, F5_USER_IRQ1 = 0x02, F5_NO_LISTS = 0x20, F5_VSYNC_USER = 0x10, F5_NO_RASTER_LISTS = 0x80,
    F5_HSYNC_USER = 0x40, F5_USER_TIMER = 0x04, F5_USER_NMI = 0x08, F6_VBLANK = 0x20, F6_RASTER = 0x04,
    MPR4_BIT = 0x10, MPR5_BIT = 0x20, MPR6_BIT = 0x40,
};

/* JMP [vector]: the two bytes read, low first, and a jump into the original code they name, with the registers given. */
static void user_jump_shim(uint16_t at, uint16_t vector, uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t low = rd8(vector);
    uint8_t high = rd8((uint16_t)(vector + 1));

    cpu.a = a;
    cpu.x = x;
    cpu.y = y;
    call_original_at(at, (uint16_t)(low | (high << 8)));
}

/*
 * @card 00:E733 jump_user_irq2
 * WHAT IT DOES: Goes to the program's IRQ2 handler.
 * HOW: JMP through $2200.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_irq2(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE733, VECTOR_IRQ2, a, x, y);
}

void abi_jump_user_irq2(void)
{
    jump_user_irq2(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E867 jump_user_hsync
 * WHAT IT DOES: Goes to the program's horizontal sync handler.
 * HOW: JMP through $220A.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_hsync(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE867, VECTOR_HSYNC, a, x, y);
}

void abi_jump_user_hsync(void)
{
    jump_user_hsync(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E86A jump_user_vsync
 * WHAT IT DOES: Goes to the program's vertical sync handler.
 * HOW: JMP through $2208.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_vsync(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE86A, VECTOR_VSYNC, a, x, y);
}

void abi_jump_user_vsync(void)
{
    jump_user_vsync(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E86D jump_user_irq1
 * WHAT IT DOES: Goes to the program's IRQ1 handler.
 * HOW: JMP through $2202.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_irq1(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE86D, VECTOR_IRQ1, a, x, y);
}

void abi_jump_user_irq1(void)
{
    jump_user_irq1(cpu.a, cpu.x, cpu.y);
}

/* What a routine called leaves in the registers the handler goes on with. */
static void take(CardExit e, uint8_t *a, uint8_t *x, uint8_t *y)
{
    if (e.set_a)
        *a = e.a;
    if (e.set_x)
        *x = e.x;
    if (e.set_y)
        *y = e.y;
}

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

/* LDA #mask; TSB or TRB: A the mask, N and V from the byte before, Z when the byte written is zero. */
static CardExit exit_mask(uint8_t mask, uint8_t old, bool set)
{
    CardExit e = { 0 };
    uint8_t written = set ? (uint8_t)(old | mask) : (uint8_t)(old & ~mask);

    e.a = mask;
    e.n = (old & 0x80) != 0;
    e.v = (old & 0x40) != 0;
    e.z = written == 0;
    e.set_a = e.set_n = e.set_v = e.set_z = true;
    return e;
}

/* LDA #mask; TRB $F2: the bit the interrupt answered is no longer owed. */
static void clear_owed(uint8_t bit)
{
    uint8_t value = RD8(CZP->cd_irq_owed);

    WR8(CZP->cd_irq_owed, (uint8_t)(value & ~bit));
}

/* The answer to a sector of an ADPCM play read: the next ones asked for. What it leaves. */
static CardExit irq_sector_done(uint8_t x, uint8_t y)
{
    CardExit e;
    CardExit sent;
    uint8_t held;
    uint8_t value;
    uint8_t amount;

    held = TRB8(CCDU->irq_control, OWED_DONE);
    (void)held;
    clear_owed(OWED_DONE);
    cli();
    value = rd8(CardAdpcmSectorsLeft);
    value = (uint8_t)(value | rd8((uint16_t)(CardAdpcmSectorsLeft + 1)));
    value = (uint8_t)(value | rd8((uint16_t)(CardAdpcmSectorsLeft + 2)));
    e = exit_a(value);
    if (value == 0)
        return e;
    value = (uint8_t)(RD8(CCDU->bus_status) & CD_BUSY);
    e = exit_a(value);
    if (value != 0) {
        WR8(CRAM->cd_busy, 0);
        jsr_push(0xE771);
        ad_stop_clear();
        jsr_pop();
        return e;
    }
    jsr_push(0xE776);
    clear_cd_command(x);
    jsr_pop();
    WR8_IDX(COL(CRAM->cd_command), 0, CD_COMMAND_READ);
    value = RD8(CRAM->adpcm_next_sector.hi);
    WR8_IDX(COL(CRAM->cd_command), 1, value);
    value = RD8(CRAM->adpcm_next_sector.mid);
    WR8_IDX(COL(CRAM->cd_command), 2, value);
    value = RD8(CRAM->adpcm_next_sector.lo);
    WR8_IDX(COL(CRAM->cd_command), 3, value);
    amount = SECTORS_AT_ONCE;
    value = rd8((uint16_t)(CardAdpcmSectorsLeft + 1));
    value = (uint8_t)(value | rd8((uint16_t)(CardAdpcmSectorsLeft + 2)));
    if (value == 0) {
        value = rd8(CardAdpcmSectorsLeft);
        if (value < SECTORS_AT_ONCE)
            amount = value;
    }
    WR8(CRAM->adpcm_step, amount);
    WR8_IDX(COL(CRAM->cd_command), 4, amount);
    WR8(CRAM->cd_busy, 1);
    jsr_push(0xE7AE);
    sent = cd_send_command_start();
    jsr_pop();
    held = TSB8(CCDU->irq_control, IRQ_PLAY_BITS);
    e = card_exit_over(with_x(sent, sent.set_x ? sent.x : amount), exit_mask(IRQ_PLAY_BITS, held, true));
    (void)y;
    return e;
}

/* The answer to the data phase: the handshake of the data and the message bytes, and a play's next step. What it leaves. */
static CardExit irq_data(void)
{
    CardExit e;
    uint8_t held;
    uint8_t value;
    uint8_t bus;

    held = TRB8(CCDU->irq_control, OWED_DATA);
    (void)held;
    clear_owed(OWED_DATA);
    cli();
    value = RD8(CRAM->cd_busy);
    if (value != 0)
        WR8(CCDU->adpcm_dma, 0);
    value = RD8(CCDU->data);
    WR8(CRAM->cd_status, value);
    if (value != 0) {
        WR8(CRAM->cd_busy, 0);
        jsr_push(0xE7E8);
        ad_stop_clear();
        jsr_pop();
    }
    (void)TSB8(CCDU->irq_control, CD_ACK);
    do {
        bus = RD8(CCDU->bus_status);
    } while ((bus & CD_REQUEST) != 0);
    (void)TRB8(CCDU->irq_control, CD_ACK);
    do {
        value = (uint8_t)(RD8(CCDU->bus_status) & PHASE_BITS);
    } while (value != PHASE_MESSAGE);
    (void)RD8(CCDU->data);
    (void)TSB8(CCDU->irq_control, CD_ACK);
    do {
        bus = RD8(CCDU->bus_status);
    } while ((bus & CD_REQUEST) != 0);
    (void)TRB8(CCDU->irq_control, CD_ACK);
    do {
        bus = RD8(CCDU->bus_status);
    } while ((bus & CD_BUSY) != 0);
    value = RD8(CRAM->cd_busy);
    e = with_c(with_v(exit_a(value), (bus & 0x40) != 0), true);     /* the C of the last compare of the message phase */
    if (value == 0)
        return e;
    WR8(CRAM->cd_busy, 0);
    jsr_push(0xE825);
    e = cplay_advance();
    jsr_pop();
    WR8(CRAM->adpcm_step, 0);
    held = TSB8(CCDU->irq_control, OWED_DONE);
    return card_exit_over(e, exit_mask(OWED_DONE, held, true));
}

/* The answer to a subcode byte ready. What it leaves. */
static CardExit irq_subcode(void)
{
    uint8_t held;

    held = TRB8(CCDU->irq_control, OWED_SUBCODE);
    (void)held;
    clear_owed(OWED_SUBCODE);
    cli();
    jsr_push(0xE83D);
    (void)cd_subrd_read();
    jsr_pop();
    held = TSB8(CCDU->irq_control, OWED_SUBCODE);
    return with_c(exit_mask(OWED_SUBCODE, held, true), false);
}

/* The answer to the ADPCM play half way or ended. What it leaves. */
static CardExit irq_adpcm(void)
{
    CardExit e;
    uint8_t held;
    uint8_t value;

    held = TRB8(CCDU->irq_control, IRQ_HALF_AND_END);
    (void)held;
    clear_owed(OWED_ADPCM);
    held = TRB8(CCDU->adpcm_control, IRQ_PLAY_BITS);
    jsr_push(0xE856);
    ad_stop_clear();
    jsr_pop();
    cli();
    value = RD8(CRAM->adpcm_active);
    e = with_v(exit_a(value), (held & 0x40) != 0);
    if (value == 0)
        return e;
    do {
        value = RD8(CCDU->adpcm_status);
    } while ((value & ADPCM_BUSY) != 0);
    jsr_push(0xE866);
    e = ad_play_latch();
    jsr_pop();
    return e;
}

/*
 * @card 00:E742 cd_interrupt
 * WHAT IT DOES: Answers what the CD unit's interrupt says: a sector of an ADPCM play read (the next asked for), the transfer to
 * ADPCM started, data ready (its handshake taken), a subcode byte ready, the ADPCM play half way or ended.
 * HOW: The enabled and raised bits of the unit are ORed into the owed bits at $F2, and each bit owed is answered in turn:
 * bit 2 the next block of an ADPCM play from the disc, bit 6 the transfer started, bit 5 the data phase and its handshake, bit 4
 * the subcode, bit 3 the ADPCM end; each clears its enable and its owed bit and allows interrupts again before it works.
 * WAITS: on the bus's request line in the handshake, and for the ADPCM unit to stop, with interrupts on.
 * Entry: X, Y (the interrupted code's). Exit: RTS to the handler, A, X, Y and the flags as the last step left them.
 */
CardExit cd_interrupt(uint8_t x, uint8_t y)
{
    uint8_t value;
    CardExit e;

    value = RD8(CCDU->irq_control);
    value = (uint8_t)(value & RD8(CCDU->irq_status));
    value = (uint8_t)(value | RD8(CZP->cd_irq_owed));
    WR8(CZP->cd_irq_owed, value);
    e = exit_a(value);
    if ((RD8(CZP->cd_irq_owed) & OWED_DONE) != 0)
        e = card_exit_over(e, irq_sector_done(x, y));
    if ((RD8(CZP->cd_irq_owed) & OWED_DMA) != 0) {
        (void)TRB8(CCDU->irq_control, OWED_DMA);
        clear_owed(OWED_DMA);
        cli();
        WR8(CCDU->adpcm_dma, ADPCM_DMA_START);
        e = card_exit_over(e, exit_a(ADPCM_DMA_START));
    }
    if ((RD8(CZP->cd_irq_owed) & OWED_DATA) != 0)
        e = card_exit_over(e, irq_data());
    if ((RD8(CZP->cd_irq_owed) & OWED_SUBCODE) != 0)
        e = card_exit_over(e, irq_subcode());
    if ((RD8(CZP->cd_irq_owed) & OWED_ADPCM) != 0)
        e = card_exit_over(e, irq_adpcm());
    return e;
}

void abi_cd_interrupt(void)
{
    card_exit_apply(cd_interrupt(cpu.x, cpu.y));
}

/*
 * @card 00:E736 card_irq2
 * WHAT IT DOES: The IRQ2 interrupt: the CD unit's. A program that has set its own handler (bit 0 of CardIrqFlags) has it;
 * otherwise cd_interrupt answers.
 * HOW: A, X and Y pushed, cd_interrupt called, Y, X and A pulled, RTI.
 * WAITS: through cd_interrupt.
 * Entry: interrupt; A, X, Y the interrupted code's. Exit: RTI, every register as it was.
 */
void card_irq2(uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t flags = RD8(CZP->irq_flags);

    if ((flags & F5_USER_IRQ2) != 0) {
        user_jump_shim(0xE733, VECTOR_IRQ2, a, x, y);   /* the branch into jump_user_irq2: not an entry, the same call */
        return;
    }
    push8(a);
    push8(x);
    push8(y);
    jsr_push(0xE73E);
    (void)cd_interrupt(x, y);
    jsr_pop();
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

void abi_card_irq2(void)
{
    Cpu saved = cpu;

    card_irq2(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}

/*
 * @card 00:E6CF run_bank2_tasks
 * WHAT IT DOES: Steps the card's PSG BIOS player in bank 2: the sub track (psg_sub_step) when CardPsgMode is not 0, the main track
 * (psg_main_step) unless it is 1; a track whose step answers 0 (no channel playing) is marked idle in CardPsgStatus (bit 6 the sub
 * track, bit 7 the main). Then, unless the driver is stepped by the vertical sync (CardPsgState's bit 0), the timer is loaded from
 * CardPsgTempo once (its bit 7 marks it written), and the PSG's channel select put back from CardPsgSelect.
 * HOW: MPR4, MPR5 and MPR6 kept on the stack; MPR4 and MPR5 set from CardPsgBanks, MPR6 to bank 2; the steps called; the MPRs
 * pulled back.
 * WAITS: no.
 * Entry: nothing. Exit: A CardPsgSelect's byte, N and Z from it, C 1; X, Y and V as the last step left them.
 */
CardExit run_bank2_tasks(void)
{
    CardExit e = { 0 };
    CardExit step;
    uint8_t value;
    uint8_t mode;

    value = tma(MPR4_BIT);
    push8(value);
    value = tma(MPR5_BIT);
    push8(value);
    value = tma(MPR6_BIT);
    push8(value);
    value = RD8(CRAM->psg_banks[0]);
    tam(MPR4_BIT, value);
    value = RD8(CRAM->psg_banks[1]);
    tam(MPR5_BIT, value);
    tam(MPR6_BIT, 2);
    mode = RD8(CRAM->psg_mode);
    if (mode != 0) {
        jsr_push(0xE6EE);
        step = psg_sub_step();
        jsr_pop();
        e = card_exit_over(e, step);
        if (step.a == 0) {
            value = RD8(CRAM->psg_status);
            WR8(CRAM->psg_status, (uint8_t)(value | 0x40));
        }
    }
    mode = RD8(CRAM->psg_mode);
    if (mode != 1) {
        jsr_push(0xE704);
        step = psg_main_step();
        jsr_pop();
        e = card_exit_over(e, step);
        if (step.a == 0) {
            value = RD8(CRAM->psg_status);
            WR8(CRAM->psg_status, (uint8_t)(value | 0x80));
        }
    }
    value = RD8(CZP->psg_state);
    if ((value & 1) == 0) {
        value = RD8(CRAM->psg_tempo);
        if ((value & 0x80) == 0) {
            WR8(CTIMER->counter, value);
            WR8(CRAM->psg_tempo, (uint8_t)(value | 0x80));
        }
    }
    value = pull8();
    tam(MPR6_BIT, value);
    value = pull8();
    tam(MPR5_BIT, value);
    value = pull8();
    tam(MPR4_BIT, value);
    value = RD8(CRAM->psg_select);
    WR8(CPSGP->select, value);
    return card_exit_over(e, with_c(exit_a(value), true));
}

void abi_run_bank2_tasks(void)
{
    card_exit_apply(run_bank2_tasks());
}

/*
 * @card 00:E870 card_irq1
 * WHAT IT DOES: The IRQ1 interrupt: the VDC's. A program that has set its own handler (bit 1 of CardIrqFlags) has it. Otherwise: at
 * the vertical blank (the VDC's status bit 5) the VDC's control register copy is written and the frame counted; unless the program
 * asked not to (bit 5) the scroll (CardScrollX, CardScrollY) is written, the colours set, the sound stepped when psg_on chose the
 * vertical sync (CardPsgState 1), and the pads read; the program's vertical sync handler called (bit 4). At a raster interrupt
 * (status bit 2) the raster scroll (CardRasterScrollX, CardRasterScrollY) is written unless the program asked not to (bit 7), and
 * the horizontal sync handler called (bit 6).
 * HOW: A, X and Y pushed, the VDC's status kept in CardVdcStatus and tested, TII block moves of the scroll words to the VDC's
 * data port, ex_colorcmd, run_bank2_tasks, ex_joysns,
 * the register the VDC had selected put back, the registers pulled, RTI.
 * WAITS: no.
 * Entry: interrupt; A, X, Y the interrupted code's. Exit: RTI, every register as it was.
 */
void card_irq1(uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t flags = RD8(CZP->irq_flags);
    uint8_t status;

    if ((flags & F5_USER_IRQ1) != 0) {
        user_jump_shim(0xE86D, VECTOR_IRQ1, a, x, y);   /* the branch into jump_user_irq1: not an entry, the same call */
        return;
    }
    push8(a);
    push8(x);
    push8(y);
    a = RD8(CVDC->addr);
    WR8(CZP->vdc_status, a);
    status = RD8(CZP->vdc_status);
    if ((status & F6_VBLANK) != 0) {
        CardExit step;

        st0(VDC_REG_CR);
        a = RD8(CZP->vdc_cr.lo);
        WR8(CVDC->data_lo, a);
        a = RD8(CZP->vdc_cr.hi);
        WR8(CVDC->data_hi, a);
        (void)INC8(CRAM->frame_tick);
        flags = RD8(CZP->irq_flags);
        if ((flags & F5_NO_LISTS) == 0) {
            st0(VDC_REG_BXR);
            block_move_tii(ADDR_OF(CRAM->scroll_x), ADDR_OF8(CVDC->data_lo), 2, a, x, y);
            st0(VDC_REG_BYR);
            block_move_tii(ADDR_OF(CRAM->scroll_y), ADDR_OF8(CVDC->data_lo), 2, a, x, y);
            jsr_push(0xE8A5);
            step = ex_colorcmd(x, y);
            jsr_pop();
            take(step, &a, &x, &y);
            (void)INC8(CRAM->rnd_seed);
            a = RD8(CZP->psg_state);
            if (a == PSG_BY_VSYNC) {
                jsr_push(0xE8B1);
                step = run_bank2_tasks();
                jsr_pop();
                take(step, &a, &x, &y);
            }
            jsr_push(0xE8B4);
            step = ex_joysns();
            jsr_pop();
            take(step, &a, &x, &y);
        }
        flags = RD8(CZP->irq_flags);
        if ((flags & F5_VSYNC_USER) != 0) {
            jsr_push(0xE8B9);
            jump_user_vsync(a, x, y);
            jsr_pop();
        }
    }
    status = RD8(CZP->vdc_status);
    if ((status & F6_RASTER) != 0) {
        flags = RD8(CZP->irq_flags);
        if ((flags & F5_NO_RASTER_LISTS) == 0) {
            jsr_push(0xE8C1);
            jsr_pop();
            jsr_push(0xE8C3);
            jsr_pop();
            st0(VDC_REG_BXR);
            block_move_tii(ADDR_OF(CRAM->raster_scroll_x), ADDR_OF8(CVDC->data_lo), 2, a, x, y);
            st0(VDC_REG_BYR);
            block_move_tii(ADDR_OF(CRAM->raster_scroll_y), ADDR_OF8(CVDC->data_lo), 2, a, x, y);
        }
        flags = RD8(CZP->irq_flags);
        if ((flags & F5_HSYNC_USER) != 0) {
            jsr_push(0xE8DA);
            jump_user_hsync(a, x, y);
            jsr_pop();
        }
    }
    a = RD8(CZP->vdc_reg);
    WR8(CVDC->addr, a);
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

void abi_card_irq1(void)
{
    Cpu saved = cpu;

    card_irq1(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}

/*
 * @card 00:E6AD jump_user_nmi
 * WHAT IT DOES: Goes to the program's NMI handler.
 * HOW: JMP through $2206.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_nmi(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE6AD, VECTOR_NMI, a, x, y);
}

void abi_jump_user_nmi(void)
{
    jump_user_nmi(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E6B0 jump_user_timer
 * WHAT IT DOES: Goes to the program's timer handler.
 * HOW: JMP through $2204.
 * WAITS: no.
 * Entry, exit: the program's.
 */
void jump_user_timer(uint8_t a, uint8_t x, uint8_t y)
{
    user_jump_shim(0xE6B0, VECTOR_TIMER, a, x, y);
}

void abi_jump_user_timer(void)
{
    jump_user_timer(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E6A9 card_nmi
 * WHAT IT DOES: The NMI: a program that has set its own handler (bit 3 of CardIrqFlags) has it; otherwise nothing.
 * HOW: BBS3 on CardIrqFlags to jump_user_nmi; else RTI.
 * WAITS: no.
 * Entry: interrupt. Exit: RTI, every register as it was; or the program's.
 */
void card_nmi(uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t flags = RD8(CZP->irq_flags);

    if ((flags & F5_USER_NMI) != 0) {
        jump_user_nmi(a, x, y);     /* the branch into it: not a call */
    }
}

void abi_card_nmi(void)
{
    card_nmi(cpu.a, cpu.x, cpu.y);
}

/*
 * @card 00:E6B3 card_timer
 * WHAT IT DOES: The timer interrupt: a program that has set its own handler (bit 2 of CardIrqFlags) has it. Otherwise the
 * interrupt is acknowledged and, unless one is still at it, the sound tasks run when CardPsgState is 0 (the driver running, stepped
 * by the timer), with interrupts let back in.
 * HOW: A, X and Y pushed; a write to IrqStatus; CardSoundBusy raised around CLI and run_bank2_tasks; Y, X and A pulled; RTI.
 * WAITS: no.
 * Entry: interrupt; A, X, Y the interrupted code's (A is the byte written to IrqStatus). Exit: RTI, every register as it was.
 */
void card_timer(uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t flags = RD8(CZP->irq_flags);
    uint8_t value;

    if ((flags & F5_USER_TIMER) != 0) {
        jump_user_timer(a, x, y);   /* the branch into it: not a call */
        return;
    }
    push8(a);
    push8(x);
    push8(y);
    WR8(CIRQP->status, a);
    value = RD8(CZP->sound_busy);
    if (value == 0) {
        INC8(CZP->sound_busy);
        cli();
        value = RD8(CZP->psg_state);
        if (value == 0) {
            jsr_push(0xE6C9);
            (void)run_bank2_tasks();
            jsr_pop();
        }
        WR8(CZP->sound_busy, 0);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

void abi_card_timer(void)
{
    Cpu saved = cpu;

    card_timer(cpu.a, cpu.x, cpu.y);
    cpu = saved;
}
