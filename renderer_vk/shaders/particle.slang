// renderer_vk/shaders/particle.slang
struct PushConstants {
    float4x4 uView;
    float4x4 uProj;
};
[[vk::push_constant]] PushConstants pc;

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

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput o;
    float4 viewPos = mul(pc.uView, float4(input.pos, 1.0));
    viewPos.xy += input.corner * input.size;
    o.svPos = mul(pc.uProj, viewPos);
    o.uv = input.uv;
    o.color = input.color;
    return o;
}

[[vk::binding(0, 0)]] Sampler2D uTex;

[shader("fragment")]
float4 fragmentMain(VSOutput input) : SV_Target {
    float4 t = uTex.Sample(input.uv);
    return float4(input.color.rgb, input.color.a * t.a);
}