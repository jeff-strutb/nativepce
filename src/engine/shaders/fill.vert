#version 450
#extension GL_GOOGLE_include_directive : require
/* fill: rectangles of a palette entry each (the backdrop, the border), in one draw.
   i[0].x: the rectangles' first word, six each: x0, y0, x1, y1 (floats, in the picture's units), the entry | grey << 31,
   the palette's version; f[3].x: the depth */
#include "common.glsl"
layout(location = 0) flat out uvec2 v_e;   /* the entry, the version */
void main()
{
    int k = u.i[0].x + gl_InstanceIndex * 6;
    vec2 p0 = vec2(uintBitsToFloat(word(k)), uintBitsToFloat(word(k + 1)));
    vec2 p1 = vec2(uintBitsToFloat(word(k + 2)), uintBitsToFloat(word(k + 3)));
    v_e = uvec2(word(k + 4), word(k + 5));
    gl_Position = clip_at(mix(p0, p1, corner(gl_VertexIndex)), u.f[3].x);
}
