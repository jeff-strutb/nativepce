/* picture.c: the game's picture calls (api.md 3.1 to 3.4, and 3.6's changes
 * by line). Tiles, maps and
 * the palette are textures on the GPU: a write here records only the texels,
 * words or entries that changed, as writes in the frame being filled. What
 * draw sets is handed to compose.c, which turns it into the renderer's draws.
 * Changes by line become the screen's rows, each a run of parts (from a unit
 * of the frame on) with the values in force there (eng_state): bookkeeping of
 * values, not of pixels; a change of a palette entry makes a new version of
 * the palette, a row of its texture.
 * No picture pixel is made here: the one thing worked out from texels on this
 * thread is npce_sprites_events, a status the game asks for (api.md 3.4).
 * The objects and texture writes are adapted from nativeshvc's picture.c
 * (same owner and licence). */
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "inspect.h"
#include "picture.h"
#include "rr.h"

#define MAX_SPRITES 65536
#define MAX_SIDE 8192           /* a texture's width or height: a map's, an atlas's */

eng_tiles eng_tiles_of[ENG_OBJECTS];
eng_map eng_maps_of[ENG_OBJECTS];
uint32_t eng_ntiles = 1, eng_nmaps = 1;     /* 0: none */

/* three frames: one being filled, one the render thread may be running, and the last it ran, which it keeps for a read
   (rr.h) until it runs another */
#define FRAMES 3
static rr_frame frames[FRAMES];
static int cur;
static uint32_t ntextures = 1;

/* ---- this picture's settings: draw sets the whole picture ---- */
static npce_screen screen;
static npce_limits limits;
static npce_layer layers[2];             /* layer 0, and the SuperGrafx's second (api.md 3.5) */
static npce_sprite *sprites[2];          /* set 0, and the SuperGrafx's second */
static uint32_t nsprites[2];
static size_t cap_sprites[2];
static int sprites_on[2] = { 1, 1 };
static npce_windows windows;             /* zeroed: no windows, both sets everywhere, set 0 in front */

/* the palette, kept between pictures: a 9-bit colour, or ENG_RGB | 0xRRGGBB; the entries changed since it was last
   sent, lo to hi - 1 */
static uint32_t palette[512];
static uint32_t pal_lo = 0, pal_hi = 512;
static uint32_t palette_tex, palette_rows;
static int last_w = 256, last_h = 240;
static int last_top, last_rows;     /* the last picture's border above it, and its rows (0: none drawn yet) */
static int64_t last_uw;             /* its width in the frame's units */

/* ---- changes by line (api.md 3.6): this picture's, in the order made ---- */
#define WHOLE_LINE INT32_MIN    /* npce_line's: the line from its left edge, its border included */
typedef struct { uint32_t line, order; int32_t column; int field; int32_t value; } Change;
static Change *changes;
static size_t nchanges, cap_changes;

static void *grow(void *p, size_t *cap, size_t want, size_t size)
{
    size_t c;
    void *n;
    if (want <= *cap)
        return p;
    c = *cap ? *cap : 256;
    while (c < want)
        c *= 2;
    if (!(n = realloc(p, c * size))) {
        eng_report("nativepce", "no memory for %zu items", c);
        exit(70);
    }
    *cap = c;
    return n;
}

/* ---- textures ---- */
uint32_t eng_texture_id(void) { return ntextures++; }
rr_frame *eng_frame_now(void) { return &frames[cur]; }

void eng_texture_create(rr_frame *f, uint32_t id, uint32_t w, uint32_t h, int format, int flags)
{
    rr_tex_op *o;
    f->texops = (rr_tex_op *)grow(f->texops, &f->cap_texops, f->ntexops + 1, sizeof *f->texops);
    o = &f->texops[f->ntexops++];
    memset(o, 0, sizeof *o);
    o->id = id;
    o->op = RR_TEX_CREATE;
    o->format = (uint8_t)format;
    o->flags = (uint8_t)flags;
    o->w = w;
    o->h = h;
}

uint8_t *eng_texture_write(rr_frame *f, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, int bytes)
{
    rr_tex_op *o;
    size_t n = (size_t)w * h * (size_t)bytes, at = (f->upload_bytes + 15) & ~(size_t)15;
    f->texops = (rr_tex_op *)grow(f->texops, &f->cap_texops, f->ntexops + 1, sizeof *f->texops);
    f->upload = (uint8_t *)grow(f->upload, &f->upload_cap, at + n, 1);
    o = &f->texops[f->ntexops++];
    memset(o, 0, sizeof *o);
    o->id = id;
    o->op = RR_TEX_WRITE;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    o->at = at;
    o->bytes = n;
    f->upload_bytes = at + n;
    return f->upload + at;
}

/* ---- tile sets ---- */
npce_tiles npce_tiles_create(uint8_t size, uint32_t count, uint8_t tpp)
{
    static const char call[] = "npce_tiles_create";
    npce_tiles r = { 0 };
    eng_tiles *o;
    uint32_t s, most_rows, cols;
    if (!eng_on(call, ENG_GAME))
        return r;
    if ((size != 8 && size != 16) || !count || !tpp || tpp > 16 || eng_ntiles == ENG_OBJECTS) {
        eng_report(call, "size %u, count %u, texels_per_pixel %u", size, count, tpp);
        return r;
    }
    /* the atlas: 16 tiles a row, more when it would be taller than MAX_SIDE */
    s = (uint32_t)size * tpp;
    most_rows = MAX_SIDE / s;
    if ((uint64_t)count > (uint64_t)most_rows * most_rows) {
        eng_report(call, "%u tiles of %u texels a side", count, s);
        return r;
    }
    o = &eng_tiles_of[eng_ntiles];
    cols = count < 16 ? count : 16;
    if ((count + cols - 1) / cols > most_rows)
        cols = (count + most_rows - 1) / most_rows;
    r.id = eng_art_id(ENG_ART_TILES);
    if (eng_art_left(ENG_ART_TILES, r.id) && o->size == size && o->count == count && o->tpp == tpp)
        return r;
    o->cols = cols;
    o->rows = (count + cols - 1) / cols;
    o->tex = eng_texture_id();
    o->cls_tex = eng_texture_id();
    o->count = count;
    o->size = size;
    o->tpp = tpp;
    free(o->cls);
    free(o->texels);
    /* a tile never written reads 0, here as on the GPU (a new texture reads 0, rr.h): blank */
    o->cls = (uint8_t *)calloc(count, 1);
    o->texels = (uint8_t *)calloc((size_t)count * s * s, 1);
    if (!o->cls || !o->texels) {
        eng_report(call, "no memory for %u tiles", count);
        exit(70);
    }
    eng_texture_create(&frames[cur], o->tex, o->cols * s, o->rows * s, RR_R8U, 0);
    eng_texture_create(&frames[cur], o->cls_tex, o->cols, o->rows, RR_R8U, 0);
    return r;
}

/* one tile in the console's planar format (V-1, V-12) as a byte a texel */
static void planar(const uint8_t *in, uint32_t size, uint8_t *out)
{
    uint32_t x, y, p;
    if (size == 8) {
        /* words 0-7: planes 0 (low byte) and 1 (high) of a row; 8-15: planes 2 and 3; the leftmost texel bit 7 */
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                uint32_t v = 0;
                for (p = 0; p < 4; p++)
                    v |= (uint32_t)((in[(p / 2) * 16 + y * 2 + (p & 1)] >> (7 - x)) & 1) << p;
                out[y * 8 + x] = (uint8_t)v;
            }
        return;
    }
    /* 16 rows of plane 0, then planes 1, 2 and 3, a little-endian word a row; the leftmost texel bit 15 */
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            uint32_t v = 0;
            for (p = 0; p < 4; p++) {
                uint32_t wd = (uint32_t)in[(p * 16 + y) * 2] | (uint32_t)in[(p * 16 + y) * 2 + 1] << 8;
                v |= ((wd >> (15 - x)) & 1) << p;
            }
            out[y * 16 + x] = (uint8_t)v;
        }
}

/* tiles whose texels have changed, into the textures: each one's class over all its texels, for the layer, which draws only
   the tiles that need it; then a write of texels and of classes for each run of tiles along a row of the atlas */
static void tiles_send(eng_tiles *o, uint32_t first, uint32_t count)
{
    uint32_t s = o->size * o->tpp, tb = s * s, n, a;
    for (n = first; n < first + count; n++) {
        const uint8_t *tx = o->texels + (size_t)n * tb;
        uint32_t i, nz = 0;
        for (i = 0; i < tb; i++)
            nz += tx[i] != 0;
        o->cls[n] = (uint8_t)(nz == 0 ? ENG_TILE_BLANK : nz == tb ? ENG_TILE_SOLID : ENG_TILE_MIXED);
    }
    for (a = first; a < first + count;) {
        uint32_t row = a / o->cols, b = (row + 1) * o->cols, k, y;
        uint8_t *out;
        if (b > first + count)
            b = first + count;
        out = eng_texture_write(&frames[cur], o->tex, (a % o->cols) * s, row * s, (b - a) * s, s, 1);
        for (y = 0; y < s; y++)
            for (k = a; k < b; k++)
                memcpy(out + (size_t)y * (b - a) * s + (size_t)(k - a) * s, o->texels + (size_t)k * tb + (size_t)y * s, s);
        memcpy(eng_texture_write(&frames[cur], o->cls_tex, a % o->cols, row, b - a, 1, 1), o->cls + a, b - a);
        a = b;
    }
}

