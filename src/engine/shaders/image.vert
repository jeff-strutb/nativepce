#version 450
#extension GL_GOOGLE_include_directive : require
/* image: an image in a layer's place (api.md 3.3, 4) over its strips' rectangles, a quad each, an instance each. The
   image is the layer's map: its texels lie over the layer's pixels at f[5].yz texels a pixel (the image's size over the
   picture's, so at scroll 0 it covers the picture), placed by the strip's scroll as a map is, repeating or not
   (`outside`). A rectangle is a record of 12 words (compose.c, records): the rectangle drawn (x0, y0, x1, y1, in the
   frame's units), the layer's pixel at the picture's top left by the strip's values (its scroll and fraction, its row at
   line 0: x, y), where the picture's column 0 is in the frame's units, the frame's units a pixel of the strip's lines
   (floats), the palette's version and grey.
   f[3].x: the depth; f[4].w: where the picture's line 0 is in the frame's units
   f[5].yz: the image's texels a layer pixel across and down
   i[0]: the image's width and height, 1 if full colour (tc1) or 0 indexed (ti0, through the palette), outside
   i[1].x: the records' first word */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the image's texels, before it repeats */
layout(location = 1) flat out ivec4 v_r;    /* the texels the rectangle shows: first x, y, last x, y (before it repeats) */
layout(location = 2) flat out ivec2 v_ver;  /* the strip's palette version, grey */
void main()
{
    int k = u.i[1].x + gl_InstanceIndex * 12;
    vec4 r = vec4(wordf(k), wordf(k + 1), wordf(k + 2), wordf(k + 3));
    vec2 o = vec2(wordf(k + 4), wordf(k + 5)), at = vec2(wordf(k + 6), u.f[4].w);
    vec2 scale = vec2(wordf(k + 7), 1.0), tpp = u.f[5].yz;
    vec2 p = mix(r.xy, r.zw, corner(gl_VertexIndex));
    /* a point of the frame as the image's texels */
    vec2 t0 = (o + (r.xy - at) / scale) * tpp, t1 = (o + (r.zw - at) / scale) * tpp;
    v_t = (o + (p - at) / scale) * tpp;
    ivec2 lo = ivec2(floor(t0 + 1.0 / 1024.0));
    v_r = ivec4(lo, max(ivec2(ceil(t1 - 1.0 / 1024.0)) - 1, lo));
    v_ver = ivec2(int(word(k + 8)), int(word(k + 9)));
    gl_Position = clip_at(p, u.f[3].x);
}
