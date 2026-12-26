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
    if ((kind > 0.5 && kind < 2.5) || kind == 18.0 || kind == 21.0)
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
    if (kind == 8.0)
    {
        float speed = .48 + .35 * (.5 + .5 * sin(phase));
        pos.y = mod(pos.y + motionTime * resolution.y * speed, resolution.y);
        pos.x = mod(pos.x - motionTime * resolution.y * (.025 + .015 * sin(phase)), resolution.x);
    }
    if (kind == 10.0 || kind == 16.0)
    {
        pos.x += sin(motionTime * .17 + pos.y / resolution.y * 5.7 + phase * .38) * cell.x * 1.20;
        pos.y += sin(motionTime * .13 + phase + pos.x / resolution.x * 4.4) * cell.y * .60;
    }
    if (kind == 12.0)
    {
        pos.y = resolution.y * .14 + mod(pos.y - resolution.y * .14 -
                                             motionTime * resolution.y * (.052 + .02 * sin(phase)),
                                         resolution.y * .70);
        pos.x += sin(motionTime * .78 + phase + pos.y / resolution.y * 8.0) * resolution.y * .045;
    }
    if (kind == 13.0)
    {
        float ribbon = sin(motionTime * .36 - pos.x / resolution.x * 8.0 + phase * .16) +
                       .40 * sin(motionTime * .68 + pos.x / resolution.x * 17.0);
        pos.y += ribbon * resolution.y * .016;
        pos.x += sin(motionTime * .19 + pos.y / resolution.y * 4.6) * cell.x * .9;
    }
    if (kind == 14.0)
        pos.x += sin(motionTime * 1.3 + phase) * cell.x * .22;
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
    if (kind == 7.0 || kind == 10.0 || kind == 13.0 || kind == 17.0)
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
    if (kind == 20.0 || kind == 21.0)
        scale = vec2(cell.y, cell.y) * (kind == 20.0 ? 3.4 : 3.2);
    if (kind == 8.0)
        scale *= vec2(.90, 1.55);
    vec2 offset = (corner - 0.5) * scale;
    if (kind > 3.5 && kind < 4.5)
    {
        float c = cos(phase), s = sin(phase);
        offset = rotateVector(offset, c, s) * .91;
    }
    if (kind == 6.0 || kind == 12.0)
        offset *= 1.5;
    vec2 pixel = pos + offset;
    clipPosition =
        vec4(pixel.x / resolution.x * 2.0 - 1.0, 1.0 - pixel.y / resolution.y * 2.0, 0, 1);
    float ch = clamp(positionGlyph.z - 32.0, 0.0, 95.0);
    vec2 tile = vec2(mod(ch, 16.0), floor(ch / 16.0));
    uv = (tile + mix(vec2(0.02, 0.02), vec2(0.98, 0.98), corner)) / vec2(16.0, 6.0);
    if (kind == 20.0 || kind == 21.0 || kind == 22.0)
        uv = corner;
    color = tint;
    if ((kind > 1.5 && kind < 2.5) || kind == 18.0 || kind == 21.0)
    {
        color.a *= 0.93 + 0.07 * sin(clockTime * 1.1 + phase);
        color.rgb *= 0.94 + 0.12 * sin(clockTime * 0.65 + phase * 2.3);
    }
    if ((kind > 1.5 && kind < 2.5) || (kind > 3.5 && kind < 4.5))
    {
        float lum = max(color.r, max(color.g, color.b));
        color.rgb = mix(color.rgb, seasonTint * lum, seasonMix);
    }
    if ((kind > 2.5 && kind < 3.5) || kind == 19.0 || kind == 20.0)
    {
        float star = sin(clockTime * (0.6 + 0.15 * sin(phase)) + phase);
        color.a *= 0.58 + 0.42 * star * star;
    }
    if (kind == 7.0)
    {
        float crest = .5 + .5 * sin(motionTime * 1.4 + phase + pos.x / resolution.x * 15.0);
        color.rgb *= .78 + .32 * crest;
    }
    if (kind == 8.0)
    {
        color.a *= .78 + .22 * sin(motionTime + phase);
    }
    if (kind == 9.0)
    {
        color.a *= .84 + .16 * abs(sin(clockTime * .67 + phase));
    }
    if (kind == 10.0 || kind == 16.0)
    {
        color.a *= .82 + .18 * sin(motionTime * .32 + phase);
    }
    if (kind == 11.0)
    {
        float heat = .66 + .34 * sin(motionTime * 2.7 - normalizedY * 21.0 + phase * .17);
        color.rgb *= .78 + .32 * heat;
        color.a *= .87 + .13 * heat;
    }
    if (kind == 12.0)
    {
        float y = pos.y / resolution.y;
        color.a *= smoothstep(.14, .28, y) * (1.0 - smoothstep(.72, .84, y));
        color.a *= .68 + .32 * abs(sin(clockTime * 2.3 + phase));
    }
    if (kind == 13.0)
    {
        float pulse =
            .5 + .5 * sin(motionTime * .55 - pos.x / resolution.x * 10.0 + normalizedY * 8.0);
        color.rgb *= .84 + .25 * pulse;
        color.a *= .72 + .28 * pulse;
    }
    if (kind == 14.0)
        color.a *= .71 + .29 * abs(sin(motionTime * 1.5 + phase));
    if (kind == 15.0)
    {
        float flash = pow(max(0.0, sin(motionTime * .43 + .9)), 64.0);
        color.a *= flash;
    }
    if (kind == 17.0)
    {
        color.a *= .86 + .14 * abs(sin(motionTime * .7 + phase));
    }
}