void eng_tiles_back(uint32_t id, uint32_t first, uint32_t count, const uint8_t *texels)
{
    eng_tiles *o = &eng_tiles_of[id];
    size_t tb = (size_t)(o->size * o->tpp) * (o->size * o->tpp);
    memcpy(o->texels + first * tb, texels, count * tb);
    tiles_send(o, first, count);
}

void npce_tiles_write(npce_tiles t, uint32_t first, const void *data, uint32_t count, npce_tile_format f)
{
    static const char call[] = "npce_tiles_write";
    eng_tiles *o;
    const uint8_t *in = (const uint8_t *)data;
    uint32_t s, tb, n;
    if (!eng_on(call, ENG_GAME))
        return;
    if (!t.id || t.id >= eng_ntiles || !data || (uint64_t)first + count > eng_tiles_of[t.id].count ||
        (f != NPCE_TILES_PLANAR && f != NPCE_TILES_PACKED)) {
        eng_report(call, "tile set %u, first %u, count %u, format %d", t.id, first, count, (int)f);
        return;
    }
    if (!count)
        return;
    o = &eng_tiles_of[t.id];
    if (f == NPCE_TILES_PLANAR && o->tpp != 1) {
        eng_report(call, "the console's planar format has one texel a pixel");
        return;
    }
    s = o->size * o->tpp;
    tb = s * s;
    if (eng_art_undone(ENG_ART_TILES, t.id))
        memcpy(eng_undo_note(ENG_ART_TILES, t.id, first, 0, count, 0, (size_t)count * tb), o->texels + (size_t)first * tb, (size_t)count * tb);
    for (n = 0; n < count; n++) {
        uint8_t *tx = o->texels + (size_t)(first + n) * tb;
        uint32_t i;
        if (f == NPCE_TILES_PLANAR)
            planar(in + (size_t)n * (o->size == 8 ? 32 : 128), o->size, tx);
        else
            for (i = 0; i < tb; i++)
                tx[i] = in[(size_t)n * tb + i] & 15;
    }
    tiles_send(o, first, count);
}

/* ---- maps ---- */
npce_map npce_map_create(uint32_t w, uint32_t h)
{
    static const char call[] = "npce_map_create";
    npce_map r = { 0 };
    eng_map *o;
    if (!eng_on(call, ENG_GAME))
        return r;
    if (!w || !h || w > MAX_SIDE || h > MAX_SIDE || eng_nmaps == ENG_OBJECTS) {
        eng_report(call, "%u x %u", w, h);
        return r;
    }
    r.id = eng_art_id(ENG_ART_MAP);
    o = &eng_maps_of[r.id];
    if (eng_art_left(ENG_ART_MAP, r.id) && o->w == w && o->h == h)
        return r;
    o->tex = eng_texture_id();
    o->w = w;
    o->h = h;
    free(o->entries);
    o->entries = NULL;
    if ((eng_inspecting() || eng_ahead_may()) && !(o->entries = (uint32_t *)calloc((size_t)w * h, 4))) {
        eng_report(call, "no memory for a copy of a %u x %u map", w, h);
        exit(70);
    }
    eng_texture_create(&frames[cur], o->tex, w, h, RR_R32U, 0);
    return r;
}

/* the words written, into the copy the run keeps, if it does */
static void map_keep(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t *words)
{
    const eng_map *o = &eng_maps_of[m.id];
    size_t across = (size_t)w * 4;
    uint32_t r;
    if (!o->entries)
        return;
    if (eng_art_undone(ENG_ART_MAP, m.id)) {
        uint8_t *old = eng_undo_note(ENG_ART_MAP, m.id, x, y, w, h, across * h);
        for (r = 0; r < h; r++)
            memcpy(old + r * across, o->entries + (size_t)(y + r) * o->w + x, across);
    }
    for (r = 0; r < h; r++)
        memcpy(o->entries + (size_t)(y + r) * o->w + x, words + (size_t)r * w, across);
}

void eng_map_back(uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t *words)
{
    const eng_map *o = &eng_maps_of[id];
    size_t across = (size_t)w * 4;
    uint32_t r;
    for (r = 0; r < h; r++)
        memcpy(o->entries + (size_t)(y + r) * o->w + x, words + r * across, across);
    memcpy(eng_texture_write(&frames[cur], o->tex, x, y, w, h, 4), words, across * h);
}

static uint32_t *map_args(const char *call, npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *data)
{
    if (!eng_on(call, ENG_GAME))
        return NULL;
    if (!m.id || m.id >= eng_nmaps || !data || !w || !h || (uint64_t)x + w > eng_maps_of[m.id].w ||
        (uint64_t)y + h > eng_maps_of[m.id].h) {
        eng_report(call, "map %u, at %u,%u, %u x %u", m.id, x, y, w, h);
        return NULL;
    }
    return (uint32_t *)(void *)eng_texture_write(&frames[cur], eng_maps_of[m.id].tex, x, y, w, h, 4);
}

void npce_map_write(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const npce_map_entry *e)
{
    uint32_t *out = map_args("npce_map_write", m, x, y, w, h, e), k;
    if (!out)
        return;
    for (k = 0; k < w * h; k++)
        out[k] = (uint32_t)e[k].tile | (uint32_t)(e[k].palette & 15) << 16;
    map_keep(m, x, y, w, h, out);
}

/* the console's words (V-2): the tile in bits 0-11, the palette in 12-15 */
void npce_map_write_pce(npce_map m, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *words)
{
    uint32_t *out = map_args("npce_map_write_pce", m, x, y, w, h, words), k;
    if (!out)
        return;
    for (k = 0; k < w * h; k++)
        out[k] = (uint32_t)(words[k] & 0xFFF) | (uint32_t)(words[k] >> 12) << 16;
    map_keep(m, x, y, w, h, out);
}

/* ---- the palette ---- */
/* entries about to be written: sent with the next picture */
static void palette_dirty(uint32_t first, uint32_t count)
{
    if (first < pal_lo || pal_lo >= pal_hi)
        pal_lo = first;
    if (first + count > pal_hi || pal_lo >= pal_hi)
        pal_hi = first + count;
}

static int palette_args(const char *call, uint32_t first, uint32_t count, const void *c)
{
    if (!eng_on(call, ENG_GAME))
        return 0;
    if (!c || (uint64_t)first + count > 512) {
        eng_report(call, "first %u, count %u: the palette has 512 entries", first, count);
        return 0;
    }
    if (count) {
        palette_dirty(first, count);
        if (eng_ahead)
            memcpy(eng_undo_note(ENG_ART_PALETTE, 0, first, 0, count, 0, (size_t)count * 4), &palette[first], (size_t)count * 4);
    }
    return 1;
}

void eng_palette_back(uint32_t first, uint32_t count, const uint8_t *entries)
{
    palette_dirty(first, count);
    memcpy(&palette[first], entries, (size_t)count * 4);
}

void npce_palette_write(uint32_t first, uint32_t count, const uint16_t *c)
{
    uint32_t i;
    if (palette_args("npce_palette_write", first, count, c))
        for (i = 0; i < count; i++)
            palette[first + i] = c[i] & 0x1FFu;
}

void npce_palette_write_rgb(uint32_t first, uint32_t count, const uint32_t *c)
{
    uint32_t i;
    if (palette_args("npce_palette_write_rgb", first, count, c))
        for (i = 0; i < count; i++)
            palette[first + i] = ENG_RGB | (c[i] & 0xFFFFFFu);
}

/* An entry as the window shows it, 0xFFRRGGBB. A 9-bit colour's three bits a channel n (blue 0-2, red 3-5, green
   6-8, C-1) show as the level n x 255 / 7, rounded to the nearest: 0, 36, 73, 109, 146, 182, 219, 255. The levels
   the console's video output gives are UNSOURCED (hardware-rules.md C-1): this rule is the engine's own, OPEN for
   the maintainer. A colour of the scenes is compared in its 9 bits (tests/scenes/compare.py), not in these levels. */
static uint32_t shown(uint32_t e)
{
    uint32_t b, r, g;
    if (e & ENG_RGB)
        return 0xFF000000u | (e & 0xFFFFFFu);
    b = (e & 7) * 255 / 7 + ((e & 7) * 255 % 7 >= 4);
    r = ((e >> 3) & 7) * 255 / 7 + (((e >> 3) & 7) * 255 % 7 >= 4);
    g = ((e >> 6) & 7) * 255 / 7 + (((e >> 6) & 7) * 255 % 7 >= 4);
    return 0xFF000000u | r << 16 | g << 8 | b;
}

