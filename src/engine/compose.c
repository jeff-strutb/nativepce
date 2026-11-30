/* compose.c: the picture (api.md 3.1 to 3.4) as native draws on the renderer
 * (rr.h), at the window's resolution. Each capability becomes geometry and
 * GPU state:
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
 *   the backdrop  a rectangle of entry 0 over the picture, farthest
 *   the border    rectangles of entry 256 in the margins around it; with
 *                 `blank`, over the whole screen and nothing else
 *
 * A picture is one pass into the window: a multisampled target with depth
 * and stencil at the window's size, resolved into its drawable. The frame's
 * units are the screen's pixels and lines (its border included), shown at the
 * screen's shape (picture.c eng_picture_aspect). Texels are drawn sharp
 * (common.glsl). Nothing is worked out per pixel here: the CPU gives each
 * draw its uniforms, the sprites' pieces and the rectangles.
 * The frame's helpers are adapted from nativeshvc's compose.c (same owner and
 * licence). */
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

static void wordf(uint32_t at, float v) { memcpy(&F->data[at], &v, 4); }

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
    (*u)->f[1][0] = (float)P->sw;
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

/* rectangles of one palette entry: one draw, or none where every rectangle is empty */
static void fill(uint32_t entry, const float (*r)[4], int n)
{
    rr_uniform *u;
    rr_cmd *d;
    uint32_t at;
    int k, m = 0;
    for (k = 0; k < n; k++)
        m += r[k][0] < r[k][2] && r[k][1] < r[k][3];
    if (!m)
        return;
    at = words((size_t)m * 4);
    m = 0;
    for (k = 0; k < n; k++)
        if (r[k][0] < r[k][2] && r[k][1] < r[k][3]) {
            wordf(at + (uint32_t)m * 4, r[k][0]);
            wordf(at + (uint32_t)m * 4 + 1, r[k][1]);
            wordf(at + (uint32_t)m * 4 + 2, r[k][2]);
            wordf(at + (uint32_t)m * 4 + 3, r[k][3]);
            m++;
        }
    d = draw(P_FILL, &u);
    u->i[0][0] = (int32_t)at;
    u->i[1][0] = (int32_t)entry;
    u->f[3][0] = DEPTH_BACK;
    d->instances = (uint32_t)m;
}

/* ---- the layer ---- */
static void layer_draws(void)
{
    const npce_layer *l = &P->layer;
    const eng_tiles *t = &eng_tiles_of[l->tiles.id];
    const eng_map *m = &eng_maps_of[l->map.id];
    float ox = (float)l->scroll_x + (float)l->scroll_x_sub / 256.0f, oy = (float)l->scroll_y + (float)l->scroll_y_sub / 256.0f;
    int c0 = (int)floorf(ox / 8.0f), r0 = (int)floorf(oy / 8.0f), cols = P->w / 8 + 2, rows = P->h / 8 + 2, pass;
    for (pass = 0; pass < 2; pass++) {
        rr_uniform *u;
        rr_cmd *d;
        int all = l->planes == NPCE_PLANES_ALL;
        if (pass == 0 && !all)
            continue;           /* two planes: no tile is solid for certain, all drawn by tiles */
        d = draw(pass == 0 ? P_TILES_SOLID : P_TILES, &u);
        rect_of(u, (float)P->left, (float)P->top, (float)(P->left + P->w), (float)(P->top + P->h));
        u->f[3][0] = DEPTH_LAYER;
        u->f[4][0] = ox;
        u->f[4][1] = oy;
        u->i[0][0] = c0;
        u->i[0][1] = r0;
        u->i[0][2] = cols;
        u->i[0][3] = rows;
        u->i[1][0] = (int32_t)m->w;
        u->i[1][1] = (int32_t)m->h;
        u->i[1][2] = l->outside != 0;
        u->i[1][3] = l->planes;
        u->i[2][0] = (int32_t)t->tpp;
        u->i[2][1] = (int32_t)t->cols;
        u->i[2][2] = (int32_t)t->count;
        u->i[2][3] = pass == 0 ? 1 << ENG_TILE_SOLID : all ? 1 << ENG_TILE_MIXED : 1 << ENG_TILE_SOLID | 1 << ENG_TILE_MIXED;
        d->tex[3] = (int32_t)t->tex;
        d->tex[4] = (int32_t)m->tex;
        d->tex[5] = (int32_t)t->cls_tex;
        d->instances = (uint32_t)(cols * rows);
    }
}

/* ---- sprites ---- */
static eng_cells cells;
static uint32_t *pieces;
static size_t npieces, cap_pieces;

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

