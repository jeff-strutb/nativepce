#version 450
#extension GL_GOOGLE_include_directive : require
/* sprites: over one strip, an instance for each piece of a sprite (the whole sprite, or the rows and columns of it the
   line limit keeps), eleven words: the piece's rectangle (x0, y0, x1, y1) and the sprite's top left (x, y), in the
   picture's pixels and lines; width | height << 16, in pixels; its first cell, the bits the console's sizes replace
   cleared; the cells a row of the sprite steps by | palette << 16 | hflip << 20 | vflip << 21 | in front << 22 |
   planes << 24; and its place's fraction x, y in 256ths of a pixel: the piece is moved by the fraction, then kept to
   the rectangle drawn.
   An instance is a piece in a strip's rectangle: the rectangles are records of 8 words (compose.c, records), each the
   rectangle drawn (x0, y0, x1, y1, in the frame's units: the strip, kept to its lines' picture, or not with the sprites
   not kept to it), where the picture's column 0 is in the frame's units, the units a pixel of the strip's lines
   (floats), the palette's version and grey; a record's pieces after another's.
   f[3]: the depth in front of the layer, behind it; f[4].y: where the picture's line 0 is in the frame's units
   i[0]: the pieces' first word, the atlas's cells a row, texels a pixel, the set's cell count
   i[1]: the records' first word, the pieces a record
   ti0: the cells */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the sprite's texels, the flips done */
layout(location = 1) flat out uvec4 v_s;    /* width | height << 16, first cell, the word of steps and flags */
layout(location = 2) flat out ivec4 v_r;    /* the sprite's texels the piece shows in the strip: first x, y, last x, y */
layout(location = 3) flat out ivec2 v_ver;  /* the strip's palette version, grey */
void main()
{
    int rec = u.i[1].x + (gl_InstanceIndex / u.i[1].y) * 8;
    int k = u.i[0].x + (gl_InstanceIndex % u.i[1].y) * 11;
    vec4 rect = vec4(wordf(rec), wordf(rec + 1), wordf(rec + 2), wordf(rec + 3));
    vec2 scale = vec2(wordf(rec + 5), 1.0), at = vec2(wordf(rec + 4), u.f[4].y);
    vec2 fr = vec2(float(int(word(k + 9))), float(int(word(k + 10)))) / 256.0;
    vec2 p0 = at + (vec2(float(int(word(k))), float(int(word(k + 1)))) + fr) * scale;
    vec2 p1 = at + (vec2(float(int(word(k + 2))), float(int(word(k + 3)))) + fr) * scale;
    vec2 o = at + (vec2(float(int(word(k + 4))), float(int(word(k + 5)))) + fr) * scale;
    uint size = word(k + 6), n = word(k + 8);
    if (!keep_to(p0, p1, rect)) {
        gl_Position = NOWHERE;
        return;
    }
    vec2 wh = vec2(float(size & 0xFFFFu), float(size >> 16));
    bvec2 flip = bvec2(((n >> 20) & 1u) != 0u, ((n >> 21) & 1u) != 0u);
    float tpp = float(u.i[0].z);
    /* a point of the frame as the sprite's texels, the flips done */
    vec2 t0 = (p0 - o) / scale, t1 = (p1 - o) / scale;
    t0 = mix(t0, wh - t0, vec2(flip));
    t1 = mix(t1, wh - t1, vec2(flip));
    vec2 c = corner(gl_VertexIndex);
    v_t = mix(t0, t1, c) * tpp;
    v_s = uvec4(size, word(k + 7), n, 0u);
    v_r = shown_texels(t0 * tpp, t1 * tpp, ivec2(wh * tpp) - 1);
    v_ver = ivec2(int(word(rec + 6)), int(word(rec + 7)));
    gl_Position = clip_at(mix(p0, p1, c), ((n >> 22) & 1u) != 0u ? u.f[3].x : u.f[3].y);
}