/* ---- settings for this picture ---- */
#define IN_DRAW(call) eng_on(call, ENG_GAME)

void npce_screen_set(const npce_screen *s)
{
    if (!IN_DRAW("npce_screen_set") || !s)
        return;
    if (s->width < 0 || s->height < 0 || s->width > MAX_SIDE || s->height > MAX_SIDE || s->pixel_width > NPCE_PIXEL_512 ||
        s->border_left < 0 || s->border_right < 0 || s->border_top < 0 || s->border_bottom < 0 ||
        s->border_left > MAX_SIDE || s->border_right > MAX_SIDE || s->border_top > MAX_SIDE || s->border_bottom > MAX_SIDE) {
        eng_report("npce_screen_set", "%d x %d, pixel width %u, border %d %d %d %d", s->width, s->height, s->pixel_width,
                   s->border_left, s->border_right, s->border_top, s->border_bottom);
        return;
    }
    screen = *s;
}

void npce_limits_set(const npce_limits *l) { if (IN_DRAW("npce_limits_set") && l) limits = *l; }

void npce_layer_set(uint8_t n, const npce_layer *l)
{
    if (!IN_DRAW("npce_layer_set") || !l)
        return;
    if (n > 1) {
        eng_report("npce_layer_set", "layer %u: 0 the console's, 1 the SuperGrafx's second", n);
        return;
    }
    if (l->image.id || l->draw_list.id) {
        /* an image or a draw list in the place of tiles and map (api.md 3.3, 4): one of them */
        if ((l->image.id && l->draw_list.id) || l->image.id >= eng_nimages || l->draw_list.id >= eng_nlists) {
            eng_report("npce_layer_set", "image %u, draw list %u: one or the other, made by the game", l->image.id,
                       l->draw_list.id);
            return;
        }
        layers[n] = *l;
        return;
    }
    if (l->enabled && (!l->tiles.id || l->tiles.id >= eng_ntiles || eng_tiles_of[l->tiles.id].size != 8 || !l->map.id ||
                       l->map.id >= eng_nmaps || l->planes > NPCE_PLANES_23)) {
        eng_report("npce_layer_set", "tiles %u (of 8 x 8 tiles), map %u, planes %u", l->tiles.id, l->map.id, l->planes);
        return;
    }
    layers[n] = *l;
}

void npce_sprites_set(uint8_t set, const npce_sprite *list, uint32_t count)
{
    static const char call[] = "npce_sprites_set";
    uint32_t i;
    if (!IN_DRAW(call))
        return;
    if (set > 1) {
        eng_report(call, "set %u: 0 the console's, 1 the SuperGrafx's second", set);
        return;
    }
    if ((count && !list) || count > MAX_SPRITES) {
        eng_report(call, "%u sprites", count);
        return;
    }
    for (i = 0; i < count; i++) {
        const npce_sprite *s = &list[i];
        if (!s->width || !s->height || s->width % 16 || s->height % 16 || !s->tiles.id || s->tiles.id >= eng_ntiles ||
            eng_tiles_of[s->tiles.id].size != 16 || s->palette > 15 || s->planes > NPCE_PLANES_23) {
            eng_report(call, "sprite %u: %u x %u, tiles %u (of 16 x 16 cells), palette %u, planes %u", i, s->width, s->height,
                       s->tiles.id, s->palette, s->planes);
            return;
        }
    }
    sprites[set] = (npce_sprite *)grow(sprites[set], &cap_sprites[set], count + 1, sizeof *sprites[set]);
    if (count)
        memcpy(sprites[set], list, count * sizeof *sprites[set]);
    nsprites[set] = count;
}

void npce_sprites_show(uint8_t set, uint8_t on)
{
    if (!IN_DRAW("npce_sprites_show"))
        return;
    if (set > 1) {
        eng_report("npce_sprites_show", "set %u: 0 the console's, 1 the SuperGrafx's second", set);
        return;
    }
    sprites_on[set] = on != 0;
}

/* a region as npce_line's NPCE_LINE_REGION value packs it: hide_first | hide_second << 1 | order << 2 */
static uint8_t region_pack(const npce_region *r)
{
    return (uint8_t)((r->hide_first != 0) | (r->hide_second != 0) << 1 | r->order << 2);
}

void npce_windows_set(const npce_windows *w)
{
    static const char call[] = "npce_windows_set";
    int k;
    if (!IN_DRAW(call) || !w)
        return;
    for (k = 0; k < 2; k++)
        if (w->right[k] < 0 || w->right[k] > MAX_SIDE) {
            eng_report(call, "window %d ends at column %d", k + 1, (int)w->right[k]);
            return;
        }
    for (k = 0; k < 4; k++)
        if (w->region[k].order > NPCE_ORDER_FIRST_SPRITES_BEHIND) {
            eng_report(call, "region %d, order %u", k, w->region[k].order);
            return;
        }
    windows = *w;
}

/* ---- changes by line (api.md 3.6) ---- */

/* 1 when the field and value are ones this engine draws, else 0 and reported */
static int line_field_ok(const char *call, uint32_t line, int field, int32_t v)
{
    int base = field >= NPCE_LINE_PALETTE ? NPCE_LINE_PALETTE : field < NPCE_LINE_WIDTH ? field & ~1 : field;
    switch (base) {
    case NPCE_LINE_SCROLL_X: case NPCE_LINE_SCROLL_Y: case NPCE_LINE_LAYER_ON: case NPCE_LINE_SCROLL_X_SUB:
    case NPCE_LINE_SCROLL_Y_SUB:
        if ((base == NPCE_LINE_SCROLL_X_SUB || base == NPCE_LINE_SCROLL_Y_SUB) && (v < -32768 || v > 32767)) {
            eng_report(call, "line %u, field %d: a fraction of %d 256ths", line, field, (int)v);
            return 0;
        }
        return 1;
    case NPCE_LINE_PLANES:
        if (v < NPCE_PLANES_ALL || v > NPCE_PLANES_23) {
            eng_report(call, "line %u, field %d, planes %d", line, field, (int)v);
            return 0;
        }
        return 1;
    case NPCE_LINE_SPRITES_ON:
        return 1;
    case NPCE_LINE_WIDTH: case NPCE_LINE_BORDER_LEFT:
        if (v < 0 || v > MAX_SIDE) {
            eng_report(call, "line %u, field %d, %d pixels", line, field, (int)v);
            return 0;
        }
        return 1;
    case NPCE_LINE_PIXEL_WIDTH:
        if (v < NPCE_PIXEL_256 || v > NPCE_PIXEL_512) {
            eng_report(call, "line %u, pixel width %d", line, (int)v);
            return 0;
        }
        return 1;
    case NPCE_LINE_BLANK:
        return 1;
    case NPCE_LINE_GREY:
        return 1;
    case NPCE_LINE_PALETTE:
        if (field - NPCE_LINE_PALETTE < 512)
            return 1;
        break;
    default:
        if (field == NPCE_LINE_WINDOW_RIGHT || field == NPCE_LINE_WINDOW_RIGHT + 1) {
            if (v < 0 || v > MAX_SIDE) {
                eng_report(call, "line %u, window %d ends at column %d", line, field - NPCE_LINE_WINDOW_RIGHT + 1, (int)v);
                return 0;
            }
            return 1;
        }
        if (field >= NPCE_LINE_REGION && field < NPCE_LINE_REGION + 4) {
            if (v < 0 || v > 15 || (v >> 2) > NPCE_ORDER_FIRST_SPRITES_BEHIND) {
                eng_report(call, "line %u, region %d: %d (hide_first | hide_second << 1 | order << 2)", line,
                           field - NPCE_LINE_REGION, (int)v);
                return 0;
            }
            return 1;
        }
        break;
    }
    eng_report(call, "line %u: no field %d", line, field);
    return 0;
}

static void change_add(uint32_t line, int32_t column, int field, int32_t value)
{
    changes = (Change *)grow(changes, &cap_changes, nchanges + 1, sizeof *changes);
    changes[nchanges].line = line;
    changes[nchanges].order = (uint32_t)nchanges;
    changes[nchanges].column = column;
    changes[nchanges].field = field;
    changes[nchanges].value = value;
    nchanges++;
}

void npce_line(uint32_t line, npce_line_field f, int32_t v)
{
    if (IN_DRAW("npce_line") && line_field_ok("npce_line", line, (int)f, v))
        change_add(line, WHOLE_LINE, (int)f, v);
}

void npce_line_from(uint32_t line, int32_t column, npce_line_field f, int32_t v)
{
    if (!IN_DRAW("npce_line_from"))
        return;
    if (column == WHOLE_LINE) {
        eng_report("npce_line_from", "line %u, column %d", line, (int)column);
        return;
    }
    if (line_field_ok("npce_line_from", line, (int)f, v))
        change_add(line, column, (int)f, v);
}

