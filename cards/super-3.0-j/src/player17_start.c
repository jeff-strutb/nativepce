/*
 * The card's CD+G player (banks $17-$1B at $4000): its start, the screen's set-up and the main loop.
 *
 * The picture is a background map of 28 rows of 39 tiles, each its own tile from $3E0 on, so that every dot of the
 * CD+G screen can be drawn in VRAM; the sprites' patterns come from bank 7.
 */
#include "player17.h"

enum {
    IO_MPR_BIT = 0x01, RAM_MPR_BIT = 0x02, IO_BANK = 0xFF, RAM_BANK = 0xF8, STACK_TOP = 0xFF,
    ZERO_PAGE_CLEARED = 0xEB, RAM_CLEAR_FROM = 0xD0, RAM_CLEARED = 0x1D2F,
    VECTOR_IRQ2 = 0, VECTOR_IRQ1 = 2, VDC_IRQ_HANDLER = 0x4202, CD_IRQ_HANDLER = 0x54D8, USER_IRQ1_AND_IRQ2 = 0x03,
    LIST_END = 0xFF, SAT_IN_VRAM = 0x0F00, SCROLL_HOME = 0x0C, SCREEN_SIZE = 1,
    MAP_ROWS = 0x1C, MAP_COLUMNS = 0x27, MAP_FILL = 0x19, FIRST_TILE = 0x03E0,
    SPRITE_BANK = 0x07, MPR5_BIT = 0x20, SPRITE_TILES_IN_VRAM = 0x1000, SPRITE_TILES_BYTES = 0x1400,
    BACKGROUND_COLORS = 0x100, BACKGROUND_FILL = 0x0002, SPRITE_COLORS_AT = 0x0100, SPRITE_COLORS_BYTES = 0x80
};

/* SEI, CSH and CLD, as the program starts. */
static void start_cpu_shim(void)
{
    sei();
    csh();
    abi_flag(P_D, false);
}

/* LDX #$FF, TXS: the stack emptied. */
static void empty_stack_shim(void)
{
    cpu.x = STACK_TOP;
    cpu.s = STACK_TOP;
}

/*
 * @card 17:4000 cdg_start
 * WHAT IT DOES: Starts the CD+G player: the CPU, the RAM, the video and the interrupts, then the main loop.
 * HOW: SEI, CSH, CLD, I/O at MPR0 and work RAM at MPR1, the stack from $FF; cdg_clear_ram, cdg_setup and a JMP to
 * cdg_main_loop.
 * WAITS: as cdg_main_loop.
 * Entry: nothing (the reset's $E133 has mapped banks $17-$1B at $4000; cdg_item_disc jumps here again). Exit: does
 * not return.
 */
void cdg_start(void)
{
    start_cpu_shim();
    tam(IO_MPR_BIT, IO_BANK);
    tam(RAM_MPR_BIT, RAM_BANK);
    empty_stack_shim();
    CALL(0x4010, cdg_clear_ram());
    CALL(0x4012, cdg_setup());
    cdg_main_loop();
}

void abi_cdg_start(void)
{
    cdg_start();
}

/*
 * @card 17:4015 cdg_clear_ram
 * WHAT IT DOES: Clears the zero page up to $20EB and the RAM from $22D0 to $3FFF.
 * HOW: The return address pulled into X and Y; a zero stored at each start and spread up by a TII; the return
 * address pushed again. The TIIs' pushes of Y, A and X lie below the stack pointer and are not read: not carried.
 * WAITS: no.
 * Entry: nothing. Exit: the return address as it was, X its low byte and Y its high byte; A as on entry.
 */
void cdg_clear_ram(void)
{
    uint8_t low = pull8();
    uint8_t high = pull8();

    wr8(CardZeroPage_BASE, 0);
    cdg_move_up(CardZeroPage_BASE, (uint16_t)(CardZeroPage_BASE + 1), ZERO_PAGE_CLEARED);
    wr8((uint16_t)(CardRam_BASE + RAM_CLEAR_FROM), 0);
    cdg_move_up((uint16_t)(CardRam_BASE + RAM_CLEAR_FROM), (uint16_t)(CardRam_BASE + RAM_CLEAR_FROM + 1), RAM_CLEARED);
    push8(high);
    push8(low);
}

void abi_cdg_clear_ram(void)
{
    cdg_clear_ram();
}

/*
 * @card 17:402D cdg_set_vectors
 * WHAT IT DOES: Makes the program's own handlers the IRQ1 (VDC) and IRQ2 (CD) interrupts' handlers.
 * HOW: cdg_vdc_irq ($4202) at $2202 and cdg_cd_irq ($54D8) at $2200, low bytes first; bits 0 and 1 of CardIrqFlags
 * set, so that the card's handlers jump to them.
 * WAITS: no.
 * Entry: nothing. Exit: A CardIrqFlags.
 */
