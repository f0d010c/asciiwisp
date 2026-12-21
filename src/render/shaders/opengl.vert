#version 330 core
layout(location = 0) in vec3 positionGlyph;
layout(location = 1) in vec4 tint;
layout(location = 2) in vec2 kindPhase;
layout(std140) uniform Frame
{
#include "frame.glsl"
};
out vec2 uv;
out vec4 color;
flat out float kind;
const vec2 corners[4] = vec2[4](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 1));

vec2 rotateVector(vec2 v, float c, float s)
{
    return mat2(c, s, -s, c) * v;
}

#include "vertex_effects.glsl"

void main()
{
    animateGlyph(positionGlyph, tint, kindPhase, corners[gl_VertexID], gl_Position, uv, color, kind);
}