void npce_lines(uint32_t first, uint32_t count, npce_line_field f, const int32_t *v)
{
    uint32_t i;
    if (!IN_DRAW("npce_lines"))
        return;
    if ((count && !v) || (uint64_t)first + count > (uint64_t)UINT32_MAX + 1) {
        eng_report("npce_lines", "first %u, count %u", first, count);
        return;
    }
    for (i = 0; i < count; i++)
        if (!line_field_ok("npce_lines", first + i, (int)f, v[i]))
            return;             /* one report a call */
    for (i = 0; i < count; i++)
        change_add(first + i, WHOLE_LINE, (int)f, v[i]);
}

/* ---- the line limit ---- */
static int pic_w(void) { return screen.width > 0 ? screen.width : 256; }
static int pic_h(void) { return screen.height > 0 ? screen.height : 240; }

void eng_sprite_cells(eng_cells *c, const npce_sprite *list, uint32_t n, int lines, uint32_t cells)
{
    size_t total = 0, ne = 0;
    uint32_t i;
    int y;
    c->start = (size_t *)grow(c->start, &c->cap_start, (size_t)n + 1, sizeof *c->start);
    for (i = 0; i < n; i++) {
        c->start[i] = total;
        total += list[i].height;
    }
    c->start[n] = total;
    c->kept = (int32_t *)grow(c->kept, &c->cap_kept, total + 1, sizeof *c->kept);
    for (i = 0; i < n; i++) {
        uint32_t r;
        for (r = 0; r < list[i].height; r++)
            c->kept[c->start[i] + r] = list[i].width / 16;
    }
    if (!cells || lines <= 0)
        return;
    /* each picture line's sprites, in the list's order */
    c->row_n = (int32_t *)grow(c->row_n, &c->cap_rn, (size_t)lines + 1, sizeof *c->row_n);
    c->row_at = (int32_t *)grow(c->row_at, &c->cap_ra, (size_t)lines + 1, sizeof *c->row_at);
    memset(c->row_n, 0, ((size_t)lines + 1) * sizeof *c->row_n);
    for (i = 0; i < n; i++) {
        int64_t y0 = list[i].y, y1 = y0 + list[i].height;
        for (y = (int)(y0 < 0 ? 0 : y0); y < lines && y < y1; y++)
            c->row_n[y]++;
    }
    for (y = 0; y < lines; y++) {
        c->row_at[y] = (int32_t)ne;
        ne += (size_t)c->row_n[y];
    }
    c->entries = (int32_t *)grow(c->entries, &c->cap_e, ne + 1, sizeof *c->entries);
    memset(c->row_n, 0, ((size_t)lines + 1) * sizeof *c->row_n);
    for (i = 0; i < n; i++) {
        int64_t y0 = list[i].y, y1 = y0 + list[i].height;
        for (y = (int)(y0 < 0 ? 0 : y0); y < lines && y < y1; y++)
            c->entries[c->row_at[y] + c->row_n[y]++] = (int32_t)i;
    }
    for (y = 0; y < lines; y++) {
        int32_t k;
        uint32_t left = cells;
        for (k = 0; k < c->row_n[y]; k++) {
            uint32_t s = (uint32_t)c->entries[c->row_at[y] + k], want = list[s].width / 16, keep = want < left ? want : left;
            c->kept[c->start[s] + (size_t)(y - list[s].y)] = (int32_t)keep;
            left -= keep;
        }
    }
}

/* ---- what the console's sprite status told a game (api.md 3.4, V-19, V-20) ---- */

/* sprite s's texel at its own pixel (px, py), its flips and planes done: 0 see-through */
static uint32_t sprite_texel(const npce_sprite *s, int px, int py)
{
    const eng_tiles *t = &eng_tiles_of[s->tiles.id];
    uint32_t first, step, cell, c, side = 16 * t->tpp, tx, ty;
    if (s->hflip)
        px = s->width - 1 - px;
    if (s->vflip)
        py = s->height - 1 - py;
    first = s->cell;
    step = s->width <= 32 ? 2 : s->width / 16u;
    if (s->width <= 32) {
        if (s->width == 32)
            first &= ~1u;
        if (s->height == 32)
            first &= ~2u;
        else if (s->height == 64)
            first &= ~6u;
    }
    cell = first + (uint32_t)px / 16 + step * ((uint32_t)py / 16);
    if (cell >= t->count)
        return 0;
    tx = (uint32_t)(px % 16) * t->tpp + t->tpp / 2;      /* the texel at the pixel's centre */
    ty = (uint32_t)(py % 16) * t->tpp + t->tpp / 2;
    c = t->texels[(size_t)cell * side * side + ty * side + tx];
    return s->planes == NPCE_PLANES_01 ? c & 3 : s->planes == NPCE_PLANES_23 ? (c >> 2) & 3 : c;
}

npce_sprite_events npce_sprites_events(uint8_t set)
{
    static eng_cells cl;
    npce_sprite_events ev = { -1, -1 };
    int w = pic_w(), h = pic_h(), y;
    uint32_t i, n;
    const npce_sprite *list;
    if (!eng_on("npce_sprites_events", ENG_GAME))
        return ev;
    if (set > 1) {
        eng_report("npce_sprites_events", "set %u: 0 the console's, 1 the SuperGrafx's second", set);
        return ev;
    }
    /* each set is its own controller's, with its own limit and its own first sprite (S-1) */
    list = sprites[set];
    n = nsprites[set];
    if (!n)
        return ev;
    /* the console's limit, 16 cells a line, whatever npce_limits says: overflow is the first line on which it left
       a cell of a sprite out */
    eng_sprite_cells(&cl, list, n, h, 16);
    for (y = 0; y < h && ev.overflow_line < 0; y++) {
        uint32_t want = 0;
        for (i = 0; i < n; i++)
            if (list[i].y <= y && y < list[i].y + (int)list[i].height)
                want += list[i].width / 16u;
        if (want > 16)
            ev.overflow_line = y;
    }
    /* the first line on which a texel (not 0) of the first sprite fell on another kept sprite's texel (not 0),
       within the picture */
    {
        const npce_sprite *a = &list[0];
        for (y = a->y < 0 ? 0 : a->y; y < h && y < a->y + (int)a->height && ev.hit_line < 0; y++) {
            int ka = cl.kept[cl.start[0] + (size_t)(y - a->y)];
            for (i = 1; i < n && ev.hit_line < 0; i++) {
                const npce_sprite *b = &list[i];
                int kb, x0, x1, x;
                if (y < b->y || y >= b->y + (int)b->height)
                    continue;
                kb = cl.kept[cl.start[i] + (size_t)(y - b->y)];
                x0 = a->x > b->x ? a->x : b->x;
                x1 = a->x + 16 * ka < b->x + 16 * kb ? a->x + 16 * ka : b->x + 16 * kb;
                if (x0 < 0)
                    x0 = 0;
                if (x1 > w)
                    x1 = w;
                for (x = x0; x < x1; x++)
                    if (sprite_texel(a, x - a->x, y - a->y) && sprite_texel(b, x - b->x, y - b->y)) {
                        ev.hit_line = y;
                        break;
                    }
            }
        }
    }
    return ev;
}

/* ---- the picture ---- */

/* the shape the screen is shown at: the game's, else the console's pixels against a 4:3 picture: 8:7 at 256,
   6:7 at 341 and 4:7 at 512 (hardware-rules.md C-6: a general source, provisional) */
float eng_picture_aspect(void)
{
    static const float shape[3] = { 8.0f / 7.0f, 6.0f / 7.0f, 4.0f / 7.0f };
    int sw = pic_w() + screen.border_left + screen.border_right, sh = pic_h() + screen.border_top + screen.border_bottom;
    if (screen.aspect != 0.0f)
        return screen.aspect;
    return (float)sw * shape[screen.pixel_width <= 2 ? screen.pixel_width : 0] / (float)sh;
}

/* the screen last drawn, its border included, in its pixels and lines */
void eng_picture_size(int *w, int *h)
{
    *w = last_w;
    *h = last_h;
}

void eng_picture_init(void) {}


void eng_picture_begin(void)
{
    memset(&screen, 0, sizeof screen);
    memset(&limits, 0, sizeof limits);
    memset(layers, 0, sizeof layers);
    memset(&windows, 0, sizeof windows);
    nsprites[0] = nsprites[1] = 0;
    sprites_on[0] = sprites_on[1] = 1;
    nchanges = 0;
    eng_draw_begin();
}

/* ---- the rows: the values in force on each part of each of the screen's rows ---- */
static eng_row *rows;
static size_t cap_rows;
static eng_part *parts;
static size_t cap_parts;
static eng_state *states;
static size_t cap_states;
/* The palette's versions: a change of an entry by line makes a new version, a row of the palette texture. Version 0
   is the palette as the picture begins (`palette`); version k (k >= 1) is it with this picture's changes of entries
   0 to ver_end[k] - 1 made in order (pchg: each change's entry and 9-bit value, in the order they take effect). No
   version is written out entry by entry here: a row is made only where it is sent (eng_picture_end), and an
   inspection makes them all (`versions`) */
