/* programs.h: the engine's programs on the renderer (rr.h), for C and GLSL
 * alike: their numbers, and the stencil bits the picture uses. Each
 * program's uniforms are described at its source. */
#ifndef ENGINE_PROGRAMS_H
#define ENGINE_PROGRAMS_H

#define P_FILL 0        /* rectangles of one palette entry: the backdrop, the border */
#define P_TILES 1       /* a layer's tiles with some texels 0 (mixed): an instance a tile */
#define P_TILES_SOLID 2 /* a layer's tiles with no texel 0 (solid): tiles.vert, a fragment stage that rejects nothing */
#define P_SPRITES 3     /* sprites: an instance a piece */

/* the stencil's bits in the window's target */
#define SB_SPRITE 1     /* a sprite's pixel is here: those after it in the list are hidden (each set's in turn) */
/* where a region's order is not NPCE_ORDER_FIRST_FRONT (compose.c MODE_RESOLVE): what won in each set at a sample */
#define SB_SPRITE_WON_0 2       /* set 0's sprite */
#define SB_LAYER_0 4            /* set 0's layer */
#define SB_SPRITE_WON_1 8       /* set 1's sprite */
#define SB_LAYER_1 16           /* set 1's layer */

#endif
