// renderer_vk/shaders/entity.slang
struct VSInput {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
};

struct VSOutput {
    float4 svPos  : SV_Position;
    float3 normal : NORMAL;
};

struct PushConstants {
    float4x4 mvp;
    float4   color;
};
[[vk::push_constant]] PushConstants pc;

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput out;
    out.svPos  = mul(pc.mvp, float4(input.pos, 1.0));
    out.normal = input.normal;
    return out;
}

[shader("fragment")]
float4 fragmentMain(VSOutput input) : SV_Target {
    float3 N = normalize(input.normal);
    float3 sunDir = normalize(float3(0.45, 0.85, 0.30));
    float diff = max(dot(N, sunDir), 0.0) * 0.55 + 0.45;
    return float4(pc.color.rgb * diff, pc.color.a);
}
