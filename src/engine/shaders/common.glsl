/* common.glsl: what every program of the engine's shares: the renderer's
 * bindings (rr.h) and the helpers for drawing texels sharply at any scale.
 * Adapted from nativeshvc's (same owner and licence), with the SNES's colour
 * maths and Mode 7 left out. */
#include "programs.h"

layout(std140, binding = 0) uniform D { vec4 f[8]; ivec4 i[8]; } u;
layout(std430, binding = 1) readonly buffer W { uint w[]; } data;
layout(binding = 2) uniform sampler2D tc0;     /* the palette: 512 entries in a row, as the window shows them, a row a
                                                  version (a draw list's: its full-colour image; placed: the side target;
                                                  an overlay: its image) */
layout(binding = 3) uniform sampler2D tc1;     /* a draw list's palette; an image layer's full-colour image */
layout(binding = 5) uniform usampler2D ti0;    /* a tile set's texels: its atlas; an indexed image */
layout(binding = 6) uniform usampler2D ti1;    /* a layer's map; a mesh's vertices */
layout(binding = 7) uniform usampler2D ti2;    /* a tile set's classes: a texel a tile, at the tile's place in the atlas's grid */

/* a normalised point (-1 to 1, y down) as the clip space of the target it is
   drawn into. u.f[0].w is the backend's code, a small whole number: bit 0, the
   API's clip y is down (else up); bits 1-2, quarter turns clockwise; bit 3,
   mirrored left to right first: a window-sized target the display is turned
   from is drawn turned (the backend turns its viewport and scissors to match) */
vec4 oriented(vec2 n, float depth)
{
    int code = int(u.f[0].w);
    if ((code & 8) != 0)
        n.x = -n.x;
    switch ((code >> 1) & 3) {
    case 1: n = vec2(-n.y, n.x); break;
    case 2: n = -n; break;
    case 3: n = vec2(n.y, -n.x); break;
    }
    return vec4(n.x, (code & 1) != 0 ? n.y : -n.y, depth, 1.0);
}

/* u.f[1].xy: the units of the picture's space: the screen's width in quarters of a NPCE_PIXEL_256 pixel, its lines
   (its border included; compose.c) */
vec4 clip_at(vec2 p, float depth)
{
    return oriented(p * (2.0 / u.f[1].xy) - 1.0, depth);
}

/* a target pixel's position as window pixels, u.f[0].xy the target's size (unturned): an overlay */
vec4 clip_at_target(vec2 p)
{
    return oriented(p * (2.0 / u.f[0].xy) - 1.0, 0.0);
}

/* the corner of a quad that vertex i of 6 is: two triangles */
vec2 corner(int i)
{
    return vec2(i == 1 || i == 2 || i == 4 ? 1.0 : 0.0, i == 2 || i == 4 || i == 5 ? 1.0 : 0.0);
}

/* nowhere: an instance with nothing to draw */
const vec4 NOWHERE = vec4(4.0, 4.0, 4.0, 1.0);

/* the rectangle p0-p1 kept to r (x0, y0, x1, y1): false when nothing is left */
bool keep_to(inout vec2 p0, inout vec2 p1, vec4 r)
{
    p0 = max(p0, r.xy);
    p1 = min(p1, r.zw);
    return p0.x < p1.x && p0.y < p1.y;
}

int imod(int a, int m) { int r = a % m; return r < 0 ? r + m : r; }
int fdiv(int a, int m) { return (a - imod(a, m)) / m; }

uint word(int k) { return data.w[k]; }
float wordf(int k) { return uintBitsToFloat(data.w[k]); }

/* the palette version and grey at point p of the frame (its units), for the draws that are not kept to one strip's
   values (a draw list; a layer's tiles, sprites and an image take their strip's from its record, compose.c), as
   version | grey << 30: the draw's own, u.i[7].z - 1, where every row and column it covers has one (u.i[7].z 0 where
   not); else as its row has it: the frame's words from u.i[7].w hold two a row (its first entry's word, its entries),
   an entry the unit of the frame the value starts at and the value (compose.c) */
