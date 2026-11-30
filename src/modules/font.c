/*
 * The font (include/npce/font.h): a code found in the game's table, its glyph copied into the canvas's form. The
 * card's routine found a glyph by Shift-JIS rules over its own font's rows and unpacked its 12-dot glyphs; those rules
 * are now the game's, in the table and glyphs it supplies (docs/system-card.md section 8.2).
 */
#include "npce/font.h"

int npce_font_glyph(const npce_font *font, uint16_t code, uint8_t out[32])
{
    uint32_t lo = 0, hi = font->codes;
    uint32_t g;

    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;

        if (font->code[mid] < code)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo == font->codes || font->code[lo] != code)
        return 0;
    g = font->glyph[lo];
    if (g >= font->glyphs || font->width == 0 || font->width > 16 || font->height == 0 || font->height > 16)
        return 0;
    for (int row = 0; row < 16; row++) {
        uint16_t bits = 0;

        if (row < font->height) {
            const uint8_t *b = font->bits + ((size_t)g * font->height + row) * 2;

            bits = (uint16_t)(((b[0] << 8) | b[1]) & ((1u << 16) - (1u << (16 - font->width))));
        }
        out[2 * row] = (uint8_t)(bits >> 8);
        out[2 * row + 1] = (uint8_t)bits;
    }
    return 1;
}

void npce_font_tiles(npce_tiles tiles, uint32_t first, const uint8_t glyph[32], uint8_t ink, uint8_t paper)
{
    uint8_t texels[4][64];

    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int set = (glyph[2 * y + (x >> 3)] >> (7 - (x & 7))) & 1;

            texels[(y >> 3) * 2 + (x >> 3)][(y & 7) * 8 + (x & 7)] = (uint8_t)((set ? ink : paper) & 0x0F);
        }
    npce_tiles_write(tiles, first, texels, 4, NPCE_TILES_PACKED);
}
