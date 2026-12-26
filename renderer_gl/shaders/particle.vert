#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aCorner;
layout(location=2) in vec2 aUV;
layout(location=3) in vec4 aColor;
layout(location=4) in float aSize;

uniform mat4 uView;
uniform mat4 uProj;

out vec2 vUV;
out vec4 vColor;

void main() {
    vec4 viewPos = uView * vec4(aPos, 1.0);
    viewPos.xy += aCorner * aSize;
    gl_Position = uProj * viewPos;
    vUV = aUV;
    vColor = aColor;
}