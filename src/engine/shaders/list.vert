#version 450
#extension GL_GOOGLE_include_directive : require
/* list: a draw list's triangles, seven words a vertex: x, y, z, w, u, v (floats) and 0xAARRGGBB. Its vertex stage is
   also the game's shaders' (tools/npce-shaders), whose inputs match these outputs. Adapted from nativeshvc's (same
   owner and licence): the list's pixels lie over the picture from f[7].xy, f[6].xy of the frame's units a list pixel.
   f[3].x: alpha written; f[4], f[5]: the material's eight inputs
   f[6]: the frame's units a list pixel across and down, the depth of z 0 and of z 1
   f[7].xy: where the list's pixel (0, 0) is in the frame's units (the picture's top left)
   i[0]: the first vertex's word, the image's width and height, 1 if it has an image
   i[1].x: 1 if the image is indexed (ti0, through the palette tc1, the version the row's: row_palette at v_p)
   i[7].zw: the palette's version (common.glsl row_palette)
   tc0: a full-colour image */
#include "common.glsl"
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_colour;
layout(location = 2) noperspective out vec2 v_p;
void main()
{
    int k = u.i[0].x + gl_VertexIndex * 7;
    float w = wordf(k + 3);
    uint c = word(k + 6);
    if (w == 0.0)
        w = 1.0;
    vec2 p = u.f[7].xy + vec2(wordf(k), wordf(k + 1)) * u.f[6].xy;
    gl_Position = clip_at(p, mix(u.f[6].z, u.f[6].w, wordf(k + 2))) * w;
    v_uv = vec2(wordf(k + 4), wordf(k + 5));
    v_p = p;
    v_colour = vec4(float((c >> 16) & 255u), float((c >> 8) & 255u), float(c & 255u), float(c >> 24)) / 255.0;
}
