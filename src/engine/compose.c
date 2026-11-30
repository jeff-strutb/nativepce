/* compose.c: the picture (api.md 3.1 to 3.4, and 3.6's changes by line) as
 * native draws on the renderer (rr.h), at the window's resolution. Each
 * capability becomes geometry and GPU state:
 *
 *   the layer     an instance for each tile of the map the picture shows,
 *                 placed by the scroll, its map entry and its tile's class
 *                 read by the vertex stage from the map's and the tile set's
 *                 textures, which keeps only the instances a draw is for: one
 *                 draw for the solid tiles (tiles_solid, whose fragment stage
 *                 rejects nothing), one for the mixed (tiles), none for the
 *                 blank. With two planes read, any tile can show texel 0, so
 *                 the solid and mixed are drawn by tiles
 *   sprites       an instance for each piece: a whole sprite, or where the
 *                 line limit cuts it, the rows that keep the same columns;
 *                 the first in the list to show a pixel keeps it, by a stencil
 *                 bit that a sprite sets wherever it is drawn
 *   priority      depth and the depth test: a sprite in front of the layer
 *                 nearest, the layer, a sprite behind it, the backdrop. So a
 *                 sprite behind shows where the layer's texel is 0 (the layer
 *                 draws nothing there), and an earlier sprite behind the layer
 *                 hides a later one in front, the layer showing (V-15)
 *   the backdrop  rectangles of entry 0 over each line's picture, farthest
 *   the border    rectangles of entry 256 beside and around it; with `blank`,
 *                 over the whole screen and nothing else
 *   by line       strips: the rows (and, where a change comes within a line,
 *                 the columns) where a capability's values are the same are
 *                 drawn together, with those values; each capability finds
 *                 its own strips, so the sprites are not cut where only the
 *                 layer's scroll changes. A strip's palette is a version, a
 *                 row of the palette's texture
 *
 * A picture is one pass into the window: a multisampled target with depth
 * and stencil at the window's size, resolved into its drawable. The frame's
 * units are the screen's lines down and quarters of a NPCE_PIXEL_256 pixel
 * across (picture.h ENG_UNITS), so lines of each pixel width lie in it side
 * by side; shown at the screen's shape (picture.c eng_picture_aspect). Texels
 * are drawn sharp (common.glsl), and a pixel at a strip's edge takes, for the
 * part of it the strip covers, only the texels the strip shows. Nothing is
 * worked out per pixel here: the CPU gives each draw its uniforms, the
 * sprites' pieces and the rectangles.
 * The frame's helpers and the strips are adapted from nativeshvc's compose.c
 * (same owner and licence). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "picture.h"
#include "shaders/programs.h"

/* by set. Where every region's order is NPCE_ORDER_FIRST_FRONT (every PC Engine picture), the order is depth alone:
   set 1's band farther, all of set 1 behind all of set 0. Where one is not, depth only settles each set's own priority
   (V-15), and set 1's band is nearer, so that each set's drawing to find what wins in it is not hidden by the other's
   (MODE_RESOLVE, below) */
static const float DEPTH_FRONT[2][2] = { { 0.25f, 0.8f }, { 0.25f, 0.1f } };    /* a sprite in front of its layer */
static const float DEPTH_LAYER[2][2] = { { 0.5f, 0.85f }, { 0.5f, 0.15f } };
static const float DEPTH_BEHIND[2][2] = { { 0.75f, 0.9f }, { 0.75f, 0.2f } };   /* a sprite behind it */
#define DEPTH_BACK 1.0f         /* the backdrop and the border: the target's clear depth, which "nearer or equal" passes */
#define PIECE_WORDS 11

static rr_frame *F;
static const eng_picture *P;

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

/* ---- the frame ---- */
static uint32_t words(size_t n)
{
    size_t at = F->data_words;
    F->data = (uint32_t *)grow(F->data, &F->data_cap, at + n, 4);
    F->data_words = at + n;
    return (uint32_t)at;
}