void cdg_set_vectors(void)
{
    WR8_IDX(ADDR_OF8(CRAM->irq_vectors), VECTOR_IRQ1, (uint8_t)VDC_IRQ_HANDLER);
    WR8_IDX(ADDR_OF8(CRAM->irq_vectors), VECTOR_IRQ1 + 1, (uint8_t)(VDC_IRQ_HANDLER >> 8));
    WR8_IDX(ADDR_OF8(CRAM->irq_vectors), VECTOR_IRQ2, (uint8_t)CD_IRQ_HANDLER);
    WR8_IDX(ADDR_OF8(CRAM->irq_vectors), VECTOR_IRQ2 + 1, (uint8_t)(CD_IRQ_HANDLER >> 8));
    (void)RMW8(CZP->irq_flags, old_, old_ | USER_IRQ1_AND_IRQ2);
}

void abi_cdg_set_vectors(void)
{
    cdg_set_vectors();
}

/*
 * @card 17:4048 cdg_setup
 * WHAT IT DOES: Sets the video up, the interrupts on and the screen's size.
 * HOW: From CardCdgVdcSetup, through CardCdgVdcList: the VCE's control byte, then each VDC register (kept in
 * CardVdcReg as it is chosen) and its two bytes, to $FF. The sprite table at VRAM $0F00, the VDC control 0, no
 * interrupt masked, the timer off; cdg_set_vectors, ex_dspoff, cdg_subcode_stop, ex_irqon, CLI, cdg_scroll_home and
 * ex_scrsiz 1.
 * WAITS: no.
 * Entry: nothing. Exit: as ex_scrsiz.
 */
void cdg_setup(void)
{
    uint8_t y = 0;
    uint8_t value;

    WR8(CGZP->vdc_list, (uint8_t)ADDR_OF(CCDGT->vdc_setup));
    WR8(CGZP->vdc_list_hi, (uint8_t)(ADDR_OF(CCDGT->vdc_setup) >> 8));
    value = RD8_PTR_Y(CGZP->vdc_list, y);
    WR8(CVCE->control, value);
    y++;
    for (;;) {
        uint8_t reg = RD8_PTR_Y(CGZP->vdc_list, y);

        if (reg == LIST_END) {
            break;
        }
        y++;
        WR8(CZP->vdc_reg, reg);
        WR8(CVDC->addr, reg);
        value = RD8_PTR_Y(CGZP->vdc_list, y);
        y++;
        WR8(CVDC->data_lo, value);
        value = RD8_PTR_Y(CGZP->vdc_list, y);
        y++;
        WR8(CVDC->data_hi, value);
    }
    WR8(CRAM->sat_address.lo, (uint8_t)SAT_IN_VRAM);
    WR8(CRAM->sat_address.hi, (uint8_t)(SAT_IN_VRAM >> 8));
    WR8(CZP->vdc_cr.hi, 0);
    WR8(CZP->vdc_cr.lo, 0);
    WR8(CIRQP->disable, 0);
    WR8(CTIMER->control, 0);
    CALL(0x408D, cdg_set_vectors());
    CALL(0x4090, ex_dspoff());
    CALL(0x4093, cdg_subcode_stop());
    CALL(0x4096, (void)ex_irqon());
    cli();
    CALL(0x409A, cdg_scroll_home());
    CALL(0x409F, (void)ex_scrsiz(SCREEN_SIZE));
}

void abi_cdg_setup(void)
{
    cdg_setup();
}

/*
 * @card 17:40C0 cdg_scroll_home
 * WHAT IT DOES: Puts the picture's scroll back where it starts.
 * HOW: CardScrollX and CardScrollY $000C; CardCdgOffsetX and CardCdgOffsetY 0.
 * WAITS: no.
 * Entry: nothing. Exit: A $0C.
 */
void cdg_scroll_home(void)
{
    WR8(CRAM->scroll_x.lo, SCROLL_HOME);
    WR8(CRAM->scroll_x.hi, 0);
    WR8(CRAM->scroll_y.lo, SCROLL_HOME);
    WR8(CRAM->scroll_y.hi, 0);
    WR8(CGZP->offset_x, 0);
    WR8(CGZP->offset_y, 0);
}

void abi_cdg_scroll_home(void)
{
    cdg_scroll_home();
}

/*
 * @card 17:40D3 cdg_make_map
 * WHAT IT DOES: Writes the background map: 28 rows of 39 tiles, numbered on from $3E0, each row filled out to 64
 * words with zeros.
 * HOW: The VRAM write address 0 (chosen with ST0 after CardVdcReg), then for each row the 39 words of
 * CardCdgTileNumber, which counts up, and 25 zero words with ST1 and ST2.
 * WAITS: no.
 * Entry: nothing. Exit: X 0, Y 0, Z 1.
 */
void cdg_make_map(void)
{
    WR8(CZP->vdc_reg, VDC_MAWR);
    st0(VDC_MAWR);
    st1(0);
    st2(0);
    WR8(CGZP->tile_number, (uint8_t)FIRST_TILE);
    WR8(CGZP->tile_number_hi, (uint8_t)(FIRST_TILE >> 8));
    WR8(CZP->vdc_reg, VDC_DATA);
    st0(VDC_DATA);
    for (unsigned row = 0; row < MAP_ROWS; row++) {
        for (unsigned column = 0; column < MAP_COLUMNS; column++) {
            uint8_t value = RD8(CGZP->tile_number);

            WR8(CVDC->data_lo, value);
            value = RD8(CGZP->tile_number_hi);
            WR8(CVDC->data_hi, value);
            if (INC8(CGZP->tile_number) == 0) {
                (void)INC8(CGZP->tile_number_hi);
            }
        }
        for (unsigned fill = 0; fill < MAP_FILL; fill++) {
            st1(0);
            st2(0);
        }
    }
}

