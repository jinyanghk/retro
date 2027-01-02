#version 330 core
in vec3 vDir;
out vec4 FragColor;
uniform samplerCube uSkybox;
uniform float uSkyboxExposure;
void main() {
    vec3 c = texture(uSkybox, vDir).rgb;
    c *= uSkyboxExposure;
    c = c / (c + vec3(1.0));          // Reinhard
    c = pow(c, vec3(1.0 / 2.2));      // gamma
    FragColor = vec4(c, 1.0);
}