/* a draw, its uniforms returned in *u (valid until the next draw) */
static rr_cmd *draw(int program, rr_uniform **u)
{
    rr_cmd *c;
    F->cmds = (rr_cmd *)grow(F->cmds, &F->cap_cmds, F->ncmds + 1, sizeof *F->cmds);
    F->uniforms = (rr_uniform *)grow(F->uniforms, &F->cap_uniforms, F->nuniforms + 1, sizeof *F->uniforms);
    c = &F->cmds[F->ncmds++];
    memset(c, 0, sizeof *c);
    c->program = (uint8_t)program;
    c->blend = RR_BLEND_REPLACE;
    c->depth = RR_DEPTH_LEQUAL;
    c->space = RR_SPACE_VIEW;
    c->uniform = (uint32_t)F->nuniforms;
    c->vertices = 6;
    c->instances = 1;
    c->tex[0] = (int32_t)P->palette_tex;
    *u = &F->uniforms[F->nuniforms++];
    memset(*u, 0, sizeof **u);
    (*u)->f[1][0] = (float)P->uw;
    (*u)->f[1][1] = (float)P->sh;
    return c;
}

static void rect_of(rr_uniform *u, float x0, float y0, float x1, float y1)
{
    u->f[2][0] = x0;
    u->f[2][1] = y0;
    u->f[2][2] = x1;
    u->f[2][3] = y1;
}

/* ---- a row's values, as the frame's units ---- */
static int units_of(const eng_state *s) { return ENG_UNITS(s->pixel_width); }

/* the columns of the frame a state's line shows its picture in, [*l, *r); empty (*l == *r) for a row of the border alone,
   or with the whole screen blank */
static void span_of(const eng_state *s, int *l, int *r)
{
    int64_t a = (int64_t)s->border_left * units_of(s), b = a + (int64_t)s->width * units_of(s);
    if (a > P->uw)
        a = P->uw;
    if (b > P->uw)
        b = P->uw;
    if (P->blank || s->width <= 0 || b <= a)
        a = b = 0;
    *l = (int)a;
    *r = (int)b;
}

static int same_span(const eng_state *a, const eng_state *b)
{
    int al, ar, bl, br;
    span_of(a, &al, &ar);
    span_of(b, &bl, &br);
    return al == bl && ar == br;
}

/* ---- strips ---- */
typedef int (*eq_fn)(const eng_state *a, const eng_state *b);
typedef void (*emit_fn)(const eng_state *s, int x0, int y0, int x1, int y1);
typedef struct { int x0, x1, y0; const eng_state *s; } Seg;
static Seg *open_s, *cur_s;
static size_t cap_open, cap_cur;

/* the screen's rows in rectangles where eq holds between neighbouring parts and rows: emit called for each with its
   values, in the frame's units */
static void strips(eq_fn eq, emit_fn emit)
{
    size_t nopen = 0, ncur, k;
    int r;
    for (r = 0; r <= P->sh; r++) {
        int same;
        ncur = 0;
        if (r < P->sh) {
            const eng_row *row = &P->rows[r];
            uint32_t i;
            for (i = 0; i < row->count; i++) {
                const eng_part *pt = &P->parts[row->first + i];
                const eng_state *s = &P->states[pt->state];
                int x0 = pt->x0, x1 = i + 1 < row->count ? P->parts[row->first + i + 1].x0 : P->uw;
                if (x0 < 0)
                    x0 = 0;
                if (x1 > P->uw)
                    x1 = P->uw;
                if (x1 <= x0)
                    continue;
                if (ncur && cur_s[ncur - 1].x1 == x0 && eq(cur_s[ncur - 1].s, s)) {
                    cur_s[ncur - 1].x1 = x1;
                    continue;
                }
                cur_s = (Seg *)grow(cur_s, &cap_cur, ncur + 1, sizeof *cur_s);
                cur_s[ncur].x0 = x0;
                cur_s[ncur].x1 = x1;
                cur_s[ncur].s = s;
                ncur++;
            }
        }
        same = r < P->sh && ncur == nopen;
        for (k = 0; same && k < ncur; k++)
            same = cur_s[k].x0 == open_s[k].x0 && cur_s[k].x1 == open_s[k].x1 && eq(open_s[k].s, cur_s[k].s);
        if (same)
            continue;
        for (k = 0; k < nopen; k++)
            emit(open_s[k].s, open_s[k].x0, open_s[k].y0, open_s[k].x1, r);
        open_s = (Seg *)grow(open_s, &cap_open, ncur + 1, sizeof *open_s);
        for (k = 0; k < ncur; k++) {
            open_s[k] = cur_s[k];
            open_s[k].y0 = r;
        }
        nopen = ncur;
    }
}

