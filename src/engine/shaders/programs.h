/* programs.h: the engine's programs on the renderer (rr.h), for C and GLSL
 * alike: their numbers, and the stencil bits the picture uses. Each
 * program's uniforms are described at its source. */
#ifndef ENGINE_PROGRAMS_H
#define ENGINE_PROGRAMS_H

#define P_FILL 0        /* rectangles of one palette entry: the backdrop, the border */
#define P_TILES 1       /* a layer's tiles with some texels 0 (mixed): an instance a tile */
#define P_TILES_SOLID 2 /* a layer's tiles with no texel 0 (solid): tiles.vert, a fragment stage that rejects nothing */
#define P_SPRITES 3     /* sprites: an instance a piece */
#define P_IMAGE 4       /* an image as a layer: an instance a strip's rectangle */
#define P_LIST 5        /* a draw list's triangles */
#define P_LINES 6       /* a draw list's lines, as quads a list pixel wide */
#define P_LIST_MESH 7   /* a draw list's instanced mesh: projected in the vertex stage, list.frag's fragment stage */
#define P_PLACED 8      /* a draw list drawn into a side target of its own, placed where its layer is */
#define P_OVERLAY 9     /* an overlay in window pixels */
#define P_STRAIGHT 10   /* a draw list's side target copied into an image */
#define P_IMAGE_DOTS 11 /* a picture of whole dots, drawn a texel a dot, enlarged into the window */
/* the renderer's own follow (rr.h, RR_CATHODE_LINES on) */

/* the stencil's bits in the window's target */
#define SB_SPRITE 1     /* a sprite's pixel is here: those after it in the list are hidden (each set's in turn) */
/* where a region's order is not NPCE_ORDER_FIRST_FRONT (compose.c MODE_RESOLVE): what won in each set at a sample */
#define SB_SPRITE_WON_0 2       /* set 0's sprite */
#define SB_LAYER_0 4            /* set 0's layer */
#define SB_SPRITE_WON_1 8       /* set 1's sprite */
#define SB_LAYER_1 16           /* set 1's layer */
#define SB_GROUP 32     /* a draw list's strips of one group: the list is drawn once, kept to them (compose.c groups) */
/* a picture drawn again without the layer each dot shows (compose.c eng_scene_behind) keeps layer `who` (1 to 4) from its own
   dots by a bit that picture does not use: in the plain order those of the winners above, under another order those from
   SB_GROUP on, as it then has no draw list */
#define SB_PEEL(who, general) ((general) ? 32 << ((who) - 1) : 2 << ((who) - 1))

#endif
