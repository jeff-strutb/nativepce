/* undo.c: what a step ahead (ahead.c, docs/api.md section 1.1) does to the picture's objects, put back before the next real
 * update. A GPU's object has no read back, so for a game that may run ahead each object's contents are kept on the game
 * thread as written (its texels, entries or vertices: picture.c, draw.c); what a step ahead replaces is noted here, and
 * written again when the real world is put back. The objects steps ahead make are the last of their kind: their ids go back
 * too, and the next made there, the real update's, is the one left if it is made the same.
 * Adapted from nativeshvc's picture.c (same owner and licence). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "picture.h"

static uint32_t ahead_from[ENG_ART_KINDS];      /* the first of a kind the steps ahead made, or 0 */
static uint32_t left_to[ENG_ART_KINDS];         /* one past the last id left empty by them */
static uint32_t *const next_of[ENG_ART_KINDS] = { &eng_ntiles, &eng_nmaps, &eng_nimages, &eng_nmeshes, &eng_nlists };

typedef struct { int kind; uint32_t id, x, y, w, h; size_t at; } Undo;
static Undo *undos;
static size_t nundos, cap_undos;
static uint8_t *undo_data;
static size_t undo_used, cap_undo_data;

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

/* One that draw makes past those of the steps ahead is the game's to keep: none of that kind go back */
uint32_t eng_art_id(int kind)
{
    if (eng_ahead && !ahead_from[kind])
        ahead_from[kind] = *next_of[kind];
    else if (!eng_ahead)
        ahead_from[kind] = 0;
    return (*next_of[kind])++;
}

int eng_art_left(int kind, uint32_t id) { return id < left_to[kind]; }

int eng_art_undone(int kind, uint32_t id) { return eng_ahead || (ahead_from[kind] && id >= ahead_from[kind]); }

uint8_t *eng_undo_note(int kind, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, size_t bytes)
{
    Undo *u;
    undo_used = (undo_used + 7) & ~(size_t)7;
    undos = (Undo *)grow(undos, &cap_undos, nundos + 1, sizeof *undos);
    undo_data = (uint8_t *)grow(undo_data, &cap_undo_data, undo_used + bytes + 1, 1);
    u = &undos[nundos++];
    u->kind = kind;
    u->id = id;
    u->x = x;
    u->y = y;
    u->w = w;
    u->h = h;
    u->at = undo_used;
    undo_used += bytes;
    return undo_data + u->at;
}

/* ---- the draw lists: as each was before a step ahead first changed it; its buffers go round between the two ---- */
static struct { int held; eng_list was; } list_was[ENG_LISTS];

void eng_list_hold(uint32_t id, int whole)
{
    eng_list *l = &eng_lists_of[id], t;
    if (!eng_ahead || list_was[id].held || (ahead_from[ENG_ART_LIST] && id >= ahead_from[ENG_ART_LIST]))
        return;
    t = list_was[id].was;
    list_was[id].was = *l;
    list_was[id].held = 1;
    l->v = t.v;
    l->cap_v = t.cap_v;
    l->cmd = t.cmd;
    l->cap_c = t.cap_c;
    l->mw = t.mw;
    l->cap_mw = t.cap_mw;
    if (whole)
        return;
    t = list_was[id].was;
    l->v = (npce_vertex *)grow(l->v, &l->cap_v, t.nv, sizeof *l->v);
    l->cmd = (eng_list_cmd *)grow(l->cmd, &l->cap_c, t.nc, sizeof *l->cmd);
    l->mw = (float *)grow(l->mw, &l->cap_mw, t.nmw, sizeof *l->mw);
    if (t.nv)
        memcpy(l->v, t.v, t.nv * sizeof *l->v);
    if (t.nc)
        memcpy(l->cmd, t.cmd, t.nc * sizeof *l->cmd);
    if (t.nmw)
        memcpy(l->mw, t.mw, t.nmw * sizeof *l->mw);
}

/* a list as one just made, its buffers kept */
static void list_empty(eng_list *l)
{
    eng_list e;
    memset(&e, 0, sizeof e);
    e.v = l->v;
    e.cap_v = l->cap_v;
    e.cmd = l->cmd;
    e.cap_c = l->cap_c;
    e.mw = l->mw;
    e.cap_mw = l->cap_mw;
    e.samples = ENG_LIST_SAMPLES;
    *l = e;
}

/* ---- the objects as the real update left them ---- */
void eng_picture_undo(void)
{
    uint32_t i, k;
    size_t n;
    for (n = nundos; n-- > 0;) {
        const Undo *u = &undos[n];
        const uint8_t *old = undo_data + u->at;
        switch (u->kind) {
        case ENG_ART_TILES: eng_tiles_back(u->id, u->x, u->w, old); break;
        case ENG_ART_MAP: eng_map_back(u->id, u->x, u->y, u->w, u->h, old); break;
        case ENG_ART_IMAGE: eng_image_back(u->id, old); break;
        case ENG_ART_MESH: eng_mesh_back(u->id, u->w, old); break;
        case ENG_ART_PALETTE: eng_palette_back(u->x, u->w, old); break;
        default: memcpy(&eng_overlays[u->id], old, sizeof eng_overlays[0]); break;
        }
    }
    nundos = undo_used = 0;
    for (i = 1; i < eng_nlists; i++)
        if (list_was[i].held) {
            eng_list t = eng_lists_of[i];
            eng_lists_of[i] = list_was[i].was;
            list_was[i].was = t;
            list_was[i].held = 0;
        }
    if (ahead_from[ENG_ART_IMAGE])
        for (i = ahead_from[ENG_ART_IMAGE]; i < eng_nimages; i++)
            eng_image_back(i, eng_images_of[i].texels);     /* empty again if a list was drawn into it */
    if (ahead_from[ENG_ART_LIST])
        for (i = ahead_from[ENG_ART_LIST]; i < eng_nlists; i++)
            list_empty(&eng_lists_of[i]);
    for (k = 0; k < ENG_ART_KINDS; k++)
        if (ahead_from[k]) {
            if (left_to[k] < *next_of[k])
                left_to[k] = *next_of[k];
            *next_of[k] = ahead_from[k];
            ahead_from[k] = 0;
        }
}
