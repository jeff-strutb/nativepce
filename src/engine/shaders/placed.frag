#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) out vec4 o;
void main()
{
    /* the side target's pixel (resolved: its alpha how much of the pixel the list covers, its colour that much of it),
       as the list's own pixel here: the same share of the pixel's samples */
    vec4 t = texelFetch(tc0, ivec2(gl_FragCoord.xy), 0);
    int m = cover_mask(t.a);
    if (m == 0)
        discard;
    gl_SampleMask[0] = m;
    o = vec4(t.rgb / t.a, 1.0);
}