void abi_cdg_make_map(void)
{
    cdg_make_map();
}

/*
 * @card 17:410F cdg_wait_frame
 * WHAT IT DOES: Waits for the next vertical blank.
 * HOW: Until CardFrameTick, which cdg_vdc_irq counts, is no longer what it was.
 * WAITS: yes, for the VDC's interrupt.
 * Entry: nothing. Exit: A CardFrameTick as it was, Z 0.
 */
void cdg_wait_frame(void)
{
    uint8_t was = RD8(CRAM->frame_tick);

    while (RD8(CRAM->frame_tick) == was) {
    }
}

void abi_cdg_wait_frame(void)
{
    cdg_wait_frame();
}

/*
 * @card 17:4118 cdg_main_loop
 * WHAT IT DOES: Sets the screen and the menu up, then decodes the subcode and runs the menu for good.
 * HOW: cdg_load_sprites, cdg_make_map, cdg_fill_screen 0, ex_dspon, cdg_menu_start, cdg_make_map and
 * cdg_fill_screen 0 again, cdg_subcode_stop, cdg_subcode_start and cdg_ring_reset; then cdg_decode_pack and
 * cdg_frame, over and over.
 * WAITS: yes, on the drive and the user, in what it calls.
 * Entry: nothing. Exit: does not return.
 */
void cdg_main_loop(void)
{
    CALL(0x411A, cdg_load_sprites());
    CALL(0x411D, cdg_make_map());
    CALL(0x4121, cdg_fill_screen(0));
    CALL(0x4124, ex_dspon());
    CALL(0x4127, cdg_menu_start());
    CALL(0x412A, cdg_make_map());
    CALL(0x412E, cdg_fill_screen(0));
    CALL(0x4131, cdg_subcode_stop());
    CALL(0x4134, cdg_subcode_start());
    CALL(0x4137, cdg_ring_reset());
    for (;;) {
        CALL(0x413A, cdg_decode_pack());
        CALL(0x413D, cdg_frame());
    }
}

void abi_cdg_main_loop(void)
{
    cdg_main_loop();
}

/*
 * @card 17:413F cdg_load_sprites
 * WHAT IT DOES: Loads the sprites' patterns into VRAM, then the colours.
 * HOW: Bank 7 at MPR5; the VRAM write address $1000 (chosen through CardVdcReg with ST0) and a TIA of $1400 bytes
 * from CardCdgSpriteTiles to the VDC's data port; then cdg_set_colors, which it runs into. The TIA's pushes of Y, A
 * and X are not read: not carried.
 * WAITS: no.
 * Entry: nothing. Exit: as cdg_set_colors.
 */
void cdg_load_sprites(void)
{
    tam(MPR5_BIT, SPRITE_BANK);
    WR8(CZP->vdc_reg, VDC_MAWR);
    st0(VDC_MAWR);
    WR8(CVDC->data_lo, (uint8_t)SPRITE_TILES_IN_VRAM);
    WR8(CVDC->data_hi, (uint8_t)(SPRITE_TILES_IN_VRAM >> 8));
    WR8(CZP->vdc_reg, VDC_DATA);
    st0(VDC_DATA);
    cdg_move_alternate(COL(CCDGTILES->tiles), ADDR_OF(CVDC->data_lo), SPRITE_TILES_BYTES);
    cdg_set_colors();
}

void abi_cdg_load_sprites(void)
{
    cdg_load_sprites();
}

/*
 * @card 17:4160 cdg_set_colors
 * WHAT IT DOES: Sets every background colour to $002, and the first four sprite palettes.
 * HOW: The VCE's address 0 and 256 colours of $0002; then the address $100 and a TIA of $80 bytes from
 * CardCdgSpriteColors to the VCE's data port. The TIA's pushes are not read: not carried.
 * WAITS: no.
 * Entry: nothing. Exit: A 1, X 0.
 */
void cdg_set_colors(void)
{
    WR8(CVCE->addr_lo, 0);
    WR8(CVCE->addr_hi, 0);
    for (unsigned i = 0; i < BACKGROUND_COLORS; i++) {
        WR8(CVCE->data_lo, (uint8_t)BACKGROUND_FILL);
        WR8(CVCE->data_hi, 0);
    }
    WR8(CVCE->addr_lo, (uint8_t)SPRITE_COLORS_AT);
    WR8(CVCE->addr_hi, (uint8_t)(SPRITE_COLORS_AT >> 8));
    cdg_move_alternate(COL(CCDGT->sprite_colors), ADDR_OF(CVCE->data_lo), SPRITE_COLORS_BYTES);
}

void abi_cdg_set_colors(void)
{
    cdg_set_colors();
}
