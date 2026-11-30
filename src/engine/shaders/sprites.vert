#version 450
#extension GL_GOOGLE_include_directive : require
/* sprites: an instance for each piece of a sprite (the whole sprite, or the rows and columns of it the line limit
   keeps), eleven words: the piece's rectangle (x0, y0, x1, y1) and the sprite's top left (x, y), in the picture's
   units; width | height << 16, in pixels; its first cell, the bits the console's sizes replace cleared; the cells a
   row of the sprite steps by | palette << 16 | hflip << 20 | vflip << 21 | in front << 22 | planes << 24; and its
   place's fraction x, y in 256ths of a pixel: the piece is moved by the fraction, then kept to the rectangle drawn.
   f[2]: the rectangle drawn (the picture, or the whole screen with the sprites not kept to it); f[3]: the depth in
   front of the layer, behind it
   i[0]: the pieces' first word, the atlas's cells a row, texels a pixel, the set's cell count
   ti0: the cells */
#include "common.glsl"
layout(location = 0) out vec2 v_t;          /* the pixel in the sprite's texels, the flips done */
layout(location = 1) flat out uvec4 v_s;    /* width | height << 16, first cell, the word of steps and flags */
void main()
{
    int k = u.i[0].x + gl_InstanceIndex * 11;
    vec2 fr = vec2(float(int(word(k + 9))), float(int(word(k + 10)))) / 256.0;
    vec2 p0 = vec2(float(int(word(k))), float(int(word(k + 1)))) + fr;
    vec2 p1 = vec2(float(int(word(k + 2))), float(int(word(k + 3)))) + fr;
    vec2 o = vec2(float(int(word(k + 4))), float(int(word(k + 5)))) + fr;
    uint size = word(k + 6), n = word(k + 8);
    if (!keep_to(p0, p1, u.f[2])) {
        gl_Position = NOWHERE;
        return;
    }
    vec2 p = mix(p0, p1, corner(gl_VertexIndex));
    vec2 t = p - o, wh = vec2(float(size & 0xFFFFu), float(size >> 16));
    if (((n >> 20) & 1u) != 0u)
        t.x = wh.x - t.x;
    if (((n >> 21) & 1u) != 0u)
        t.y = wh.y - t.y;
    v_t = t * float(u.i[0].z);
    v_s = uvec4(size, word(k + 7), n, 0u);
    gl_Position = clip_at(p, ((n >> 22) & 1u) != 0u ? u.f[3].x : u.f[3].y);
}
