#version 330 core
in vec3 vNormal;
in vec3 vWorldPos;
in vec3 vColor;
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform int uAlphaTest;

uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;

uniform int   uDynLightCount;
uniform vec3  uDynLightPos[16];
uniform vec3  uDynLightColor[16];
uniform float uDynLightRadius[16];
uniform float uDynLightIntensity[16];
uniform vec3  uDynLightDir[16];
uniform float uDynLightInnerCos[16];
uniform float uDynLightOuterCos[16];

void main() {
    vec4 texColor = texture(uTex, vUV);
    if (uAlphaTest == 1) {
        if (texColor.a < 0.1) discard;
    }

    vec3 bakedLight = max(vColor, vec3(0.3));

    vec3 N = normalize(vNormal);
    vec3 L = normalize(-uSunDir);          // 光方向 = -太阳方向
    float NdotL = max(dot(N, L), 0.0);
    vec3 envLight = uAmbient + uSunColor * NdotL;

    // 保留一点 bakedLight，避免完全失去顶点烘焙光
    vec3 lit = texColor.rgb * (bakedLight * 0.5 + envLight);

    // 动态点光
    for (int i = 0; i < uDynLightCount; ++i) {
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

        lit += texColor.rgb * uDynLightColor[i] * att * uDynLightIntensity[i] * 0.5;
    }

    FragColor = vec4(lit, 1.0);
}