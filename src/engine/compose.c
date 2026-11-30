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

#define DEPTH_FRONT 0.25f       /* a sprite in front of the layer */
#define DEPTH_LAYER 0.5f
#define DEPTH_BEHIND 0.75f      /* a sprite behind it */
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

/* ---- the layer ---- */
static int layer_valid;

static int layer_on(const eng_state *s)
{
    int l, r;
    span_of(s, &l, &r);
    return layer_valid && s->layer_on && !s->blank && l < r;
}

static int eq_layer(const eng_state *a, const eng_state *b)
{
    int on = layer_on(a);
    if (on != layer_on(b))
        return 0;
    return !on || (a->scroll_x == b->scroll_x && a->row0 == b->row0 && a->scroll_x_sub == b->scroll_x_sub &&
                   a->scroll_y_sub == b->scroll_y_sub && a->planes == b->planes && a->pixel_width == b->pixel_width &&
                   a->pal == b->pal && same_span(a, b));
}

static void emit_layer(const eng_state *s, int x0, int y0, int x1, int y1)
{
    const npce_layer *l = &P->layer;
    const eng_tiles *t = &eng_tiles_of[l->tiles.id];
    const eng_map *m = &eng_maps_of[l->map.id];
    int sl, sr, un = units_of(s), c0, c1, r0, r1, pass;
    double ox = (double)s->scroll_x + (double)s->scroll_x_sub / 256.0, oy = (double)s->row0 + (double)s->scroll_y_sub / 256.0;
    if (!layer_on(s))
        return;
    span_of(s, &sl, &sr);
    if (x0 < sl)
        x0 = sl;
    if (x1 > sr)
        x1 = sr;
    if (x1 <= x0)
        return;
    /* the map's tiles over the strip: the layer's pixel at the strip's corners, in its own pixels and rows */
    c0 = (int)floor((ox + (double)(x0 - sl) / un) / 8.0);
    c1 = (int)floor((ox + (double)(x1 - sl) / un) / 8.0);
    r0 = (int)floor((oy + (double)(y0 - P->top)) / 8.0);
    r1 = (int)floor((oy + (double)(y1 - P->top)) / 8.0);
    for (pass = 0; pass < 2; pass++) {
        rr_uniform *u;
        rr_cmd *d;
        int all = s->planes == NPCE_PLANES_ALL;
        if (pass == 0 && !all)
            continue;           /* two planes: no tile is solid for certain, all drawn by tiles */
        d = draw(pass == 0 ? P_TILES_SOLID : P_TILES, &u);
        rect_of(u, (float)x0, (float)y0, (float)x1, (float)y1);
        u->f[3][0] = DEPTH_LAYER;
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
        u->i[1][3] = s->planes;
        u->i[2][0] = (int32_t)t->tpp;
        u->i[2][1] = (int32_t)t->cols;
        u->i[2][2] = (int32_t)t->count;
        u->i[2][3] = pass == 0 ? 1 << ENG_TILE_SOLID : all ? 1 << ENG_TILE_MIXED : 1 << ENG_TILE_SOLID | 1 << ENG_TILE_MIXED;
        u->i[7][0] = s->pal;
        d->tex[3] = (int32_t)t->tex;
        d->tex[4] = (int32_t)m->tex;
        d->tex[5] = (int32_t)t->cls_tex;
        d->instances = (uint32_t)((c1 - c0 + 1) * (r1 - r0 + 1));
    }
}

/* ---- sprites ---- */
static eng_cells cells;
static uint32_t *pieces;
static size_t npieces, cap_pieces;
typedef struct { size_t first, count; uint32_t tiles; } Run;
static Run *runs;
static size_t nruns, cap_runs;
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

/* the pieces, once a picture: each sprite's rows that run on keeping the same columns, in the list's order, in runs
   of sprites from one tile set, so that drawn run after run the first to show a pixel keeps it */
