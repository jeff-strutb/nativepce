#version 450
#extension GL_GOOGLE_include_directive : require
/* image: an image in a layer's place (api.md 3.3, 4) over one rectangle of a strip, a quad. The image is the layer's
   map: its texels lie over the layer's pixels at f[5].yz texels a pixel (the image's size over the picture's, so at
   scroll 0 it covers the picture), placed by the strip's scroll as a map is, repeating or not (`outside`).
   f[2]: the rectangle drawn, in the frame's units; f[3].x: the depth
   f[4]: the layer's pixel at the picture's top left by the strip's values (its scroll and fraction, its row at line 0:
         x, y), then where the picture's column 0 and line 0 are in the frame's units (x, y)
   f[5].x: the frame's units a pixel of the strip's lines; f[5].yz: the image's texels a layer pixel across and down
   i[0]: the image's width and height, 1 if full colour (tc1) or 0 indexed (ti0, through the palette), outside
   i[7].x: the palette's version */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the image's texels, before it repeats */
layout(location = 1) flat out ivec4 v_r;    /* the texels the rectangle shows: first x, y, last x, y (before it repeats) */
void main()
{
    vec4 r = u.f[2];
    vec2 scale = vec2(u.f[5].x, 1.0), tpp = u.f[5].yz;
    vec2 p = mix(r.xy, r.zw, corner(gl_VertexIndex));
    /* a point of the frame as the image's texels */
    vec2 t0 = (u.f[4].xy + (r.xy - u.f[4].zw) / scale) * tpp, t1 = (u.f[4].xy + (r.zw - u.f[4].zw) / scale) * tpp;
    v_t = (u.f[4].xy + (p - u.f[4].zw) / scale) * tpp;
    ivec2 lo = ivec2(floor(t0 + 1.0 / 1024.0));
    v_r = ivec4(lo, max(ivec2(ceil(t1 - 1.0 / 1024.0)) - 1, lo));
    gl_Position = clip_at(p, u.f[3].x);
}
