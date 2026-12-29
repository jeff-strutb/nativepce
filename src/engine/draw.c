/* draw.c: the drawing pipeline's calls and their objects (api.md 4: images, draw lists, the depth state, game shaders,
 * instanced meshes) and the overlays (api.md 5). An image and a mesh are textures on the GPU, written as texels in the
 * frame being filled; a draw list is the game's vertices and commands, kept on this side until compose.c puts them in
 * the frame's words for its draws; a shader is the backend's compiled form, read from the game's package and handed to
 * the backend in the frame. Nothing here makes a pixel: compose.c turns all of it into the renderer's draws.
 * Adapted from nativeshvc's picture.c (same owner and licence). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "inspect.h"
#include "picture.h"
#include "rr.h"

#define MAX_SIDE 8192           /* an image's width or height */
#define MAX_SHADERS 256
#define LIST_ROLES (ENG_GAME | ENG_JOB)

eng_image eng_images_of[ENG_OBJECTS];
uint32_t eng_nimages = 1;       /* 0: none */
eng_list eng_lists_of[ENG_LISTS];
uint32_t eng_nlists = 1;
eng_mesh eng_meshes_of[ENG_OBJECTS];
uint32_t eng_nmeshes = 1;
eng_overlay eng_overlays[NPCE_OVERLAYS];
static eng_to_image *to_images;     /* this picture's lists drawn into images, in the order asked */
static size_t nto_images, cap_to_images;
static uint32_t plain_lists[NPCE_PICTURE_LISTS], nplain, plain_over;    /* npce_picture_lists' */
static int plain;
static uint32_t nshaders = 1;
static char *shader_ahead[MAX_SHADERS];      /* the name of one a step ahead loaded: the same one for the next that asks */
static char shader_names[MAX_SHADERS][16];   /* for an inspection: each shader's name, cut to 15 bytes */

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

/* ---- images ---- */
npce_image npce_image_create(uint32_t w, uint32_t h, npce_image_format f)
{
    static const char call[] = "npce_image_create";
    npce_image r = { 0 };
    eng_image *o;
    if (!eng_on(call, ENG_GAME))
        return r;
    if (!w || !h || w > MAX_SIDE || h > MAX_SIDE || eng_nimages == ENG_OBJECTS || (f != NPCE_IMAGE_INDEXED && f != NPCE_IMAGE_RGBA)) {
        eng_report(call, "%u x %u, format %d", w, h, (int)f);
        return r;
    }
    r.id = eng_art_id(ENG_ART_IMAGE);
    o = &eng_images_of[r.id];
    if (eng_art_left(ENG_ART_IMAGE, r.id) && o->w == w && o->h == h && o->format == (uint32_t)f)
        return r;
    o->tex = eng_texture_id();
    o->w = w;
    o->h = h;
    o->format = (uint32_t)f;
    free(o->texels);
    o->texels = NULL;
    if ((eng_inspecting() || eng_ahead_may()) && !(o->texels = (uint8_t *)calloc((size_t)w * h, f == NPCE_IMAGE_RGBA ? 4 : 1))) {
        eng_report(call, "no memory for a copy of a %u x %u image", w, h);
        exit(70);
    }
    /* a full-colour image can be drawn into (npce_draw_list_to_image), and is made so from the first */
    eng_texture_create(eng_frame_now(), o->tex, w, h, f == NPCE_IMAGE_RGBA ? RR_BGRA8 : RR_R8U, f == NPCE_IMAGE_RGBA ? RR_TEX_TARGET : 0);
    return r;
}

static size_t image_bytes(const eng_image *o) { return (size_t)o->w * o->h * (o->format == NPCE_IMAGE_RGBA ? 4 : 1); }

static void image_send(const eng_image *o, const void *texels)
{
    /* 0xAARRGGBB words are BGRA bytes */
    memcpy(eng_texture_write(eng_frame_now(), o->tex, 0, 0, o->w, o->h, o->format == NPCE_IMAGE_RGBA ? 4 : 1), texels, image_bytes(o));
}

