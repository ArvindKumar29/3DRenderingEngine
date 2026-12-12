#version 450

layout(set = 0, binding = 0) uniform samplerCube envCubemap;

layout(location = 0) in vec3 inLocalPos;
layout(location = 0) out vec4 outColor;

void main()
{
    vec3 dir = normalize(inLocalPos);
    vec3 envColor = texture(envCubemap, dir).rgb;
    outColor = vec4(envColor, 1.0);
}