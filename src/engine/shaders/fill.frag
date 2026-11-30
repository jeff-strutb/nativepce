#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uvec2 v_e;
layout(location = 0) out vec4 o;
void main()
{
    o = vec4(palette_of(v_e.x, int(v_e.y)), 1.0);
}
