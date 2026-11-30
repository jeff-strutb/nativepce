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
 *   images        an image in a layer's place: a quad over each of the layer's
 *                 strips, its texels placed by the strip's scroll as a map's
 *   draw lists    a list in a layer's place: its own triangles, lines and
 *                 meshes, their depths in a slice between its set's sprites
 *                 in front and behind, drawn once for all its strips, kept to
 *                 them by a stencil bit (SB_GROUP); or, with fewer samples than
 *                 the picture's, a depth of its own, or under a SuperGrafx
 *                 order that is not the plain one, drawn first into a side
 *                 target of its own and placed as a quad over each strip
 *   grey          (C-8, the engine's provisional rule) where each colour is
 *                 written, by the strip's or row's value: a layer's tiles,
 *                 sprites, an image, the backdrop and the border by their
 *                 strip's (its record's, a rectangle's), a draw list by row
 *                 as its palette is (common.glsl grey_if, row_value); the
 *                 overlays are the game's, over the window, and stay in colour
 *   overlays      the game's images over the window, in its pixels
 *   by line       strips: the rows (and, where a change comes within a line,
 *                 the columns) where a capability's values are the same are
 *                 drawn together, with those values; each capability finds
 *                 its own strips, so the sprites are not cut where only the
 *                 layer's scroll changes. A strip's palette is a version, a
 *                 row of the palette's texture. A strip's rectangles are not a
 *                 draw each: each is a record of its values in the frame's
 *                 words, and a capability's records are drawn together, one
 *                 draw for each pass, tile set and region's stencil, each
 *                 instance finding its record (records, below). The strips
 *                 are cut as they were, so every rectangle, and so every
 *                 pixel, is the same; strips never overlap, so only each
 *                 strip's own order of draws, which is kept, decides any
 *
 * A picture is one pass into the window: a multisampled target with depth
 * and stencil at the window's size, resolved into its drawable; before it, a
 * window-sized pass for each draw list drawn into a side target. The frame's
 * units are the screen's lines down and quarters of a NPCE_PIXEL_256 pixel
 * across (picture.h ENG_UNITS), so lines of each pixel width lie in it side
 * by side; shown at the screen's shape (picture.c eng_picture_aspect). Texels
 * are drawn sharp (common.glsl), and a pixel at a strip's edge takes, for the
 * part of it the strip covers, only the texels the strip shows. Nothing is
 * worked out per pixel here: the CPU gives each draw its uniforms, the
 * sprites' pieces and the rectangles.
 * The frame's helpers, the strips, the groups, the images, the lists, the side
 * targets and the overlays are adapted from nativeshvc's compose.c (same owner
 * and licence). */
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
/* a draw list's depths in the picture's (api.md 4): a slice of a sixteenth (as nativeshvc's) between its set's sprite in
   front and its sprite behind, in the plain order (MODE_DEPTH); under another order every list is placed from a side
   target at its layer's depth */
#define LIST_SLICE (0.999f / 16.0f)
static const float LIST_FAR[2] = { 0.5f, 0.875f };
#define DEPTH_BACK 1.0f         /* the backdrop and the border: the target's clear depth, which "nearer or equal" passes */
#define PIECE_WORDS 11

static rr_frame *F;
static const eng_picture *P;
static uint32_t rows_at;        /* each row's palette versions and grey in the frame's words (common.glsl row_value), or 0 */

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
    (*u)->i[7][3] = (int32_t)rows_at;
    return c;
}

static void wordf(uint32_t at, float v) { memcpy(&F->data[at], &v, 4); }

static void pass_begin(int target)
{
    rr_pass *p;
    F->passes = (rr_pass *)grow(F->passes, &F->cap_passes, F->npasses + 1, sizeof *F->passes);
    p = &F->passes[F->npasses++];
    memset(p, 0, sizeof *p);
    p->target = (uint8_t)target;
    p->first = F->ncmds;
}

static void pass_end(void) { F->passes[F->npasses - 1].count = F->ncmds - F->passes[F->npasses - 1].first; }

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

static void fill_add(uint32_t entry, int32_t version, int grey, int x0, int y0, int x1, int y1)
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
    w[4] = entry | (uint32_t)(grey != 0) << 31;      /* grey: fill.frag */
    w[5] = (uint32_t)version;
}

static int eq_edges(const eng_state *a, const eng_state *b) { return a->pal == b->pal && a->grey == b->grey && same_span(a, b); }

