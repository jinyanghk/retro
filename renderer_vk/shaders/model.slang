// renderer_vk/shaders/model.slang —— 蒙皮 + 光照 + 纹理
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
[[vk::binding(0, 1)]] StructuredBuffer<float4x4> uBones;

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput out;

    float4x4 skin = float4x4(0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0);
    float totalWeight = 0.0;
    for (int i = 0; i < 4; ++i) {
        int boneID = input.boneIds[i];
        float w = input.boneWeights[i];
        if (boneID >= 0 && w > 0.0) {
            skin += uBones[boneID] * w;
            totalWeight += w;
        }
    }
    if (totalWeight < 0.0001) {
        skin = float4x4(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
    } else {
        skin /= totalWeight;
    }

    float4 localPos = mul(skin, float4(input.pos, 1.0));
    out.svPos = mul(pc.mvp, localPos);   // pc.mvp = vp * model（含 feetPos/yaw），和 GL 的 (m_mvp*modelMat) * (skin*pos) 一致
    out.normal = mul((float3x3)pc.model, mul((float3x3)skin, input.normal));
    out.uv = input.uv;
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