/* ---- the backdrop and the border: rectangles of a palette entry and version each, one draw ---- */
#define FILL_WORDS 6
static uint32_t *fills;
static size_t nfills, cap_fills;

static void fill_add(uint32_t entry, int32_t version, int x0, int y0, int x1, int y1)
{
    uint32_t *w;
    float r[4];
    if (x1 <= x0 || y1 <= y0)
        return;
    fills = (uint32_t *)grow(fills, &cap_fills, (nfills + 1) * FILL_WORDS, 4);
    w = &fills[nfills++ * FILL_WORDS];
    r[0] = (float)x0;
    r[1] = (float)y0;
    r[2] = (float)x1;
    r[3] = (float)y1;
    memcpy(w, r, sizeof r);
    w[4] = entry;
    w[5] = (uint32_t)version;
}

static int eq_edges(const eng_state *a, const eng_state *b) { return a->pal == b->pal && same_span(a, b); }

static void emit_edges(const eng_state *s, int x0, int y0, int x1, int y1)
{
    int l, r;
    span_of(s, &l, &r);
    if (l == r) {
        fill_add(256, s->pal, x0, y0, x1, y1);
        return;
    }
    fill_add(256, s->pal, x0, y0, x1 < l ? x1 : l, y1);
    fill_add(0, s->pal, x0 > l ? x0 : l, y0, x1 < r ? x1 : r, y1);
    fill_add(256, s->pal, x0 > r ? x0 : r, y0, x1, y1);
}

static void fills_draw(void)
{
    rr_uniform *u;
    rr_cmd *d;
    uint32_t at;
    if (!nfills)
        return;
    at = words(nfills * FILL_WORDS);
    memcpy(&F->data[at], fills, nfills * FILL_WORDS * 4);
    d = draw(P_FILL, &u);
    u->i[0][0] = (int32_t)at;
    u->f[3][0] = DEPTH_BACK;
    d->instances = (uint32_t)nfills;
    nfills = 0;
}

/* ---- the windows and regions (api.md 3.5) ---- */
static int SET;                 /* the set (layer and sprites) the strips are being found and drawn for */

static int same_windows(const eng_state *a, const eng_state *b)
{
    return a->win[0] == b->win[0] && a->win[1] == b->win[1] && !memcmp(a->region, b->region, sizeof a->region);
}

/* the parts of [x0, x1) of a row (in the frame's units) in which SET is shown: each window covers the line's picture
   columns 0 to win[w] - 1, so a row is at most three regions, both windows, the wider alone, neither; columns outside
   the picture are in neither window. Returns the count, the parts' edges in a[k], b[k] and the region's value (its
   hide flags and order) in reg[k]; neighbouring parts of the same value are one */
static int shown_parts(const eng_state *s, int x0, int x1, int *a, int *b, uint8_t *reg)
{
    int un = units_of(s), cut[4], nc = 0, k, n = 0;
    int64_t e;
    cut[nc++] = x0;
    for (k = 0; k < 2; k++)
        if (s->win[k] > 0) {
            e = (int64_t)s->border_left * un + (int64_t)s->win[k] * un;
            if (e > x0 && e < x1)
                cut[nc++] = (int)e;
        }
    e = (int64_t)s->border_left * un;
    if (e > x0 && e < x1)
        cut[nc++] = (int)e;
    /* in order */
    for (k = 1; k < nc; k++) {
        int v = cut[k], j = k;
        while (j > 0 && cut[j - 1] > v) {
            cut[j] = cut[j - 1];
            j--;
        }
        cut[j] = v;
    }
    for (k = 0; k < nc; k++) {
        int p0 = cut[k], p1 = k + 1 < nc ? cut[k + 1] : x1, w, in = 0;
        int64_t col;
        if (p1 <= p0)
            continue;
        col = ((int64_t)p0 - (int64_t)s->border_left * un) / un;      /* the picture column the part begins in */
        if (p0 >= (int64_t)s->border_left * un)
            for (w = 0; w < 2; w++)
                if (col < s->win[w])
                    in |= 1 << w;
        if (s->region[in] & (1 << SET))
            continue;           /* hidden there (hide_first, hide_second) */
        if (n && b[n - 1] == p0 && reg[n - 1] == s->region[in])
            b[n - 1] = p1;
        else {
            a[n] = p0;
            b[n] = p1;
            reg[n] = s->region[in];
            n++;
        }
    }
    return n;
}

