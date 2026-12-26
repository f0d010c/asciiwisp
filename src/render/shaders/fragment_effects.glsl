// Both atlas channels are sampled by the calling backend.
vec4 shadeGlyph(vec2 uv, vec2 mask, vec4 color, float kind, float glow, float brightness)
{
    float strength = kind == 6.0 ? 1.8 : kind == 5.0 ? .25 : kind > 1.5 ? 1.12 : .42;
    if (kind == 25.0)
        strength = 2.4;
    if (kind == 23.0 || kind == 24.0)
        strength = .24 + color.a * .65;
    float halo = mask.g * glow * strength;
    if (kind == 19.0)
    {
        halo += glow * mask.g * 2.5;
    }
    float opacity = clamp01(mask.r + halo) * color.a;
    vec3 rgb = clamp01(color.rgb * brightness * (0.76 + 0.38 * mask.r));
    return vec4(rgb, opacity);
}
