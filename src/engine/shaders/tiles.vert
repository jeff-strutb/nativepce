#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles: a layer over its strips, an instance for each tile of its map a strip's rectangle shows, the map read here.
   Each rectangle is a record of 16 words (compose.c, records): its rectangle drawn (x0, y0, x1, y1: the strip's, kept to
   its lines' picture, in the picture's units), the layer's pixel at the picture's top left by the strip's values (its
   scroll and fraction, its row at line 0: x, y), where the picture's column 0 is in the frame's units, the frame's units
   a pixel of the strip's lines (floats); the first tile's column and row in the layer, the columns of instances, the
   planes read (common.glsl), the palette's version, grey, and the first of its instances in the draw (whole numbers).
   f[3].x: the depth; f[4].w: where the picture's line 0 is in the frame's units
   i[0]: the records' first word, how many
   i[1]: the map's width and height in tiles, outside (0 the map repeats, 1 nothing past it)
   i[2]: texels a pixel, the atlas's tiles a row, the set's tile count, the classes the draw is for (bit 1 solid,
         bit 2 mixed: a tile's class is 0 blank, 1 solid, 2 mixed; a blank tile, or one past the count, is in no draw)
   ti0: the tiles; ti1: the map (tile | palette << 16); ti2: the classes */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the tile's texels */
layout(location = 1) flat out uint v_pal;   /* the tile's palette */
layout(location = 2) flat out ivec2 v_o;    /* the tile's texels' top left in the atlas */
layout(location = 3) flat out ivec4 v_r;    /* the tile's texels the strip shows: first x, y, last x, y */
layout(location = 4) flat out ivec3 v_vp;   /* the strip's palette version, the planes read, grey */
void main()
{
    /* the record this instance is of: the last whose first instance is at most this one */
    int lo = 0, hi = u.i[0].y - 1;
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (int(word(u.i[0].x + mid * 16 + 14)) <= gl_InstanceIndex)
            lo = mid;
        else
            hi = mid - 1;
    }
    int k = u.i[0].x + lo * 16, n = gl_InstanceIndex - int(word(k + 14));
    int cols = int(word(k + 10));
    int c = int(word(k + 8)) + n % cols, r = int(word(k + 9)) + n / cols;
    vec4 rect = vec4(wordf(k), wordf(k + 1), wordf(k + 2), wordf(k + 3));
    vec2 scale = vec2(wordf(k + 7), 1.0);
    vec2 p0 = vec2(wordf(k + 6), u.f[4].w) + (vec2(float(c * 8), float(r * 8)) - vec2(wordf(k + 4), wordf(k + 5))) * scale, p1 = p0 + 8.0 * scale;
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
    v_vp = ivec3(int(word(k + 12)), int(word(k + 11)), int(word(k + 13)));
    gl_Position = clip_at(p, u.f[3].x);
}
