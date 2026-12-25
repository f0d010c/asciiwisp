#define vec2 float2
#define vec3 float3
#define vec4 float4

cbuffer Frame : register(b0)
{
#include "frame.glsl"
};

Texture2D<float4> atlas : register(t0);
SamplerState atlasSampler : register(s0);

struct Input
{
    float3 positionGlyph : POSITION;
    float4 tint : COLOR;
    float2 kindPhase : TEXCOORD0;
};

struct Output
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation float kind : TEXCOORD1;
};

static const float2 corners[4] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1) };

float wrap(float value, float period)
{
    return value - period * floor(value / period);
}

float2 rotateVector(float2 v, float c, float s)
{
    return float2(v.x * c - v.y * s, v.x * s + v.y * c);
}

// Map the remaining shared operations to HLSL.
#define mod wrap
#define mix lerp
#define clamp01(value) saturate(value)

#include "vertex_effects.glsl"
#include "fragment_effects.glsl"

Output vertex_main(Input input, uint vertex : SV_VertexID)
{
    Output output;
    animateGlyph(
        input.positionGlyph, input.tint, input.kindPhase, corners[vertex],
        output.position, output.uv, output.color, output.kind
    );
    return output;
}

float4 pixel_main(Output input) : SV_Target
{
    float4 sampleColor = atlas.Sample(atlasSampler, input.uv);
    return input.kind == 22.0 ? sampleColor :
        shadeGlyph(input.uv, sampleColor.rg, input.color, input.kind, glow, brightness);
}