/* ---- how a set's draws are made: the three modes, and the stencil (api.md 3.5) ----
   MODE_DEPTH    every region's order NPCE_ORDER_FIRST_FRONT: the colour, the order by depth alone; a sprite keeps
                 the pixel for its set by SB_SPRITE (EQUAL_INC), taken afresh for set 1
   MODE_RESOLVE  another order somewhere: each set drawn into depth and stencil alone, its sprites first, to record
                 what wins in it (V-15) at each sample: SB_SPRITE where a sprite of the set has a texel (the first of
                 them keeps it), then SB_LAYER where the layer is drawn, not hidden by depth (EQUAL_SET), so where it is
                 not under a sprite in front of it; then SB_SPRITE_WON where a sprite has the pixel and the layer does
                 not (a rectangle, EQUAL_SET), and SB_SPRITE cleared (SET)
   MODE_COLOUR   then each set's colour, depth off, each draw passing only where its set's winner is its kind and the
                 other set's winner is one the region's order puts it in front of: a single stencil equality each */
enum { MODE_DEPTH, MODE_RESOLVE, MODE_COLOUR };
static int MODE, GENERAL;
#define SB_SPRITE_WON(set) ((set) ? SB_SPRITE_WON_1 : SB_SPRITE_WON_0)
#define SB_LAYER(set) ((set) ? SB_LAYER_1 : SB_LAYER_0)

/* where the other set's winner lets a set's sprites (kind 0) or layer (kind 1) show, by the region's order: the bits of
   the other set's winners that must be 0 (FIRST_FRONT: set 0's anything over set 1's; SECOND_SPRITES_BETWEEN: set 1's
   sprites over set 0's layer, under its sprites; FIRST_SPRITES_BEHIND: set 0's sprites under set 1's layer, the rest
   as FIRST_FRONT, api.md 3.5) */
static uint8_t order_mask(int set, int kind, int order)
{
    if (set == 0) {
        if (order == NPCE_ORDER_SECOND_SPRITES_BETWEEN && kind == 1)
            return SB_SPRITE_WON_1;                 /* set 0's layer: not where set 1's sprite won */
        if (order == NPCE_ORDER_FIRST_SPRITES_BEHIND && kind == 0)
            return SB_LAYER_1;                      /* set 0's sprites: not where set 1's layer won */
        return 0;
    }
    if (order == NPCE_ORDER_SECOND_SPRITES_BETWEEN && kind == 0)
        return SB_SPRITE_WON_0;                     /* set 1's sprites: only where set 0's sprite did not win */
    if (order == NPCE_ORDER_FIRST_SPRITES_BEHIND && kind == 1)
        return SB_LAYER_0;                          /* set 1's layer: only where set 0's layer did not win */
    return SB_SPRITE_WON_0 | SB_LAYER_0;            /* only where set 0 shows nothing */
}

