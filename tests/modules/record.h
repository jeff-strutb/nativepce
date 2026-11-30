/* The record run as it is (record.c): what the checks call. Test code only. */
#ifndef MODULES_RECORD_H
#define MODULES_RECORD_H

#include <stdint.h>

void rec_init(const uint8_t *card_image);

#include "meaning.h"

void rec_game(const uint8_t *bytes, uint32_t size);
void rec_songs_reset(uint8_t setup);
void rec_songs_banks(void);
void rec_songs_tables(uint16_t songs, uint16_t waves, uint16_t envelopes, uint16_t fm, uint16_t pe, uint16_t pc);
void rec_songs_on(uint8_t by_picture);
void rec_songs_off(void);
void rec_songs_play(uint8_t song, uint8_t wave);
uint8_t rec_songs_playing(uint8_t track);
void rec_songs_stop(uint8_t track, uint8_t voices);
void rec_songs_stop_all(void);
void rec_songs_pause(uint8_t voices);
void rec_songs_resume(uint8_t which);
void rec_songs_fade(uint8_t step);
void rec_songs_divider(uint8_t steps);
void rec_songs_tempo(uint8_t tempo);
int rec_songs_step(void);
uint8_t rec_timer_count(void);
uint8_t rec_ram(uint16_t addr);
void rec_psg(psg_meaning *out, int clear_counts);

int32_t rec_font_index(uint16_t code);
int rec_font(uint16_t code, int twelve, uint8_t out[32]);

void rec_canvas_start(void);
void rec_canvas_clear(void);
void rec_canvas_forget(void);
void rec_canvas_dot(uint8_t x, uint8_t y, uint8_t c);
uint8_t rec_canvas_point(uint8_t x, uint8_t y);
void rec_canvas_line(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c);
void rec_canvas_box(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c);
void rec_canvas_fill_box(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c);
int rec_canvas_paint(uint8_t x, uint8_t y, uint8_t c);
void rec_canvas_paint_border(uint8_t x, uint8_t y, uint8_t c, uint16_t borders);
void rec_canvas_char(uint8_t x, uint8_t y, uint8_t mode, uint16_t code, const uint8_t glyph[32], uint8_t flags_bg,
                    uint8_t fg, int dots, uint8_t across, uint8_t down);
void rec_canvas_map(uint8_t x, uint8_t y, uint8_t map_x, uint8_t map_y, uint8_t w, uint8_t h, uint8_t palette,
                    uint8_t map_width_bits);
const uint16_t *rec_vram(void);
uint16_t rec_canvas_base(void);

#endif