typedef struct { uint16_t entry, value; } PalChange;
static PalChange *pchg;
static size_t npchg, cap_pchg;
static uint32_t *ver_end;
static size_t cap_ver_end;
static uint32_t *versions;      /* an inspection's: the versions past the first, 512 entries each */
static size_t cap_versions;
#define MAX_VERSIONS 4096       /* rows of the palette texture */
/* What the palette texture's rows past the first hold: row k (1 to held_rows - 1) is row 0 (the palette as last sent)
   with held changes 0 to held_end[k] - 1 made in order. A picture whose versions are made by the same changes finds
   its rows already there, and sends none of them */
static PalChange *held;
static size_t nheld, cap_held;
static uint32_t *held_end;
static size_t cap_held_end;
static uint32_t held_rows;

/* whether change x goes after y: by line, then column (npce_line's, WHOLE_LINE, first), then the order made (each
   change's own, so the order is whole) */
static int change_after(const Change *x, const Change *y)
{
    if (x->line != y->line)
        return x->line > y->line;
    if (x->column != y->column)
        return x->column > y->column;
    return x->order > y->order;
}

/* the changes in that order: a merge of the runs already in order, which a game's changes mostly are (one run, or a
   run for each kind of change it makes down the picture). Adapted from nativeshvc's (same owner and licence) */
static Change *changes_tmp;
static size_t cap_changes_tmp;
static void changes_sort(void)
{
    size_t width, i;
    Change *a = changes, *b;
    for (i = 1; i < nchanges && !change_after(&a[i - 1], &a[i]); i++)
        ;
    if (i >= nchanges)
        return;
    changes_tmp = (Change *)grow(changes_tmp, &cap_changes_tmp, nchanges, sizeof *changes_tmp);
    b = changes_tmp;
    for (width = 1; width < nchanges; width *= 2) {
        Change *x;
        for (i = 0; i < nchanges; i += 2 * width) {
            size_t lo = i, mid = i + width < nchanges ? i + width : nchanges, hi = i + 2 * width < nchanges ? i + 2 * width : nchanges;
            size_t p = lo, q = mid, k = lo;
            if (mid == hi || !change_after(&a[mid - 1], &a[mid])) {
                memcpy(b + lo, a + lo, (hi - lo) * sizeof *a);
                continue;
            }
            while (p < mid && q < hi)
                b[k++] = change_after(&a[p], &a[q]) ? a[q++] : a[p++];
            memcpy(b + k, a + p, (mid - p) * sizeof *a);
            k += mid - p;
            memcpy(b + k, a + q, (hi - q) * sizeof *a);
        }
        x = a;
        a = b;
        b = x;
    }
    if (a != changes)
        memcpy(changes, a, nchanges * sizeof *a);
}

static void apply(eng_state *n, const Change *c, int *pal_changed)
{
    int32_t v = c->value;
    int f = c->field;
    if (f >= NPCE_LINE_PALETTE) {
        pchg = (PalChange *)grow(pchg, &cap_pchg, npchg + 1, sizeof *pchg);
        pchg[npchg].entry = (uint16_t)(f - NPCE_LINE_PALETTE);
        pchg[npchg++].value = (uint16_t)((uint32_t)v & 0x1FFu);
        *pal_changed = 1;
        return;
    }
    if (f >= NPCE_LINE_WINDOW_RIGHT && f < NPCE_LINE_WINDOW_RIGHT + 2) {
        n->win[f - NPCE_LINE_WINDOW_RIGHT] = v;
        return;
    }
    if (f >= NPCE_LINE_REGION && f < NPCE_LINE_REGION + 4) {
        n->region[f - NPCE_LINE_REGION] = (uint8_t)v;
        return;
    }
    if (f < NPCE_LINE_WIDTH) {
        int k = f & 1;          /* the layer or set */
        switch (f & ~1) {
        case NPCE_LINE_SCROLL_X: n->scroll_x[k] = v; break;
        /* V-5, as api.md 3.6 keeps it: from line n the layer shows its row v + 1, and the lines after the rows after */
        case NPCE_LINE_SCROLL_Y: n->row0[k] = (int32_t)((int64_t)v + 1 - (int64_t)c->line); break;
        case NPCE_LINE_LAYER_ON: n->layer_on[k] = v != 0; break;
        case NPCE_LINE_SPRITES_ON: n->sprites_on[k] = v != 0; break;
        case NPCE_LINE_SCROLL_X_SUB: n->scroll_x_sub[k] = (int16_t)v; break;
        case NPCE_LINE_SCROLL_Y_SUB: n->scroll_y_sub[k] = (int16_t)v; break;
        case NPCE_LINE_PLANES: n->planes[k] = (uint8_t)v; break;
        default: break;
        }
        return;
    }
    switch (f) {
    case NPCE_LINE_WIDTH: n->width = v; break;
    case NPCE_LINE_PIXEL_WIDTH: n->pixel_width = (uint8_t)v; break;
    case NPCE_LINE_BORDER_LEFT: n->border_left = v; break;
    case NPCE_LINE_BLANK: n->blank = v != 0; break;
    case NPCE_LINE_GREY: n->grey = v != 0; break;
    default: break;             /* refused when it was made (line_field_ok) */
    }
}

/* The screen's rows, from the picture's values and its changes: a row above
   the picture is the border's, as the picture begins; a row of the picture is
   its line's parts, from the unit of the frame at which each change takes
   effect (npce_line's from the line's left edge, npce_line_from's from its
   column of the picture, in the line's pixels as they stood before it); a row
   below is the border's, as the picture ended. Returns the palette's versions. */
static uint32_t build(int top, int h, int sh)
{
    eng_state n;
    size_t c = 0, np = 0, ns = 0, now, bottom = 0;
    uint32_t npal = 1;
    int r;
    memset(&n, 0, sizeof n);
    for (r = 0; r < 2; r++) {
        n.scroll_x[r] = layers[r].scroll_x;
        n.row0[r] = layers[r].scroll_y;
        n.scroll_x_sub[r] = layers[r].scroll_x_sub;
        n.scroll_y_sub[r] = layers[r].scroll_y_sub;
        n.layer_on[r] = layers[r].enabled != 0;
        n.planes[r] = layers[r].planes;
        n.sprites_on[r] = (uint8_t)sprites_on[r];
        n.win[r] = windows.right[r];
    }
    for (r = 0; r < 4; r++)
        n.region[r] = region_pack(&windows.region[r]);
    n.pixel_width = screen.pixel_width;
    n.grey = screen.grey != 0;
    n.width = pic_w();
    n.border_left = screen.border_left;
    npchg = 0;
    changes_sort();
    rows = (eng_row *)grow(rows, &cap_rows, (size_t)sh + 1, sizeof *rows);
    parts = (eng_part *)grow(parts, &cap_parts, (size_t)sh + nchanges + 1, sizeof *parts);
    states = (eng_state *)grow(states, &cap_states, nchanges + 3, sizeof *states);
    states[ns] = n;
    states[ns++].width = 0;     /* above the picture: the border */
    states[ns] = n;
    now = ns++;
    for (r = 0; r < sh; r++) {
        uint32_t count = 1;
        rows[r].first = (uint32_t)np;
        parts[np].x0 = 0;
        if (r < top) {
            parts[np].state = 0;
        } else if (r >= top + h) {
            if (r == top + h) {
                states[ns] = states[now];
                states[ns].width = 0;   /* below it: the border, as the picture ended */
                bottom = ns++;
            }
            parts[np].state = (uint32_t)bottom;
        } else {
            uint32_t line = (uint32_t)(r - top);
            parts[np].state = (uint32_t)now;
            while (c < nchanges && changes[c].line < line)
                c++;            /* none: each line's are taken on it */
            while (c < nchanges && changes[c].line == line) {
                int32_t col = changes[c].column;
                const eng_state *was = &states[now];
                int64_t x = col == WHOLE_LINE ? 0 : ((int64_t)was->border_left + col) * ENG_UNITS(was->pixel_width);
                int pal_changed = 0;
                eng_part *last;
                if (x < 0)
                    x = 0;
                if (x > INT32_MAX)
                    x = INT32_MAX;
                while (c < nchanges && changes[c].line == line && changes[c].column == col)
                    apply(&n, &changes[c++], &pal_changed);
                if (pal_changed) {
                    if (npal == MAX_VERSIONS) {
                        eng_report("nativepce", "more than %d versions of the palette in a picture: the last is kept", MAX_VERSIONS);
                        npchg = ver_end[npal - 1];      /* (its changes in no version) */
                    } else {
                        ver_end = (uint32_t *)grow(ver_end, &cap_ver_end, (size_t)npal + 1, sizeof *ver_end);
                        ver_end[npal] = (uint32_t)npchg;
                        n.pal = (int32_t)npal++;
                    }
                }
                states[ns] = n;
                now = ns++;
                /* from x on; a change at or before the last part's start takes that part */
                last = &parts[np + count - 1];
                if (x <= last->x0)
                    last->state = (uint32_t)now;
                else {
                    parts[np + count].x0 = (int32_t)x;
                    parts[np + count].state = (uint32_t)now;
                    count++;
                }
            }
        }
        rows[r].count = count;
        np += count;
    }
    return npal;
}

