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
   a tile after another, for npce_sprites_events (api.md 3.4) and for what a
   step ahead replaces (undo.c): no picture is made from it. */
enum { ENG_TILE_BLANK, ENG_TILE_SOLID, ENG_TILE_MIXED };
typedef struct {
    uint32_t tex, cls_tex, count, size, tpp, cols, rows;
    uint8_t *cls;
    uint8_t *texels;
} eng_tiles;
/* a map: an R32U texture, tile | palette << 16; `entries` the same words kept on the game thread only while the run
   inspects (inspect.c), for its inspection, or may run ahead (undo.c): no picture is made from it */
typedef struct { uint32_t tex, w, h; uint32_t *entries; } eng_map;
extern eng_tiles eng_tiles_of[ENG_OBJECTS];
extern eng_map eng_maps_of[ENG_OBJECTS];
extern uint32_t eng_ntiles, eng_nmaps;

/* an image (api.md 4): BGRA8 (full colour, 0xAARRGGBB words), or R8U indexed (a byte a texel, palette entry n);
   `texels` what the game wrote, kept on the game thread as a map's entries are. A full-colour one can be drawn into by a
   draw list on the GPU (npce_draw_list_to_image), which `texels` does not have */
typedef struct { uint32_t tex, w, h, format; uint8_t *texels; } eng_image;
extern eng_image eng_images_of[ENG_OBJECTS];
extern uint32_t eng_nimages;

/* a draw list (api.md 4): filled by the game or by a job given it. Adapted from nativeshvc's (same owner and licence) */
typedef struct {
    uint32_t first, count, lines;
    uint32_t mesh, ninst, moff; /* an instanced mesh (npce_draw_mesh): its id, its instances, and where its view's words
                                   (ENG_VIEW_WORDS) and then its instances' (4 each) start in the list's mesh words; the
                                   mesh's vertices are the mesh's, `count` is its count when drawn */
    uint8_t cull, front_ccw, keep;   /* the list's draw state when this was drawn (triangles and meshes) */
    uint8_t front;              /* an image (npce_draw_image): at the list's nearest depth, whichever end that is when it is composed */
    float bias, slope;
    uint32_t image;             /* full colour or indexed (through the row's palette), or 0 */
    uint32_t shader;
    float inputs[8];
} eng_list_cmd;
typedef struct {
    uint32_t w, h, rule, samples;     /* samples: asked for, 1, 2, 4, 8 (ENG_LIST_SAMPLES, the default) or 16 */
    npce_vertex *v;
    size_t nv, cap_v;
    eng_list_cmd *cmd;
    size_t nc, cap_c;
    float *mw;                  /* the mesh commands' view and instance words, as floats */
    size_t nmw, cap_mw;
    npce_draw_state state;      /* what triangles and meshes drawn now take; zero after a clear */
    uint32_t own;               /* a depth of its own */
    uint32_t order;             /* npce_depth_order */
} eng_list;
#define ENG_LIST_SAMPLES 8
#define ENG_VIEW_WORDS 20
/* a mesh: its vertices, six words each (x, y, z, u, v, colour), in an R32U texture 1024 words wide, kept between pictures */
typedef struct { uint32_t tex, max, count; npce_mesh_vertex *v; } eng_mesh;   /* v: kept as a map's entries are */
#define ENG_MESH_WIDTH 1024
extern eng_mesh eng_meshes_of[ENG_OBJECTS];
extern uint32_t eng_nmeshes;
#define ENG_LISTS 256
extern eng_list eng_lists_of[ENG_LISTS];
extern uint32_t eng_nlists;

/* an overlay (api.md 5): kept until set again */
typedef struct { uint32_t image; float corners[6]; float alpha; } eng_overlay;
/* a draw list drawn into an image this picture (npce_draw_list_to_image) */
typedef struct { uint32_t list, image; } eng_to_image;

/* The frame's units (api.md 3.1, 3.6). Down, a line. Across, a quarter of a
   pixel of NPCE_PIXEL_256: a pixel of _256 is 4 units, of _341 3, of _512 2,
   so a line of each width (341 of _341 as wide as 256 of _256) lies in one
   frame with its edges on whole units. A shape, not a clock: nothing counts
   them. */
#define ENG_UNITS(pixel_width) (4 - (int)(pixel_width))

/* the values a line can change (api.md 3.6), as they stand on a part of a
   row. `row0` is the layer's row at picture line 0 by the count the line is
   in: line y shows the layer's row row0 + y (V-5: a change of the vertical
   scroll at line n to v makes it v + 1 - n). `width` 0 is a row of the
   border's alone (above and below the picture) */
typedef struct {
    int32_t scroll_x[2], row0[2];               /* each by layer: 0, and the SuperGrafx's second */
    int16_t scroll_x_sub[2], scroll_y_sub[2];
    uint8_t layer_on[2], planes[2], sprites_on[2];  /* sprites_on by set */
    uint8_t blank, pixel_width;
    uint8_t grey;               /* the picture in shades of grey (C-8, the engine's provisional rule: compose.c) */
    int32_t width, border_left;
    int32_t win[2];             /* the windows: each covers the line's picture columns 0 to win[w] - 1; 0 none */
    uint8_t region[4];          /* by NPCE_REGION_*: hide_first | hide_second << 1 | order << 2 */
    int32_t pal;                /* the palette's version: its row of the palette texture */
} eng_state;
typedef struct { int32_t x0; uint32_t state; } eng_part;   /* from the frame's unit x0 on */
typedef struct { uint32_t first, count; } eng_row;

