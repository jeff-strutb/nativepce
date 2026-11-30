#version 450
#extension GL_GOOGLE_include_directive : require
/* placed: a draw list drawn into a side target of its own (at its own samples, or with a depth of its own, or under a
   SuperGrafx order that is not NPCE_ORDER_FIRST_FRONT), placed where its layer is: a quad over a strip's rectangle, which
   is to the picture what a layer's texels are. Adapted from nativeshvc's (same owner and licence).
   f[2]: the rectangle drawn, in the frame's units; f[3].x: its depth
   tc0: the side target's texture */
#include "common.glsl"
void main()
{
    vec4 r = u.f[2];
    gl_Position = clip_at(mix(r.xy, r.zw, corner(gl_VertexIndex)), u.f[3].x);
}