int row_value(vec2 p)
{
    if (u.i[7].z > 0)
        return u.i[7].z - 1;
    int r = clamp(int(floor(p.y)), 0, int(u.f[1].y) - 1), k = u.i[7].w + r * 2;
    int first = int(word(k)), n = int(word(k + 1)), pal = int(word(first + 1));
    for (int i = 1; i < n; i++)
        if (p.x >= float(int(word(first + i * 2))))
            pal = int(word(first + i * 2 + 1));
    return pal;
}

int row_palette(vec2 p) { return row_value(p) & 0x3FFFFFFF; }
bool row_grey(vec2 p) { return ((row_value(p) >> 30) & 1) != 0; }

/* C-8, the engine's provisional rule (no source gives the console's greys): with the colour burst off, a colour is shown
   as its brightness by ITU-R BT.601's weights, 0.299 red + 0.587 green + 0.114 blue, of the colour as the window shows
   it (C-1's levels) */
const vec3 GREY_WEIGHTS = vec3(0.299, 0.587, 0.114);
vec3 grey_if(vec3 c, bool grey)
{
    return grey ? vec3(dot(c, GREY_WEIGHTS)) : c;
}

/* palette entry e (0-511) of version v, the palette's row by line changes (picture.c), as the window shows it */
vec3 palette_of(uint e, int v)
{
    return texelFetch(tc0, ivec2(int(e), v), 0).rgb;
}

/* The texels a quad shows, as a range for the sharp texels' 2 x 2 (sharp()):
   t0 and t1 its corners in texels, the first and last texel it covers, at
   most 0 and last. A pixel the quad's edge crosses takes, for the samples the
   quad covers, the texels inside it only: so at a strip's edge it never mixes
   in a texel of a row or column the strip does not show */
ivec4 shown_texels(vec2 t0, vec2 t1, ivec2 last)
{
    vec2 a = min(t0, t1), b = max(t0, t1);
    ivec2 lo = clamp(ivec2(floor(a + 1.0 / 1024.0)), ivec2(0), last);
    ivec2 hi = clamp(ivec2(ceil(b - 1.0 / 1024.0)) - 1, lo, last);
    return ivec4(lo, hi);
}

/* a texel's colour index with only some of its planes read: 0 all four; 1 planes 0 and 1; 2 planes 2 and 3, kept in
   place (a layer's colours 0, 4, 8, 12) or, `down`, moved to colours 0-3 (a sprite's) */
uint planes_of(uint c, int planes, bool down)
{
    if (planes == 1)
        return c & 3u;
    if (planes == 2)
        return down ? (c >> 2) & 3u : c & 12u;
    return c;
}

/* the alpha a draw of the picture writes: 1, or where the picture is drawn to say which layer each dot shows (compose.c
   eng_scene_behind) that layer, from 1, in eighths: u.i[7].x */
float shown_alpha() { return u.i[7].x > 0 ? float(u.i[7].x) / 8.0 : 1.0; }

#ifdef FRAG
/* Sharp texels: a pixel takes the texel it falls in, and the one pixel that
   an edge between texels crosses mixes the two by how much of it each covers.
   t is the pixel's centre in texels: k the nearest texel edge, w the part of
   the pixel past it (texel k's share; texel k - 1 has the rest).
   Or the pixel is the one texel at its centre, where the draw is for a picture shader's raster (u.i[7].y 1: compose.c
   eng_scene_size), which has a hundred such pixels to a dot and adds them up as light. */
void sharp(vec2 t, out ivec2 k, out vec2 w)
{
    vec2 d = max(fwidth(t), vec2(1.0 / 256.0));
    if (u.i[7].y > 0) {
        k = ivec2(floor(t + 0.0004));       /* a centre on the very edge is the next texel's, as it is the next tile's, whatever t's last bits say */
        w = vec2(1.0);
        return;
    }
    vec2 b = floor(t + 0.5);
    w = clamp((t - b) / d + 0.5, 0.0, 1.0);
    k = ivec2(b);
}

/* the weight of corner (i, j) of the 2 x 2 texels around edge k */
float share(vec2 w, int i, int j)
{
    return (i == 0 ? 1.0 - w.x : w.x) * (j == 0 ? 1.0 - w.y : w.y);
}
#endif

/* the samples a part `cover` of a pixel covers, as a sample mask; u.f[0].z the samples */
int cover_mask(float cover)
{
    int n = int(cover * u.f[0].z + 0.5);
    return n >= 31 ? -1 : int((1u << uint(n)) - 1u);
}
