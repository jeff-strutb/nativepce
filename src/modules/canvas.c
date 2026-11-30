/*
 * The canvas (include/npce/canvas.h), converted from the record of a card's drawing routines; which routine each
 * function comes from is listed in tests/modules, which holds each to it. The record drew into the console's memory; here
 * the bitmap is the canvas's bytes, laid out as that memory was (a tile's planes 0 and 1 in its first eight words, planes
 * 2 and 3 in its next eight, a word a row), so the same arithmetic finds the same dot. Its tables were bit masks and
 * multiples, computed here.
 *
 * Kept because it changes what is drawn: the planes of the word last drawn or read held and used again for a dot in that
 * word (a dot, a point read), and not re-keyed by a horizontal line; the flood fill's 256-byte seed stack with its
 * byte-wide top; its scan of the row below a span from the column equal to that row's number.
 */
#include "npce/canvas.h"

enum { NO_DOT = 0xFF, TILE_COLUMN_BITS = 0xF8, NEXT_TILE_ROW = 0x1F9, EDGE = 0xFF };

/* ---- the bitmap, by word address (32 x 32 tiles of 16 words) ---- */

static uint8_t byte_at(const npce_canvas *c, uint16_t word, int high)
{
    return c->bytes[((word & 0x3FFF) << 1) | high];
}

static void byte_put(npce_canvas *c, uint16_t word, int high, uint8_t v)
{
    c->bytes[((word & 0x3FFF) << 1) | high] = v;
    c->written[(word & 0x3FFF) >> 7] &= (uint8_t)~(1 << (((word & 0x3FFF) >> 4) & 7));
}

/* The word of dot (x, y). */
static uint16_t dot_word(uint8_t x, uint8_t y)
{
    return (uint16_t)((y & 7) + ((y >> 3) << 9) + ((x & TILE_COLUMN_BITS) << 1));
}

static uint8_t dot_mask(uint8_t x)
{
    return (uint8_t)(0x80 >> (x & 7));
}

/* A plane's byte with the masked dots given the colour's bit for the plane. */
static uint8_t paint(uint8_t value, uint8_t mask, uint8_t colour, unsigned plane)
{
    value &= (uint8_t)~mask;
    if (colour & (1u << plane))
        value |= mask;
    return value;
}

/* The masked dots of the word given the colour, all four planes, read from the bitmap; the bytes held. */
static void plot_mask(npce_canvas *c, uint16_t word, uint8_t mask, uint8_t colour)
{
    for (unsigned plane = 0; plane < 4; plane++) {
        uint16_t w = (uint16_t)(word + (plane >> 1) * 8);
        uint8_t v = paint(byte_at(c, w, plane & 1), mask, colour, plane);

        byte_put(c, w, plane & 1, v);
        c->held[plane] = v;
    }
}

/* As plot_mask, nothing held: a character's row. */
static void plane_mask(npce_canvas *c, uint16_t word, uint8_t mask, uint8_t colour)
{
    for (unsigned plane = 0; plane < 4; plane++) {
        uint16_t w = (uint16_t)(word + (plane >> 1) * 8);

        byte_put(c, w, plane & 1, paint(byte_at(c, w, plane & 1), mask, colour, plane));
    }
}

void npce_canvas_clear(npce_canvas *c)
{
    for (uint32_t i = 0; i < sizeof c->bytes; i++)
        c->bytes[i] = 0;
    for (uint32_t i = 0; i < sizeof c->written; i++)
        c->written[i] = 0;
}

void npce_canvas_forget(npce_canvas *c)
{
    c->held_row = c->held_column = NO_DOT;
}

static void dot_read(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour)
{
    c->held_column = (uint8_t)(x & TILE_COLUMN_BITS);
    c->held_row = y;
    plot_mask(c, dot_word(x, y), dot_mask(x), colour);
}

/* A dot: from the held planes when it is in the held word, else read from the bitmap */
void npce_canvas_dot(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour)
{
    uint16_t word;

    if (y != c->held_row || (x & TILE_COLUMN_BITS) != c->held_column) {
        dot_read(c, x, y, colour);
        return;
    }
    word = dot_word(x, y);
    for (unsigned plane = 0; plane < 4; plane++) {
        c->held[plane] = paint(c->held[plane], dot_mask(x), colour, plane);
        byte_put(c, (uint16_t)(word + (plane >> 1) * 8), plane & 1, c->held[plane]);
    }
}

