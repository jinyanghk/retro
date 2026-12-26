#version 330 core
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTex;
out vec4 FragColor;
void main() {
    vec4 t = texture(uTex, vUV);
    FragColor = vec4(vColor.rgb, vColor.a * t.a);
}