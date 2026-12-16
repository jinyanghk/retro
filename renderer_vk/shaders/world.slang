struct VSInput {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float3 color  : COLOR;
    float2 uv     : TEXCOORD0;
};

struct VSOutput {
    float4 svPos  : SV_Position;
    float3 normal : NORMAL;
    float3 color  : COLOR;
    float2 uv     : TEXCOORD0;
};

struct PushConstants {
    float4x4 mvp;
};
[[vk::push_constant]] PushConstants pc;

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput out;
    out.svPos  = mul(pc.mvp, float4(input.pos, 1.0));
    out.normal = input.normal;
    out.color  = input.color;
    out.uv     = input.uv;
    return out;
}

[shader("fragment")]
float4 fragmentMain(VSOutput input) : SV_Target {
    float3 N = normalize(input.normal);
    float3 sunDir = normalize(float3(0.45, 0.85, 0.30));
    float diff = max(dot(N, sunDir), 0.0) * 0.65 + 0.35;
    float3 bakedLight = max(input.color, float3(0.30, 0.30, 0.30));
    return float4(bakedLight * diff, 1.0);
}