/* A dot's colour: from the held planes when it is in the held word, else read, held and keyed */
uint8_t npce_canvas_point(npce_canvas *c, uint8_t x, uint8_t y)
{
    uint8_t mask = dot_mask(x);
    uint8_t colour = 0;

    if (y != c->held_row || (x & TILE_COLUMN_BITS) != c->held_column) {
        uint16_t word = dot_word(x, y);

        c->held_column = (uint8_t)(x & TILE_COLUMN_BITS);
        c->held_row = y;
        for (unsigned plane = 0; plane < 4; plane++)
            c->held[plane] = byte_at(c, (uint16_t)(word + (plane >> 1) * 8), plane & 1);
    }
    for (unsigned plane = 0; plane < 4; plane++)
        if (c->held[plane] & mask)
            colour |= (uint8_t)(1u << plane);
    return colour;
}

/* Row y from column x0 to x1 (x0 the lower): the first tile's part, whole tiles, the last tile's part */
static void hline(npce_canvas *c, uint8_t y, uint8_t x0, uint8_t x1, uint8_t colour)
{
    uint16_t word = dot_word(x0, y);
    uint8_t tiles = (uint8_t)((uint8_t)((x1 & TILE_COLUMN_BITS) - (x0 & TILE_COLUMN_BITS)) >> 3);
    uint8_t from = (uint8_t)(0xFF >> (x0 & 7));
    uint8_t to = (uint8_t)(0xFF << (7 - (x1 & 7)));

    if (tiles == 0) {
        plot_mask(c, word, (uint8_t)(from & to), colour);
        return;
    }
    plot_mask(c, word, from, colour);
    word = (uint16_t)(word + 16);
    /* the whole tiles between, each byte all set or all clear by the colour's planes */
    for (uint8_t n = tiles; --n != 0;) {
        for (unsigned plane = 0; plane < 4; plane++)
            byte_put(c, (uint16_t)(word + (plane >> 1) * 8), plane & 1, (colour & (1u << plane)) ? 0xFF : 0);
        word = (uint16_t)(word + 16);
    }
    plot_mask(c, word, to, colour);
}

/* Column x from row y0 up to the row before y1 */
static void vline(npce_canvas *c, uint8_t x, uint8_t y0, uint8_t y1, uint8_t colour)
{
    for (uint8_t y = y0; y != y1; y++)
        dot_read(c, x, y, colour);
}

/* Rows y0 to y1, each from x0 to x1 */
static void fill_rows(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour)
{
    for (uint8_t y = y0;; y++) {
        hline(c, y, x0, x1, colour);
        if (y == y1)
            break;
    }
}

static void order(uint8_t *a, uint8_t *b)
{
    if (*a >= *b) {
        uint8_t t = *a;

        *a = *b;
        *b = t;
    }
}

/* A sloped line: Bresenham's, the longer distance stepped, the last dot as any dot */
static void line_sloped(npce_canvas *c, uint8_t x, uint8_t y, uint8_t x1, uint8_t y1, uint8_t colour)
{
    uint8_t major = x1 >= x ? (uint8_t)(x1 - x) : (uint8_t)(x - x1);
    uint8_t minor = y1 >= y ? (uint8_t)(y1 - y) : (uint8_t)(y - y1);
    uint8_t across = x1 == x ? 0 : x1 < x ? 0xFF : 1;
    uint8_t down = y1 == y ? 0 : y1 < y ? 0xFF : 1;
    int steep = 0;
    uint16_t error;
    uint8_t count = 0;

    if (minor >= major) {
        uint8_t t = major;

        major = minor;
        minor = t;
        steep = 1;
    }
    error = (uint16_t)(2u * minor - major);
    for (;;) {
        if (count == major) {
            npce_canvas_dot(c, x, y, colour);
            return;
        }
        count++;
        npce_canvas_dot(c, x, y, colour);
        while (!(error & 0x8000) && error != 0) {
            if (steep)
                x = (uint8_t)(x + across);
            else
                y = (uint8_t)(y + down);
            error = (uint16_t)(error - 2u * major);
        }
        if (steep)
            y = (uint8_t)(y + down);
        else
            x = (uint8_t)(x + across);
        error = (uint16_t)(error + 2u * minor);
    }
}

void npce_canvas_line(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour)
{
    if (y0 == y1) {
        order(&x0, &x1);
        hline(c, y0, x0, x1, colour);
    } else if (x0 != x1) {
        line_sloped(c, x0, y0, x1, y1, colour);
    } else {
        order(&y0, &y1);
        vline(c, x0, y0, y1, colour);
    }
}

void npce_canvas_box(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour)
{
    order(&x0, &x1);
    order(&y0, &y1);
    hline(c, y0, x0, x1, colour);
    hline(c, y1, x0, x1, colour);
    vline(c, x0, y0, y1, colour);
    vline(c, x1, y0, y1, colour);
}

