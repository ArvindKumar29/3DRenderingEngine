#version 450

layout(push_constant) uniform GridPC
{
    mat4 viewProj;
    vec4 camPosAndSize; // xyz = cameraPos, w = gridSize
} pc;

layout(location = 0) out vec3 worldPos;
layout(location = 1) out vec3 camPosOut;

const vec2 quadOffsets[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);

void main()
{
    vec2 snappedCenter = floor(pc.camPosAndSize.xz);
    vec2 offset = quadOffsets[gl_VertexIndex] * pc.camPosAndSize.w;
    vec3 pos = vec3(snappedCenter.x + offset.x, 0.0, snappedCenter.y + offset.y);

    worldPos = pos;
    camPosOut = pc.camPosAndSize.xyz;
    gl_Position = pc.viewProj * vec4(pos, 1.0);
}