static void emit_edges(const eng_state *s, int x0, int y0, int x1, int y1)
{
    int l, r;
    span_of(s, &l, &r);
    if (l == r) {
        fill_add(256, s->pal, s->grey, x0, y0, x1, y1);
        return;
    }
    fill_add(256, s->pal, s->grey, x0, y0, x1 < l ? x1 : l, y1);
    fill_add(0, s->pal, s->grey, x0 > l ? x0 : l, y0, x1 < r ? x1 : r, y1);
    fill_add(256, s->pal, s->grey, x0 > r ? x0 : r, y0, x1, y1);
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

/* ---- records: a strip's rectangle and its values, gathered for one draw of a capability ----
   Each capability's strips are found (strips()) and each rectangle of them is a record in a group; once the capability's
   strips are all found its groups are drawn (layer_flush, sprites_flush), a draw for each pass and tile set. A group is
   the records that share a draw's state: the region's value (its stencil, in MODE_DEPTH unused), and for tiles whether
   all four planes are read (which passes there are). A record's words are the uniforms its own draw had; its tiles'
   instances follow on from the records before it in the group (TREC_FIRST), its sprites' are the run's pieces each */
#define TREC 16                 /* tiles: x0 y0 x1 y1 ox oy sl un (floats), c0 r0 cols planes pal grey first (ints), 0 */
#define TREC_FIRST 14
#define SREC 8                  /* sprites: x0 y0 x1 y1 left un (floats), pal grey */
#define IREC 12                 /* an image: x0 y0 x1 y1 ox oy sl un (floats), pal grey, 0, 0 */
#define GROUPS 16               /* by the region's value: hide flags | order << 2, at most 11 */
typedef struct { uint32_t *w; size_t n, cap; uint32_t instances; } Group;
static Group tgroup[2][GROUPS], sgroup[GROUPS], igroup[GROUPS];     /* tgroup[all planes read][region] */

static uint32_t *group_add(Group *g, size_t words_each)
{
    g->w = (uint32_t *)grow(g->w, &g->cap, (g->n + 1) * words_each, 4);
    return &g->w[g->n++ * words_each];
}

static void putf(uint32_t *w, float v) { memcpy(w, &v, 4); }

static uint32_t group_words(const Group *g, size_t words_each)
{
    uint32_t at = words(g->n * words_each);
    memcpy(&F->data[at], g->w, g->n * words_each * 4);
    return at;
}

/* ---- the layers: tiles and a map, an image, or a draw list (api.md 3.3, 4) ---- */
enum { K_NONE, K_TILES, K_IMAGE, K_LIST };
static int layer_valid[2];      /* by layer: its kind, K_NONE when it draws nothing */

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
    if (on && layer_valid[k] == K_LIST)
        /* a list is placed by the picture, not by the scroll: its strips differ only where it is shown */
        return a->pixel_width == b->pixel_width && same_span(a, b) && same_windows(a, b);
    if (on && layer_valid[k] == K_IMAGE)
        return a->scroll_x[k] == b->scroll_x[k] && a->row0[k] == b->row0[k] && a->scroll_x_sub[k] == b->scroll_x_sub[k] &&
               a->scroll_y_sub[k] == b->scroll_y_sub[k] && a->pixel_width == b->pixel_width && a->pal == b->pal &&
               a->grey == b->grey && same_span(a, b) && same_windows(a, b);
    return !on || (a->scroll_x[k] == b->scroll_x[k] && a->row0[k] == b->row0[k] && a->scroll_x_sub[k] == b->scroll_x_sub[k] &&
                   a->scroll_y_sub[k] == b->scroll_y_sub[k] && a->planes[k] == b->planes[k] &&
                   a->pixel_width == b->pixel_width && a->pal == b->pal && a->grey == b->grey && same_span(a, b) &&
                   same_windows(a, b));
}

