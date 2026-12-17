#version 450

layout(set = 0, binding = 0) uniform sampler2D srcTexture;

layout(push_constant) uniform DownsamplePC
{
    vec2 srcResolution;
    float threshold;
    int mipLevel;
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

vec3 karisAverage(vec3 col)
{
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    return col / (1.0 + luma);
}

void main()
{
    vec2 srcTexelSize = 1.0 / pc.srcResolution;
    float x = srcTexelSize.x;
    float y = srcTexelSize.y;

    // 13-tap downsample (Jimenez / COD:AW)
    vec3 a = texture(srcTexture, vec2(inUV.x - 2.0 * x, inUV.y + 2.0 * y)).rgb;
    vec3 b = texture(srcTexture, vec2(inUV.x,           inUV.y + 2.0 * y)).rgb;
    vec3 c = texture(srcTexture, vec2(inUV.x + 2.0 * x, inUV.y + 2.0 * y)).rgb;

    vec3 d = texture(srcTexture, vec2(inUV.x - 2.0 * x, inUV.y)).rgb;
    vec3 e = texture(srcTexture, vec2(inUV.x,           inUV.y)).rgb;
    vec3 f = texture(srcTexture, vec2(inUV.x + 2.0 * x, inUV.y)).rgb;

    vec3 g = texture(srcTexture, vec2(inUV.x - 2.0 * x, inUV.y - 2.0 * y)).rgb;
    vec3 h = texture(srcTexture, vec2(inUV.x,           inUV.y - 2.0 * y)).rgb;
    vec3 i = texture(srcTexture, vec2(inUV.x + 2.0 * x, inUV.y - 2.0 * y)).rgb;

    vec3 j = texture(srcTexture, vec2(inUV.x - x, inUV.y + y)).rgb;
    vec3 k = texture(srcTexture, vec2(inUV.x + x, inUV.y + y)).rgb;
    vec3 l = texture(srcTexture, vec2(inUV.x - x, inUV.y - y)).rgb;
    vec3 m = texture(srcTexture, vec2(inUV.x + x, inUV.y - y)).rgb;

    vec3 result = vec3(0.0);
    if (pc.mipLevel == 0)
    {
        // Soft threshold on first mip to extract bright regions + reduce fireflies
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;

        result = karisAverage(g0) * 0.125 +
                 karisAverage(g1) * 0.125 +
                 karisAverage(g2) * 0.125 +
                 karisAverage(g3) * 0.125 +
                 karisAverage(g4) * 0.5;

        float brightness = max(result.r, max(result.g, result.b));
        float soft = max(brightness - pc.threshold, 0.0);
        result *= (soft / max(brightness, 0.0001));
    }
    else
    {
        result = e * 0.125;
        result += (a + c + g + i) * 0.03125;
        result += (b + d + f + h) * 0.0625;
        result += (j + k + l + m) * 0.125;
    }

    outColor = vec4(max(result, vec3(0.0)), 1.0);
}