void npce_canvas_fill_box(npce_canvas *c, uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t colour)
{
    order(&x0, &x1);
    order(&y0, &y1);
    fill_rows(c, x0, y0, x1, y1, colour);
}

/* ---- flood fills ---- */

static void push_seed(npce_canvas *c, uint8_t x, uint8_t y)
{
    c->seeds[c->seed_top++] = x;
    c->seeds[c->seed_top++] = y;
}

/* Whether a dot stops the fill: for a fill a colour other than the seed's, for a border fill a border's. */
typedef struct fill {
    uint8_t seed_colour;
    const uint8_t *borders;     /* 0: a fill to the seed's colour */
} fill;

static int stops(npce_canvas *c, const fill *f, uint8_t x, uint8_t y)
{
    uint8_t colour = npce_canvas_point(c, x, y);

    return f->borders ? f->borders[colour] != 0 : colour != f->seed_colour;
}

/* A row scanned: a dot that does not stop the fill, after one that does, is a seed */
static void scan(npce_canvas *c, const fill *f, uint8_t y, uint8_t from, uint8_t last)
{
    int after_stop = 1;

    for (uint8_t x = from;; x++) {
        if (stops(c, f, x, y)) {
            after_stop = 1;
        } else if (after_stop) {
            push_seed(c, x, y);
            after_stop = 0;
        }
        if (x == last)
            break;
    }
}

/* The spans of both fills: each seed widened left and right, drawn, and its neighbours scanned. */
static int spans(npce_canvas *c, const fill *f, uint8_t x, uint8_t y, uint8_t colour)
{
    int left_card = 0;

    c->seed_top = 0;
    push_seed(c, x, y);
    do {
        uint8_t row, seed_x, left, right;

        row = c->seeds[--c->seed_top];
        seed_x = c->seeds[--c->seed_top];
        x = seed_x;
        for (;;) {
            if (stops(c, f, x, row))
                break;
            x--;
            if (x == EDGE)
                break;
        }
        left = (uint8_t)(x + 1);
        x = seed_x;
        for (;;) {
            x++;
            if (stops(c, f, x, row))
                break;
            if (x == 0)
                break;
        }
        right = (uint8_t)(x - 1);
        if (right < left)
            continue;
        hline(c, row, left, right, colour);
        if (row != 0)
            scan(c, f, (uint8_t)(row - 1), left, right);
        else
            left_card = 1;
        if (row != EDGE) {
            if (f->borders)
                scan(c, f, (uint8_t)(row + 1), left, right);
            else
                scan(c, f, (uint8_t)(row + 1), (uint8_t)(row + 1), row != 0 ? right : 2);
        }
    } while (c->seed_top != 0);
    return left_card;
}

int npce_canvas_paint(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour)
{
    fill f = { 0, 0 };

    f.seed_colour = npce_canvas_point(c, x, y);
    if (f.seed_colour == colour)
        return 0;
    return spans(c, &f, x, y, colour);
}

void npce_canvas_paint_border(npce_canvas *c, uint8_t x, uint8_t y, uint8_t colour, uint16_t borders)
{
    uint8_t marks[16] = { 0 };
    fill f = { 0, marks };

    if (npce_canvas_point(c, x, y) == colour)
        return;
    for (unsigned n = 0; n < 16; n++)
        if (borders & (1u << n))
            marks[n]++;
    marks[colour & 0x0F]++;
    (void)spans(c, &f, x, y, colour);
}

/* ---- characters ---- */

/* A character: each row's dots and their inverse shifted to the column over three bytes, drawn a tile apart while on the
 * canvas, the set dots in ink, the others in paper; down the rows, tile row by tile row, to the canvas's bottom. */
