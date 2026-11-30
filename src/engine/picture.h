/* picture.h: what picture.c (the game's picture calls and their objects) and
 * compose.c (the picture as the renderer's draws) share. */
#ifndef ENGINE_PICTURE_H
#define ENGINE_PICTURE_H

#include <stdint.h>
#include "npce/npce.h"
#include "rr.h"

#define ENG_OBJECTS 4096
#define ENG_RGB 0x80000000u     /* a palette entry past 9 bits: ENG_RGB | 0xRRGGBB */

/* a tile set. Its texels are an R8U atlas, `cols` tiles a row, size * tpp
   texels a side; its classes an R8U texture a texel a tile at the tile's
   place in the atlas's grid (ENG_TILE_*), kept when a tile is written, never
   per picture. `texels` is the same atlas's texels kept on the game thread,
   a tile after another, for npce_sprites_events alone (api.md 3.4): no
   picture is made from it. */
enum { ENG_TILE_BLANK, ENG_TILE_SOLID, ENG_TILE_MIXED };
typedef struct {
    uint32_t tex, cls_tex, count, size, tpp, cols, rows;
    uint8_t *cls;
    uint8_t *texels;
} eng_tiles;
/* a map: an R32U texture, tile | palette << 16 */
typedef struct { uint32_t tex, w, h; } eng_map;
extern eng_tiles eng_tiles_of[ENG_OBJECTS];
extern eng_map eng_maps_of[ENG_OBJECTS];
extern uint32_t eng_ntiles, eng_nmaps;

/* the picture as draw left it, for compose.c */
typedef struct {
    int w, h;                   /* the picture, in its pixels and lines */
    int left, top;              /* where it starts in the screen (its border margins), in the same units */
    int sw, sh;                 /* the screen: the picture and its border */
    int blank;
    npce_limits limits;
    npce_layer layer;
    const npce_sprite *sprites;
    uint32_t nsprites;
    int sprites_on;
    uint32_t palette_tex;
} eng_picture;

/* a texture's id, never used before */
uint32_t eng_texture_id(void);
/* a texture's creation, or a write of its texels (returned: w * h * bytes a
   texel to fill), in the frame being filled */
void eng_texture_create(rr_frame *f, uint32_t id, uint32_t w, uint32_t h, int format, int flags);
uint8_t *eng_texture_write(rr_frame *f, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, int bytes);

/* the cells a sprite shows on each of its rows under a limit of `cells`
   cells a picture line (0 none): kept[start[i] + r] for row r of sprite i,
   its own rows. Kept are the sprites first in the list; one with fewer places
   left than it has cells shows that many of its columns, from its left on the
   screen (V-18). A row outside the picture's lines keeps all its cells. */
typedef struct { int32_t *kept; size_t *start, cap_kept, cap_start; int32_t *row_n, *row_at, *entries; size_t cap_rn, cap_ra, cap_e; } eng_cells;
void eng_sprite_cells(eng_cells *c, const npce_sprite *list, uint32_t n, int lines, uint32_t cells);

/* the picture's draws, into f (compose.c) */
void eng_compose(rr_frame *f, const eng_picture *p);

#endif