/* the layer's tiles over one rectangle of a strip, in the frame's units: a record of its group (layer_flush) */
static void layer_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg)
{
    int sl, sr, un = units_of(s), c0, c1, r0, r1, k = SET;
    double ox = (double)s->scroll_x[k] + (double)s->scroll_x_sub[k] / 256.0;
    double oy = (double)s->row0[k] + (double)s->scroll_y_sub[k] / 256.0;
    Group *g = &tgroup[s->planes[k] == NPCE_PLANES_ALL][reg & (GROUPS - 1)];
    uint32_t *w;
    span_of(s, &sl, &sr);
    /* the map's tiles over the rectangle: the layer's pixel at its corners, in its own pixels and rows */
    c0 = (int)floor((ox + (double)(x0 - sl) / un) / 8.0);
    c1 = (int)floor((ox + (double)(x1 - sl) / un) / 8.0);
    r0 = (int)floor((oy + (double)(y0 - P->top)) / 8.0);
    r1 = (int)floor((oy + (double)(y1 - P->top)) / 8.0);
    w = group_add(g, TREC);
    putf(&w[0], (float)x0);
    putf(&w[1], (float)y0);
    putf(&w[2], (float)x1);
    putf(&w[3], (float)y1);
    putf(&w[4], (float)ox);
    putf(&w[5], (float)oy);
    putf(&w[6], (float)sl);
    putf(&w[7], (float)un);
    w[8] = (uint32_t)c0;
    w[9] = (uint32_t)r0;
    w[10] = (uint32_t)(c1 - c0 + 1);
    w[11] = s->planes[k];
    w[12] = (uint32_t)s->pal;
    w[13] = s->grey;
    w[TREC_FIRST] = g->instances;
    w[15] = 0;
    g->instances += (uint32_t)((c1 - c0 + 1) * (r1 - r0 + 1));
}

/* the layer's tiles: each group's records in one draw a pass, the solid tiles then the mixed where all four planes are
   read (as a strip's own two draws were), else one of every tile */
static void tiles_flush(void)
{
    const npce_layer *l = &P->layer[SET];
    const eng_tiles *t = &eng_tiles_of[l->tiles.id];
    const eng_map *m = &eng_maps_of[l->map.id];
    int all, r, pass;
    for (all = 0; all < 2; all++)
        for (r = 0; r < GROUPS; r++) {
            Group *g = &tgroup[all][r];
            uint32_t at;
            if (!g->n)
                continue;
            at = group_words(g, TREC);
            for (pass = 0; pass < 2; pass++) {
                rr_uniform *u;
                rr_cmd *d;
                if (pass == 0 && !all)
                    continue;           /* two planes: no tile is solid for certain, all drawn by tiles */
                d = draw(pass == 0 ? P_TILES_SOLID : P_TILES, &u);
                u->f[3][0] = DEPTH_LAYER[GENERAL][SET];
                u->f[4][3] = (float)P->top;
                u->i[0][0] = (int32_t)at;
                u->i[0][1] = (int32_t)g->n;
                u->i[1][0] = (int32_t)m->w;
                u->i[1][1] = (int32_t)m->h;
                u->i[1][2] = l->outside != 0;
                u->i[2][0] = (int32_t)t->tpp;
                u->i[2][1] = (int32_t)t->cols;
                u->i[2][2] = (int32_t)t->count;
                u->i[2][3] = pass == 0 ? 1 << ENG_TILE_SOLID : all ? 1 << ENG_TILE_MIXED : 1 << ENG_TILE_SOLID | 1 << ENG_TILE_MIXED;
                d->tex[3] = (int32_t)t->tex;
                d->tex[4] = (int32_t)m->tex;
                d->tex[5] = (int32_t)t->cls_tex;
                d->instances = g->instances;
                draw_state(d, 1, (uint8_t)r);
            }
            g->n = 0;
            g->instances = 0;
        }
}

static void image_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg);
static void list_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg);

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
        switch (layer_valid[SET]) {
        case K_TILES: layer_rect(s, a[k], y0, b[k], y1, reg[k]); break;
        case K_IMAGE: image_rect(s, a[k], y0, b[k], y1, reg[k]); break;
        default: list_rect(s, a[k], y0, b[k], y1, reg[k]); break;
        }
}

/* ---- an image in a layer's place: a quad over a rectangle of a strip, its texels placed as a map's: a record of its
   group (image_flush), a quad each ---- */
static void image_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg)
{
    int sl, sr, k = SET;
    uint32_t *w = group_add(&igroup[reg & (GROUPS - 1)], IREC);
    span_of(s, &sl, &sr);
    putf(&w[0], (float)x0);
    putf(&w[1], (float)y0);
    putf(&w[2], (float)x1);
    putf(&w[3], (float)y1);
    putf(&w[4], (float)((double)s->scroll_x[k] + (double)s->scroll_x_sub[k] / 256.0));
    putf(&w[5], (float)((double)s->row0[k] + (double)s->scroll_y_sub[k] / 256.0));
    putf(&w[6], (float)sl);
    putf(&w[7], (float)units_of(s));
    w[8] = (uint32_t)s->pal;
    w[9] = s->grey;
    w[10] = w[11] = 0;
}