static void sprite_pieces(void)
{
    uint32_t i;
    npieces = nruns = 0;
    eng_sprite_cells(&cells, P->sprites, P->nsprites, P->h, P->limits.sprite_cells_per_line);
    for (i = 0; i < P->nsprites; i++) {
        const npce_sprite *s = &P->sprites[i];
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
        if (!nruns || runs[nruns - 1].tiles != s->tiles.id) {
            runs = (Run *)grow(runs, &cap_runs, nruns + 1, sizeof *runs);
            runs[nruns].first = before;
            runs[nruns].count = 0;
            runs[nruns].tiles = s->tiles.id;
            nruns++;
        }
        runs[nruns - 1].count += npieces - before;
    }
    if (npieces) {
        pieces_at = words(npieces * PIECE_WORDS);
        memcpy(&F->data[pieces_at], pieces, npieces * PIECE_WORDS * 4);
    }
}

static int sprites_on(const eng_state *s)
{
    int l, r;
    span_of(s, &l, &r);
    return npieces && s->sprites_on && !s->blank && !P->blank && (!P->limits.sprites_clip || l < r);
}

static int eq_sprites(const eng_state *a, const eng_state *b)
{
    int on = sprites_on(a);
    if (on != sprites_on(b))
        return 0;
    if (!on)
        return 1;
    if (a->pixel_width != b->pixel_width || a->border_left != b->border_left || a->pal != b->pal)
        return 0;
    return !P->limits.sprites_clip || same_span(a, b);
}

static void emit_sprites(const eng_state *s, int x0, int y0, int x1, int y1)
{
    size_t k;
    int sl, sr;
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
    for (k = 0; k < nruns; k++) {
        const eng_tiles *t = &eng_tiles_of[runs[k].tiles];
        rr_uniform *u;
        rr_cmd *d = draw(P_SPRITES, &u);
        rect_of(u, (float)x0, (float)y0, (float)x1, (float)y1);
        u->f[3][0] = DEPTH_FRONT;
        u->f[3][1] = DEPTH_BEHIND;
        u->f[4][0] = (float)(s->border_left * units_of(s));
        u->f[4][1] = (float)P->top;
        u->f[4][2] = (float)units_of(s);
        u->i[0][0] = (int32_t)(pieces_at + runs[k].first * PIECE_WORDS);
        u->i[0][1] = (int32_t)t->cols;
        u->i[0][2] = (int32_t)t->tpp;
        u->i[0][3] = (int32_t)t->count;
        u->i[7][0] = s->pal;
        d->tex[3] = (int32_t)t->tex;
        d->instances = (uint32_t)runs[k].count;
        /* the first sprite to show a pixel keeps it, in front of the layer or behind it */
        d->stencil = RR_STENCIL_EQUAL_INC;
        d->ref = 0;
        d->read_mask = SB_SPRITE;
        d->write_mask = SB_SPRITE;
    }
}

/* ---- the picture ---- */
void eng_compose(rr_frame *f, const eng_picture *p)
{
    rr_pass *ps;
    const npce_layer *l = &p->layer;
    F = f;
    P = p;
    f->data_words = f->nuniforms = f->npasses = f->ncmds = 0;
    f->passes = (rr_pass *)grow(f->passes, &f->cap_passes, 1, sizeof *f->passes);
    ps = &f->passes[f->npasses++];
    memset(ps, 0, sizeof *ps);
    ps->target = RR_TARGET_WINDOW;
    ps->first = 0;
    layer_valid = l->tiles.id && l->tiles.id < eng_ntiles && eng_tiles_of[l->tiles.id].size == 8 && l->map.id &&
                  l->map.id < eng_nmaps;
    nfills = 0;
    /* front to back, so what is hidden is not shaded. No result hangs on the order but the sprites' own, which the
       stencil keeps: every draw has a depth of its own, and each capability's strips are apart */
    if (!p->blank && p->nsprites)
        sprite_pieces();
    else
        npieces = nruns = 0;
    strips(eq_sprites, emit_sprites);
    strips(eq_layer, emit_layer);
    strips(eq_edges, emit_edges);
    fills_draw();
    f->passes[0].count = f->ncmds;
}
