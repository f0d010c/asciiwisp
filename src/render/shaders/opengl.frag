#version 330 core
in vec2 uv;
in vec4 color;
flat in float kind;
out vec4 FragColor;
uniform sampler2D atlas;
layout(std140) uniform Frame
{
#include "frame.glsl"
};

#define clamp01(value) clamp(value, 0.0, 1.0)

#include "fragment_effects.glsl"

void main()
{
    FragColor = shadeGlyph(uv, texture(atlas, uv).rg, color, kind, glow, brightness);
}