void eng_image_back(uint32_t id, const uint8_t *texels)
{
    const eng_image *o = &eng_images_of[id];
    if (o->texels != texels)
        memcpy(o->texels, texels, image_bytes(o));
    image_send(o, texels);
}

void npce_image_write(npce_image i, const void *texels)
{
    static const char call[] = "npce_image_write";
    eng_image *o;
    if (!eng_on(call, ENG_GAME))
        return;
    if (!i.id || i.id >= eng_nimages || !texels) {
        eng_report(call, "image %u", i.id);
        return;
    }
    o = &eng_images_of[i.id];
    image_send(o, texels);
    if (!o->texels)
        return;
    if (eng_art_undone(ENG_ART_IMAGE, i.id))
        memcpy(eng_undo_note(ENG_ART_IMAGE, i.id, 0, 0, 0, 0, image_bytes(o)), o->texels, image_bytes(o));
    memcpy(o->texels, texels, image_bytes(o));
}

/* ---- overlays ---- */
void npce_overlay_set(uint32_t id, npce_image i, const float corners[6], float alpha)
{
    static const char call[] = "npce_overlay_set";
    if (!eng_on(call, ENG_GAME))
        return;
    if (id >= NPCE_OVERLAYS || (i.id && (i.id >= eng_nimages || eng_images_of[i.id].format != NPCE_IMAGE_RGBA)) || (i.id && !corners)) {
        eng_report(call, "overlay %u, image %u (an RGBA image, with its corners)", id, i.id);
        return;
    }
    if (eng_ahead)
        memcpy(eng_undo_note(ENG_ART_OVERLAY, id, 0, 0, 0, 0, sizeof eng_overlays[id]), &eng_overlays[id], sizeof eng_overlays[id]);
    eng_overlays[id].image = i.id;
    if (i.id)
        memcpy(eng_overlays[id].corners, corners, sizeof eng_overlays[id].corners);
    eng_overlays[id].alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
}

/* ---- draw lists ---- */
npce_draw_list npce_draw_list_create(void)
{
    static const char call[] = "npce_draw_list_create";
    npce_draw_list r = { 0 };
    if (!eng_on(call, ENG_GAME))
        return r;
    if (eng_nlists == ENG_LISTS) {
        eng_report(call, "more than %d lists", ENG_LISTS - 1);
        return r;
    }
    r.id = eng_art_id(ENG_ART_LIST);
    eng_lists_of[r.id].samples = ENG_LIST_SAMPLES;
    return r;
}

static eng_list *list_named(const char *call, npce_draw_list d)
{
    if (!eng_on(call, LIST_ROLES))
        return NULL;
    if (!d.id || d.id >= eng_nlists) {
        eng_report(call, "list %u", d.id);
        return NULL;
    }
    return &eng_lists_of[d.id];
}

/* a list about to be changed */
static eng_list *list_of(const char *call, npce_draw_list d)
{
    eng_list *l = list_named(call, d);
    if (l)
        eng_list_hold(d.id, 0);
    return l;
}

void npce_draw_list_clear(npce_draw_list d, uint32_t width, uint32_t height)
{
    eng_list *l = list_named("npce_draw_list_clear", d);
    if (!l)
        return;
    if (!width || !height || width > 16384 || height > 16384) {
        eng_report("npce_draw_list_clear", "%u x %u", width, height);
        return;
    }
    eng_list_hold(d.id, 1);
    l->w = width;
    l->h = height;
    l->nv = l->nc = l->nmw = 0;
    l->rule = NPCE_FILL_SMOOTH;
    memset(&l->state, 0, sizeof l->state);
}

void npce_draw_samples(npce_draw_list d, uint32_t samples)
{
    eng_list *l = list_of("npce_draw_samples", d);
    if (!l)
        return;
    if (samples != 1 && samples != 2 && samples != 4 && samples != 8 && samples != 16) {
        eng_report("npce_draw_samples", "%u samples", samples);
        return;
    }
    l->samples = samples;
}

