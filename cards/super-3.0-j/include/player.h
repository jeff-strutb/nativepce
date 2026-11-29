/*
 * The card's CD player (banks 04-08, run at $4000-$DFFF): what its files share.
 *
 * Every block move pushes Y, A and X, so the values those registers hold reach the stack. A routine
 * that makes one, or whose caller makes one later, takes or returns them as a Held. Flags appear only
 * where a caller branches on them, as a bool. Only the abi_ wrappers meet the CPU.
 */
#ifndef PLAYER_H
#define PLAYER_H

#include "card.h"
#include "card_access.h"
#include "syscard.h"

/* A, X and Y as the next block move or push will find them. */
typedef struct {
    uint8_t a, x, y;
} Held;

/* A packed decimal byte, and the carry of the addition or the no-borrow of the subtraction that made it. */
typedef struct {
    uint8_t value;
    bool carry;
} Bcd;

/* A time taken from another: the last digits worked out, and whether it went below zero. */
typedef struct {
    uint8_t a;
    bool negative;
} Difference;

/* A packed decimal byte one was taken from, and whether that borrowed. */
typedef struct {
    uint8_t value;
    bool borrowed;
} Decremented;

/* The typed number and whether the disc has a track of it. */
typedef struct {
    uint8_t digits;
    bool taken;
} DigitTrack;

/* The two digits typed for the intro scan's length: whether both were, and the registers. */
typedef struct {
    Held held;
    bool typed;
} ScanDigits;

/* The shuffle's draw: the registers, and whether every track had been drawn already. */
typedef struct {
    Held held;
    bool all_drawn;
} ShuffleDraw;

/* What loading a widget leaves in X and Y: its first byte, and the offset past its style. */
typedef struct {
    uint8_t x, y;
} WidgetLoaded;

enum { VDC_MAWR = 0, VDC_MARR = 1, VDC_DATA = 2 };

/* ADC with the decimal flag set. */
static inline Bcd bcd_add(uint8_t a, uint8_t b, bool carry_in)
{
    int low = (a & 0x0F) + (b & 0x0F) + (carry_in ? 1 : 0);
    int high = (a & 0xF0) + (b & 0xF0);
    Bcd sum;

    if (low > 0x09) {
        high += 0x10;
        low += 0x06;
    }
    if (high > 0x90) {
        high += 0x60;
    }
    sum.carry = (high & 0xFF00) != 0;
    sum.value = (uint8_t)((low & 0x0F) + (high & 0xF0));
    return sum;
}

/* SBC with the decimal flag set. */
static inline Bcd bcd_sub(uint8_t a, uint8_t b, bool carry_in)
{
    int borrow = carry_in ? 0 : 1;
    int sum = a - b - borrow;
    int low = (a & 0x0F) - (b & 0x0F) - borrow;
    int high = (a & 0xF0) - (b & 0xF0);
    Bcd result;

    if (low & 0xF0) {
        low -= 6;
    }
    if (low & 0x80) {
        high -= 0x10;
    }
    if (high & 0x0F00) {
        high -= 0x60;
    }
    result.carry = (sum & 0xFF00) == 0;
    result.value = (uint8_t)((low & 0x0F) + (high & 0xF0));
    return result;
}

/* TII: Y, A and X pushed, the bytes moved up one at a time, X, A and Y pulled. */
static inline void tii(Held held, uint16_t source, uint16_t destination, uint16_t length)
{
    push8(held.y);
    push8(held.a);
    push8(held.x);
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + i), byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/* TIA: as TII, the destination going back and forth between two bytes. */
static inline void tia(Held held, uint16_t source, uint16_t destination, uint16_t length)
{
    push8(held.y);
    push8(held.a);
    push8(held.x);
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + (i & 1)), byte);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
}

/* A JSR the player makes: ret is the address after it. */
#define CALL(ret, call)  \
    do {                 \
        jsr_push(ret);   \
        call;            \
        jsr_pop();       \
    } while (0)

/* The registers a card routine changed, laid over those held. */
static inline Held held_after(Held held, CardExit e)
{
    if (e.set_a) {
        held.a = e.a;
    }
    if (e.set_x) {
        held.x = e.x;
    }
    if (e.set_y) {
        held.y = e.y;
    }
    return held;
}

