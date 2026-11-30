#version 300 es

#extension GL_ARB_shading_language_include : enable
precision highp float;
in vec4 v_color;

#include "rounding.glsl"

layout(location = 0) out vec4 fragColor;
void main() {
    fragColor = rounding(v_color);
}