/* the palette `pal` (version k - 1, its changes made up to *at) brought to version k */
static void version_next(uint32_t *pal, size_t *at, uint32_t k)
{
    for (; *at < ver_end[k]; (*at)++)
        pal[pchg[*at].entry] = pchg[*at].value;
}

/* ---- shades that go down the picture in steps, where the game asks for them smooth (api.md 3.6) ----
   A sky is a backdrop whose colour goes by the console's steps, so many lines each. The shade meant is the one the steps
   stand for: a run of lines has its step in its middle, and where two runs meet the shade is halfway between theirs. So no
   line is more than half a step from what the game gave it. A change of more than `shades_most` steps in any channel is
   an edge, and stays one; a run with none beside it stays as it is. Adapted from nativeshvc's (same owner and licence) */
static int shades_most;         /* npce_shades_smooth's: 0 none */
static eng_shade *shades[2];    /* the backdrop's rows, the border's */
static size_t cap_shades[2];
static int32_t *shade_val;      /* the entry's 9-bit colour on each row; -1 where the row has more than one, or it has none */
static size_t cap_shade_val;
static int32_t *ver_val;        /* and in each version of the palette */
static size_t cap_ver_val;
static float *shade_fine;       /* three channels at each row's top, then at its middle, in steps */
static size_t cap_shade_fine;

void npce_shades_smooth(uint8_t most)
{
    if (eng_on("npce_shades_smooth", ENG_GAME) && !eng_ahead)
        shades_most = most;
}

static int shade_step(int r, int k) { return shade_val[r] >> 3 * k & 7; }     /* k: 0 blue, 1 red, 2 green */

/* one channel over the rows from `from` up to `to`: whether it has a step in it */
static int shade_channel(int k, int from, int to)
{
    int a, b, before = 0, any = 0;
    for (a = from; a < to; before = b - a, a = b) {
        int step = shade_step(a, k), after = 0, n;
        float half;
        for (b = a + 1; b < to && shade_step(b, k) == step; b++)
            ;
        if (b < to)
            for (after = 1; b + after < to && shade_step(b + after, k) == shade_step(b, k); after++)
                ;
        half = (float)(b - a) / 2;
        /* every half line, and so each place where the slope changes: a run's middle and its reach are whole halves. Where two
           runs meet is the second's top */
        for (n = 0; n < 2 * (b - a) + (b == to); n++) {
            float at = (float)n / 2, reach = half, v = (float)step;
            int upper = at < half, beside = upper ? before : after;
            if (beside) {
                float edge = (float)(step + shade_step(upper ? a - 1 : b, k)) / 2, off = upper ? at : (float)(b - a) - at;
                /* a run at the end may be far longer than those beside it: it comes to its step as soon as they do */
                if (!(upper ? after : before) && reach > (float)beside / 2)
                    reach = (float)beside / 2;
                if (off < reach)
                    v = edge + (v - edge) * off / reach;
            }
            shade_fine[(2 * a + n) * 3 + k] = v;
        }
        any |= before || after;
    }
    return any;
}

/* the colour `n` half lines down the screen, 10 bits a channel, red lowest */
static uint32_t shade_ten(int n)
{
    static const int place[3] = { 20, 0, 10 };      /* blue, red, green */
    uint32_t c = 0;
    int k;
    for (k = 0; k < 3; k++)
        c |= (uint32_t)(shade_fine[n * 3 + k] * (1023.0f / 7.0f) + 0.5f) << place[k];
    return c;
}

/* rows y0 to y1 - 1 of the screen whose palette entry `entry` is one shade, smooth, into shades[which]; NULL for none */
static const eng_shade *shades_make(int which, uint32_t entry, int y0, int y1, int sh, uint32_t npal)
{
    size_t at = 0;
    uint32_t v, now = palette[entry];
    int from, to, r, any = 0;
    if (!shades_most)
        return NULL;
    ver_val = (int32_t *)grow(ver_val, &cap_ver_val, npal, sizeof *ver_val);
    ver_val[0] = now & ENG_RGB ? -1 : (int32_t)now;
    for (v = 1; v < npal; v++) {
        for (; at < ver_end[v]; at++)
            if (pchg[at].entry == entry)
                now = pchg[at].value;
        ver_val[v] = now & ENG_RGB ? -1 : (int32_t)now;
    }
    shade_val = (int32_t *)grow(shade_val, &cap_shade_val, (size_t)sh + 1, sizeof *shade_val);
    shade_fine = (float *)grow(shade_fine, &cap_shade_fine, ((size_t)sh + 1) * 6, sizeof *shade_fine);
    shades[which] = (eng_shade *)grow(shades[which], &cap_shades[which], (size_t)sh + 1, sizeof *shades[which]);
    memset(shades[which], 0, (size_t)sh * sizeof *shades[which]);
    for (r = y0; r < y1; r++) {
        uint32_t i;
        shade_val[r] = ver_val[states[parts[rows[r].first].state].pal];
        for (i = 1; i < rows[r].count; i++)
            if (ver_val[states[parts[rows[r].first + i].state].pal] != shade_val[r])
                shade_val[r] = -1;
    }
    for (from = y0; from < y1; from = to) {
        int k, steps = 0;
        for (to = from + 1; to < y1 && shade_val[to - 1] >= 0 && shade_val[to] >= 0; to++) {
            for (k = 0; k < 3 && abs(shade_step(to - 1, k) - shade_step(to, k)) <= shades_most; k++)
                ;
            if (k < 3)
                break;
        }
        if (to - from < 2)
            continue;
        for (k = 0; k < 3; k++)
            steps |= shade_channel(k, from, to);
        if (!steps)
            continue;
        any = 1;
        for (r = from; r < to; r++) {
            eng_shade *s = &shades[which][r];
            s->on = 1;
            s->top = shade_ten(2 * r);
            s->middle = shade_ten(2 * r + 1);
            s->bottom = shade_ten(2 * r + 2);
        }
    }
    return any ? shades[which] : NULL;
}

/* the picture's pixel at (fx, fy) of the last picture's screen, each 0 to 1 across it (api.md 7,
   npce_window_to_picture): its line, and the column in that line's own pixels from the picture's first, as the line's
   values stood at that place (its pixel width, left border and width, by line too: api.md 3.6). 0 in the border, above
   and below the picture, and before any picture. Its rows are the game thread's until the next picture ends */
int eng_picture_at(double fx, double fy, int32_t *picture_x, int32_t *picture_y)
{
    const eng_state *st;
    const eng_row *row;
    double u;
    int64_t col;
    uint32_t k;
    int r;
    if (!last_rows || fx < 0.0 || fy < 0.0 || fx >= 1.0 || fy >= 1.0)
        return 0;
    r = (int)(fy * last_rows);
    u = fx * (double)last_uw;
    row = &rows[r];
    for (k = 1; k < row->count && (double)parts[row->first + k].x0 <= u; k++)
        ;
    st = &states[parts[row->first + k - 1].state];
    if (st->width <= 0)
        return 0;
    col = (int64_t)floor(u / ENG_UNITS(st->pixel_width)) - st->border_left;
    if (col < 0 || col >= st->width)
        return 0;
    if (picture_x)
        *picture_x = (int32_t)col;
    if (picture_y)
        *picture_y = r - last_top;
    return 1;
}

/* eng_picture_at's inverse, for a replay's places in the picture's pixels (api.md 7): where on the last picture's
   screen, each 0 to 1 across it, the picture's pixel (x, y) is. Its line's middle, and the middle of the units the
   pixel covers in the first part of its line (by the values that part's state gives: pixel width, left border and
   width) where that line shows it, so eng_picture_at gives back (x, y) exactly. 0 where no part of the line shows
   it (past the line's width, above or below the picture) and before any picture */
int eng_picture_place(int32_t picture_x, int32_t picture_y, double *fx, double *fy)
{
    const eng_row *row;
    uint32_t k;
    int64_t r;
    if (!last_rows || last_uw <= 0 || picture_x < 0 || picture_y < 0)
        return 0;
    r = (int64_t)picture_y + last_top;
    if (r >= last_rows)
        return 0;
    row = &rows[r];
    for (k = 0; k < row->count; k++) {
        const eng_state *st = &states[parts[row->first + k].state];
        const int64_t units = ENG_UNITS(st->pixel_width);
        int64_t lo = parts[row->first + k].x0, hi = k + 1 < row->count ? parts[row->first + k + 1].x0 : last_uw;
        if (st->width <= 0 || picture_x >= st->width)
            continue;
        if (lo < ((int64_t)picture_x + st->border_left) * units)
            lo = ((int64_t)picture_x + st->border_left) * units;
        if (hi > ((int64_t)picture_x + st->border_left + 1) * units)
            hi = ((int64_t)picture_x + st->border_left + 1) * units;
        if (lo < 0)
            lo = 0;
        if (hi > last_uw)
            hi = last_uw;
        if (lo < hi) {
            *fx = ((double)lo + (double)hi) / 2.0 / (double)last_uw;
            *fy = ((double)r + 0.5) / (double)last_rows;
            return 1;
        }
    }
    return 0;
}

