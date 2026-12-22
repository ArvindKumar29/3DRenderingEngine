#version 450

layout(set = 0, binding = 0) uniform sampler2D hdrColorMap;
layout(set = 0, binding = 1) uniform sampler2D bloomMap;

layout(push_constant) uniform TonemapPC
{
    float exposure;
    float bloomStrength;
    uint flags; // bit 0: enableBloom, bit 1: applyGamma (if swapchain isn't sRGB)
    uint _pad;
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

const uint FLAG_BLOOM_ENABLED = 1u << 0;
const uint FLAG_GAMMA_ENCODE  = 1u << 1;

vec3 acesToneMap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 linearToSrgb(vec3 c)
{
    vec3 cutoff = step(vec3(0.0031308), c);
    vec3 higher = 1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    vec3 lower  = c * 12.92;
    return mix(lower, higher, cutoff);
}

void main()
{
    vec3 hdrColor = texture(hdrColorMap, inUV).rgb;

    vec3 bloomColor = vec3(0.0);
    if ((pc.flags & FLAG_BLOOM_ENABLED) != 0u)
    {
        bloomColor = texture(bloomMap, inUV).rgb * pc.bloomStrength;
    }

    vec3 combined = (hdrColor + bloomColor) * max(pc.exposure, 0.0);
    vec3 mapped = acesToneMap(combined);

    if ((pc.flags & FLAG_GAMMA_ENCODE) != 0u)
    {
        mapped = linearToSrgb(mapped);
    }

    outColor = vec4(mapped, 1.0);
}