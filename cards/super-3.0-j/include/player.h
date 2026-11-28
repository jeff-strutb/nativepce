/*
 * The card's CD player (banks 04-08, run at $4000-$DFFF): its register file and the instructions
 * whose effects its routines need.
 *
 * The player's routines pass A, X, Y and the flags to one another all through, and every block move
 * pushes Y, A and X, so each routine takes the registers it is entered with and returns the ones it
 * leaves. A routine's abi_ wrapper is the only place that meets the CPU.
 */
#ifndef PLAYER_H
#define PLAYER_H

#include "card.h"
#include "card_access.h"
#include "syscard.h"

typedef struct {
    uint8_t a, x, y;
    bool n, v, z, c;
} Regs;

static inline void set_nz(Regs *r, uint8_t value)
{
    r->n = (value & 0x80) != 0;
    r->z = value == 0;
}

static inline void lda(Regs *r, uint8_t value)
{
    r->a = value;
    set_nz(r, value);
}

static inline void ldx(Regs *r, uint8_t value)
{
    r->x = value;
    set_nz(r, value);
}

static inline void ldy(Regs *r, uint8_t value)
{
    r->y = value;
    set_nz(r, value);
}

/* CMP, CPX or CPY of the register's value with the operand. */
static inline void compare(Regs *r, uint8_t reg, uint8_t operand)
{
    set_nz(r, (uint8_t)(reg - operand));
    r->c = reg >= operand;
}

/* ASL A and LSR A. */
static inline void asl_a(Regs *r)
{
    r->c = (r->a & 0x80) != 0;
    lda(r, (uint8_t)(r->a << 1));
}

static inline void lsr_a(Regs *r)
{
    r->c = (r->a & 0x01) != 0;
    lda(r, (uint8_t)(r->a >> 1));
}

/* BIT, TST, TSB and TRB: N and V from the byte in memory, Z from its AND with the mask. */
static inline void bit_flags(Regs *r, uint8_t mask, uint8_t byte)
{
    r->n = (byte & 0x80) != 0;
    r->v = (byte & 0x40) != 0;
    r->z = (byte & mask) == 0;
}

/* ADC and SBC with the decimal flag clear. */
static inline void adc(Regs *r, uint8_t operand)
{
    Sum s = add8(r->a, operand, r->c);

    lda(r, s.value);
    r->c = s.carry;
    r->v = s.overflow;
}

static inline void sbc(Regs *r, uint8_t operand)
{
    Sum s = sub8(r->a, operand, r->c);

    lda(r, s.value);
    r->c = s.carry;
    r->v = s.overflow;
}

/* ADC with the decimal flag set: packed digits. V is not changed. */
static inline void adc_decimal(Regs *r, uint8_t operand)
{
    int low = (r->a & 0x0F) + (operand & 0x0F) + (r->c ? 1 : 0);
    int high = (r->a & 0xF0) + (operand & 0xF0);

    if (low > 0x09) {
        high += 0x10;
        low += 0x06;
    }
    if (high > 0x90) {
        high += 0x60;
    }
    r->c = (high & 0xFF00) != 0;
    lda(r, (uint8_t)((low & 0x0F) + (high & 0xF0)));
}

/* SBC with the decimal flag set. V is not changed. */
static inline void sbc_decimal(Regs *r, uint8_t operand)
{
    int borrow = r->c ? 0 : 1;
    int sum = r->a - operand - borrow;
    int low = (r->a & 0x0F) - (operand & 0x0F) - borrow;
    int high = (r->a & 0xF0) - (operand & 0xF0);

    if (low & 0xF0) {
        low -= 6;
    }
    if (low & 0x80) {
        high -= 0x10;
    }
    if (high & 0x0F00) {
        high -= 0x60;
    }
    r->c = (sum & 0xFF00) == 0;
    lda(r, (uint8_t)((low & 0x0F) + (high & 0xF0)));
}

static inline void pha(const Regs *r)
{
    push8(r->a);
}

static inline void pla(Regs *r)
{
    lda(r, pull8());
}

static inline void phx(const Regs *r)
{
    push8(r->x);
}

static inline void plx(Regs *r)
{
    ldx(r, pull8());
}

static inline void phy(const Regs *r)
{
    push8(r->y);
}

static inline void ply(Regs *r)
{
    ldy(r, pull8());
}

/* TII: Y, A and X pushed, the bytes moved up one at a time, X, A and Y pulled. Registers and flags kept. */
static inline void tii(const Regs *r, uint16_t source, uint16_t destination, uint16_t length)
{
    push8(r->y);
    push8(r->a);
    push8(r->x);
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + i), byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/* What a card routine with its own exit type left, laid over the registers. */
static inline void take(Regs *r, CardExit e)
{
    if (e.set_a) {
        r->a = e.a;
    }
    if (e.set_x) {
        r->x = e.x;
    }
    if (e.set_y) {
        r->y = e.y;
    }
    if (e.set_nz) {
        set_nz(r, e.nz);
    }
    if (e.set_n) {
        r->n = e.n;
    }
    if (e.set_z) {
        r->z = e.z;
    }
    if (e.set_c) {
        r->c = e.c;
    }
    if (e.set_v) {
        r->v = e.v;
    }
}

/* SMBn and RMBn: one read and one write of a zero page byte, no flags. */
#define SMB(field, bit) RMW8(field, old_, old_ | (1u << (bit)))
#define RMB(field, bit) RMW8(field, old_, old_ & ~(1u << (bit)))

