#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uvec2 v_e;
layout(location = 0) out vec4 o;
void main()
{
    o = vec4(grey_if(palette_of(v_e.x & 0x7FFFFFFFu, int(v_e.y)), (v_e.x >> 31) != 0u), 1.0);
}
