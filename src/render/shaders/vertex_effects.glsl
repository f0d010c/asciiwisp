// Shared animation and glyph placement for the two renderers.
void animateGlyph(
    vec3 positionGlyph,
    vec4 tint,
    vec2 kindPhase,
    vec2 corner,
    out vec4 clipPosition,
    out vec2 uv,
    out vec4 color,
    out float kind
)
{
    vec2 pos = positionGlyph.xy;
    kind = kindPhase.x;
    float phase = kindPhase.y;
    float height = clamp(0.875 - pos.y / resolution.y, 0.0, 0.8);
    if (kind > 0.5 && kind < 2.5)
    {
        float gust =
            sin(clockTime * 0.52 - pos.x / resolution.y * 5.7 + pos.y / resolution.y * 4.2) +
            0.45 * sin(clockTime * 1.1 - pos.x / resolution.y * 7.0);
        pos.x += gust * height * height * resolution.y * 0.018 * wind;
        vec2 fromMouse = pos - mousePos;
        float proximity = max(0.0, 1.0 - length(fromMouse) / (resolution.y * .14));
        pos += fromMouse * proximity * proximity * mouseStrength * 0.035 * height;
        if (kind > 1.5)
            pos.y += sin(clockTime * 1.13 + phase) * 0.55 * wind;
    }
    float motionTime = clockTime * wind;
    float normalizedY = pos.y / resolution.y;
    if (kind == 7.0)
    {
        float travel =
            sin(motionTime * 1.35 - pos.x / resolution.x * 12.0 + normalizedY * 23.0 + phase * .21);
        pos.y += travel * cell.y * (.24 + .32 * normalizedY);
        pos.x += sin(motionTime * .7 + phase) * cell.x * .14;
    }
    if (kind == 17.0)
    {
        float angle = motionTime * .014;
        vec2 center = vec2(resolution.x * .50, resolution.y * .50);
        float c = cos(angle), s = sin(angle);
        vec2 offsetFromCenter = pos - center;
        vec2 disk = vec2(
            dot(offsetFromCenter, vec2(.9781476, .2079117)),
            dot(offsetFromCenter, vec2(-.2079117, .9781476)) * 1.90
        );
        disk = rotateVector(disk, c, s);
        disk.y /= 1.90;
        pos = center + rotateVector(disk, .9781476, .2079117);
    }
    if (kind == 7.0 || kind == 17.0)
    {
        vec2 away = pos - mousePos;
        float nearMouse = max(0.0, 1.0 - length(away) / (resolution.y * .12));
        pos += away * nearMouse * nearMouse * mouseStrength * .05;
    }
    if (kind == 23.0)
    {
        float pulse = .5 + .5 * cos(phase + clockTime * 1.4);
        tint.rgb *= .79 + .38 * pulse * pulse;
    }
    if (kind == 24.0)
    {
        float sway = sin(motionTime * .38 - pos.x / resolution.y * 8.0 + normalizedY * 6.0);
        pos.x += sway * cell.x * height * .78 * wind;
        pos.y += sin(motionTime * .7 + phase) * cell.y * .05 * wind;
        tint.rgb *= .92 + .12 * sin(clockTime * .85 + phase);
    }
    if (kind == 26.0)
    {
        pos.x += sin(motionTime * .45 + phase + normalizedY * 4.0) * cell.x * .65 * wind;
        tint.a *= .72 + .28 * sin(clockTime * 1.2 + phase - normalizedY * 18.0);
    }
    if (kind == 25.0)
    {
        float speed = .025 + .012 * sin(phase);
        pos.y = mod(pos.y - motionTime * resolution.y * speed, resolution.y);
        pos.x += sin(motionTime * .55 + phase + normalizedY * 8.0) * resolution.y * .025;
        tint.a *= smoothstep(.0, .16, pos.y / resolution.y) *
                  (1.0 - smoothstep(.78, 1.0, pos.y / resolution.y));
        tint.a *= .55 + .45 * sin(clockTime * 1.3 + phase);
    }
    if (kind == 24.0 || kind == 25.0)
    {
        vec2 away = pos - mousePos;
        float proximity = max(0.0, 1.0 - length(away) / (resolution.y * .13));
        pos += away * proximity * proximity * mouseStrength * .035;
    }
    vec2 scale = cell * vec2(1.38, 1.35);
    if (kind == 23.0 || kind == 24.0)
        scale *= 1.28;
    if (kind == 22.0)
        scale = cell;
    if (kind == 19.0)
        scale *= 1.3;
    vec2 offset = (corner - 0.5) * scale;
    if (kind > 3.5 && kind < 4.5)
    {
        float c = cos(phase), s = sin(phase);
        offset = rotateVector(offset, c, s) * .91;
    }
    if (kind == 6.0)
        offset *= 1.5;
    vec2 pixel = pos + offset;
    clipPosition =
        vec4(pixel.x / resolution.x * 2.0 - 1.0, 1.0 - pixel.y / resolution.y * 2.0, 0, 1);
    float ch = clamp(positionGlyph.z - 32.0, 0.0, 95.0);
    vec2 tile = vec2(mod(ch, 16.0), floor(ch / 16.0));
    uv = (tile + mix(vec2(0.02, 0.02), vec2(0.98, 0.98), corner)) / vec2(16.0, 6.0);
    if (kind == 22.0)
        uv = corner;
    color = tint;
    if (kind > 1.5 && kind < 2.5)
    {
        color.a *= 0.93 + 0.07 * sin(clockTime * 1.1 + phase);
        color.rgb *= 0.94 + 0.12 * sin(clockTime * 0.65 + phase * 2.3);
    }
    if ((kind > 1.5 && kind < 2.5) || (kind > 3.5 && kind < 4.5))
    {
        float lum = max(color.r, max(color.g, color.b));
        color.rgb = mix(color.rgb, seasonTint * lum, seasonMix);
    }
    if ((kind > 2.5 && kind < 3.5) || kind == 19.0)
    {
        float star = sin(clockTime * (0.6 + 0.15 * sin(phase)) + phase);
        color.a *= 0.58 + 0.42 * star * star;
    }
    if (kind == 7.0)
    {
        float crest = .5 + .5 * sin(motionTime * 1.4 + phase + pos.x / resolution.x * 15.0);
        color.rgb *= .78 + .32 * crest;
    }
    if (kind == 17.0)
    {
        color.a *= .86 + .14 * abs(sin(motionTime * .7 + phase));
    }
}
