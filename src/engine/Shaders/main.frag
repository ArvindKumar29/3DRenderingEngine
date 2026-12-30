#version 450
#extension GL_EXT_nonuniform_qualifier : require

const float PI = 3.14159265359;
const float MAX_REFLECTION_LOD = 4.0; // matches 5 mip levels (0..4)

const uint FLAG_IBL_ENABLED        = 1u << 0;
const uint FLAG_SHADOWS_ENABLED    = 1u << 1;
const uint FLAG_NORMAL_MAP_ENABLED = 1u << 2;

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

// Matches VKRENDERER::SceneUBO in vlk.h (std140)
layout(set = 0, binding = 1) uniform SceneUBO
{
    mat4 view;
    mat4 proj;
    mat4 cascadeMatrices[4];
    vec4 cascadeSplits;
    vec3 cameraPos;
    float exposure;
    vec3 lightDir;
    float iblIntensity;
    uint featureFlags;
    uint debugViewMode;
    float bloomStrength;
    uint cascadeDebug;
} scene;

layout(set = 0, binding = 2) readonly buffer MaterialBuffer
{
    MaterialData materials[];
} materialBuf;

layout(set = 0, binding = 3) uniform samplerCube irradianceMap;
layout(set = 0, binding = 4) uniform samplerCube prefilterMap;
layout(set = 0, binding = 5) uniform sampler2D brdfLUT;
layout(set = 0, binding = 6) uniform sampler2DArray shadowMap;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragNormal;
layout(location = 3) flat in uint fragMaterialIndex;
layout(location = 4) in vec3 fragWorldPos;

layout(location = 0) out vec4 outColor;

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

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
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

int selectCascadeIndex(float viewDepth)
{
    if (viewDepth < scene.cascadeSplits.x) return 0;
    if (viewDepth < scene.cascadeSplits.y) return 1;
    if (viewDepth < scene.cascadeSplits.z) return 2;
    return 3;
}

vec3 cascadeDebugColor(int cascadeIdx)
{
    if (cascadeIdx == 0) return vec3(1.0, 0.2, 0.2); // Red
    if (cascadeIdx == 1) return vec3(0.2, 1.0, 0.2); // Green
    if (cascadeIdx == 2) return vec3(0.2, 0.4, 1.0); // Blue
    return vec3(1.0, 1.0, 0.2);                  // Yellow
}

float computeShadowCSM(vec3 worldPos, float viewDepth, vec3 N, vec3 L, out int outCascade)
{
    int cascadeIdx = selectCascadeIndex(viewDepth);
    outCascade = cascadeIdx;

    vec4 lightSpacePos = scene.cascadeMatrices[cascadeIdx] * vec4(worldPos, 1.0);
    vec3 projCoords = lightSpacePos.xyz / max(lightSpacePos.w, 0.0001);
    projCoords.xy = projCoords.xy * 0.5 + 0.5;

    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0 ||
        projCoords.z > 1.0 || projCoords.z < 0.0)
    {
        return 1.0;
    }

    float biasScale = 1.0 + float(cascadeIdx) * 0.25;
    float bias = max(0.00015 * biasScale * (1.0 - dot(N, L)), 0.00002);

    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0).xy);
    float shadow = 0.0;

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            vec2 sampleUV = projCoords.xy + vec2(x, y) * texelSize;
            float pcfDepth = texture(shadowMap, vec3(sampleUV, float(cascadeIdx))).r;
            shadow += (projCoords.z - bias > pcfDepth) ? 0.0 : 1.0;
        }
    }

    return shadow / 9.0;
}

void main()
{
    MaterialData mat = materialBuf.materials[fragMaterialIndex];

    vec4 baseSample = texture(texArray[nonuniformEXT(mat.albedoTexIndex)], fragTexCoord);
    vec3 albedo = baseSample.rgb * mat.baseColorFactor.rgb;
    float alpha = baseSample.a * mat.baseColorFactor.a;

    vec4 mrSample = texture(texArray[nonuniformEXT(mat.mrTexIndex)], fragTexCoord);
    float metallic = clamp(mat.metallicFactor * mrSample.b, 0.0, 1.0);
    float roughness = clamp(mat.roughnessFactor * mrSample.g, 0.04, 1.0);

    vec3 N = normalize(fragNormal);
    if ((scene.featureFlags & FLAG_NORMAL_MAP_ENABLED) != 0u)
    {
        vec3 normalMapSample = texture(texArray[nonuniformEXT(mat.normalTexIndex)], fragTexCoord).rgb;
        if (length(normalMapSample) > 0.001)
        {
            N = perturbNormal(N, fragWorldPos, fragTexCoord, normalMapSample, mat.normalScale);
        }
    }

    if (scene.debugViewMode == 1u)
    {
        outColor = vec4(albedo, alpha);
        return;
    }
    if (scene.debugViewMode == 2u)
    {
        outColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    }
    if (scene.debugViewMode == 3u)
    {
        outColor = vec4(vec3(roughness), 1.0);
        return;
    }
    if (scene.debugViewMode == 4u)
    {
        outColor = vec4(vec3(metallic), 1.0);
        return;
    }

    vec3 V = normalize(scene.cameraPos - fragWorldPos);
    float NdotV = max(dot(N, V), 0.0);

    vec3 L = length(scene.lightDir) > 0.0001 ? normalize(scene.lightDir) : normalize(vec3(0.5, 1.0, 0.3));
    vec3 H = normalize(V + L);

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 specularDirect = (NDF * G * F) / (4.0 * NdotV * max(dot(N, L), 0.0) + 0.0001);
    vec3 kD_direct = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    vec3 radiance = vec3(1.5);
    vec3 Lo = (kD_direct * albedo / PI + specularDirect) * radiance * NdotL;

    vec3 ambientIBL = vec3(0.0);
    if ((scene.featureFlags & FLAG_IBL_ENABLED) != 0u)
    {
        vec3 F_ibl = fresnelSchlickRoughness(NdotV, F0, roughness);
        vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metallic);

        vec3 irradiance = texture(irradianceMap, N).rgb;
        vec3 diffuseIBL = irradiance * albedo;

        vec3 R = reflect(-V, N);
        float lod = roughness * roughness * MAX_REFLECTION_LOD;
        vec3 prefilteredColor = textureLod(prefilterMap, R, lod).rgb;
        vec2 brdf = texture(brdfLUT, vec2(NdotV, roughness)).rg;
        vec3 specularIBL = prefilteredColor * (F_ibl * brdf.x + brdf.y);

        float ao = mix(1.0, mrSample.r, mat.aoStrength);
        ambientIBL = (kD_ibl * diffuseIBL + specularIBL) * ao * scene.iblIntensity;
    }

    vec3 emissive = texture(texArray[nonuniformEXT(mat.emissiveTexIndex)], fragTexCoord).rgb * mat.emissiveFactor;

    float shadowFactor = 1.0;
    int cascadeIdx = 0;
    if ((scene.featureFlags & FLAG_SHADOWS_ENABLED) != 0u)
    {
        float viewDepth = abs((scene.view * vec4(fragWorldPos, 1.0)).z);
        float shadow = computeShadowCSM(fragWorldPos, viewDepth, N, L, cascadeIdx);
        shadowFactor = mix(0.25, 1.0, shadow);
    }

    vec3 color = (Lo + ambientIBL * shadowFactor) * shadowFactor + emissive;
    if (scene.cascadeDebug != 0u)
    {
        color = mix(color, cascadeDebugColor(cascadeIdx), 0.35);
    }
    outColor = vec4(color, alpha);
}