/* SMBn: one read and one write of a zero page byte. */
#define SMB(field, bit) RMW8(field, old_, old_ | (1u << (bit)))

/* RMBn: one read and one write of a zero page byte. */
#define RMB(field, bit) RMW8(field, old_, old_ & ~(1u << (bit)))

/* A byte of zero page by its offset, as zp,X reaches it: the offset wraps in the page. */
static inline uint16_t zp_at(uint8_t offset)
{
    return (uint16_t)(0x2000 | offset);
}

/* A VDC register chosen as the player does it: its number kept at CardVdcReg for the interrupts, then the port. */
static inline void select_vdc(uint8_t number)
{
    WR8(CZP->vdc_reg, number);
    WR8(CVDC->addr, number);
}

/* MAWR set to a fixed VRAM address, and the data register chosen. */
static inline void aim_vdc_write(uint16_t at)
{
    select_vdc(VDC_MAWR);
    st1((uint8_t)at);
    st2((uint8_t)(at >> 8));
    select_vdc(VDC_DATA);
}

/* A row number times 32 made in a pair of zero page bytes, as three LSR and ROR pairs do it. */
static inline void row_to_address(uint16_t low_at, uint16_t high_at, uint8_t row)
{
    wr8(low_at, 0);
    wr8(high_at, row);
    for (unsigned i = 0; i < 3; i++) {
        uint8_t high = rd8(high_at);
        uint8_t low;

        wr8(high_at, (uint8_t)(high >> 1));
        low = rd8(low_at);
        wr8(low_at, (uint8_t)((low >> 1) | (uint8_t)(high << 7)));
    }
}

/* ex_bcdbin as the player calls it, X going on the stack inside: the binary value, or the byte given. */
static inline uint8_t bcd_to_binary(uint8_t bcd, uint8_t x)
{
    return ex_bcdbin(bcd, x).value;
}

/* ex_binbcd as the player calls it: the packed decimal value, or the byte given. */
static inline uint8_t binary_to_bcd(uint8_t value, uint8_t x)
{
    return ex_binbcd(value, x).value;
}

/* The CPU's registers, for the abi_ wrappers only. */
static inline Held abi_held(void)
{
    Held held = { cpu.a, cpu.x, cpu.y };

    return held;
}

static inline void abi_leave(Held held)
{
    cpu.a = held.a;
    cpu.x = held.x;
    cpu.y = held.y;
}

/* The wrapper of a routine entered with the registers its block moves push, and leaving them. */
#define HELD_ABI(name)              \
    void abi_##name(void)           \
    {                               \
        abi_leave(name(abi_held())); \
    }

/* player_time.c */
Held player_track_start_times(Held held);
Held player_toc_entry(uint8_t track, uint8_t x);
bool player_check_track(uint8_t track);
bool player_check_repeat_span(uint8_t track);
DigitTrack player_take_digit_track(void);
Held player_program_next(Held held);
Held player_program_previous(Held held);
uint8_t player_busy_or_paused(void);
void player_position_to_track_start(Held held);
Held player_msf_length(Held held);
Held player_msf_program_remaining(Held held);
Held player_msf_remaining_of_disc(Held held);
Difference player_msf_subtract(void);
Held player_program_total_time(Held held);
Held player_program_sum_times(Held held);
Held player_track_length(Held held);
Held player_program_elapsed_time(Held held);
uint8_t player_msf_add_to_sum(void);
uint8_t player_bcd_increment(uint8_t value);
Decremented player_bcd_decrement(uint8_t value);
Held player_program_reload(Held held);
Held player_program_clear_list(Held held);
Held player_read_toc(Held held);
void player_clear_seconds(void);

/* player_drive.c */
Held player_start_play(Held held);
Held player_resume_play(Held held);
Held player_seek_track(Held held);
Held player_drive_result(Held held);
Held player_seek_span_from(Held held);
Held player_read_subq(Held held);
Held player_reset_drive(void);