static void image_flush(void)
{
    const npce_layer *l = &P->layer[SET];
    const eng_image *im = &eng_images_of[l->image.id];
    int r, rgba = im->format == NPCE_IMAGE_RGBA;
    for (r = 0; r < GROUPS; r++) {
        Group *g = &igroup[r];
        rr_uniform *u;
        rr_cmd *d;
        if (!g->n)
            continue;
        d = draw(P_IMAGE, &u);
        u->f[3][0] = DEPTH_LAYER[GENERAL][SET];
        u->f[4][3] = (float)P->top;
        /* the image over the picture as the screen gives it: its texels a layer pixel */
        u->f[5][1] = (float)im->w / (float)P->w;
        u->f[5][2] = (float)im->h / (float)P->h;
        u->i[0][0] = (int32_t)im->w;
        u->i[0][1] = (int32_t)im->h;
        u->i[0][2] = rgba;
        u->i[0][3] = l->outside != 0;
        u->i[1][0] = (int32_t)group_words(g, IREC);
        d->tex[rgba ? 1 : 3] = (int32_t)im->tex;
        d->instances = (uint32_t)g->n;
        draw_state(d, 1, (uint8_t)r);
        g->n = 0;
    }
}

/* ---- draw lists (api.md 4) ---- */

/* the samples a list is drawn with: as many as asked that the device has, no more than the picture's */
static int list_samples(const eng_list *l)
{
    int n = rr_samples_at_most((int)l->samples);
    return n < rr_samples() ? n : rr_samples();
}

/* the list a layer shows, or 0 */
static uint32_t list_on(int k)
{
    return layer_valid[k] == K_LIST ? P->layer[k].draw_list.id : 0;
}

/* lists drawn into a side target first: by list, 1 + its side target, or 0 (drawn in the picture's pass) */
static uint8_t list_side[ENG_LISTS];
static uint8_t side_samples[RR_SIDES], side_own[RR_SIDES];     /* side_own: 0 none, 1 a depth of its own with NEAR_0, 2 with NEAR_1 */
static uint32_t side_list[RR_SIDES];
static int nsides;

/* whether any row shows layer k (its list): a list on a layer not shown is not drawn at all (api.md 4) */
static int layer_shown(int k)
{
    int r, was = SET, on = 0;
    SET = k;
    for (r = 0; r < P->sh && !on; r++) {
        uint32_t i;
        for (i = 0; i < P->rows[r].count && !on; i++)
            on = layer_on(&P->states[P->parts[P->rows[r].first + i].state]);
    }
    SET = was;
    return on;
}

/* each list this picture shows that is drawn into a side target: one with fewer samples than the picture's, one with a
   depth of its own, and, under an order other than the plain one, every list (its colour is then drawn with depth off,
   and the depth held by the other set's, so the list's own depths could not be kept in the picture's pass: drawn apart,
   it is to the picture what a layer's texels are). More than RR_SIDES: the rest said so, and drawn in the picture's
   pass, with its depth */
static void side_lists(void)
{
    static int said, said_depth;
    int k;
    memset(list_side, 0, sizeof list_side);
    nsides = 0;
    for (k = 0; k < 2; k++) {
        uint32_t id = list_on(k);
        int c, own;
        if (!id || list_side[id] || !layer_shown(k))
            continue;
        c = list_samples(&eng_lists_of[id]);
        own = eng_lists_of[id].own != 0;
        if (own && !rr_depth_own()) {
            if (!said_depth++)
                eng_report("nativepce", "no 32-bit float depth here: a list's own depth is not made, the picture's is used");
            own = 0;
        }
        if (c >= rr_samples() && !own && !GENERAL)
            continue;
        if (nsides == RR_SIDES) {
            if (!said++)
                eng_report("nativepce", "more than %d draw lists to draw apart in one picture: the rest are drawn in its pass", RR_SIDES);
            continue;
        }
        list_side[id] = (uint8_t)(1 + nsides);
        side_samples[nsides] = (uint8_t)c;
        side_own[nsides] = (uint8_t)(own ? 1 + (eng_lists_of[id].order == NPCE_DEPTH_NEAR_1) : 0);
        side_list[nsides++] = id;
    }
}

/* the palette version and grey (version | grey << 30) every unit of the rectangle shows, as its rows have it; -1 where
   more than one */
