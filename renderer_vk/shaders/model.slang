// renderer_vk/shaders/model.slang
struct VSInput {
    float3 pos         : POSITION;
    float3 normal      : NORMAL;
    float2 uv          : TEXCOORD0;
    int4   boneIds     : BLENDINDICES;
    float4 boneWeights : BLENDWEIGHT;
};

struct VSOutput {
    float4 svPos  : SV_Position;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD0;
};

struct PushConstants {
    float4x4 mvp;
    float4x4 model;
    float4   tint;
    int      hasTexture;
};
[[vk::push_constant]] PushConstants pc;

[[vk::binding(0, 0)]] Sampler2D uTex;

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput out;
    out.svPos  = mul(pc.mvp, float4(input.pos, 1.0));
    out.normal = mul((float3x3)pc.model, input.normal);
    out.uv     = input.uv;
    return out;
}

[shader("fragment")]
float4 fragmentMain(VSOutput input) : SV_Target {
    float4 baseCol = (pc.hasTexture != 0) ? uTex.Sample(input.uv) : float4(1.0, 1.0, 1.0, 1.0);
    if (baseCol.a < 0.2) discard;

    float3 N = normalize(input.normal);
    float3 sunDir = normalize(float3(0.45, 0.85, 0.30));
    float diff = max(dot(N, sunDir), 0.0) * 0.60 + 0.40;
    return float4(baseCol.rgb * pc.tint.rgb * diff, baseCol.a * pc.tint.a);
}
