// Both atlas channels are sampled by the calling backend.
vec4 shadeGlyph(vec2 uv, vec2 mask, vec4 color, float kind, float glow, float brightness)
{
    if (kind == 20.0 || kind == 21.0)
    {
        vec2 delta = uv - 0.5;
        float falloff = max(0.0, 1.0 - 4.0 * dot(delta, delta));
        float strength = kind == 20.0 ? 0.22 : 0.27;
        return vec4(color.rgb, clamp01(color.a * glow * strength * falloff * falloff));
    }
    float strength = kind == 6.0    ? 1.8
                     : kind == 5.0  ? 0.25
                     : kind == 8.0  ? 0.45
                     : kind == 16.0 ? 0.46
                     : kind == 15.0 ? 1.9
                     : kind > 1.5   ? 1.12
                                    : 0.42;
    if (kind == 25.0)
        strength = 2.4;
    if (kind == 23.0 || kind == 24.0)
        strength = .24 + color.a * .65;
    float halo = mask.g * glow * strength;
    if (kind == 18.0 || kind == 19.0)
    {
        halo += glow * mask.g * (kind == 18.0 ? 1.5 : 2.5);
    }
    float opacity = clamp01(mask.r + halo) * color.a;
    vec3 rgb = clamp01(color.rgb * brightness * (0.76 + 0.38 * mask.r));
    return vec4(rgb, opacity);
}
