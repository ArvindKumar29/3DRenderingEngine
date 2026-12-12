#version 450

layout(set = 0, binding = 1) uniform SceneUBO
{
    mat4 view;
    mat4 proj;
    vec4 cameraPos;
} scene;

layout(push_constant) uniform PC
{
    mat4 model;
    uint materialIndex;
} pc;

layout (location = 0) out vec3 fragColor;
layout (location = 1) out vec2 fragTexCoord;
layout (location = 2) out vec3 fragNormal;
layout (location = 3) flat out uint fragMaterialIndex;
layout (location = 4) out vec3 fragWorldPos;

layout (location = 0) in vec3 inPosition;
layout (location = 1) in vec3 inColor;
layout (location = 2) in vec2 inTexCoord;
layout (location = 3) in vec3 inNormal;

void main()
{
    vec4 worldPos = pc.model * vec4(inPosition, 1.0);
    gl_Position = scene.proj * scene.view * worldPos;
    fragWorldPos = worldPos.xyz;
    fragColor = inColor;
    fragTexCoord = inTexCoord;
    fragNormal = mat3(transpose(inverse(pc.model))) * inNormal;
    fragMaterialIndex = pc.materialIndex;
}