static int pal_over(float fx0, float fy0, float fx1, float fy1)
{
    int r, pal = -1, x0 = (int)floorf(fx0), x1 = (int)ceilf(fx1), y0 = (int)floorf(fy0), y1 = (int)ceilf(fy1);
    if (y0 < 0) y0 = 0;
    if (y1 > P->sh) y1 = P->sh;
    for (r = y0; r < y1; r++) {
        const eng_row *row = &P->rows[r];
        uint32_t i;
        for (i = 0; i < row->count; i++) {
            const eng_part *pt = &P->parts[row->first + i];
            int p;
            if ((i + 1 < row->count && P->parts[row->first + i + 1].x0 <= x0) || (i > 0 && pt->x0 >= x1))
                continue;
            p = P->states[pt->state].pal | P->states[pt->state].grey << 30;   /* common.glsl row_value */
            if (pal >= 0 && p != pal)
                return -1;
            pal = p;
        }
    }
    return pal;
}

/* each list's vertices in this frame's words, once: seven words a vertex */
static uint32_t list_at[ENG_LISTS], list_mw_at[ENG_LISTS];   /* and its meshes' view and instance words */
static uint8_t list_put[ENG_LISTS];

/* a list's commands kept to the box (the frame's units): for layer k in the picture's pass (its depth slice, kept to
   its group of strips by SB_GROUP), or, with `side`, into its side target (alpha 1, its depth of its own, or the slice
   at the far end of the target's) */
static void list_draws(uint32_t id, const float *box, int k, int side)
{
    const eng_list *l = &eng_lists_of[id];
    float z = side ? 1.0f : LIST_FAR[k];
    uint32_t c;
    int pal = pal_over(box[0], box[1], box[2], box[3]);     /* the box's one palette version, or -1: by row */
    if (!list_put[id]) {
        size_t i;
        list_at[id] = words(l->nv * 7);
        for (i = 0; i < l->nv; i++) {
            uint32_t at = list_at[id] + (uint32_t)i * 7;
            const npce_vertex *p = &l->v[i];
            wordf(at, p->x);
            wordf(at + 1, p->y);
            wordf(at + 2, p->z);
            wordf(at + 3, p->w);
            wordf(at + 4, p->u);
            wordf(at + 5, p->v);
            F->data[at + 6] = p->colour;
        }
        /* an image is at the list's nearest end of z in the order the list has now: 0 for NEAR_0, 1 for NEAR_1 */
        for (i = 0; i < l->nc; i++)
            if (l->cmd[i].front) {
                uint32_t j;
                for (j = 0; j < l->cmd[i].count; j++)
                    wordf(list_at[id] + (l->cmd[i].first + j) * 7 + 2, l->order == NPCE_DEPTH_NEAR_1 ? 1.0f : 0.0f);
            }
        if (l->nmw) {
            list_mw_at[id] = words(l->nmw);
            memcpy(&F->data[list_mw_at[id]], l->mw, l->nmw * sizeof *l->mw);
        }
        list_put[id] = 1;
    }
    for (c = 0; c < l->nc; c++) {
        const eng_list_cmd *cm = &l->cmd[c];
        rr_uniform *u;
        rr_cmd *d;
        if (cm->mesh && !eng_meshes_of[cm->mesh].count)
            continue;                   /* a mesh with no triangles written: nothing */
        d = draw(cm->mesh ? P_LIST_MESH : cm->lines ? P_LINES : P_LIST, &u);
        rect_of(u, box[0], box[1], box[2], box[3]);
        u->f[3][0] = 1.0f;
        memcpy(u->f[4], cm->inputs, 32);
        /* the list's width x height pixels over the picture as the screen gives it: its pixels of the screen's width
           from its left border, its lines from its top border */
        u->f[6][0] = (float)((double)P->w * ENG_UNITS(P->pixel_width) / (double)l->w);
        u->f[6][1] = (float)((double)P->h / (double)l->h);
        u->f[7][0] = (float)(P->left * ENG_UNITS(P->pixel_width));
        u->f[7][1] = (float)P->top;
        /* the list's depths within its slice: in front of what is behind its layer, behind what is in front */
        if (side && side_own[list_side[id] - 1]) {
            /* a depth of its own: the list's z as it is, over the whole range */
            u->f[6][2] = 0.0f;
            u->f[6][3] = 1.0f;
        } else if (l->order == NPCE_DEPTH_NEAR_1) {
            /* the picture's slice is nearer-is-less: the list's order reversed into it, z = 1 nearest at its near end */
            u->f[6][2] = z;
            u->f[6][3] = z - LIST_SLICE;
        } else {
            u->f[6][2] = z - LIST_SLICE;
            u->f[6][3] = z;
        }
        u->i[0][0] = (int32_t)(list_at[id] + cm->first * 7);
        if (cm->image) {
            const eng_image *im = &eng_images_of[cm->image];
            u->i[0][1] = (int32_t)im->w;
            u->i[0][2] = (int32_t)im->h;
            u->i[0][3] = 1;
            if (im->format == NPCE_IMAGE_RGBA) {
                d->tex[0] = (int32_t)im->tex;
            } else {
                u->i[1][0] = 1;
                d->tex[3] = (int32_t)im->tex;
            }
        }
        /* the palette (tc1, a game shader's npce_palette too), and its version: the box's own, else by row */
        d->tex[1] = (int32_t)P->palette_tex;
        u->i[7][2] = pal >= 0 ? pal + 1 : 0;
        d->shader = (uint16_t)cm->shader;
        if (cm->mesh) {
            /* one instanced draw: the mesh's vertices once for each instance, projected by list_mesh.vert from the view's
               and instances' words and the mesh's texture (ti1) */
            const eng_mesh *ms = &eng_meshes_of[cm->mesh];
            u->i[2][0] = (int32_t)(list_mw_at[id] + cm->moff);
            d->tex[4] = (int32_t)ms->tex;
            d->vertices = ms->count;
            d->instances = cm->ninst;
        } else {
            d->vertices = cm->lines ? cm->count / 2 * 6 : cm->count;
        }
        d->depth = cm->keep ? RR_DEPTH_KEEP : RR_DEPTH_LEQUAL;
        d->cull = cm->cull;
        d->front_ccw = cm->front_ccw;
        d->bias = cm->bias;
        d->slope = cm->slope;
        if (!side) {
            /* kept to its group's strips */
            d->stencil = RR_STENCIL_EQUAL;
            d->read_mask = SB_GROUP;
            d->ref = SB_GROUP;
        }
    }
}

