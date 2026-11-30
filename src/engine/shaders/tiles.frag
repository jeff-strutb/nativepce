#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles: a layer's tiles with some texels 0 (mixed), or any tile when only two planes are read: a texel 0 is
   see-through (the backdrop shows, C-3), the pixel covered by what the others cover. Uniforms: tiles.vert's */
#include "common.glsl"
layout(location = 0) in vec2 v_t;
layout(location = 1) flat in uint v_pal;
layout(location = 2) flat in ivec2 v_o;
layout(location = 3) flat in ivec4 v_r;
layout(location = 0) out vec4 o;
void main()
{
    int planes = u.i[1].w;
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
            uint c = planes_of(texelFetch(ti0, v_o + q, 0).r, planes, false);
            if (c != 0u)
                acc += vec4(palette(v_pal * 16u + c) * wt, wt);
        }
    int m = cover_mask(acc.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(acc.rgb / acc.a, 1.0);
}