/* ---- an inspection (inspect.c): what this picture was set to, as the engine holds it ---- */

/* a change's field by name (npce.h's npce_line_field) */
static void field_name(char *o, size_t n, int f)
{
    static const char *const by_layer[] = { "scroll_x", "scroll_y", "layer_on", "sprites_on", "scroll_x_sub",
                                            "scroll_y_sub", "planes" };
    if (f >= NPCE_LINE_PALETTE)
        snprintf(o, n, "palette.%d", f - NPCE_LINE_PALETTE);
    else if (f < NPCE_LINE_WIDTH && f / 2 < (int)(sizeof by_layer / sizeof *by_layer))
        snprintf(o, n, "%s.%d", by_layer[f / 2], f & 1);
    else if (f == NPCE_LINE_WIDTH)
        snprintf(o, n, "width");
    else if (f == NPCE_LINE_PIXEL_WIDTH)
        snprintf(o, n, "pixel_width");
    else if (f == NPCE_LINE_BORDER_LEFT)
        snprintf(o, n, "border_left");
    else if (f == NPCE_LINE_BLANK)
        snprintf(o, n, "blank");
    else if (f >= NPCE_LINE_WINDOW_RIGHT && f < NPCE_LINE_WINDOW_RIGHT + 2)
        snprintf(o, n, "window_right.%d", f - NPCE_LINE_WINDOW_RIGHT);
    else if (f >= NPCE_LINE_REGION && f < NPCE_LINE_REGION + 4)
        snprintf(o, n, "region.%d", f - NPCE_LINE_REGION);
    else
        snprintf(o, n, "field.%d", f);
}

/* an entry as the game gave it: a 9-bit colour in three hex digits, or #RRGGBB past 9 bits */
static void entry_put(FILE *f, uint32_t e)
{
    if (e & ENG_RGB)
        fprintf(f, " #%06x", e & 0xFFFFFFu);
    else
        fprintf(f, " %03x", e);
}

static void tiles_put(FILE *f, uint32_t id)
{
    const eng_tiles *t = &eng_tiles_of[id];
    uint32_t s = t->size * t->tpp, k;
    char key[64];
    fprintf(f, "tiles.%u size %u count %u texels_per_pixel %u\n", id, t->size, t->count, t->tpp);
    for (k = 0; k < t->count; k++) {
        snprintf(key, sizeof key, "tiles.%u.%u", id, k);
        eng_inspect_nibbles(f, key, t->texels + (size_t)k * s * s, (size_t)s * s);
    }
}

static void map_put(FILE *f, uint32_t id)
{
    const eng_map *m = &eng_maps_of[id];
    uint32_t x, y;
    fprintf(f, "map.%u width %u height %u\n", id, m->w, m->h);
    fprintf(f, "map.%u.columns tile.palette (hex), a row a line\n", id);
    for (y = 0; y < m->h; y++) {
        fprintf(f, "map.%u.%u", id, y);
        for (x = 0; x < m->w; x++) {
            uint32_t e = m->entries[(size_t)y * m->w + x];
            fprintf(f, " %x.%x", e & 0xFFFFu, e >> 16);
        }
        fputc('\n', f);
    }
}

static void state_put(FILE *f, uint32_t k, const eng_state *st)
{
    fprintf(f, "states.%u %d %d %d %d %d %d %d %d %u %u %u %u %u %u %u %u %d %d %d %d %u %u %u %u %d %u\n", k,
            (int)st->scroll_x[0], (int)st->scroll_x[1], (int)st->row0[0], (int)st->row0[1], st->scroll_x_sub[0],
            st->scroll_x_sub[1], st->scroll_y_sub[0], st->scroll_y_sub[1], st->layer_on[0], st->layer_on[1], st->planes[0],
            st->planes[1], st->sprites_on[0], st->sprites_on[1], st->blank, st->pixel_width, (int)st->width,
            (int)st->border_left, (int)st->win[0], (int)st->win[1], st->region[0], st->region[1], st->region[2],
            st->region[3], (int)st->pal, st->grey);
}

static void inspect(FILE *f, int sh, uint32_t npal)
{
    static const char *const layer_kind[] = { "tiles", "image", "draw_list" };
    uint32_t used_tiles[2 + 2 * 1024], nused = 0, maps[2], nmaps = 0, lists[2], nl = 0, images[2 + NPCE_OVERLAYS], ni = 0;
    uint32_t k, n, e;
    size_t c, nstates = 0;
    int r;
    /* the screen as set, and as drawn: in its pixels and lines, its border included, and its width in the frame's units */
    fprintf(f, "screen.width %d\nscreen.height %d\nscreen.pixel_width %u\nscreen.grey %u\nscreen.blank %u\n", screen.width,
            screen.height, screen.pixel_width, screen.grey, screen.blank);
    fprintf(f, "screen.border %d %d %d %d\nscreen.aspect %.9g\n", screen.border_left, screen.border_right,
            screen.border_top, screen.border_bottom, (double)screen.aspect);
    fprintf(f, "screen.drawn %d %d units %d shape %.9g\n", pic_w() + screen.border_left + screen.border_right, sh,
            (pic_w() + screen.border_left + screen.border_right) * ENG_UNITS(screen.pixel_width),
            (double)eng_picture_aspect());
    fprintf(f, "shades.smooth %d\nlimits.sprite_cells_per_line %u\nlimits.sprites_clip %u\nlimits.save_bytes %u\n",
            shades_most, limits.sprite_cells_per_line, limits.sprites_clip, eng_files_limit());
    for (k = 0; k < 2; k++) {
        const npce_layer *l = &layers[k];
        int kind = l->draw_list.id ? 2 : l->image.id ? 1 : 0;
        fprintf(f, "layer.%u.enabled %u\nlayer.%u.kind %s\nlayer.%u.tiles %u\nlayer.%u.map %u\nlayer.%u.image %u\n", k,
                l->enabled, k, layer_kind[kind], k, l->tiles.id, k, l->map.id, k, l->image.id);
        fprintf(f, "layer.%u.draw_list %u\nlayer.%u.scroll %d %d\nlayer.%u.scroll_sub %d %d\nlayer.%u.outside %u\n"
                   "layer.%u.planes %u\n", k, l->draw_list.id, k, (int)l->scroll_x, (int)l->scroll_y, k, l->scroll_x_sub,
                l->scroll_y_sub, k, l->outside, k, l->planes);
        if (kind == 0 && l->tiles.id && l->tiles.id < eng_ntiles)
            used_tiles[nused++] = l->tiles.id;
        if (kind == 0 && l->map.id && l->map.id < eng_nmaps)
            maps[nmaps++] = l->map.id;
        if (kind == 1)
            images[ni++] = l->image.id;
        if (kind == 2)
            lists[nl++] = l->draw_list.id;
    }
    for (n = 0; n < 2; n++) {
        fprintf(f, "sprites.%u.shown %d\nsprites.%u.count %u\n", n, sprites_on[n], n, nsprites[n]);
        fprintf(f, "sprites.%u.columns x y width height tiles cell palette in_front hflip vflip planes x_sub y_sub\n", n);
        for (k = 0; k < nsprites[n]; k++) {
            const npce_sprite *q = &sprites[n][k];
            fprintf(f, "sprites.%u.%u %d %d %u %u %u %u %u %u %u %u %u %d %d\n", n, k, (int)q->x, (int)q->y, q->width,
                    q->height, q->tiles.id, q->cell, q->palette, q->in_front, q->hflip, q->vflip, q->planes, q->x_sub,
                    q->y_sub);
            for (e = 0; e < nused && used_tiles[e] != q->tiles.id; e++)
                ;
            if (e == nused && nused < sizeof used_tiles / sizeof *used_tiles)
                used_tiles[nused++] = q->tiles.id;
        }
    }
    fprintf(f, "windows.right %d %d\n", (int)windows.right[0], (int)windows.right[1]);
    fprintf(f, "windows.columns hide_first hide_second order (by region: outside, in 1, in 2, in both)\n");
    for (k = 0; k < 4; k++)
        fprintf(f, "windows.region.%u %u %u %u\n", k, windows.region[k].hide_first != 0, windows.region[k].hide_second != 0,
                windows.region[k].order);
    /* the palette as the game set it (its first version: the picture begins with it) */
    for (k = 0; k < 512; k += 16) {
        fprintf(f, "palette.%u", k);
        for (e = k; e < k + 16; e++)
            entry_put(f, palette[e]);
        fputc('\n', f);
    }
    /* the changes by line in the order they take effect, then what they made: each state (the values in force on a
       part of a row), each of the screen's rows as its parts, and each version of the palette past the first by the
       entries it changed */
    fprintf(f, "lines.count %zu\nlines.columns line column field value (column - : the whole line)\n", nchanges);
    for (c = 0; c < nchanges; c++) {
        char name[32];
        field_name(name, sizeof name, changes[c].field);
        if (changes[c].column == WHOLE_LINE)
            fprintf(f, "lines.%zu %u - %s %d\n", c, changes[c].line, name, (int)changes[c].value);
        else
            fprintf(f, "lines.%zu %u %d %s %d\n", c, changes[c].line, (int)changes[c].column, name, (int)changes[c].value);
    }
    for (r = 0; r < sh; r++)
        for (k = 0; k < rows[r].count; k++)
            if (parts[rows[r].first + k].state + 1 > nstates)
                nstates = parts[rows[r].first + k].state + 1;
    fprintf(f, "states.count %zu\n", nstates);
    fprintf(f, "states.columns scroll_x.0 scroll_x.1 row0.0 row0.1 scroll_x_sub.0 scroll_x_sub.1 scroll_y_sub.0 "
               "scroll_y_sub.1 layer_on.0 layer_on.1 planes.0 planes.1 sprites_on.0 sprites_on.1 blank pixel_width width "
               "border_left window_right.0 window_right.1 region.0 region.1 region.2 region.3 palette_version grey\n");
    for (c = 0; c < nstates; c++)
        state_put(f, (uint32_t)c, &states[c]);
    fprintf(f, "rows.count %d\nrows.columns unit:state ... (from the frame's unit on, a pixel of 256 being 4 units)\n", sh);
    for (r = 0; r < sh; r++) {
        fprintf(f, "rows.%d", r);
        for (k = 0; k < rows[r].count; k++)
            fprintf(f, " %d:%u", (int)parts[rows[r].first + k].x0, parts[rows[r].first + k].state);
        fputc('\n', f);
    }
    fprintf(f, "palette_versions.count %u\n", npal);
    if (npal > 1) {
        uint32_t cur[512];
        size_t at = 0;
        memcpy(cur, palette, sizeof cur);
        versions = (uint32_t *)grow(versions, &cap_versions, (size_t)(npal - 1) * 512, 4);
        for (k = 1; k < npal; k++) {
            version_next(cur, &at, k);
            memcpy(versions + (size_t)(k - 1) * 512, cur, sizeof cur);
        }
    }
    for (k = 1; k < npal; k++) {
        const uint32_t *v = versions + (size_t)(k - 1) * 512;
        fprintf(f, "palette_versions.%u", k);
        for (e = 0; e < 512; e++)
            if (v[e] != palette[e]) {
                fprintf(f, " %u=", e);
                entry_put(f, v[e]);
            }
        fputc('\n', f);
    }
    /* the objects this picture uses, each once: tile sets, maps, then the drawing pipeline's (draw.c) */
    for (k = 0; k < nused; k++) {
        for (e = 0; e < k && used_tiles[e] != used_tiles[k]; e++)
            ;
        if (e == k)
            tiles_put(f, used_tiles[k]);
    }
    for (k = 0; k < nmaps; k++)
        if (!(k == 1 && maps[1] == maps[0]))
            map_put(f, maps[k]);
    for (k = 0; k < NPCE_OVERLAYS; k++)
        if (eng_overlays[k].image)
            images[ni++] = eng_overlays[k].image;
    eng_draw_inspect(f, lists, nl, images, ni);
}