/* ---- a list's strips: gathered, then drawn once ---- */
static float *gs;
static size_t ngs, cap_gs;

/* a rectangle of a strip where layer SET's list is shown: a placed quad when the list is drawn apart (as a layer's
   texels, in every mode), else gathered for one drawing of the list (list_group) */
static void list_rect(const eng_state *s, int x0, int y0, int x1, int y1, uint8_t reg)
{
    uint32_t id = P->layer[SET].draw_list.id;
    (void)s;
    if (list_side[id]) {
        rr_uniform *u;
        rr_cmd *d = draw(P_PLACED, &u);
        rect_of(u, (float)x0, (float)y0, (float)x1, (float)y1);
        u->f[3][0] = DEPTH_LAYER[GENERAL][SET];
        d->tex[0] = RR_TEX_SIDE0 - (list_side[id] - 1);
        draw_state(d, 1, reg);
        return;
    }
    gs = (float *)grow(gs, &cap_gs, (ngs + 1) * 4, sizeof *gs);
    gs[ngs * 4] = (float)x0;
    gs[ngs * 4 + 1] = (float)y0;
    gs[ngs * 4 + 2] = (float)x1;
    gs[ngs * 4 + 3] = (float)y1;
    ngs++;
}

/* the gathered rectangles of layer SET's list (plain order: drawn in the picture's pass), the list drawn once over them:
   SB_GROUP set over them, the list's draws kept to it, then cleared. A list's draws hang on no strip's values (its
   palette is read by row), so all its strips are one group */
static void list_group(void)
{
    float box[4];
    uint32_t at, id = P->layer[SET].draw_list.id;
    size_t k;
    rr_uniform *u;
    rr_cmd *d;
    int pass;
    if (!ngs)
        return;
    box[0] = box[2] = gs[0];
    box[1] = box[3] = gs[1];
    at = words(ngs * FILL_WORDS);
    for (k = 0; k < ngs; k++) {
        uint32_t *w = &F->data[at + k * FILL_WORDS];
        memcpy(w, &gs[k * 4], 16);
        w[4] = 0;
        w[5] = 0;
        if (gs[k * 4] < box[0]) box[0] = gs[k * 4];
        if (gs[k * 4 + 1] < box[1]) box[1] = gs[k * 4 + 1];
        if (gs[k * 4 + 2] > box[2]) box[2] = gs[k * 4 + 2];
        if (gs[k * 4 + 3] > box[3]) box[3] = gs[k * 4 + 3];
    }
    for (pass = 0; pass < 2; pass++) {
        d = draw(P_FILL, &u);
        u->i[0][0] = (int32_t)at;
        u->f[3][0] = DEPTH_BACK;
        d->instances = (uint32_t)ngs;
        d->blend = RR_BLEND_NOCOLOUR;
        d->depth = RR_DEPTH_OFF;
        d->stencil = RR_STENCIL_SET;
        d->write_mask = SB_GROUP;
        d->ref = pass == 0 ? SB_GROUP : 0;
        if (pass == 0)
            list_draws(id, box, SET, 0);
    }
    ngs = 0;
}

