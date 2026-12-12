#version 450

layout(set = 0, binding = 0) uniform sampler2D equirectMap;

layout(location = 0) in vec3 inLocalPos;
layout(location = 0) out vec4 outColor;

const vec2 INV_ATAN = vec2(0.15915494, 0.31830989); // 1 / (2*PI), 1 / PI

vec2 sampleSphericalMap(vec3 v)
{
    vec3 dir = normalize(v);
    vec2 uv = vec2(atan(dir.z, dir.x), asin(clamp(dir.y, -1.0, 1.0)));
    uv *= INV_ATAN;
    uv += 0.5;
    return uv;
}

void main()
{
    vec2 uv = sampleSphericalMap(inLocalPos);
    vec3 envColor = texture(equirectMap, uv).rgb;
    outColor = vec4(envColor, 1.0);
}