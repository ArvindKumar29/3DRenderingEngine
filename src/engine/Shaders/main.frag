#version 450
#extension GL_EXT_nonuniform_qualifier : require

struct MaterialData
{
    vec4 baseColorFactor;
    float metallicFactor;
    float roughnessFactor;
    uint albedoTexIndex;
    uint normalTexIndex;
    uint mrTexIndex;
    uint emissiveTexIndex;
    float normalScale;
    float aoStrength;
    vec3 emissiveFactor;
    float pad0;
};

layout(set = 0, binding = 0) uniform sampler2D texArray[];

layout(set = 0, binding = 1) uniform SceneUBO
{
    mat4 view;
    mat4 proj;
    vec4 cameraPos;
} scene;

layout(set = 0, binding = 2) readonly buffer MaterialBuffer
{
    MaterialData materials[];
} materialBuf;

layout (location = 0) in vec3 fragColor;
layout (location = 1) in vec2 fragTexCoord;
layout (location = 2) in vec3 fragNormal;
layout (location = 3) flat in uint fragMaterialIndex;

layout (location = 0) out vec4 outColor;

void main()
{
    MaterialData mat = materialBuf.materials[fragMaterialIndex];

    vec4 texSample = texture(texArray[nonuniformEXT(mat.albedoTexIndex)], fragTexCoord);
    vec4 albedo = texSample * mat.baseColorFactor;

    vec3 N = normalize(fragNormal);
    vec3 L = normalize(vec3(0.5, 1.0, 0.3));
    float diff = max(dot(N, L), 0.15);

    vec3 litColor = albedo.rgb * diff;
    outColor = vec4(litColor, albedo.a);
}