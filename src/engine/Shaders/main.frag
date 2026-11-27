#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout (location = 0) in vec3 fragColor;
layout (location = 1) in vec2 fragTexCoord;
layout (location = 2) in vec3 fragNormal;
layout (location = 3) flat in uint fragTexIndex;

layout (binding = 0) uniform sampler2D texArray[];

layout (location = 0) out vec4 outColor;

void main()
{
    vec4 texColor = texture(texArray[nonuniformEXT(fragTexIndex)], fragTexCoord);

    vec3 N = normalize(fragNormal);
    vec3 lightDir = normalize(vec3(0.5, 0.8, 0.6));
    float diff = max(dot(N, lightDir), 0.0);
    float ambient = 0.25;

    vec3 finalRgb = texColor.rgb * (ambient + diff * 0.75);
    outColor = vec4(finalRgb, texColor.a);
}