/* A byte of zero page by its offset, as zp,X reaches it: the offset wraps in the page. */
static inline uint16_t zp_at(uint8_t offset)
{
    return (uint16_t)(0x2000 | offset);
}

/* TIA: as TII, the destination going back and forth between two bytes. */
static inline void tia(const Regs *r, uint16_t source, uint16_t destination, uint16_t length)
{
    push8(r->y);
    push8(r->a);
    push8(r->x);
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + (i & 1)), byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/* A VDC register chosen as the player does it: its number kept at CardVdcReg for the interrupts, then ST0's port. */
static inline void select_vdc(Regs *r, uint8_t number)
{
    lda(r, number);
    WR8(CZP->vdc_reg, r->a);
    WR8(CVDC->addr, r->a);
}

/* The wrapper that meets the CPU for a routine of this form. */
#define PLAYER_ABI(name)                                                        \
    void abi_##name(void)                                                       \
    {                                                                           \
        Regs r = { cpu.a, cpu.x, cpu.y, (cpu.p & P_N) != 0, (cpu.p & P_V) != 0, \
                   (cpu.p & P_Z) != 0, (cpu.p & P_C) != 0 };                    \
                                                                                \
        r = name(r);                                                            \
        cpu.a = r.a;                                                            \
        cpu.x = r.x;                                                            \
        cpu.y = r.y;                                                            \
        abi_flag(P_N, r.n);                                                     \
        abi_flag(P_V, r.v);                                                     \
        abi_flag(P_Z, r.z);                                                     \
        abi_flag(P_C, r.c);                                                     \
    }

/* ex_bcdbin and ex_binbcd as the player calls them: what they leave in the registers. */
static inline void bcd_to_binary(Regs *r)
{
    bool high_bad = (r->a & 0xF0) >= 0xA0;
    BcdConvert out = ex_bcdbin(r->a, r->x);

    r->a = out.value;
    set_nz(r, r->x);
    r->c = !out.converted;
    if (!high_bad) {
        r->v = false;
    }
}

static inline void binary_to_bcd(Regs *r)
{
    uint8_t given = r->a;
    BcdConvert out = ex_binbcd(given, r->x);

    r->a = out.value;
    r->c = !out.converted;
    if (out.converted) {
        set_nz(r, r->x);
        r->v = false;
    } else {
        set_nz(r, (uint8_t)(given - 100));
    }
}

/* player_time.c */
Regs player_track_start_times(Regs r);
Regs player_toc_entry(Regs r);
Regs player_check_track(Regs r);
Regs player_check_repeat_span(Regs r);
Regs player_take_digit_track(Regs r);
Regs player_program_next(Regs r);
Regs player_program_previous(Regs r);
Regs player_busy_or_paused(Regs r);
Regs player_position_to_track_start(Regs r);
Regs player_msf_length(Regs r);
Regs player_msf_program_remaining(Regs r);
Regs player_msf_remaining_of_disc(Regs r);
Regs player_msf_subtract(Regs r);
Regs player_program_total_time(Regs r);
Regs player_program_sum_times(Regs r);
Regs player_track_length(Regs r);
Regs player_program_elapsed_time(Regs r);
Regs player_msf_add_to_sum(Regs r);
Regs player_bcd_increment(Regs r);
Regs player_bcd_decrement(Regs r);
Regs player_program_reload(Regs r);
Regs player_program_clear_list(Regs r);
Regs player_read_toc(Regs r);
Regs player_clear_seconds(Regs r);

/* player_screen.c */
Regs player_widget_load(Regs r);
Regs player_widget_paint_index(Regs r);
Regs player_widget_light(Regs r);
Regs player_widget_plain(Regs r);
Regs player_widget_mark(Regs r);
Regs player_widget_paint(Regs r);
Regs player_row_write(Regs r);
Regs player_row_read(Regs r);
Regs player_screen_init(Regs r);
Regs player_clear_state(Regs r);
Regs player_panel_sprites(Regs r);
Regs player_cursor_first(Regs r);
Regs player_cursor_put(Regs r);
Regs player_next_palette(Regs r);
Regs player_set_palette(Regs r);
Regs player_fill_background(Regs r);
Regs player_copy_to_vram(Regs r);
Regs player_clear_program_display(Regs r);
Regs player_mark_program(Regs r);
Regs player_mark_disc_tracks(Regs r);
Regs player_track_sprite(Regs r);
Regs player_track_sprite_off(Regs r);
Regs player_draw_number(Regs r);
Regs player_draw_numbers(Regs r);
Regs player_blink_stop(Regs r);
Regs player_blink_step(Regs r);
Regs player_end_program_flag(Regs r);
Regs player_blink_program_flag(Regs r);

/* player_meter.c */
Regs player_level_meter(Regs r);
Regs player_meter_row(Regs r);
Regs player_meter_step(Regs r);
Regs player_meter_edge_tile(Regs r);
Regs player_meter_edge_rows(Regs r);
Regs player_meter_cell(Regs r);
Regs player_meter_address(Regs r);

/* player_input.c */
void player_timer_irq(uint8_t a, uint8_t x, uint8_t y);
Regs player_tick(Regs r);
Regs player_vsync(Regs r);
Regs player_pad_act(Regs r);
Regs player_cursor_move(Regs r);
Regs player_numbers_show(Regs r);
Regs player_numbers_hide(Regs r);
Regs player_pad_repeat(Regs r);
Regs player_wait_press(Regs r);
Regs player_wait_frames(Regs r);

#endif
