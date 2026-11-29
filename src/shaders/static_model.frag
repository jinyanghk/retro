#version 330 core
out vec4 FragColor;

in vec2 vUV;
in vec3 vNormal;

uniform sampler2D uTex;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbient;

void main() {
    // 采样贴图
    vec4 texColor = texture(uTex, vUV);
    
    // 基础光照计算
    vec3 norm = normalize(vNormal);
    float diff = max(dot(norm, -uLightDir), 0.0);
    vec3 diffuse = diff * uLightColor;
    
    // 最终颜色 = 贴图颜色 * (环境光 + 漫反射)
    vec3 result = texColor.rgb * (uAmbient + diffuse);
    
    FragColor = vec4(result, texColor.a);
}