void npce_draw_state_set(npce_draw_list d, const npce_draw_state *s)
{
    eng_list *l = list_of("npce_draw_state_set", d);
    if (!l)
        return;
    if (!s) {
        memset(&l->state, 0, sizeof l->state);
        return;
    }
    if (s->cull > NPCE_CULL_FRONT) {
        eng_report("npce_draw_state_set", "cull %u", s->cull);
        return;
    }
    l->state = *s;
}

void npce_draw_depth_own(npce_draw_list d, uint32_t on)
{
    eng_list *l = list_of("npce_draw_depth_own", d);
    if (l)
        l->own = on != 0;
}

void npce_draw_depth_order(npce_draw_list d, npce_depth_order order)
{
    eng_list *l = list_of("npce_draw_depth_order", d);
    if (!l)
        return;
    if (order != NPCE_DEPTH_NEAR_0 && order != NPCE_DEPTH_NEAR_1) {
        eng_report("npce_draw_depth_order", "order %d", (int)order);
        return;
    }
    l->order = (uint32_t)order;
}

void npce_draw_rule(npce_draw_list d, npce_fill_rule r)
{
    eng_list *l = list_of("npce_draw_rule", d);
    if (!l)
        return;
    if (r != NPCE_FILL_SMOOTH && r != NPCE_FILL_EXACT) {
        eng_report("npce_draw_rule", "rule %d", (int)r);
        return;
    }
    l->rule = (uint32_t)r;
}

/* ---- where lists go but a layer: an image, or a picture of them alone ---- */
void npce_draw_list_to_image(npce_draw_list d, npce_image target)
{
    static const char call[] = "npce_draw_list_to_image";
    if (!eng_on(call, ENG_GAME))
        return;
    if (!d.id || d.id >= eng_nlists || !target.id || target.id >= eng_nimages || eng_images_of[target.id].format != NPCE_IMAGE_RGBA) {
        eng_report(call, "list %u, image %u (an RGBA image)", d.id, target.id);
        return;
    }
    to_images = (eng_to_image *)grow(to_images, &cap_to_images, nto_images + 1, sizeof *to_images);
    to_images[nto_images].list = d.id;
    to_images[nto_images].image = target.id;
    nto_images++;
}

void npce_picture_lists(const npce_draw_list *lists, uint32_t count, uint32_t over)
{
    static const char call[] = "npce_picture_lists";
    uint32_t i;
    if (!eng_on(call, ENG_GAME))
        return;
    if ((count && !lists) || count > NPCE_PICTURE_LISTS) {
        eng_report(call, "%u lists", count);
        return;
    }
    plain = 1;
    plain_over = over;
    nplain = 0;
    for (i = 0; i < count; i++) {
        if (!lists[i].id || lists[i].id >= eng_nlists)
            eng_report(call, "list %u", lists[i].id);
        else
            plain_lists[nplain++] = lists[i].id;
    }
}

void eng_draw_begin(void)
{
    nto_images = 0;
    plain = 0;
    nplain = 0;
}

void eng_draw_settings(eng_picture *p)
{
    p->to_images = to_images;
    p->nto_images = (uint32_t)nto_images;
    p->plain = plain;
    p->lists = plain_lists;
    p->nlists = nplain;
    p->over = plain_over;
}

