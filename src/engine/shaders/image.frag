#version 450
#extension GL_GOOGLE_include_directive : require
/* image: the layer's pixels from the image's texels, sharp. A full-colour texel's alpha is how much of its place it
   covers, an indexed texel 0 covers none (the backdrop shows, as a layer's texel 0, C-3); an indexed texel n is palette
   entry n. Past the image's edge it repeats (outside 0) or covers nothing (1). Uniforms and records: image.vert's */
#include "common.glsl"
layout(location = 0) in vec2 v_t;
layout(location = 1) flat in ivec4 v_r;
layout(location = 2) flat in ivec2 v_ver;
layout(location = 0) out vec4 o;
void main()
{
    ivec2 size = u.i[0].xy, k;
    vec2 w;
    vec4 acc = vec4(0.0);
    sharp(v_t, k, w);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            float wt = share(w, i, j);
            if (wt <= 0.0)
                continue;
            ivec2 q = clamp(k - 1 + ivec2(i, j), v_r.xy, v_r.zw);
            if (u.i[0].w == 0)
                q = ivec2(imod(q.x, size.x), imod(q.y, size.y));
            else if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y)
                continue;
            if (u.i[0].z != 0) {
                vec4 c = texelFetch(tc1, q, 0);
                acc += vec4(c.rgb * c.a, c.a) * wt;
            } else {
                uint c = texelFetch(ti0, q, 0).r;
                if (c != 0u)
                    acc += vec4(palette_of(c, v_ver.x) * wt, wt);
            }
        }
    int m = cover_mask(acc.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(grey_if(acc.rgb / acc.a, v_ver.y != 0), shown_alpha());
}
