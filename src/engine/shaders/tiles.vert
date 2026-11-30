#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles: a layer over one strip, an instance for each tile of its map the strip shows, the map read here.
   f[2]: the rectangle drawn (the strip's, kept to its lines' picture), in the picture's units; f[3].x: the depth
   f[4]: the layer's pixel at the picture's top left by the strip's values (its scroll and fraction, its row at line 0:
         x, y), then where the picture's line 0 and column 0 are in the frame's units (x, y)
   f[5].x: the frame's units a pixel of the strip's lines (compose.c)
   i[0]: the first tile's column and row in the layer, the columns and rows of instances
   i[1]: the map's width and height in tiles, outside (0 the map repeats, 1 nothing past it), planes (common.glsl)
   i[2]: texels a pixel, the atlas's tiles a row, the set's tile count, the classes the draw is for (bit 1 solid,
         bit 2 mixed: a tile's class is 0 blank, 1 solid, 2 mixed; a blank tile, or one past the count, is in no draw)
   i[7].x: the palette's version
   ti0: the tiles; ti1: the map (tile | palette << 16); ti2: the classes */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the tile's texels */
layout(location = 1) flat out uint v_pal;   /* the tile's palette */
layout(location = 2) flat out ivec2 v_o;    /* the tile's texels' top left in the atlas */
layout(location = 3) flat out ivec4 v_r;    /* the tile's texels the strip shows: first x, y, last x, y */
void main()
{
    int cols = u.i[0].z;
    int c = u.i[0].x + gl_InstanceIndex % cols, r = u.i[0].y + gl_InstanceIndex / cols;
    vec4 rect = u.f[2];
    vec2 scale = vec2(u.f[5].x, 1.0);
    vec2 p0 = u.f[4].zw + (vec2(float(c * 8), float(r * 8)) - u.f[4].xy) * scale, p1 = p0 + 8.0 * scale;
    vec2 q0 = p0, q1 = p1;
    if (!keep_to(q0, q1, rect)) {
        gl_Position = NOWHERE;
        return;
    }
    int mw = u.i[1].x, mh = u.i[1].y, tx = c, ty = r;
    if (u.i[1].z == 0) {
        tx = imod(tx, mw);
        ty = imod(ty, mh);
    } else if (tx < 0 || ty < 0 || tx >= mw || ty >= mh) {
        gl_Position = NOWHERE;
        return;
    }
    uint e = texelFetch(ti1, ivec2(tx, ty), 0).r, tile = e & 0xFFFFu;
    int tc = u.i[2].y;
    if (tile >= uint(u.i[2].z)) {
        gl_Position = NOWHERE;
        return;
    }
    ivec2 at = ivec2(int(tile) % tc, int(tile) / tc);
    uint cl = texelFetch(ti2, at, 0).r;
    if (((uint(u.i[2].w) >> cl) & 1u) == 0u) {
        gl_Position = NOWHERE;
        return;
    }
    float tpp = float(u.i[2].x);
    vec2 p = mix(q0, q1, corner(gl_VertexIndex));
    v_t = (p - p0) / scale * tpp;
    v_pal = (e >> 16) & 15u;
    v_o = at * (8 * u.i[2].x);
    v_r = shown_texels((q0 - p0) / scale * tpp, (q1 - p0) / scale * tpp, ivec2(8 * u.i[2].x - 1));
    gl_Position = clip_at(p, u.f[3].x);
}
