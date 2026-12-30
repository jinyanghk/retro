#version 330 core
in vec2 vUV;
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vTangent;
in vec3 vBitangent;

out vec4 FragColor;

uniform sampler2D uTex;
uniform sampler2D uNormalMap;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uCameraPos;

uniform int   uDynLightCount;
uniform vec3  uDynLightPos[8];
uniform vec3  uDynLightColor[8];
uniform float uDynLightRadius[8];
uniform float uDynLightIntensity[8];
uniform vec3  uDynLightDir[8];
uniform float uDynLightInnerCos[8];
uniform float uDynLightOuterCos[8];

void main() {
    vec3 albedo = texture(uTex, vUV).rgb;

    vec3 normalTex = texture(uNormalMap, vUV).xyz;
    vec3 tangentNormal = normalTex * 2.0 - 1.0;

    vec3 N = normalize(vNormal);
    vec3 T = normalize(vTangent);
    vec3 B = normalize(vBitangent);
    mat3 TBN = mat3(T, B, N);
    vec3 worldNormal = normalize(TBN * tangentNormal);

    vec3 L = normalize(-uSunDir);
    float NdotL = max(dot(worldNormal, L), 0.0);

    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(worldNormal, H), 0.0), 32.0) * 0.2;

    vec3 color = albedo * (uAmbient + uSunColor * NdotL) + vec3(spec);

    // 动态点光（含 Lambert 朝向）
    for (int i = 0; i < uDynLightCount; ++i) {
        vec3 toLight = uDynLightPos[i] - vWorldPos;
        float d = length(toLight);
        float att = clamp(1.0 - d / max(uDynLightRadius[i], 1.0), 0.0, 1.0);
        att = att * att;
        vec3 Ld = (d > 0.0001) ? (toLight / d) : vec3(0.0, 1.0, 0.0);
        float ndl = max(dot(worldNormal, Ld), 0.0);
        // 加一点环境侧（背光也有微弱照亮），避免背面全黑
        float wrap = ndl * 0.85 + 0.15;
        color += albedo * uDynLightColor[i] * att * uDynLightIntensity[i] * wrap * 0.5;

        vec3 toLight = uDynLightPos[i] - vWorldPos;
        float d = length(toLight);
        float att = clamp(1.0 - d / max(uDynLightRadius[i], 1.0), 0.0, 1.0);
        att = att * att;
        vec3 Ld = (d > 0.0001) ? (toLight / d) : vec3(0.0, 1.0, 0.0);

        float spotCos = dot(-Ld, normalize(uDynLightDir[i]));
        float spotFactor = (uDynLightOuterCos[i] <= -1.0)
            ? 1.0
            : smoothstep(uDynLightOuterCos[i], uDynLightInnerCos[i], spotCos);
        att *= spotFactor;

    }

    FragColor = vec4(color, 1.0);
}