/* one of the screen's rows of the backdrop or the border as a smooth shade (npce_shades_smooth): its colour at its top, its
   middle and its bottom, 10 bits a channel, red lowest */
typedef struct { uint8_t on; uint32_t top, middle, bottom; } eng_shade;

/* the picture as draw left it, for compose.c */
typedef struct {
    int w, h;                   /* the picture, in its pixels and lines, as npce_screen_set gave it */
    int left, top;              /* where it starts in the screen (its border margins), in its pixels and lines */
    int sw, sh;                 /* the screen: the picture and its border, in its pixels and lines */
    int uw;                     /* the screen's width in the frame's units */
    int pixel_width;            /* the screen's (npce_screen_set): a draw list lies over its w x h pixels */
    int blank;
    npce_limits limits;
    npce_layer layer[2];        /* their tiles, maps, image or draw list, and outside; the rest is each row's (states) */
    const npce_sprite *sprites[2];  /* set 0's and set 1's */
    uint32_t nsprites[2];
    const eng_row *rows;        /* sh of them, the screen's rows from its top */
    const eng_part *parts;
    const eng_state *states;
    uint32_t palette_tex;
    const eng_overlay *overlays;    /* NPCE_OVERLAYS of them */
    const eng_shade *shade[2];  /* the backdrop's (entry 0) and the border's (256), sh of them; NULL where none is on */
    const eng_to_image *to_images;  /* in the order the game asked */
    uint32_t nto_images;
    int plain;                  /* a picture of draw lists alone (npce_picture_lists): these, in order, and nothing the rows,
                                   layers, sprites, windows, limits or blank say */
    const uint32_t *lists;
    uint32_t nlists;
    uint32_t over;              /* 0xAARRGGBB blended over them by its alpha */
} eng_picture;

/* the frame being filled on the game thread (draw.c's objects are written into it) */
rr_frame *eng_frame_now(void);
extern eng_overlay eng_overlays[NPCE_OVERLAYS];

/* a texture's id, never used before */
uint32_t eng_texture_id(void);
/* a texture's creation, or a write of its texels (returned: w * h * bytes a
   texel to fill), in the frame being filled. flags: RR_TEX_TARGET */
void eng_texture_create(rr_frame *f, uint32_t id, uint32_t w, uint32_t h, int format, int flags);
uint8_t *eng_texture_write(rr_frame *f, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, int bytes);

/* the cells a sprite shows on each of its rows under a limit of `cells`
   cells a picture line (0 none): kept[start[i] + r] for row r of sprite i,
   its own rows. Kept are the sprites first in the list; one with fewer places
   left than it has cells shows that many of its columns, from its left on the
   screen (V-18). A row outside the picture's lines keeps all its cells. */
typedef struct { int32_t *kept; size_t *start, cap_kept, cap_start; int32_t *row_n, *row_at, *entries; size_t cap_rn, cap_ra, cap_e; } eng_cells;
void eng_sprite_cells(eng_cells *c, const npce_sprite *list, uint32_t n, int lines, uint32_t cells);

/* this picture's draw.c settings: the lists drawn into images, and npce_picture_lists' (draw.c) */
void eng_draw_begin(void);
void eng_draw_settings(eng_picture *p);

/* what a step ahead changes of the objects (undo.c). The kinds of object, then what has no ids of its own */
enum { ENG_ART_TILES, ENG_ART_MAP, ENG_ART_IMAGE, ENG_ART_MESH, ENG_ART_LIST, ENG_ART_KINDS, ENG_ART_PALETTE = ENG_ART_KINDS,
       ENG_ART_OVERLAY };
uint32_t eng_art_id(int kind);                  /* the id for a new object */
int eng_art_left(int kind, uint32_t id);        /* a step ahead made that one and it was put back, empty: it is the new one if made the same */
int eng_art_undone(int kind, uint32_t id);      /* a write to it now is put back: a step ahead's, and draw's to one the steps made */
/* notes what is about to be replaced: `bytes` to fill with it, given to the kind's eng_..._back again */
uint8_t *eng_undo_note(int kind, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, size_t bytes);
void eng_list_hold(uint32_t id, int whole);     /* a step ahead is about to change a list (`whole`: to empty it). A list is one thread's at a time */
void eng_tiles_back(uint32_t id, uint32_t first, uint32_t count, const uint8_t *texels);
void eng_map_back(uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t *words);
void eng_palette_back(uint32_t first, uint32_t count, const uint8_t *entries);
void eng_image_back(uint32_t id, const uint8_t *texels);
void eng_mesh_back(uint32_t id, uint32_t count, const uint8_t *vertices);

/* the picture's draws, into f (compose.c) */
void eng_compose(rr_frame *f, const eng_picture *p);

#endif
