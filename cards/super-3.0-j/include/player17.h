/*
 * The card's program in banks $17-$1B (run at $4000-$DFFF), which the CD player goes to: a CD+G player. What its
 * files share.
 *
 * The CD unit's subcode port gives, for each frame of audio, a byte of the subchannels P to W. The CD interrupt keeps
 * them in groups of 96 (after a byte with bit 7 set, the sync), and puts each group in a ring of 64. The main loop
 * takes the groups out one at a time, the Q subchannel (bit 6) for the place on the disc, and the six bits R to W as
 * four packs of 24 symbols, deinterleaved across three groups; each pack is put right by its P and Q parity and, if
 * its command is 9 (CD+G), its instruction is run. The pad works a menu of sprites over the picture.
 *
 * A block move pushes Y, A and X and pulls them back: the bytes lie below the stack pointer, where nothing reads
 * them, so they are not game state (Jeff, 2026-11-28) and the C does not carry the registers into its moves. Where
 * a card routine pushes a register it is given (A or X to cd_*, X to ex_binbcd), the value is passed where it is
 * known and 0 where it only reaches such a byte; each routine's header says which. Only the abi_ wrappers meet the
 * CPU.
 */
#ifndef PLAYER17_H
#define PLAYER17_H

#include "player.h"

/* TII, without the pushes of Y, A and X, which nothing reads back. */
static inline void cdg_move_up(uint16_t source, uint16_t destination, uint16_t length)
{
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + i), byte);
    }
}

/* TIA, without the pushes of Y, A and X: the destination goes back and forth between two bytes. */
static inline void cdg_move_alternate(uint16_t source, uint16_t destination, uint16_t length)
{
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = rd8((uint16_t)(source + i));

        wr8((uint16_t)(destination + (i & 1)), byte);
    }
}

/* A card routine's A on its way out, or the A it was given where it leaves A alone. */
static inline uint8_t cdg_exit_a(CardExit e, uint8_t a)
{
    return e.set_a ? e.a : a;
}

/* player17_start.c */
void cdg_start(void);
void cdg_clear_ram(void);
void cdg_set_vectors(void);
void cdg_setup(void);
void cdg_scroll_home(void);
void cdg_make_map(void);
void cdg_wait_frame(void);
void cdg_main_loop(void);
void cdg_load_sprites(void);
void cdg_set_colors(void);

/* player17_irq.c */
void cdg_vdc_irq(uint8_t a, uint8_t x, uint8_t y);
void cdg_colors_out(void);
void cdg_pad_repeat(void);

/* player17_subcode.c */
void cdg_subcode_stop(void);
void cdg_ring_reset(void);
void cdg_subcode_start(void);
void cdg_cd_irq(uint8_t a, uint8_t x, uint8_t y);
void cdg_take_subcode(void);
void cdg_store_group(void);
bool cdg_ring_take(void);
void cdg_take_q(void);
bool cdg_next_pack(void);

/* player17_decode.c */
void cdg_decode_pack(void);
void cdg_unscramble(void);
void cdg_run_instruction(uint8_t y);
void cdg_fill_screen(uint8_t color);
void cdg_fill_tile(void);
void cdg_memory_preset(void);
uint8_t cdg_color_planes(void);
void cdg_correct_pack(void);

/* player17_tiles.c */
void cdg_border_preset(void);
void cdg_load_colors_low(void);
void cdg_load_colors(uint8_t x);
void cdg_load_colors_high(void);
void cdg_tile_block(void);
void cdg_draw_tile(void);
void cdg_tile_block_xor(void);
bool cdg_tile_off_screen(void);
void cdg_column_on(uint8_t column);
void cdg_row_on(uint8_t row);
void cdg_read_tile(void);
void cdg_tile_place(void);
void cdg_write_tile(void);
void cdg_tile_rows(void);
void cdg_row_bits(uint8_t dots);
void cdg_row_planes(void);
void cdg_tile_masks(void);
void cdg_row_merge(void);

/* player17_scroll.c */
void cdg_scroll_preset(void);
void cdg_scroll(void);
void cdg_scroll_copy(void);
void cdg_scroll_offsets(void);
void cdg_scroll_tiles(void);
void cdg_shift_rows_back(void);
void cdg_shift_rows_on(void);
void cdg_shift_columns_back(void);
void cdg_shift_columns_on(void);
void cdg_map_row_to(uint8_t row);
void cdg_map_row_from(uint8_t row);
void cdg_copy_map_column(void);
void cdg_copy_map_row(void);
void cdg_copy_words(uint8_t words);
void cdg_fill_row(uint8_t row);
void cdg_fill_column(uint8_t column, uint8_t y);
void cdg_column_mask_fill(uint8_t mask);
void cdg_copy_column(uint8_t y);
void cdg_shift_column(void);
void cdg_shift_word(uint8_t y);
void cdg_column_masks(void);
void cdg_fill_tile_row(void);
void cdg_fill_tile_halves(void);
void cdg_fill_half_tile(void);
void cdg_mask_tile(uint8_t y);

/* player17_menu.c */
void cdg_frame(void);
void cdg_numbers_if_shown(void);
void cdg_channel_if_shown(void);
void cdg_item_play(void);
void cdg_item_pause(void);
void cdg_item_stop(void);
void cdg_item_back(void);
void cdg_item_forward(void);
void cdg_item_channel_up(void);
void cdg_item_channel_down(void);
void cdg_item_time(void);
void cdg_item_repeat(void);
void cdg_item_disc(void);
void cdg_item_leave(void);
void cdg_leave(void);
void cdg_check_end(void);
void cdg_resume(void);
void cdg_seek_track(void);
void cdg_track_start_time(void);
void cdg_wait_disc(void);
void cdg_menu_start(void);
void cdg_show_channel(void);
void cdg_show_numbers(void);
void cdg_menu_run(uint8_t item);
void cdg_menu_dispatch(uint8_t x);
void cdg_pad_act(uint8_t buttons);
void cdg_cursor_put(void);
void cdg_cursor_place(uint8_t item);
void cdg_menu_toggle_on_press(void);
void cdg_menu_toggle(void);
void cdg_menu_show(void);
void cdg_menu_sprites_out(void);
uint8_t cdg_menu_lights(void);
void cdg_light(uint8_t icon, uint8_t palette);
void cdg_light_at_once(uint8_t icon);
void cdg_light_off(uint8_t icon);
void cdg_lights_clear(void);
void cdg_numbers_reset(void);
void cdg_numbers_hide(void);
void cdg_number_sprites_out(void);
void cdg_blank(void);
void cdg_wait_frames(uint8_t frames);
void cdg_disc_last(void);
void cdg_check_drive(uint8_t result);
void cdg_restart(void);
void cdg_seek_first(void);

#endif
