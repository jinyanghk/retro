#version 330 core
in vec2 vUV;
in vec3 vNormal;
in vec3 vWorldPos;
out vec4 FragColor;

uniform sampler2D uTex;
uniform vec3 uFakeLightDir; // Base fill light so the weapon always keeps depth

// Dynamic lights (8 max, matching game_map.frag & entity_model.frag)
uniform vec3  uDynLightPos[16];
uniform vec3  uDynLightColor[16];
uniform float uDynLightRadius[16];
uniform float uDynLightIntensity[16];
uniform int   uDynLightCount;
uniform vec3  uDynLightDir[16];
uniform float uDynLightInnerCos[16];
uniform float uDynLightOuterCos[16];


void main() {
    vec3 N = normalize(vNormal);

    // Base view-space fill light
    float diff = max(dot(N, normalize(uFakeLightDir)), 0.0);
    vec3 light = vec3(0.4) + vec3(0.6) * diff;

    // Accumulate nearby dynamic point lights in world space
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

        float ndl = max(dot(N, Ld), 0.0);
        float wrap = ndl * 0.85 + 0.15;
        light += uDynLightColor[i] * att * uDynLightIntensity[i] * wrap * 0.65;
    }

    vec4 texColor = texture(uTex, vUV);
    FragColor = vec4(texColor.rgb * light, texColor.a);
}
