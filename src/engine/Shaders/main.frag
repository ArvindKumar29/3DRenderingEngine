#version 450
#extension GL_EXT_nonuniform_qualifier : require

const float PI = 3.14159265359;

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
layout (location = 4) in vec3 fragWorldPos;

layout (location = 0) out vec4 outColor;

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
    return a2 / max(denom, 0.000001);
}

float geometrySchlickGGX(float NdotX, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotX / max(NdotX * (1.0 - k) + k, 0.000001);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 perturbNormal(vec3 N, vec3 pos, vec2 uv, vec3 mapNormal, float scale)
{
    vec3 dp1 = dFdx(pos);
    vec3 dp2 = dFdy(pos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    float invMax = inversesqrt(max(dot(T, T), dot(B, B)));
    mat3 TBN = mat3(T * invMax, B * invMax, N);

    vec3 n = mapNormal * 2.0 - 1.0;
    n.xy *= scale;
    return normalize(TBN * normalize(n));
}

void main()
{
    MaterialData mat = materialBuf.materials[fragMaterialIndex];

    vec4 baseSample = texture(texArray[nonuniformEXT(mat.albedoTexIndex)], fragTexCoord);
    vec4 albedo = baseSample * mat.baseColorFactor;

    vec4 mrSample = texture(texArray[nonuniformEXT(mat.mrTexIndex)], fragTexCoord);
    float metallic = clamp(mat.metallicFactor * mrSample.b, 0.0, 1.0);
    float roughness = clamp(mat.roughnessFactor * mrSample.g, 0.04, 1.0);

    vec3 normalMapSample = texture(texArray[nonuniformEXT(mat.normalTexIndex)], fragTexCoord).rgb;
    vec3 N = normalize(fragNormal);
    if (length(normalMapSample) > 0.001)
    {
        N = perturbNormal(N, fragWorldPos, fragTexCoord, normalMapSample, mat.normalScale);
    }

    vec3 V = normalize(scene.cameraPos.xyz - fragWorldPos);
    vec3 L = normalize(vec3(0.5, 1.0, 0.3));
    vec3 H = normalize(V + L);

    vec3 F0 = mix(vec3(0.04), albedo.rgb, metallic);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

    float NdotL = max(dot(N, L), 0.0);
    vec3 radiance = vec3(3.0);

    vec3 ambient = vec3(0.03) * albedo.rgb;
    vec3 emissive = texture(texArray[nonuniformEXT(mat.emissiveTexIndex)], fragTexCoord).rgb * mat.emissiveFactor;

    vec3 Lo = (kD * albedo.rgb / PI + specular) * radiance * NdotL + ambient + emissive;
    outColor = vec4(Lo, albedo.a);
}