static void piece_add(const npce_sprite *s, int k0, int k1, int cols)
{
    uint32_t *w, step, first = first_cell(s, &step);
    int x = P->left + s->x, y = P->top + s->y;
    if (cols <= 0 || k1 <= k0)
        return;
    pieces = (uint32_t *)grow(pieces, &cap_pieces, (npieces + 1) * PIECE_WORDS, 4);
    w = &pieces[npieces++ * PIECE_WORDS];
    w[0] = (uint32_t)x;
    w[1] = (uint32_t)(y + k0);
    w[2] = (uint32_t)(x + cols * 16);
    w[3] = (uint32_t)(y + k1);
    w[4] = (uint32_t)x;
    w[5] = (uint32_t)y;
    w[6] = (uint32_t)s->width | (uint32_t)s->height << 16;
    w[7] = first;
    w[8] = step | (uint32_t)s->palette << 16 | (uint32_t)(s->hflip != 0) << 20 | (uint32_t)(s->vflip != 0) << 21 |
           (uint32_t)(s->in_front != 0) << 22 | (uint32_t)s->planes << 24;
    w[9] = (uint32_t)(int32_t)s->x_sub;
    w[10] = (uint32_t)(int32_t)s->y_sub;
}

static void sprite_draws(void)
{
    uint32_t i, at, run_first = 0, run_tiles = 0;
    float clip[4];
    npieces = 0;
    eng_sprite_cells(&cells, P->sprites, P->nsprites, P->h, P->limits.sprite_cells_per_line);
    if (P->limits.sprites_clip) {
        clip[0] = (float)P->left;
        clip[1] = (float)P->top;
        clip[2] = (float)(P->left + P->w);
        clip[3] = (float)(P->top + P->h);
    } else {
        clip[0] = clip[1] = 0.0f;
        clip[2] = (float)P->sw;
        clip[3] = (float)P->sh;
    }
    /* pieces: each sprite's rows that run on keeping the same columns, in the list's order; a draw for each run of
       sprites from one tile set, in order, so the first to show a pixel keeps it */
    for (i = 0; i <= P->nsprites; i++) {
        size_t before = npieces;
        if (i < P->nsprites) {
            const npce_sprite *s = &P->sprites[i];
            const int32_t *kept = cells.kept + cells.start[i];
            int k, k0 = 0;
            for (k = 1; k <= (int)s->height; k++)
                if (k == (int)s->height || kept[k] != kept[k0]) {
                    piece_add(s, k0, k, kept[k0]);
                    k0 = k;
                }
        }
        if (i == P->nsprites || (npieces > before && run_tiles && P->sprites[i].tiles.id != run_tiles)) {
            size_t end = i == P->nsprites ? npieces : before;
            if (end > run_first) {
                const eng_tiles *t = &eng_tiles_of[run_tiles];
                rr_uniform *u;
                rr_cmd *d;
                at = words((end - run_first) * PIECE_WORDS);
                memcpy(&F->data[at], pieces + run_first * PIECE_WORDS, (end - run_first) * PIECE_WORDS * 4);
                d = draw(P_SPRITES, &u);
                rect_of(u, clip[0], clip[1], clip[2], clip[3]);
                u->f[3][0] = DEPTH_FRONT;
                u->f[3][1] = DEPTH_BEHIND;
                u->i[0][0] = (int32_t)at;
                u->i[0][1] = (int32_t)t->cols;
                u->i[0][2] = (int32_t)t->tpp;
                u->i[0][3] = (int32_t)t->count;
                d->tex[3] = (int32_t)t->tex;
                d->instances = (uint32_t)(end - run_first);
                /* the first sprite to show a pixel keeps it, in front of the layer or behind it */
                d->stencil = RR_STENCIL_EQUAL_INC;
                d->ref = 0;
                d->read_mask = SB_SPRITE;
                d->write_mask = SB_SPRITE;
            }
            run_first = (uint32_t)before;
        }
        if (i < P->nsprites && npieces > before)
            run_tiles = P->sprites[i].tiles.id;
    }
}

/* ---- the picture ---- */
void eng_compose(rr_frame *f, const eng_picture *p)
{
    rr_pass *ps;
    float x0 = (float)p->left, y0 = (float)p->top, x1 = (float)(p->left + p->w), y1 = (float)(p->top + p->h);
    float sw = (float)p->sw, sh = (float)p->sh;
    F = f;
    P = p;
    f->data_words = f->nuniforms = f->npasses = f->ncmds = 0;
    f->passes = (rr_pass *)grow(f->passes, &f->cap_passes, 1, sizeof *f->passes);
    ps = &f->passes[f->npasses++];
    memset(ps, 0, sizeof *ps);
    ps->target = RR_TARGET_WINDOW;
    ps->first = 0;
    if (p->blank) {
        /* the whole screen the border colour (V-16) */
        const float all[1][4] = { { 0.0f, 0.0f, sw, sh } };
        fill(256, all, 1);
    } else {
        /* front to back, so what is hidden is not shaded. No result hangs on the order but the sprites' own, which
           the stencil keeps: every draw has a depth of its own */
        const float back[1][4] = { { x0, y0, x1, y1 } };
        const float border[4][4] = { { 0.0f, 0.0f, sw, y0 }, { 0.0f, y1, sw, sh }, { 0.0f, y0, x0, y1 }, { x1, y0, sw, y1 } };
        if (p->sprites_on && p->nsprites)
            sprite_draws();
        if (p->layer.enabled)
            layer_draws();
        fill(0, back, 1);
        fill(256, border, 4);
    }
    f->passes[0].count = f->ncmds;
}
