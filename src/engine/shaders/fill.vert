#version 450
#extension GL_GOOGLE_include_directive : require
/* fill: rectangles of a palette entry each (the backdrop, the border), in one draw.
   i[0].x: the rectangles' first word, six each: x0, y0, x1, y1 (floats, in the picture's units), the entry | grey << 31,
   the palette's version; or, with bit 30 of the fifth set, part of a shade (compose.c shades): the colour at its top in
   bits 0-29 of the fifth and at its bottom in those of the sixth, 10 bits a channel, red lowest, bit 30 of the sixth set
   for the border's; f[3].x: the depth; f[3].y: 0, or the alpha of a colour laid over what is there, premultiplied (fill.frag) */
#include "common.glsl"
layout(location = 0) flat out uvec2 v_e;   /* the entry, the version */
layout(location = 1) out vec3 v_c;         /* a shade's colour here */
vec3 ten(uint c) { return vec3(uvec3(c, c >> 10, c >> 20) & 1023u) / 1023.0; }
void main()
{
    int k = u.i[0].x + gl_InstanceIndex * 6;
    vec2 p0 = vec2(uintBitsToFloat(word(k)), uintBitsToFloat(word(k + 1)));
    vec2 p1 = vec2(uintBitsToFloat(word(k + 2)), uintBitsToFloat(word(k + 3))), c = corner(gl_VertexIndex);
    v_e = uvec2(word(k + 4), word(k + 5));
    v_c = c.y > 0.5 ? ten(v_e.y) : ten(v_e.x);
    gl_Position = clip_at(mix(p0, p1, c), u.f[3].x);
}