/* The palette into its texture: a row of 512 entries a version. Row 0, the palette as the picture begins, is kept
   between pictures and sent only where the game wrote it since (pal_lo to pal_hi - 1). The rows past it are made from
   this picture's changes by line and sent only where they differ from what the texture holds (held): the rows before
   the first version made by other changes than the held rows' (S) hold their versions already but where row 0 was
   written since, which part of them is sent again; the rest are made and sent whole. So a picture whose changes by
   line are its last picture's sends none of its rows, as before it sent every one of them: what each row holds when
   the picture is drawn is the same */
static void palette_send(rr_frame *done, uint32_t npal)
{
    uint32_t lo = pal_lo, hi = pal_hi, k, e, S = 1, lim;
    size_t m = 0, at = 0;
    uint32_t cur[512];
    if (!palette_tex)
        palette_tex = eng_texture_id();
    if (npal > palette_rows) {
        uint32_t want = palette_rows ? palette_rows : 1;
        while (want < npal)
            want *= 2;
        palette_rows = want;
        eng_texture_create(done, palette_tex, 512, palette_rows, RR_BGRA8, 0);
        lo = 0;                 /* a texture made again holds nothing */
        hi = 512;
        held_rows = 0;
    }
    if (lo < hi) {
        uint32_t *out = (uint32_t *)(void *)eng_texture_write(done, palette_tex, lo, 0, hi - lo, 1, 4);
        for (k = lo; k < hi; k++)
            out[k - lo] = shown(palette[k]);
    }
    pal_lo = pal_hi = 0;
    /* the rows already holding their versions: 1 to S - 1, each made by the same changes as the held row */
    while (m < npchg && m < nheld && pchg[m].entry == held[m].entry && pchg[m].value == held[m].value)
        m++;
    lim = npal < held_rows ? npal : held_rows;
    while (S < lim && ver_end[S] == held_end[S] && ver_end[S] <= m)
        S++;
    memcpy(cur, palette, sizeof cur);
    if (lo < hi && S > 1) {
        uint32_t w = hi - lo, *out = (uint32_t *)(void *)eng_texture_write(done, palette_tex, lo, 1, w, S - 1, 4);
        for (k = 1; k < S; k++) {
            version_next(cur, &at, k);
            for (e = lo; e < hi; e++)
                out[(size_t)(k - 1) * w + (e - lo)] = shown(cur[e]);
        }
    } else {
        for (k = 1; k < S; k++)
            version_next(cur, &at, k);
    }
    if (S < npal) {
        uint32_t *out = (uint32_t *)(void *)eng_texture_write(done, palette_tex, 0, S, 512, npal - S, 4);
        for (k = S; k < npal; k++) {
            version_next(cur, &at, k);
            for (e = 0; e < 512; e++)
                out[(size_t)(k - S) * 512 + e] = shown(cur[e]);
        }
    }
    /* what the rows hold now */
    nheld = npal > 1 ? ver_end[npal - 1] : 0;
    held = (PalChange *)grow(held, &cap_held, nheld + 1, sizeof *held);
    memcpy(held, pchg, nheld * sizeof *held);
    held_end = (uint32_t *)grow(held_end, &cap_held_end, (size_t)npal + 1, sizeof *held_end);
    for (k = 1; k < npal; k++)
        held_end[k] = ver_end[k];
    held_rows = npal;
}

rr_frame *eng_picture_end(uint64_t update)
{
    rr_frame *done = &frames[cur];
    eng_picture p;
    FILE *f;
    uint32_t npal, k;
    int sw, sh;
    sw = pic_w() + screen.border_left + screen.border_right;
    sh = pic_h() + screen.border_top + screen.border_bottom;
    memset(&p, 0, sizeof p);
    eng_draw_settings(&p);
    if (p.plain)
        nchanges = 0;           /* none is read: the rows are the picture's place alone (eng_picture_at) */
    npal = build(screen.border_top, pic_h(), sh);
    /* an inspection, when one is due: the picture as draw set it (read, nothing changed) */
    if ((f = eng_inspect_take(update)))
        inspect(f, sh, npal);
    eng_inspect_poll();
    palette_send(done, npal);
    p.w = pic_w();
    p.h = pic_h();
    p.left = screen.border_left;
    p.top = screen.border_top;
    p.sw = sw;
    p.sh = sh;
    p.uw = sw * ENG_UNITS(screen.pixel_width);
    p.pixel_width = screen.pixel_width;
    p.blank = screen.blank != 0;
    p.limits = limits;
    for (k = 0; k < 2; k++) {
        p.layer[k] = layers[k];
        p.sprites[k] = sprites[k];
        p.nsprites[k] = nsprites[k];
    }
    p.rows = rows;
    p.parts = parts;
    p.states = states;
    p.palette_tex = palette_tex;
    p.overlays = eng_overlays;
    if (!p.plain) {
        p.shade[0] = shades_make(0, 0, screen.border_top, screen.border_top + p.h, sh, npal);
        p.shade[1] = shades_make(1, 256, 0, sh, sh, npal);
    }
    done->width = p.sw;         /* the renderer's units for a target of no size given: the screen's own pixels */
    done->height = p.sh;
    done->aspect = eng_picture_aspect();
    eng_compose(done, &p);
    last_w = p.sw;
    last_h = p.sh;
    last_top = screen.border_top;
    last_rows = sh;
    last_uw = p.uw;
    cur = (cur + 1) % FRAMES;
    /* the frame to fill next was drawn two before the one just finished: the render thread has taken the one between */
    frames[cur].ntexops = 0;
    frames[cur].upload_bytes = 0;
    frames[cur].nshaders = 0;
    return done;
}
