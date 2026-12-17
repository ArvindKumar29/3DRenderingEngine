#version 450

layout(set = 0, binding = 0) uniform sampler2D hdrColorMap;
layout(set = 0, binding = 1) uniform sampler2D bloomMap;

layout(push_constant) uniform TonemapPC
{
    float exposure;
    float bloomStrength;
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

vec3 acesToneMap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec3 hdrColor = texture(hdrColorMap, inUV).rgb;
    vec3 bloomColor = texture(bloomMap, inUV).rgb;
    vec3 combined = (hdrColor + bloomColor * pc.bloomStrength) * pc.exposure;
    vec3 mapped = acesToneMap(combined);
    outColor = vec4(mapped, 1.0);
}