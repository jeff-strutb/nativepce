#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles: a layer, an instance for each tile of its map that the picture shows, the map read here.
   f[2]: the rectangle drawn (the picture), in the picture's units; f[3].x: the depth
   f[4].xy: the layer's pixel at the rectangle's top left (the scroll and its fraction)
   i[0]: the first tile's column and row in the layer, the columns and rows of instances
   i[1]: the map's width and height in tiles, outside (0 the map repeats, 1 nothing past it), planes (common.glsl)
   i[2]: texels a pixel, the atlas's tiles a row, the set's tile count, the classes the draw is for (bit 1 solid,
         bit 2 mixed: a tile's class is 0 blank, 1 solid, 2 mixed; a blank tile, or one past the count, is in no draw)
   ti0: the tiles; ti1: the map (tile | palette << 16); ti2: the classes */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the tile's texels */
layout(location = 1) flat out uint v_pal;   /* the tile's palette */
layout(location = 2) flat out ivec2 v_o;    /* the tile's texels' top left in the atlas */
void main()
{
    int cols = u.i[0].z;
    int c = u.i[0].x + gl_InstanceIndex % cols, r = u.i[0].y + gl_InstanceIndex / cols;
    vec4 rect = u.f[2];
    vec2 p0 = rect.xy + vec2(float(c * 8), float(r * 8)) - u.f[4].xy, p1 = p0 + 8.0;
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
    vec2 p = mix(q0, q1, corner(gl_VertexIndex));
    v_t = (p - p0) * float(u.i[2].x);
    v_pal = (e >> 16) & 15u;
    v_o = at * (8 * u.i[2].x);
    gl_Position = clip_at(p, u.f[3].x);
}
