#version 330 core
in vec3 vNormal;
in vec3 vWorldPos;
in vec3 vColor;
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform int uAlphaTest;

uniform int   uDynLightCount;
uniform vec3  uDynLightPos[8];
uniform vec3  uDynLightColor[8];
uniform float uDynLightRadius[8];
uniform float uDynLightIntensity[8];
uniform vec3  uDynLightDir[8];
uniform float uDynLightInnerCos[8];
uniform float uDynLightOuterCos[8];

void main() {
    vec4 texColor = texture(uTex, vUV);
    if (uAlphaTest == 1) {
        if (texColor.a < 0.1) discard;
    }

    vec3 bakedLight = max(vColor, vec3(0.3));
    vec3 lit = texColor.rgb * bakedLight;

    // 动态点光
    for (int i = 0; i < uDynLightCount; ++i) {
        float d = length(vWorldPos - uDynLightPos[i]);
        float att = clamp(1.0 - d / max(uDynLightRadius[i], 1.0), 0.0, 1.0);
        att = att * att;
        lit += texColor.rgb * uDynLightColor[i] * att * uDynLightIntensity[i] * 0.5;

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

    FragColor = vec4(lit, 1.0);
}