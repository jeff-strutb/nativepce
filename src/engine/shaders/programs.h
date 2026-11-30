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
#define SB_SPRITE 1     /* a sprite's pixel is here: those after it in the list are hidden */

#endif
