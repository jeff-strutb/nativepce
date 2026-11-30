/*
 * font.h: the font, an optional module (docs/native-engine-plan.md, section 8 and stage 10).
 *
 * A character's glyph by its code, from a font the game supplies, in the form the canvas draws (canvas.h), and a glyph
 * written into an engine tile set. The module holds no font: where a game's font comes from is its own business, as
 * its art is. A game links npce_font. Calls are the game thread's.
 *
 * What it stands for. The System Card's font entry, ex_getfnt (with sjis_to_font_index and expand_12dot_glyph under
 * it): the caller gave a Shift-JIS code in _AX, a buffer in _BX and the size in _DH (bit 0: 12 dots), and got the
 * glyph's 32 bytes in its buffer, or A 1 for a code the card's font did not hold. The card's own font, in its own
 * banks, is gone: a game converted from such code supplies a font with the codes it used (its table can be made with
 * the same rules: docs/system-card.md section 8.2), and calls npce_font_glyph where it called ex_getfnt.
 */
#ifndef NPCE_FONT_H
#define NPCE_FONT_H

#include "npce/npce.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * A font: glyphs of one size, and a table from a character's code to its glyph. A glyph is `height` rows of two bytes,
 * bit 7 of a row's first byte its leftmost dot; dots past `width` are not drawn. The card's two sizes are 16 x 16 and
 * 12 x 12; any up to 16 x 16 may be given. Codes are any 16-bit numbers (Shift-JIS, as the card's, or the game's own),
 * in rising order.
 */
typedef struct npce_font {
    uint8_t width, height;      /* 1 to 16 each */
    uint32_t glyphs;
    const uint8_t *bits;        /* glyphs x height x 2 bytes */
    uint32_t codes;
    const uint16_t *code;       /* codes entries, rising */
    const uint32_t *glyph;      /* the glyph of code[i] */
} npce_font;

/*
 * ex_getfnt, as the game calls it now: the glyph of `code` into `out` in the canvas's form (16 rows of two bytes, the
 * dots past the font's width and height clear); 1 found, 0 (and `out` untouched) for a code the font does not hold.
 */
int npce_font_glyph(const npce_font *font, uint16_t code, uint8_t out[32]);

/*
 * No routine of the card's: the game wrote a glyph into video memory itself. A glyph (npce_font_glyph's form) written
 * into a tile set of 8 x 8 tiles as four tiles from `first` (top left, top right, bottom left, bottom right), its set
 * dots `ink` and the rest `paper` (0-15).
 *
 * Always four tiles, whatever the font's size: the glyph is the canvas's 16 x 16 form, its dots past the font's width
 * and height paper. A font 8 dots wide or less has nothing in the right two, and 8 high or less nothing in the bottom
 * two, so a game maps only the tiles its font fills (a 6 x 10 font: the left two, a column of the map and two rows);
 * the tiles it does not map are still written, and take their places in the set.
 */
void npce_font_tiles(npce_tiles tiles, uint32_t first, const uint8_t glyph[32], uint8_t ink, uint8_t paper);

#ifdef __cplusplus
}
#endif

#endif
