#version 330 core
in vec2 vUV;
in vec3 vNormal;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec3 uFakeLightDir; // 用一个来自相机方向的假光

void main() {
    // 简单的假光照，让枪有立体感（不至于全黑）
    float diff = max(dot(normalize(vNormal), normalize(uFakeLightDir)), 0.0);
    vec3 light = vec3(0.4) + vec3(0.6) * diff; 
    
    // 采样贴图
    vec4 texColor = texture(uTex, vUV);
    FragColor = vec4(texColor.rgb * light, texColor.a);
}