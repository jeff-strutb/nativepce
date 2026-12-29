#version 450
#extension GL_GOOGLE_include_directive : require
/* tiles_flat: a layer over its strips, an instance for each strip's rectangle, its tiles found by the fragment stage: for the
   GPUs that lose tiles.vert's instances (rr_vulkan.c, powervr). The records and uniforms are tiles.vert's. The draw of the
   solid tiles alone draws nothing here: the other, which is always there after it, draws every tile */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the layer's texels */
layout(location = 1) flat out ivec4 v_r;    /* the layer's texels the strip shows: first x, y, last x, y */
layout(location = 2) flat out ivec3 v_vp;   /* the strip's palette version, the planes read, grey */
void main()
{
    int k = u.i[0].x + gl_InstanceIndex * 16;
    if ((u.i[2].w & 4) == 0) {
        gl_Position = NOWHERE;
        return;
    }
    vec4 r = vec4(wordf(k), wordf(k + 1), wordf(k + 2), wordf(k + 3));
    vec2 o = vec2(wordf(k + 4), wordf(k + 5)), at = vec2(wordf(k + 6), u.f[4].w), scale = vec2(wordf(k + 7), 1.0);
    float tpp = float(u.i[2].x);
    vec2 p = mix(r.xy, r.zw, corner(gl_VertexIndex));
    vec2 t0 = (o + (r.xy - at) / scale) * tpp, t1 = (o + (r.zw - at) / scale) * tpp;
    ivec2 lo = ivec2(floor(t0 + 1.0 / 1024.0));
    v_t = (o + (p - at) / scale) * tpp;
    v_r = ivec4(lo, max(ivec2(ceil(t1 - 1.0 / 1024.0)) - 1, lo));
    v_vp = ivec3(int(word(k + 12)), int(word(k + 11)), int(word(k + 13)));
    gl_Position = clip_at(p, u.f[3].x);
}