/* ---- game shaders ---- */
npce_shader npce_shader_load(const char *name)
{
    static const char call[] = "npce_shader_load";
    npce_shader r = { 0 };
    char path[256];
    npce_asset a;
    uint8_t *code = NULL;
    size_t size = 0, cap = 0;
    rr_frame *f = eng_frame_now();
    if (!eng_on(call, ENG_GAME))
        return r;
    if (!name || !*name || nshaders == MAX_SHADERS || strlen(name) > 200) {
        eng_report(call, "shader %s", name ? name : "(none)");
        return r;
    }
    for (r.id = 1; r.id < nshaders; r.id++)
        if (shader_ahead[r.id] && !strcmp(shader_ahead[r.id], name))
            return r;
    r.id = 0;
    snprintf(path, sizeof path, "shaders/%s.%s", name, rr_shader_ext());
    a = npce_asset_open(path);
    if (!a.id && rr_shader_ext_source()) {
        /* a package made without the shaders' compiler: the source, compiled as the game runs */
        static int said;
        char compiled[256];
        snprintf(compiled, sizeof compiled, "%s", path);
        snprintf(path, sizeof path, "shaders/%s.%s", name, rr_shader_ext_source());
        a = npce_asset_open(path);
        if (a.id && !said++)
            fprintf(stderr, "nativepce: %s: no %s in the game's package: its source is compiled as the game runs (tools/npce-shaders compiles "
                            "it as the game is built)\n", call, compiled);
    }
    if (!a.id) {
        eng_report(call, "no %s in the game's package", path);
        return r;
    }
    for (;;) {
        uint32_t n;
        if (size == cap) {
            uint8_t *g;
            cap = cap ? cap * 2 : 65536;
            if (!(g = (uint8_t *)realloc(code, cap))) {
                eng_report(call, "no memory for %s", path);
                exit(70);
            }
            code = g;
        }
        n = npce_asset_read(a, code + size, (uint32_t)(cap - size));
        if (!n)
            break;
        size += n;
    }
    npce_asset_close(a);
    r.id = nshaders++;
    snprintf(shader_names[r.id], sizeof shader_names[r.id], "%s", name);
    if (eng_ahead && (shader_ahead[r.id] = (char *)malloc(strlen(name) + 1)))
        strcpy(shader_ahead[r.id], name);
    f->shaders = (rr_shader_load *)grow(f->shaders, &f->cap_shaders, (size_t)f->nshaders + 1, sizeof *f->shaders);
    f->shaders[f->nshaders].id = r.id;
    f->shaders[f->nshaders].code = code;   /* kept: the backend owns it from here */
    f->shaders[f->nshaders].size = size;
    f->nshaders++;
    return r;
}

/* ---- the list's commands ---- */
static void cmd_state(eng_list_cmd *c, const npce_draw_state *st)
{
    if (!st)
        return;
    c->cull = st->cull <= NPCE_CULL_FRONT ? st->cull : 0;
    c->front_ccw = st->front_ccw != 0;
    c->keep = st->depth_keep != 0;
    c->bias = st->depth_bias == st->depth_bias ? roundf(st->depth_bias) : 0.0f;
    c->slope = st->depth_slope == st->depth_slope ? st->depth_slope : 0.0f;
}

static void material(const char *call, eng_list_cmd *c, const npce_material *m)
{
    if (!m)
        return;
    if (m->image.id && m->image.id < eng_nimages)
        c->image = m->image.id;
    else if (m->image.id)
        eng_report(call, "image %u", m->image.id);
    if (m->shader.id && m->shader.id < nshaders)
        c->shader = m->shader.id;
    else if (m->shader.id)
        eng_report(call, "shader %u", m->shader.id);
    memcpy(c->inputs, m->inputs, sizeof c->inputs);
}

