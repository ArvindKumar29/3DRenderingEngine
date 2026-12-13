#version 450

layout(set = 0, binding = 0) uniform samplerCube envCubemap;

layout(location = 0) in vec3 inLocalPos;
layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

void main()
{
    vec3 N = normalize(inLocalPos);

    vec3 up = vec3(0.0, 1.0, 0.0);
    if (abs(N.y) > 0.999)
        up = vec3(0.0, 0.0, 1.0);

    vec3 right = normalize(cross(up, N));
    up = normalize(cross(N, right));

    vec3 irradiance = vec3(0.0);
    float sampleDelta = 0.025;
    float nrSamples = 0.0;

    for (float phi = 0.0; phi < 2.0 * PI; phi += sampleDelta)
    {
        for (float theta = 0.0; theta < 0.5 * PI; theta += sampleDelta)
        {
            // Tangent-space sample direction (hemisphere)
            vec3 tangentSample = vec3(
                sin(theta) * cos(phi),
                sin(theta) * sin(phi),
                cos(theta)
            );

            // Tangent to world space
            vec3 sampleVec = tangentSample.x * right + tangentSample.y * up + tangentSample.z * N;

            irradiance += texture(envCubemap, normalize(sampleVec)).rgb * cos(theta) * sin(theta);
            nrSamples += 1.0;
        }
    }

    irradiance = PI * irradiance * (1.0 / max(nrSamples, 1.0));
    outColor = vec4(irradiance, 1.0);
}