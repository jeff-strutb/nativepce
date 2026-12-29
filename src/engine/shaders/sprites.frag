#version 450
#extension GL_GOOGLE_include_directive : require
/* sprites: a piece's pixels; a texel 0 is see-through. Pieces, records and uniforms are sprites.vert's. The cell at the
   sprite's column c and row r is its first cell + c + (the row's step) r (V-13, api.md 3.4); a cell past the set's
   reads 0. Colour c of palette p is entry 256 + 16 p + c (C-2) */
#include "common.glsl"
layout(location = 0) in vec2 v_t;
layout(location = 1) flat in uvec4 v_s;
layout(location = 2) flat in ivec4 v_r;
layout(location = 3) flat in ivec2 v_ver;
layout(location = 0) out vec4 o;
void main()
{
    int tpp = u.i[0].z, s = 16 * tpp, cols = u.i[0].y;
    uint first = v_s.y, n = v_s.z;
    uint step = n & 0xFFFFu, pal = (n >> 16) & 15u;
    int planes = int((n >> 24) & 3u);
    ivec2 k;
    vec2 w;
    vec4 acc = vec4(0.0);
    sharp(v_t, k, w);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            float wt = share(w, i, j);
            if (wt <= 0.0)
                continue;
            ivec2 q = clamp(k - 1 + ivec2(i, j), v_r.xy, v_r.zw);
            uint cell = first + uint(q.x / s) + step * uint(q.y / s);
            if (cell >= uint(u.i[0].w))
                continue;
            ivec2 at = ivec2(int(cell) % cols * s + q.x % s, int(cell) / cols * s + q.y % s);
            uint c = planes_of(texelFetch(ti0, at, 0).r, planes, true);
            if (c != 0u)
                acc += vec4(palette_of(256u + pal * 16u + c, v_ver.x) * wt, wt);
        }
    int m = cover_mask(acc.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(grey_if(acc.rgb / acc.a, v_ver.y != 0), shown_alpha());
}