static void list_add(const char *call, eng_list *l, const npce_vertex *v, uint32_t count, uint32_t lines,
                     const npce_material *m, const npce_draw_state *st)
{
    eng_list_cmd *c;
    size_t k;
    if (count > SIZE_MAX / 2 / sizeof *l->v - l->nv) {
        /* more than memory can index (a 32-bit size_t's): none wraps, none taken */
        eng_report("nativepce", "a draw list of %zu vertices, and %u more", l->nv, count);
        return;
    }
    l->v = (npce_vertex *)grow(l->v, &l->cap_v, l->nv + count, sizeof *l->v);
    l->cmd = (eng_list_cmd *)grow(l->cmd, &l->cap_c, l->nc + 1, sizeof *l->cmd);
    memcpy(l->v + l->nv, v, count * sizeof *v);
    if (l->rule == NPCE_FILL_EXACT)
        /* the exact rule: vertices on the list's whole pixels */
        for (k = 0; k < count; k++) {
            npce_vertex *o = &l->v[l->nv + k];
            o->x = floorf(o->x + 0.5f);
            o->y = floorf(o->y + 0.5f);
        }
    c = &l->cmd[l->nc++];
    memset(c, 0, sizeof *c);
    c->first = (uint32_t)l->nv;
    c->count = count;
    c->lines = lines;
    cmd_state(c, st);
    material(call, c, m);
    l->nv += count;
}

void npce_draw_tris(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m)
{
    eng_list *l = list_of("npce_draw_tris", d);
    if (!l || !count)
        return;
    if (!v || count % 3) {
        eng_report("npce_draw_tris", "%u vertices", count);
        return;
    }
    list_add("npce_draw_tris", l, v, count, 0, m, &l->state);
}

void npce_draw_lines(npce_draw_list d, const npce_vertex *v, uint32_t count, const npce_material *m)
{
    eng_list *l = list_of("npce_draw_lines", d);
    if (!l || !count)
        return;
    if (!v || count % 2) {
        eng_report("npce_draw_lines", "%u vertices", count);
        return;
    }
    list_add("npce_draw_lines", l, v, count, 1, m, NULL);
}

void npce_draw_image(npce_draw_list d, npce_image i, const npce_rect *to, const npce_material *m)
{
    eng_list *l = list_of("npce_draw_image", d);
    npce_material mm;
    npce_vertex q[6];
    float w, h;
    int k;
    if (!l)
        return;
    if (!i.id || i.id >= eng_nimages || !to) {
        eng_report("npce_draw_image", "image %u", i.id);
        return;
    }
    if (m)
        mm = *m;
    else
        memset(&mm, 0, sizeof mm);
    w = (float)eng_images_of[i.id].w;
    h = (float)eng_images_of[i.id].h;
    mm.image = i;
    memset(q, 0, sizeof q);
    q[0].x = to->x0; q[0].y = to->y0;
    q[1].x = to->x1; q[1].y = to->y0; q[1].u = w;
    q[2].x = to->x0; q[2].y = to->y1; q[2].v = h;
    q[3] = q[2];
    q[4] = q[1];
    q[5].x = to->x1; q[5].y = to->y1; q[5].u = w; q[5].v = h;
    for (k = 0; k < 6; k++) {
        q[k].w = 1.0f;
        q[k].colour = 0xFFFFFFFFu;
    }
    {
        size_t before = l->nc;
        list_add("npce_draw_image", l, q, 6, 0, &mm, NULL);
        if (l->nc > before)
            l->cmd[l->nc - 1].front = 1;      /* its z is the list's nearest end, set when the list is composed (compose.c) */
    }
}

/* ---- meshes ---- */
npce_mesh npce_mesh_create(uint32_t max_vertices)
{
    static const char call[] = "npce_mesh_create";
    npce_mesh r = { 0 };
    eng_mesh *o;
    uint32_t words, rows;
    if (!eng_on(call, ENG_GAME))
        return r;
    if (!max_vertices || max_vertices > 262144 || eng_nmeshes == ENG_OBJECTS) {
        eng_report(call, "%u vertices", max_vertices);
        return r;
    }
    r.id = eng_art_id(ENG_ART_MESH);
    o = &eng_meshes_of[r.id];
    if (eng_art_left(ENG_ART_MESH, r.id) && o->max == max_vertices)
        return r;
    o->tex = eng_texture_id();
    o->max = max_vertices;
    o->count = 0;
    free(o->v);
    o->v = NULL;
    if ((eng_inspecting() || eng_ahead_may()) && !(o->v = (npce_mesh_vertex *)calloc(max_vertices, sizeof *o->v))) {
        eng_report(call, "no memory for a copy of a mesh of %u vertices", max_vertices);
        exit(70);
    }
    words = max_vertices * 6;
    rows = (words + ENG_MESH_WIDTH - 1) / ENG_MESH_WIDTH;
    eng_texture_create(eng_frame_now(), o->tex, ENG_MESH_WIDTH, rows, RR_R32U, 0);
    return r;
}