/* player_command.c */
Held player_command_play(Held held);
Held player_play_if_stopped(Held held);
Held player_play_current(Held held);
Held player_play_track(Held held);
Held player_start_playing(Held held);
Held player_leave_for_disc(Held held);
void player_leave_for_program17(Held held);
Held player_command_stop(void);
Held player_stop(Held held);
Held player_stop_at_disc_start(Held held);
Held player_command_fade(Held held);
Held player_command_play_order(Held held);
Held player_command_repeat(Held held);
Held player_command_intro_scan(void);
ScanDigits player_type_scan_length(Held held);
Held player_command_time_mode(Held held);
Held player_show_total_with_track(void);
Held player_command_auto_pause(Held held);
Held player_command_program_add(Held held);
Held player_show_program(void);
Held player_command_program_clear(Held held);
Held player_command_digit(Held held);

/* player_span.c */
Held player_command_span(Held held);
Held player_span_off(Held held);
Held player_clear_span(void);
Held player_check_span_end(Held held);
Held player_restart_span(Held held);

/* player_show.c */
Held player_clear_playing(void);
Held player_set_paused(void);
Held player_clear_modes(void);
Held player_show_time_mode(void);
Held player_hide_time_mode(void);
Held player_show_program_place(void);
Held player_show_index_label(void);
Held player_update_time(Held held);
Held player_follow_track(Held held);
Held player_show_time(Held held);
Held player_show_no_time(Held held);
Held player_show_track_marks(Held held);
Held player_mark_current_track(Held held);

/* player_screen.c */
WidgetLoaded player_widget_load(uint8_t widget);
Held player_widget_paint_index(uint8_t widget, uint8_t palette);
Held player_widget_light(uint8_t widget);
Held player_widget_plain(uint8_t widget);
Held player_widget_mark(uint8_t widget);
Held player_widget_paint(void);
uint8_t player_row_write(uint8_t words);
uint8_t player_row_read(uint8_t words);
Held player_screen_init(Held held);
void player_clear_state(Held held);
Held player_panel_sprites(Held held);
Held player_cursor_first(Held held);
Held player_cursor_put(Held held);
Held player_next_palette(Held held);
Held player_set_palette(Held held);
Held player_fill_background(void);
void player_copy_to_vram(uint8_t x, uint8_t y);
Held player_clear_program_display(void);
Held player_mark_program(Held held);
Held player_mark_disc_tracks(Held held);
Held player_track_sprite(Held held);
Held player_track_sprite_off(Held held);
Held player_draw_number(uint8_t number, uint8_t x, uint8_t sprite);
void player_draw_numbers(void);
Held player_blink_stop(void);
void player_blink_step(void);
Held player_end_program_flag(Held held);
void player_blink_program_flag(void);

/* player_meter.c */
void player_level_meter(uint8_t latch);
void player_meter_row(uint8_t side, uint8_t column, uint8_t row);
void player_meter_step(void);
uint8_t player_meter_edge_tile(uint8_t tile);
void player_meter_edge_rows(void);
void player_meter_cell(uint8_t tile);
void player_meter_address(uint8_t column, uint8_t row);

/* player_input.c */
void player_timer_irq(uint8_t a, uint8_t x, uint8_t y);
void player_tick(void);
void player_vsync(uint8_t y);
Held player_pad_act(Held held);
Held player_cursor_move(uint8_t button);
Held player_numbers_show(Held held);
Held player_numbers_hide(void);
uint8_t player_pad_repeat(void);
Held player_wait_press(Held held);
Held player_wait_frames(Held held);

/* player_shuffle.c */
ShuffleDraw player_shuffle_draw(Held held);
Held player_shuffle_show(Held held);

/* player_main.c */
void player_main_resume(Held held);
Held player_check_play_end(Held held);
Held player_check_intro_end(Held held);
Held player_run_command(Held held);

/* player_skip.c */
Held player_command_pause(Held held);
Held player_command_forward(Held held);
Held player_skip_forward(Held held);
Held player_skip_to(Held held);
Held player_command_back(Held held);
Held player_command_fast_forward(Held held);
Held player_seek_saved(Held held);
Held player_command_rewind(Held held);
Held player_fade_step(Held held);

#endif