/* a draw of SET's sprites (kind 0) or layer (kind 1) in a region of value `reg`, as the mode makes it */
static void draw_state(rr_cmd *d, int kind, uint8_t reg)
{
    uint8_t m;
    switch (MODE) {
    case MODE_DEPTH:
        if (kind == 0) {
            d->stencil = RR_STENCIL_EQUAL_INC;
            d->ref = 0;
            d->read_mask = d->write_mask = SB_SPRITE;
        }
        return;
    case MODE_RESOLVE:
        d->blend = RR_BLEND_NOCOLOUR;
        if (kind == 0) {
            d->stencil = RR_STENCIL_EQUAL_INC;
            d->ref = 0;
            d->read_mask = d->write_mask = SB_SPRITE;
        } else {
            d->stencil = RR_STENCIL_EQUAL_SET;
            d->ref = d->write_mask = SB_LAYER(SET);
            d->read_mask = 0;
        }
        return;
    default:
        d->depth = RR_DEPTH_OFF;
        m = order_mask(SET, kind, reg >> 2);
        if (kind == 0) {
            d->stencil = RR_STENCIL_EQUAL_INC;
            d->read_mask = (uint8_t)(SB_SPRITE | SB_SPRITE_WON(SET) | m);
            d->ref = SB_SPRITE_WON(SET);
            d->write_mask = SB_SPRITE;
        } else {
            d->stencil = RR_STENCIL_EQUAL;
            d->read_mask = (uint8_t)(SB_LAYER(SET) | m);
            d->ref = SB_LAYER(SET);
        }
        return;
    }
}

/* ---- the layers ---- */
static int layer_valid[2];

static int layer_on(const eng_state *s)
{
    int l, r;
    span_of(s, &l, &r);
    return layer_valid[SET] && s->layer_on[SET] && !s->blank && l < r;
}

static int eq_layer(const eng_state *a, const eng_state *b)
{
    int on = layer_on(a), k = SET;
    if (on != layer_on(b))
        return 0;
    return !on || (a->scroll_x[k] == b->scroll_x[k] && a->row0[k] == b->row0[k] && a->scroll_x_sub[k] == b->scroll_x_sub[k] &&
                   a->scroll_y_sub[k] == b->scroll_y_sub[k] && a->planes[k] == b->planes[k] &&
                   a->pixel_width == b->pixel_width && a->pal == b->pal && same_span(a, b) && same_windows(a, b));
}

/* the layer's tiles over one rectangle of a strip, in the frame's units */
static void layer_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg)
{
    const npce_layer *l = &P->layer[SET];
    const eng_tiles *t = &eng_tiles_of[l->tiles.id];
    const eng_map *m = &eng_maps_of[l->map.id];
    int sl, sr, un = units_of(s), c0, c1, r0, r1, pass, k = SET;
    double ox = (double)s->scroll_x[k] + (double)s->scroll_x_sub[k] / 256.0;
    double oy = (double)s->row0[k] + (double)s->scroll_y_sub[k] / 256.0;
    span_of(s, &sl, &sr);
    /* the map's tiles over the rectangle: the layer's pixel at its corners, in its own pixels and rows */
    c0 = (int)floor((ox + (double)(x0 - sl) / un) / 8.0);
    c1 = (int)floor((ox + (double)(x1 - sl) / un) / 8.0);
    r0 = (int)floor((oy + (double)(y0 - P->top)) / 8.0);
    r1 = (int)floor((oy + (double)(y1 - P->top)) / 8.0);
    for (pass = 0; pass < 2; pass++) {
        rr_uniform *u;
        rr_cmd *d;
        int all = s->planes[k] == NPCE_PLANES_ALL;
        if (pass == 0 && !all)
            continue;           /* two planes: no tile is solid for certain, all drawn by tiles */
        d = draw(pass == 0 ? P_TILES_SOLID : P_TILES, &u);
        rect_of(u, (float)x0, (float)y0, (float)x1, (float)y1);
        u->f[3][0] = DEPTH_LAYER[GENERAL][k];
        u->f[4][0] = (float)ox;
        u->f[4][1] = (float)oy;
        u->f[4][2] = (float)sl;
        u->f[4][3] = (float)P->top;
        u->f[5][0] = (float)un;
        u->i[0][0] = c0;
        u->i[0][1] = r0;
        u->i[0][2] = c1 - c0 + 1;
        u->i[0][3] = r1 - r0 + 1;
        u->i[1][0] = (int32_t)m->w;
        u->i[1][1] = (int32_t)m->h;
        u->i[1][2] = l->outside != 0;
        u->i[1][3] = s->planes[k];
        u->i[2][0] = (int32_t)t->tpp;
        u->i[2][1] = (int32_t)t->cols;
        u->i[2][2] = (int32_t)t->count;
        u->i[2][3] = pass == 0 ? 1 << ENG_TILE_SOLID : all ? 1 << ENG_TILE_MIXED : 1 << ENG_TILE_SOLID | 1 << ENG_TILE_MIXED;
        u->i[7][0] = s->pal;
        d->tex[3] = (int32_t)t->tex;
        d->tex[4] = (int32_t)m->tex;
        d->tex[5] = (int32_t)t->cls_tex;
        d->instances = (uint32_t)((c1 - c0 + 1) * (r1 - r0 + 1));
        draw_state(d, 1, reg);
    }
}