/* the side targets' passes: each list once, over the picture, at its own samples */
static void side_passes(void)
{
    int k;
    for (k = 0; k < nsides; k++) {
        float box[4];
        rr_pass *ps;
        box[0] = box[1] = 0.0f;
        box[2] = (float)P->uw;
        box[3] = (float)P->sh;
        pass_begin(RR_TARGET_SIDE);
        ps = &F->passes[F->npasses - 1];
        ps->layer = (uint32_t)k;
        ps->samples = side_samples[k];
        ps->depth_own = side_own[k] != 0;
        ps->depth_greater = side_own[k] == 2;
        ps->depth_clear = side_own[k] == 2 ? 0.0f : 1.0f;     /* the farthest */
        list_draws(side_list[k], box, 0, 1);
        pass_end();
    }
}

/* ---- the overlays: the game's images over the window, in its pixels (api.md 5) ---- */
static void overlay_draws(void)
{
    int k;
    for (k = 0; k < NPCE_OVERLAYS; k++) {
        const eng_overlay *o = &P->overlays[k];
        const eng_image *im;
        rr_uniform *u;
        rr_cmd *d;
        if (!o->image || o->alpha <= 0)
            continue;
        im = &eng_images_of[o->image];
        d = draw(P_OVERLAY, &u);
        u->f[3][0] = o->alpha;
        memcpy(u->f[4], o->corners, 16);
        u->f[5][0] = o->corners[4];
        u->f[5][1] = o->corners[5];
        u->i[0][0] = (int32_t)im->w;
        u->i[0][1] = (int32_t)im->h;
        d->tex[0] = (int32_t)im->tex;
        d->blend = RR_BLEND_OVER;
        d->depth = RR_DEPTH_OFF;
        d->space = RR_SPACE_TARGET;
    }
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
    if (a->pixel_width != b->pixel_width || a->border_left != b->border_left || a->pal != b->pal || a->grey != b->grey ||
        !same_windows(a, b))
        return 0;
    return !P->limits.sprites_clip || same_span(a, b);
}

static void emit_sprites(const eng_state *s, int x0, int y0, int x1, int y1)
{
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
    for (j = 0; j < n; j++) {
        uint32_t *w = group_add(&sgroup[reg[j] & (GROUPS - 1)], SREC);
        putf(&w[0], (float)a[j]);
        putf(&w[1], (float)y0);
        putf(&w[2], (float)b[j]);
        putf(&w[3], (float)y1);
        putf(&w[4], (float)(s->border_left * units_of(s)));
        putf(&w[5], (float)units_of(s));
        w[6] = (uint32_t)s->pal;
        w[7] = s->grey;
    }
}

/* the set's sprites: each group's records, a draw for each run of one tile set, an instance for each record and piece,
   a record's pieces after another's (as a strip's own draws were, a run after another) */
static void sprites_flush(void)
{
    int r;
    size_t k;
    for (r = 0; r < GROUPS; r++) {
        Group *g = &sgroup[r];
        uint32_t at;
        if (!g->n)
            continue;
        at = group_words(g, SREC);
        for (k = 0; k < nruns[SET]; k++) {
            const eng_tiles *t = &eng_tiles_of[runs[SET][k].tiles];
            rr_uniform *u;
            rr_cmd *d = draw(P_SPRITES, &u);
            u->f[3][0] = DEPTH_FRONT[GENERAL][SET];
            u->f[3][1] = DEPTH_BEHIND[GENERAL][SET];
            u->f[4][1] = (float)P->top;
            u->i[0][0] = (int32_t)(pieces_at + runs[SET][k].first * PIECE_WORDS);
            u->i[0][1] = (int32_t)t->cols;
            u->i[0][2] = (int32_t)t->tpp;
            u->i[0][3] = (int32_t)t->count;
            u->i[1][0] = (int32_t)at;
            u->i[1][1] = (int32_t)runs[SET][k].count;
            d->tex[3] = (int32_t)t->tex;
            d->instances = (uint32_t)(g->n * runs[SET][k].count);
            /* the first sprite of the set to show a pixel keeps it, in front of the layer or behind it */
            draw_state(d, 0, (uint8_t)r);
        }
        g->n = 0;
    }
}