void npce_canvas_char(npce_canvas *c, uint8_t x, uint8_t y, const uint8_t glyph[32], int twelve, uint8_t ink,
                      uint8_t paper, uint8_t flags)
{
    uint16_t word = dot_word(x, y);
    uint8_t shift = (uint8_t)(x & 7);
    uint8_t bytes = twelve ? 24 : 32;
    uint8_t second_mask = twelve ? 0xF0 : 0xFF;
    uint8_t down = y;
    uint8_t set[3] = { 0 }, clear[3] = { 0 };

    for (uint8_t i = 0;;) {
        set[0] = glyph[i];
        set[1] = (uint8_t)(glyph[i + 1] & second_mask);
        set[2] = 0;
        clear[0] = (uint8_t)~set[0];
        clear[1] = (uint8_t)(~set[1] & second_mask);
        clear[2] = 0;
        for (uint8_t s = shift; s != 0; s--) {
            set[2] = (uint8_t)((set[2] >> 1) | (set[1] << 7));
            set[1] = (uint8_t)((set[1] >> 1) | (set[0] << 7));
            set[0] = (uint8_t)(set[0] >> 1);
            clear[2] = (uint8_t)((clear[2] >> 1) | (clear[1] << 7));
            clear[1] = (uint8_t)((clear[1] >> 1) | (clear[0] << 7));
            clear[0] = (uint8_t)(clear[0] >> 1);
        }
        for (int pass = 0; pass < 2; pass++) {
            const uint8_t *row = pass == 0 ? set : clear;
            uint8_t colour = pass == 0 ? ink : (uint8_t)(paper & 0x0F);
            uint8_t across = x;
            uint16_t w = word;

            if (flags & (pass == 0 ? NPCE_CANVAS_NO_INK : NPCE_CANVAS_NO_PAPER))
                continue;
            for (int k = 0; k < 3; k++) {
                plane_mask(c, w, row[k], colour);
                across = (uint8_t)(across + 8);
                if ((across & TILE_COLUMN_BITS) == 0 || k == 2)
                    break;
                w = (uint16_t)(w + 16);
            }
        }
        i = (uint8_t)(i + 2);
        if (i == bytes)
            break;
        if (++down == 0)
            break;
        word = (uint16_t)(word + ((down & 7) == 0 ? NEXT_TILE_ROW : 1));
    }
    c->held_row = c->held_column = NO_DOT;
    c->held[0] = set[2];
    c->held[1] = clear[0];
    c->held[2] = clear[1];
    c->held[3] = clear[2];
}

/* The far corner of a glyph dot's box: the near one plus the size, held at 255. */
static uint8_t far(uint8_t near, uint8_t size)
{
    unsigned s = (unsigned)near + size;

    return s > 0xFF ? EDGE : (uint8_t)s;
}

/* An enlarged character: each dot of the glyph a filled box, ink or paper, held within the canvas */
void npce_canvas_char_dots(npce_canvas *c, uint8_t x, uint8_t y, const uint8_t glyph[32], int twelve, uint8_t ink,
                           uint8_t paper, uint8_t flags, uint8_t across, uint8_t down)
{
    uint8_t dots = twelve ? 12 : 16;
    uint8_t bytes = twelve ? 24 : 32;

    across &= 0x0F;
    down &= 0x0F;
    for (uint8_t i = 0;;) {
        uint16_t bits = (uint16_t)((glyph[i] << 8) | glyph[i + 1]);
        uint8_t y1 = far(y, down);
        uint8_t column = x;

        for (uint8_t n = dots;;) {
            uint8_t x1 = far(column, across);
            int on = (bits & 0x8000) != 0;

            bits = (uint16_t)(bits << 1);
            if (on ? !(flags & NPCE_CANVAS_NO_INK) : !(flags & NPCE_CANVAS_NO_PAPER))
                fill_rows(c, column, y, x1, y1, on ? ink : (uint8_t)(paper & 0x0F));
            if (x1 == EDGE)
                break;
            column = (uint8_t)(x1 + 1);
            if (--n == 0)
                break;
        }
        if (y1 == EDGE)
            break;
        y = (uint8_t)(y1 + 1);
        i = (uint8_t)(i + 2);
        if (i == bytes)
            break;
    }
}

/* ---- to the engine ---- */

void npce_canvas_write(npce_canvas *c, npce_tiles tiles, uint32_t first)
{
    for (uint32_t t = 0; t < 1024;) {
        uint32_t run;

        if (c->written[t >> 3] & (1 << (t & 7))) {
            t++;
            continue;
        }
        for (run = t; run < 1024 && !(c->written[run >> 3] & (1 << (run & 7))); run++)
            c->written[run >> 3] |= (uint8_t)(1 << (run & 7));
        npce_tiles_write(tiles, first + t, c->bytes + t * 32, run - t, NPCE_TILES_PLANAR);
        t = run;
    }
}

/* A map filled: the tile of dot (x, y) on, each map row 32 tiles on */
void npce_canvas_map(npce_canvas *c, npce_map map, uint32_t map_x, uint32_t map_y, uint8_t w, uint8_t h, uint8_t x,
                     uint8_t y, uint8_t palette, uint32_t first)
{
    uint32_t start = first + (dot_word(x, y) >> 4);
    unsigned rows = h ? h : 256, cols = w ? w : 256;
    npce_map_entry row[256];

    (void)c;
    for (unsigned j = 0; j < rows; j++) {
        for (unsigned i = 0; i < cols; i++) {
            row[i].tile = (uint16_t)(start + 32 * j + i);
            row[i].palette = (uint8_t)(palette & 0x0F);
        }
        npce_map_write(map, map_x, map_y + j, cols, 1, row);
    }
}
