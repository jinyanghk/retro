#pragma once
static const char* kWorldHlsl = R"HLSL(
cbuffer PerFrame : register(b0) {
    float4x4 uMVP;
    float4x4 uModel;
    int uAlphaTest;
    int _pad[3];
};
Texture2D    uTex        : register(t0);
SamplerState uTexSampler : register(s0);
struct VSInput {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float3 color  : COLOR;
    float2 uv     : TEXCOORD0;
};
struct VSOutput {
    float4 svPos    : SV_Position;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};
VSOutput VS(VSInput input) {
    VSOutput o;
    float4 worldPos = mul(uModel, float4(input.pos, 1.0));
    o.worldPos = worldPos.xyz;
    o.svPos    = mul(uMVP, float4(input.pos, 1.0));
    o.normal   = mul((float3x3)uModel, input.normal);
    o.color    = input.color;
    o.uv       = input.uv;
    return o;
}
float4 PS(VSOutput input) : SV_Target {
    float4 texColor = uTex.Sample(uTexSampler, input.uv);
    if (uAlphaTest == 1 && texColor.a < 0.1) discard;
    float3 bakedLight = max(input.color, float3(0.3, 0.3, 0.3));
    return float4(texColor.rgb * bakedLight, 1.0);
}
)HLSL";