static void mesh_send(eng_mesh *o, const void *v, uint32_t count)
{
    uint32_t words, whole, k;
    uint32_t *out;
    o->count = count;
    if (!count)
        return;
    /* the vertices' words, packed six each from the texture's first word: whole rows, then the part of the last */
    words = count * 6;
    whole = words / ENG_MESH_WIDTH;
    if (whole) {
        out = (uint32_t *)(void *)eng_texture_write(eng_frame_now(), o->tex, 0, 0, ENG_MESH_WIDTH, whole, 4);
        memcpy(out, v, (size_t)whole * ENG_MESH_WIDTH * 4);
    }
    k = words - whole * ENG_MESH_WIDTH;
    if (k) {
        out = (uint32_t *)(void *)eng_texture_write(eng_frame_now(), o->tex, 0, whole, k, 1, 4);
        memcpy(out, (const uint8_t *)v + (size_t)whole * ENG_MESH_WIDTH * 4, (size_t)k * 4);
    }
}

void eng_mesh_back(uint32_t id, uint32_t count, const uint8_t *vertices)
{
    eng_mesh *o = &eng_meshes_of[id];
    memcpy(o->v, vertices, (size_t)count * sizeof *o->v);
    mesh_send(o, vertices, count);
}

void npce_mesh_write(npce_mesh m, const npce_mesh_vertex *v, uint32_t count)
{
    static const char call[] = "npce_mesh_write";
    eng_mesh *o;
    if (!eng_on(call, ENG_GAME))
        return;
    if (!m.id || m.id >= eng_nmeshes || (count && !v) || count % 3 || count > eng_meshes_of[m.id].max) {
        eng_report(call, "mesh %u, %u vertices", m.id, count);
        return;
    }
    o = &eng_meshes_of[m.id];
    if (o->v) {
        /* what is replaced: all it held, as its count goes back too */
        if (eng_art_undone(ENG_ART_MESH, m.id))
            memcpy(eng_undo_note(ENG_ART_MESH, m.id, 0, 0, o->count, 0, (size_t)o->count * sizeof *v), o->v, (size_t)o->count * sizeof *v);
        if (count)
            memcpy(o->v, v, (size_t)count * sizeof *v);
    }
    mesh_send(o, v, count);
}

void npce_draw_mesh(npce_draw_list d, npce_mesh m, const npce_view *view, const npce_instance *inst, uint32_t count,
                    const npce_material *mat)
{
    eng_list *l = list_of("npce_draw_mesh", d);
    eng_list_cmd *c;
    float *w;
    uint32_t k;
    if (!l || !count)
        return;
    if (!m.id || m.id >= eng_nmeshes || !view || !inst || !(view->near > 0.0f) || count > 1u << 24) {
        eng_report("npce_draw_mesh", "mesh %u, %u instances", m.id, count);
        return;
    }
    l->mw = (float *)grow(l->mw, &l->cap_mw, l->nmw + ENG_VIEW_WORDS + (size_t)count * 4, sizeof *l->mw);
    l->cmd = (eng_list_cmd *)grow(l->cmd, &l->cap_c, l->nc + 1, sizeof *l->cmd);
    w = l->mw + l->nmw;
    memset(w, 0, ENG_VIEW_WORDS * sizeof *w);
    memcpy(w, view->eye, 3 * sizeof *w);
    memcpy(w + 3, view->rot, 9 * sizeof *w);
    w[12] = view->f; w[13] = view->cx; w[14] = view->cy; w[15] = view->near;
    w[16] = view->depth_a; w[17] = view->depth_b; w[18] = view->depth_max;
    for (k = 0; k < count; k++)
        memcpy(w + ENG_VIEW_WORDS + (size_t)k * 4, &inst[k], 4 * sizeof *w);
    c = &l->cmd[l->nc++];
    memset(c, 0, sizeof *c);
    cmd_state(c, &l->state);
    c->mesh = m.id;
    c->ninst = count;
    c->moff = (uint32_t)l->nmw;
    material("npce_draw_mesh", c, mat);
    l->nmw += ENG_VIEW_WORDS + (size_t)count * 4;
}