static void emit_layer(const eng_state *s, int x0, int y0, int x1, int y1)
{
    int sl, sr, a[4], b[4], n, k;
    uint8_t reg[4];
    if (!layer_on(s))
        return;
    span_of(s, &sl, &sr);
    if (x0 < sl)
        x0 = sl;
    if (x1 > sr)
        x1 = sr;
    if (x1 <= x0)
        return;
    n = shown_parts(s, x0, x1, a, b, reg);
    for (k = 0; k < n; k++)
        layer_rect(s, a[k], y0, b[k], y1, reg[k]);
}

/* ---- sprites ---- */
static eng_cells cells;
static uint32_t *pieces;
static size_t npieces, cap_pieces;
typedef struct { size_t first, count; uint32_t tiles; } Run;
static Run *runs[2];
static size_t nruns[2], cap_runs[2], pieces_set[2];     /* pieces_set: a set's pieces */
static uint32_t pieces_at;

/* the sprite's first cell, the bits the console's sizes replace cleared (V-13): bit 0 at 32 wide, bit 1 at 32 high,
   bits 1 and 2 at 64 high; and the cells a row steps by: 2 up to 32 wide, else the sprite's columns (api.md 3.4) */
static uint32_t first_cell(const npce_sprite *s, uint32_t *step)
{
    uint32_t c = s->cell;
    *step = s->width <= 32 ? 2u : s->width / 16u;
    if (s->width <= 32) {
        if (s->width == 32)
            c &= ~1u;
        if (s->height == 32)
            c &= ~2u;
        else if (s->height == 64)
            c &= ~6u;
    }
    return c;
}

/* a piece: the sprite's rows k0 to k1 - 1 and its first `cols` columns, in the picture's pixels and lines */
static void piece_add(const npce_sprite *s, int k0, int k1, int cols)
{
    uint32_t *w, step, first = first_cell(s, &step);
    if (cols <= 0 || k1 <= k0)
        return;
    pieces = (uint32_t *)grow(pieces, &cap_pieces, (npieces + 1) * PIECE_WORDS, 4);
    w = &pieces[npieces++ * PIECE_WORDS];
    w[0] = (uint32_t)s->x;
    w[1] = (uint32_t)(s->y + k0);
    w[2] = (uint32_t)(s->x + cols * 16);
    w[3] = (uint32_t)(s->y + k1);
    w[4] = (uint32_t)s->x;
    w[5] = (uint32_t)s->y;
    w[6] = (uint32_t)s->width | (uint32_t)s->height << 16;
    w[7] = first;
    w[8] = step | (uint32_t)s->palette << 16 | (uint32_t)(s->hflip != 0) << 20 | (uint32_t)(s->vflip != 0) << 21 |
           (uint32_t)(s->in_front != 0) << 22 | (uint32_t)s->planes << 24;
    w[9] = (uint32_t)(int32_t)s->x_sub;
    w[10] = (uint32_t)(int32_t)s->y_sub;
}

/* a set's pieces, once a picture: each sprite's rows that run on keeping the same columns, in the list's order, in runs
   of sprites from one tile set, so that drawn run after run the first to show a pixel keeps it. Each set has its own
   line limit (S-1: each controller its own) */
