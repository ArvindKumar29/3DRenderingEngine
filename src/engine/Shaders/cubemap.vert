#version 450

layout(location = 0) in vec3 inPos;

layout(push_constant) uniform CubemapPC
{
    mat4 viewProj;
} pc;

layout(location = 0) out vec3 outLocalPos;

void main()
{
    outLocalPos = inPos;
    vec4 clipPos = pc.viewProj * vec4(inPos, 1.0);
    gl_Position = clipPos;
}