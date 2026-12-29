#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uvec2 v_e;
layout(location = 1) in vec3 v_c;
layout(location = 0) out vec4 o;
void main()
{
    bool shade = ((v_e.x >> 30) & 1u) != 0u, border = shade ? ((v_e.y >> 30) & 1u) != 0u : (v_e.x & 0x3FFFFFFFu) == 256u;
    vec3 c = shade ? v_c : palette_of(v_e.x & 0x3FFFFFFFu, int(v_e.y));
    /* the border is a layer of its own to a picture drawn to say which each dot shows */
    o = vec4(grey_if(c, (v_e.x >> 31) != 0u), u.f[3].y > 0.0 ? u.f[3].y : u.i[7].x > 0 && border ? shown_alpha() + 0.125 : shown_alpha());
}
