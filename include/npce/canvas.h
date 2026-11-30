/*
 * canvas.h: the canvas, an optional module (docs/native-engine-plan.md, section 8 and stage 10).
 *
 * A bitmap of 256 by 256 dots in 16 colours, drawn on with dots, lines, boxes, flood fills and characters, and written
 * into an engine tile set as 32 x 32 tiles of 8 x 8 for a layer to show. Converted from the record of a card's drawing
 * routines (cards/): each call does what its routine did, dot for dot,
 * including what those routines did that a careful reader would not expect (said at each call). The bitmap is the
 * module's own; there is no console memory, address or port. It needs no data: its tables are arithmetic.
 *
 * Coordinates are dots, 0 to 255, as the routines took them: x across, y down. Colours are 0-15. Calls are the game
 * thread's. A game links npce_canvas.
 */
#ifndef NPCE_CANVAS_H
#define NPCE_CANVAS_H

#include "npce/npce.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The canvas. The game holds it (a static is enough) and zeroes it before use; its fields are the module's.
 * `bytes` is the bitmap as tiles in the console's planar layout (npce_tiles_write's NPCE_TILES_PLANAR): tile t is
 * bytes[32 t ...], the tile of dots (8 c, 8 r) being t = 32 r + c.
 */
typedef struct npce_canvas {
    uint8_t bytes[1024 * 32];
    uint8_t held_row, held_column;  /* the word whose planes are held (0xFF: none): the routines' shortcut, kept */
    uint8_t held[4];
    uint8_t seeds[256];             /* the flood fill's seeds, two bytes each, as the routine kept them */
    uint8_t seed_top;
    uint8_t written[1024 / 8];      /* tiles unchanged since the last write (none in a zeroed canvas) */
} npce_canvas;

/*
 * The System Card's graphics entry (grp_bios, its 17 functions in bank 3) drew into a bitmap in video memory set up by
 * grp_set_base (_AX the bitmap's address, _BX the flood fill's stack); a call gave a dot as _AL its row and _AH its
 * column, a second as _BL and _BH, the colour in _DL, and read nothing back but grp_point's colour in A. Now the canvas is
 * an object the game holds, each call takes it, and no address is given: grp_set_base, grp_get_base and grp_dot_address
 * (video memory places) have nothing to become. grp_set_mode's two bits (12 dots; the game's own glyph) are arguments of
 * the character calls. grp_show_text drew the card's own message from its ROM: not provided.
 *
 * grp_clear (function 4): the whole bitmap, 16,384 words, zeroed. The same now.
 */
void npce_canvas_clear(npce_canvas *c);     /* every dot 0 (the held word is not forgotten, as the routine's) */
/* grp_forget_dot (function 1): nothing given; the planes it held forgotten. The same now. */
void npce_canvas_forget(npce_canvas *c);

/* grp_dot (function 5): _AX the dot, _DL the colour. Now x, y and the colour. */
void npce_canvas_dot(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour);
/* grp_point (function 6): _AX the dot; read back its colour in A. Now returned. */
uint8_t npce_canvas_point(npce_canvas *c, uint8_t x, uint8_t y);

/*
 * grp_line (function 7): _AX and _BX the ends, _DL the colour. A line from (x0, y0) to (x1, y1). A vertical line stops one dot before its far end, as the routine's did; the
 * others reach both ends. A sloped line takes the held word's planes for dots in the word it last drew or read (the
 * routine's shortcut), so a line after other drawing in that word may draw what the routine drew there.
 */
void npce_canvas_line(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour);
/* grp_box (function 8): _AX and _BX the corners, _DL the colour: the outline (its two sides stop a dot short of the
 * bottom row, which the bottom line draws). grp_fill_box (function 9): the same, filled. */
void npce_canvas_box(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour);
void npce_canvas_fill_box(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour);

/*
 * grp_paint (function 10): _AX the dot, _DL the colour, the stack from grp_set_base. A flood fill from (x, y) over the
 * dots of that dot's colour. As the routine: 128 seeds at most, more wrapping over
 * the first; the row below a span scanned from the column equal to that row's number, not the span's left end. The
 * routine left the card when a span lay on row 0 (it returned through two bytes it left on its stack); here the fill
 * goes on as the routine's loop did and returns, and the call answers 1 to say it was that case, else 0.
 */
int npce_canvas_paint(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour);

/* grp_paint_border (function 11): _AX the dot, _BX the border colours a bit each, _DL the colour. A flood fill from
 * (x, y) up to the colours of `borders`' set bits (bit n colour n) and `colour` itself (0-15). */
void npce_canvas_paint_border(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour, uint16_t borders);

/*
 * grp_char (function 14): _AX the top left dot, _BX the character's Shift-JIS code (fetched with ex_getfnt) or, with
 * grp_set_mode's bit 2, the address of the game's own 32-byte glyph; _DL the ink, _CL bit 7 no ink, bit 6 no paper, its
 * low nibble the paper. Now the glyph itself (npce_font_glyph gives a font's), and the size, ink, paper and flags.
 * A character's glyph (font.h's form: 32 bytes, 16 rows of two, bit 7 leftmost) with its top left dot at (x, y): its
 * set dots `ink`, the others `paper`, either left out by NPCE_CANVAS_NO_INK, NPCE_CANVAS_NO_PAPER. `twelve`: a 12-dot
 * glyph, 12 rows of 12 dots. It stops at the canvas's right and bottom edges.
 */
enum { NPCE_CANVAS_NO_INK = 0x80, NPCE_CANVAS_NO_PAPER = 0x40 };
void npce_canvas_char(npce_canvas *c, uint8_t x, uint8_t y, const uint8_t glyph[32], int twelve, uint8_t ink,
                      uint8_t paper, uint8_t flags);

/* grp_char_dots (function 15): as grp_char, _CH's low nibble and high nibble the box's size less one across and down.
 * The same glyph enlarged: each dot a box of `across` + 1 by `down` + 1 dots (0-15 each), held within the canvas. */
void npce_canvas_char_dots(npce_canvas *c, uint8_t x, uint8_t y, const uint8_t glyph[32], int twelve, uint8_t ink,
                           uint8_t paper, uint8_t flags, uint8_t across, uint8_t down);

/*
 * No routine of the card's: its bitmap was already the tiles the console showed. The canvas's tiles into a tile set of 8 x 8 tiles, from tile `first` (1,024 of them), only those changed since the
 * last write (all of them the first time).
 */
void npce_canvas_write(npce_canvas *c, npce_tiles tiles, uint32_t first);

/*
 * grp_map_fill (function 12): _AX the dot whose tile comes first, _BX the map's row and column, _CH and _CL the width and
 * height, _DL the palette; it wrote the console's map in video memory. Now the engine's map. A rectangle of a map, w by h
 * entries from (map_x, map_y), filled with the canvas's tiles from the tile of dot (x, y),
 * a row of the map a row of 32 tiles on, in `palette`: as the routine filled the console's map. `first` is where
 * npce_canvas_write put the canvas's tiles. The rectangle must lie within the map.
 */
void npce_canvas_map(npce_canvas *c, npce_map map, uint32_t map_x, uint32_t map_y, uint8_t w, uint8_t h, uint8_t x,
                     uint8_t y, uint8_t palette, uint32_t first);

#ifdef __cplusplus
}
#endif

#endif
