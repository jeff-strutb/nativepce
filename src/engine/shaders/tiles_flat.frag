#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles_flat: a tile layer's pixel: the 2 x 2 texels around the nearest texel edge, each from its own tile (tiles.vert finds
   a tile, and tiles.frag mixes, as this does) */
#include "common.glsl"
layout(location = 0) in vec2 v_t;
layout(location = 1) flat in ivec4 v_r;
layout(location = 2) flat in ivec3 v_vp;
layout(location = 0) out vec4 o;
void main()
{
    int s = 8 * u.i[2].x, mw = u.i[1].x, mh = u.i[1].y, tc = u.i[2].y;
    ivec2 k;
    vec2 w;
    vec4 acc = vec4(0.0);
    sharp(v_t, k, w);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            float wt = share(w, i, j);
            if (wt <= 0.0)
                continue;
            ivec2 q = clamp(k - 1 + ivec2(i, j), v_r.xy, v_r.zw), t = ivec2(fdiv(q.x, s), fdiv(q.y, s));
            ivec2 in_ = q - t * s;
            if (u.i[1].z == 0)
                t = ivec2(imod(t.x, mw), imod(t.y, mh));
            else if (t.x < 0 || t.y < 0 || t.x >= mw || t.y >= mh)
                continue;
            uint e = texelFetch(ti1, t, 0).r, tile = e & 0xFFFFu;
            if (tile >= uint(u.i[2].z))
                continue;
            uint c = planes_of(texelFetch(ti0, ivec2(int(tile) % tc, int(tile) / tc) * s + in_, 0).r, v_vp.y, false);
            if (c != 0u)
                acc += vec4(palette_of(((e >> 16) & 15u) * 16u + c, v_vp.x) * wt, wt);
        }
    int m = cover_mask(acc.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(grey_if(acc.rgb / acc.a, v_vp.z != 0), shown_alpha());
}
