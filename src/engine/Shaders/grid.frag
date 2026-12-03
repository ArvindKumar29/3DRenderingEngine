#version 450

layout(location = 0) in vec3 worldPos;
layout(location = 1) in vec3 camPosOut;

layout(location = 0) out vec4 outColor;

float gridLine(vec2 coord, float scale, float lineWidth)
{
    vec2 scaled = coord / scale;
    vec2 derivative = fwidth(scaled);
    vec2 grid = abs(fract(scaled - 0.5) - 0.5) / max(derivative, vec2(0.0001));
    float line = min(grid.x, grid.y);
    return 1.0 - smoothstep(0.0, lineWidth, line);
}

void main()
{
    // Minor (1m) and major (10m) grid lines
    float minor = gridLine(worldPos.xz, 1.0, 1.2);
    float major = gridLine(worldPos.xz, 10.0, 1.6);

    // Distance fade so grid disappears smoothly into horizon
    float dist = length(worldPos.xz - camPosOut.xz);
    float fade = 1.0 - smoothstep(15.0, 80.0, dist);

    // Subtle axis highlights (X = red-ish, Z = blue-ish)
    float axisX = 1.0 - smoothstep(0.0, 0.06, abs(worldPos.z));
    float axisZ = 1.0 - smoothstep(0.0, 0.06, abs(worldPos.x));

    vec3 baseCol = vec3(0.28, 0.30, 0.34);
    if (major > 0.01) baseCol = vec3(0.45, 0.48, 0.55);
    if (axisX > 0.01) baseCol = mix(baseCol, vec3(0.85, 0.25, 0.25), axisX * 0.7);
    if (axisZ > 0.01) baseCol = mix(baseCol, vec3(0.25, 0.45, 0.90), axisZ * 0.7);

    float intensity = clamp(max(minor * 0.35, major * 0.7) + max(axisX, axisZ) * 0.5, 0.0, 1.0);
    float alpha = intensity * fade;

    if (alpha <= 0.005)
        discard;

    outColor = vec4(baseCol, alpha);
}