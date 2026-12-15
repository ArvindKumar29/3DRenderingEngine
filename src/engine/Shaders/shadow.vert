#version 450

layout(location = 0) in vec3 inPos;

layout(push_constant) uniform ShadowPC
{
    mat4 lightSpaceModel;
} pc;

void main()
{
    gl_Position = pc.lightSpaceModel * vec4(inPos, 1.0);
}