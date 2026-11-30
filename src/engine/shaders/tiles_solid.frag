#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles_solid: a layer's solid tiles (no texel 0), all four planes read (tiles.vert, i[2].w bit 1). Every texel is
   opaque, so nothing here rejects a pixel: no discard, no sample mask, and the GPU can skip what a solid tile hides */
#include "common.glsl"
layout(location = 0) in vec2 v_t;
layout(location = 1) flat in uint v_pal;
layout(location = 2) flat in ivec2 v_o;
layout(location = 3) flat in ivec4 v_r;
layout(location = 0) out vec4 o;
void main()
{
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
            acc += vec4(palette(v_pal * 16u + texelFetch(ti0, v_o + q, 0).r) * wt, wt);
        }
    o = vec4(acc.rgb / acc.a, 1.0);
}
