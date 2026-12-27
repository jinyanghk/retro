// renderer_dx11/shaders/particle.hlsl
cbuffer CB : register(b0) {
    float4x4 uView;
    float4x4 uProj;
};

struct VSInput {
    float3 pos    : POSITION;
    float2 corner : TEXCOORD0;
    float2 uv     : TEXCOORD1;
    float4 color  : COLOR;
    float  size   : TEXCOORD2;
};

struct VSOutput {
    float4 svPos : SV_Position;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;
};

VSOutput VS(VSInput input) {
    VSOutput o;
    float4 viewPos = mul(uView, float4(input.pos, 1.0));
    viewPos.xy += input.corner * input.size;
    o.svPos = mul(uProj, viewPos);
    o.uv = input.uv;
    o.color = input.color;
    return o;
}

Texture2D    uTex     : register(t0);
SamplerState uSampler : register(s0);

float4 PS(VSOutput input) : SV_Target {
    float4 t = uTex.Sample(uSampler, input.uv);
    return float4(input.color.rgb, input.color.a * t.a);
}