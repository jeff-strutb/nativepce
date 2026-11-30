#version 450
#extension GL_GOOGLE_include_directive : require
/* fill: rectangles of one palette entry (the backdrop, the border).
   i[0].x: the rectangles' first word, four floats each (x0, y0, x1, y1) in the picture's units; i[1].x: the entry
   f[3].x: the depth */
#include "common.glsl"
void main()
{
    int k = u.i[0].x + gl_InstanceIndex * 4;
    vec2 p0 = vec2(uintBitsToFloat(word(k)), uintBitsToFloat(word(k + 1)));
    vec2 p1 = vec2(uintBitsToFloat(word(k + 2)), uintBitsToFloat(word(k + 3)));
    gl_Position = clip_at(mix(p0, p1, corner(gl_VertexIndex)), u.f[3].x);
}
