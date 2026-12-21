// Both atlas channels are sampled by the calling backend.
vec4 shadeGlyph(vec2 mask, vec4 color, float kind, float glow, float brightness)
{
    float strength = kind == 6.0    ? 1.8
                     : kind == 5.0  ? 0.25
                     : kind == 8.0  ? 0.45
                     : kind == 16.0 ? 0.46
                     : kind == 15.0 ? 1.9
                     : kind > 1.5   ? 1.12
                                    : 0.42;
    float halo = mask.g * glow * strength;
    float opacity = clamp01(mask.r + halo) * color.a;
    vec3 rgb = clamp01(color.rgb * brightness * (0.76 + 0.38 * mask.r));
    return vec4(rgb, opacity);
}