static void sprite_pieces(int set)
{
    const npce_sprite *list = P->sprites[set];
    uint32_t i;
    size_t at = npieces;
    nruns[set] = 0;
    eng_sprite_cells(&cells, list, P->nsprites[set], P->h, P->limits.sprite_cells_per_line);
    for (i = 0; i < P->nsprites[set]; i++) {
        const npce_sprite *s = &list[i];
        const int32_t *kept = cells.kept + cells.start[i];
        size_t before = npieces;
        int k, k0 = 0;
        for (k = 1; k <= (int)s->height; k++)
            if (k == (int)s->height || kept[k] != kept[k0]) {
                piece_add(s, k0, k, kept[k0]);
                k0 = k;
            }
        if (npieces == before)
            continue;
        if (!nruns[set] || runs[set][nruns[set] - 1].tiles != s->tiles.id) {
            Run *r;
            runs[set] = (Run *)grow(runs[set], &cap_runs[set], nruns[set] + 1, sizeof *runs[set]);
            r = &runs[set][nruns[set]++];
            r->first = before;
            r->count = 0;
            r->tiles = s->tiles.id;
        }
        runs[set][nruns[set] - 1].count += npieces - before;
    }
    pieces_set[set] = npieces - at;
}

static int sprites_on(const eng_state *s)
{
    int l, r;
    span_of(s, &l, &r);
    return pieces_set[SET] && s->sprites_on[SET] && !s->blank && !P->blank && (!P->limits.sprites_clip || l < r);
}

static int eq_sprites(const eng_state *a, const eng_state *b)
{
    int on = sprites_on(a);
    if (on != sprites_on(b))
        return 0;
    if (!on)
        return 1;
    if (a->pixel_width != b->pixel_width || a->border_left != b->border_left || a->pal != b->pal || !same_windows(a, b))
        return 0;
    return !P->limits.sprites_clip || same_span(a, b);
}

static void emit_sprites(const eng_state *s, int x0, int y0, int x1, int y1)
{
    size_t k;
    int sl, sr, a[4], b[4], n, j;
    uint8_t reg[4];
    if (!sprites_on(s))
        return;
    span_of(s, &sl, &sr);
    if (P->limits.sprites_clip) {
        /* kept to the line's picture (V-11) */
        if (x0 < sl)
            x0 = sl;
        if (x1 > sr)
            x1 = sr;
        if (x1 <= x0)
            return;
    }
    n = shown_parts(s, x0, x1, a, b, reg);
    for (j = 0; j < n; j++)
        for (k = 0; k < nruns[SET]; k++) {
            const eng_tiles *t = &eng_tiles_of[runs[SET][k].tiles];
            rr_uniform *u;
            rr_cmd *d = draw(P_SPRITES, &u);
            rect_of(u, (float)a[j], (float)y0, (float)b[j], (float)y1);
            u->f[3][0] = DEPTH_FRONT[GENERAL][SET];
            u->f[3][1] = DEPTH_BEHIND[GENERAL][SET];
            u->f[4][0] = (float)(s->border_left * units_of(s));
            u->f[4][1] = (float)P->top;
            u->f[4][2] = (float)units_of(s);
            u->i[0][0] = (int32_t)(pieces_at + runs[SET][k].first * PIECE_WORDS);
            u->i[0][1] = (int32_t)t->cols;
            u->i[0][2] = (int32_t)t->tpp;
            u->i[0][3] = (int32_t)t->count;
            u->i[7][0] = s->pal;
            d->tex[3] = (int32_t)t->tex;
            d->instances = (uint32_t)runs[SET][k].count;
            /* the first sprite of the set to show a pixel keeps it, in front of the layer or behind it */
            draw_state(d, 0, reg[j]);
        }
}

/* a stencil-only rectangle over the whole frame: where (stencil & read) == (ref & read), the bits under `mask` set to
   `ref` (read 0: everywhere); nothing else changed */
static void stencil_rect(uint8_t ref, uint8_t read, uint8_t mask)
{
    rr_uniform *u;
    rr_cmd *d;
    uint32_t at = words(FILL_WORDS), *w = &F->data[at];
    float r[4] = { 0.0f, 0.0f, (float)P->uw, (float)P->sh };
    memcpy(w, r, sizeof r);
    w[4] = 0;
    w[5] = 0;
    d = draw(P_FILL, &u);
    u->i[0][0] = (int32_t)at;
    u->f[3][0] = DEPTH_BACK;
    d->blend = RR_BLEND_NOCOLOUR;
    d->depth = RR_DEPTH_OFF;
    d->stencil = read ? RR_STENCIL_EQUAL_SET : RR_STENCIL_SET;
    d->ref = ref;
    d->read_mask = read;
    d->write_mask = mask;
}

