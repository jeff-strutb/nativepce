#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) out vec4 o;
void main()
{
    o = vec4(palette(uint(u.i[1].x)), 1.0);
}