/* ---- an inspection (inspect.c): the overlays, and the lists, images and meshes a picture uses, as the game set them ---- */

static void image_put(FILE *f, uint32_t id)
{
    const eng_image *o = &eng_images_of[id];
    uint32_t y, b = o->format == NPCE_IMAGE_RGBA ? 4 : 1;
    char key[64];
    fprintf(f, "image.%u width %u height %u format %s\n", id, o->w, o->h, b == 4 ? "rgba" : "indexed");
    fprintf(f, "image.%u.columns a row a line: %s\n", id, b == 4 ? "0xAARRGGBB a texel, as written (bytes B G R A)"
                                                                 : "a byte a texel, palette entry n");
    if (!o->texels)
        return;
    for (y = 0; y < o->h; y++) {
        snprintf(key, sizeof key, "image.%u.%u", id, y);
        eng_inspect_hex(f, key, o->texels + (size_t)y * o->w * b, (size_t)o->w * b);
    }
}

static void material_put(const eng_list_cmd *c, FILE *f)
{
    uint32_t k;
    fprintf(f, " %u %s", c->image, c->shader ? shader_names[c->shader] : "-");
    for (k = 0; k < 8; k++)
        fprintf(f, " %.9g", (double)c->inputs[k]);
}

void eng_draw_inspect(FILE *f, const uint32_t *lists, uint32_t nl, const uint32_t *images, uint32_t ni)
{
    static uint32_t img[NPCE_OVERLAYS + 2 + 4096], meshes[4096];      /* the game thread's */
    uint32_t all[2 + NPCE_PICTURE_LISTS + 64];
    uint32_t k, i, nimg = 0, nm = 0, nall = 0;
    size_t c;
    for (k = 0; k < NPCE_OVERLAYS; k++)
        if (eng_overlays[k].image) {
            const eng_overlay *o = &eng_overlays[k];
            fprintf(f, "overlay.%u image %u corners %.9g %.9g %.9g %.9g %.9g %.9g alpha %.9g\n", k, o->image,
                    (double)o->corners[0], (double)o->corners[1], (double)o->corners[2], (double)o->corners[3],
                    (double)o->corners[4], (double)o->corners[5], (double)o->alpha);
        }
    for (k = 0; k < ni && nimg < sizeof img / sizeof *img; k++)
        img[nimg++] = images[k];
    if (plain) {
        fprintf(f, "picture_lists.over %08x\npicture_lists.count %u\npicture_lists.lists", plain_over, nplain);
        for (k = 0; k < nplain; k++)
            fprintf(f, " %u", plain_lists[k]);
        fputc('\n', f);
    }
    for (c = 0; c < nto_images; c++) {
        fprintf(f, "to_image.%zu draw_list %u image %u\n", c, to_images[c].list, to_images[c].image);
        if (nimg < sizeof img / sizeof *img)
            img[nimg++] = to_images[c].image;
    }
    /* the lists: the layers', those of a picture of them alone, those drawn into images */
    for (k = 0; k < nl; k++)
        all[nall++] = lists[k];
    for (k = 0; plain && k < nplain; k++)
        all[nall++] = plain_lists[k];
    for (c = 0; c < nto_images && nall < sizeof all / sizeof *all; c++)
        all[nall++] = to_images[c].list;
    lists = all;
    for (k = 0; k < nall; k++) {
        const eng_list *l;
        for (i = 0; i < k && all[i] != all[k]; i++)
            ;
        if (i < k)
            continue;
        l = &eng_lists_of[lists[k]];
        fprintf(f, "draw_list.%u width %u height %u rule %s samples %u depth_own %u depth_order %u\n", lists[k], l->w, l->h,
                l->rule == NPCE_FILL_EXACT ? "exact" : "smooth", l->samples, l->own, l->order);
        fprintf(f, "draw_list.%u.vertices.count %zu\n", lists[k], l->nv);
        fprintf(f, "draw_list.%u.vertices.columns x y z w u v colour\n", lists[k]);
        for (c = 0; c < l->nv; c++) {
            const npce_vertex *v = &l->v[c];
            fprintf(f, "draw_list.%u.vertices.%zu %.9g %.9g %.9g %.9g %.9g %.9g %08x\n", lists[k], c, (double)v->x,
                    (double)v->y, (double)v->z, (double)v->w, (double)v->u, (double)v->v, v->colour);
        }
        fprintf(f, "draw_list.%u.commands.count %zu\n", lists[k], l->nc);
        fprintf(f, "draw_list.%u.commands.columns what first count cull front_ccw depth_keep bias slope image shader "
                   "input0 ... input7 (a mesh: mesh instances, then its view and instances)\n", lists[k]);
        for (c = 0; c < l->nc; c++) {
            const eng_list_cmd *d = &l->cmd[c];
            const char *what = d->mesh ? "mesh" : d->front ? "image" : d->lines ? "lines" : "triangles";
            fprintf(f, "draw_list.%u.commands.%zu %s %u %u %u %u %u %.9g %.9g", lists[k], c, what, d->mesh ? d->mesh : d->first,
                    d->mesh ? d->ninst : d->count, d->cull, d->front_ccw, d->keep, (double)d->bias, (double)d->slope);
            material_put(d, f);
            fputc('\n', f);
            if (d->mesh) {
                const float *w = l->mw + d->moff;
                fprintf(f, "draw_list.%u.commands.%zu.view", lists[k], c);
                for (i = 0; i < 19; i++)
                    fprintf(f, " %.9g", (double)w[i]);
                fputc('\n', f);
                for (i = 0; i < d->ninst; i++)
                    fprintf(f, "draw_list.%u.commands.%zu.instance.%u %.9g %.9g %.9g %.9g\n", lists[k], c, i,
                            (double)w[ENG_VIEW_WORDS + 4 * i], (double)w[ENG_VIEW_WORDS + 4 * i + 1],
                            (double)w[ENG_VIEW_WORDS + 4 * i + 2], (double)w[ENG_VIEW_WORDS + 4 * i + 3]);
                for (i = 0; i < nm && meshes[i] != d->mesh; i++)
                    ;
                if (i == nm && nm < sizeof meshes / sizeof *meshes)
                    meshes[nm++] = d->mesh;
            }
            if (d->image && nimg < sizeof img / sizeof *img)
                img[nimg++] = d->image;
        }
    }
    for (k = 0; k < nm; k++) {
        const eng_mesh *o = &eng_meshes_of[meshes[k]];
        fprintf(f, "mesh.%u max %u count %u\nmesh.%u.columns x y z u v colour\n", meshes[k], o->max, o->count, meshes[k]);
        for (i = 0; o->v && i < o->count; i++)
            fprintf(f, "mesh.%u.%u %.9g %.9g %.9g %.9g %.9g %08x\n", meshes[k], i, (double)o->v[i].x, (double)o->v[i].y,
                    (double)o->v[i].z, (double)o->v[i].u, (double)o->v[i].v, o->v[i].colour);
    }
    for (k = 0; k < nimg; k++) {
        for (i = 0; i < k && img[i] != img[k]; i++)
            ;
        if (i == k && img[k] && img[k] < eng_nimages)
            image_put(f, img[k]);
    }
}