/* ---- the picture ---- */
void eng_compose(rr_frame *f, const eng_picture *p)
{
    rr_pass *ps;
    int k;
    F = f;
    P = p;
    f->data_words = f->nuniforms = f->npasses = f->ncmds = 0;
    f->passes = (rr_pass *)grow(f->passes, &f->cap_passes, 1, sizeof *f->passes);
    ps = &f->passes[f->npasses++];
    memset(ps, 0, sizeof *ps);
    ps->target = RR_TARGET_WINDOW;
    ps->first = 0;
    for (k = 0; k < 2; k++) {
        const npce_layer *l = &p->layer[k];
        layer_valid[k] = l->tiles.id && l->tiles.id < eng_ntiles && eng_tiles_of[l->tiles.id].size == 8 && l->map.id &&
                         l->map.id < eng_nmaps;
    }
    nfills = 0;
    npieces = 0;
    for (k = 0; k < 2; k++) {
        nruns[k] = pieces_set[k] = 0;
        if (!p->blank && p->nsprites[k])
            sprite_pieces(k);
    }
    if (npieces) {
        pieces_at = words(npieces * PIECE_WORDS);
        memcpy(&F->data[pieces_at], pieces, npieces * PIECE_WORDS * 4);
    }
    /* another order than FIRST_FRONT anywhere in the picture */
    GENERAL = 0;
    if (layer_valid[1] || pieces_set[1]) {
        int r;
        for (r = 0; r < p->sh && !GENERAL; r++) {
            uint32_t i;
            for (i = 0; i < p->rows[r].count && !GENERAL; i++) {
                const eng_state *st = &p->states[p->parts[p->rows[r].first + i].state];
                for (k = 0; k < 4; k++)
                    if (st->region[k] >> 2)
                        GENERAL = 1;
            }
        }
    }
    if (!GENERAL) {
        /* front to back, so what is hidden is not shaded. Every draw has a depth of its own, set 1's all behind set
           0's, and each capability's strips are apart, so no result hangs on the order of the draws but the sprites'
           own within a set, which the stencil keeps: set 1's sprites take the bit afresh, once set 0's have been drawn */
        MODE = MODE_DEPTH;
        SET = 0;
        strips(eq_sprites, emit_sprites);
        strips(eq_layer, emit_layer);
        if (pieces_set[1]) {
            if (pieces_set[0])
                stencil_rect(0, 0, SB_SPRITE);
            SET = 1;
            strips(eq_sprites, emit_sprites);
        }
        SET = 1;
        if (layer_valid[1])
            strips(eq_layer, emit_layer);
    } else {
        /* what wins in each set, into depth and stencil: its sprites before its layer, so that the layer is drawn
           (and marks SB_LAYER) only where no sprite in front of it is */
        MODE = MODE_RESOLVE;
        for (k = 0; k < 2; k++) {
            SET = k;
            strips(eq_sprites, emit_sprites);
            if (layer_valid[k])
                strips(eq_layer, emit_layer);
            if (pieces_set[k]) {
                stencil_rect(SB_SPRITE | SB_SPRITE_WON(k), SB_SPRITE | SB_LAYER(k), SB_SPRITE_WON(k));
                stencil_rect(0, 0, SB_SPRITE);
            }
        }
        /* then each set's colour where its winner shows under the region's order; the sprites keep the order of their
           list again by SB_SPRITE, taken afresh for each set */
        MODE = MODE_COLOUR;
        SET = 0;
        if (layer_valid[0])
            strips(eq_layer, emit_layer);
        strips(eq_sprites, emit_sprites);
        if (pieces_set[0] && pieces_set[1])
            stencil_rect(0, 0, SB_SPRITE);
        SET = 1;
        strips(eq_sprites, emit_sprites);
        if (layer_valid[1])
            strips(eq_layer, emit_layer);
    }
    strips(eq_edges, emit_edges);
    fills_draw();
    f->passes[0].count = f->ncmds;
}