static void sprite_strips(void)
{
    strips(eq_sprites, emit_sprites);
    sprites_flush();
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

/* each row's palette versions and grey, by the unit each starts at (common.glsl row_value): what a draw list reads its
   colours through, its draws not being kept to one strip's values */
static void rows_table(void)
{
    int r;
    uint32_t at = words((size_t)P->sh * 2);
    rows_at = at;
    for (r = 0; r < P->sh; r++) {
        const eng_row *row = &P->rows[r];
        uint32_t i, first = (uint32_t)F->data_words, n = 0;
        int last = -1;
        for (i = 0; i < row->count; i++) {
            const eng_part *pt = &P->parts[row->first + i];
            int pal = P->states[pt->state].pal | P->states[pt->state].grey << 30;   /* common.glsl row_value */
            uint32_t e;
            if (pal == last)
                continue;
            e = words(2);
            F->data[e] = (uint32_t)(n ? pt->x0 : 0);
            F->data[e + 1] = (uint32_t)pal;
            last = pal;
            n++;
        }
        F->data[at + (uint32_t)r * 2] = first;
        F->data[at + (uint32_t)r * 2 + 1] = n;
    }
}

/* a layer's strips, and its list's group */
static void layer_strips(void)
{
    if (!layer_valid[SET])
        return;
    strips(eq_layer, emit_layer);
    if (layer_valid[SET] == K_TILES)
        tiles_flush();
    else if (layer_valid[SET] == K_IMAGE)
        image_flush();
    list_group();
}

void eng_compose(rr_frame *f, const eng_picture *p)
{
    int k;
    F = f;
    P = p;
    f->data_words = f->nuniforms = f->npasses = f->ncmds = 0;
    rows_at = 0;
    for (k = 0; k < 2; k++) {
        const npce_layer *l = &p->layer[k];
        if (l->image.id && l->image.id < eng_nimages)
            layer_valid[k] = K_IMAGE;
        else if (l->draw_list.id && l->draw_list.id < eng_nlists)
            layer_valid[k] = eng_lists_of[l->draw_list.id].w ? K_LIST : K_NONE;
        else if (l->tiles.id && l->tiles.id < eng_ntiles && eng_tiles_of[l->tiles.id].size == 8 && l->map.id &&
                 l->map.id < eng_nmaps)
            layer_valid[k] = K_TILES;
        else
            layer_valid[k] = K_NONE;
    }
    nfills = 0;
    npieces = 0;
    ngs = 0;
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
    /* the draw lists: their palette by row, and those drawn apart first, each into a side target of its own */
    memset(list_put, 0, sizeof list_put);
    if (list_on(0) || list_on(1)) {
        rows_table();
        side_lists();
        side_passes();
    } else {
        nsides = 0;
        memset(list_side, 0, sizeof list_side);
    }
    pass_begin(RR_TARGET_WINDOW);
    if (!GENERAL) {
        /* front to back, so what is hidden is not shaded. Every draw has a depth of its own, set 1's all behind set
           0's, and each capability's strips are apart, so no result hangs on the order of the draws but the sprites'
           own within a set, which the stencil keeps: set 1's sprites take the bit afresh, once set 0's have been drawn */
        MODE = MODE_DEPTH;
        SET = 0;
        sprite_strips();
        layer_strips();
        if (pieces_set[1]) {
            if (pieces_set[0])
                stencil_rect(0, 0, SB_SPRITE);
            SET = 1;
            sprite_strips();
        }
        SET = 1;
        layer_strips();
    } else {
        /* what wins in each set, into depth and stencil: its sprites before its layer, so that the layer is drawn
           (and marks SB_LAYER) only where no sprite in front of it is */
        MODE = MODE_RESOLVE;
        for (k = 0; k < 2; k++) {
            SET = k;
            sprite_strips();
            layer_strips();
            if (pieces_set[k]) {
                stencil_rect(SB_SPRITE | SB_SPRITE_WON(k), SB_SPRITE | SB_LAYER(k), SB_SPRITE_WON(k));
                stencil_rect(0, 0, SB_SPRITE);
            }
        }
        /* then each set's colour where its winner shows under the region's order; the sprites keep the order of their
           list again by SB_SPRITE, taken afresh for each set */
        MODE = MODE_COLOUR;
        SET = 0;
        layer_strips();
        sprite_strips();
        if (pieces_set[0] && pieces_set[1])
            stencil_rect(0, 0, SB_SPRITE);
        SET = 1;
        sprite_strips();
        layer_strips();
    }
    strips(eq_edges, emit_edges);
    fills_draw();
    overlay_draws();
    pass_end();
}
