// renderer_vk/shaders/skybox.slang
struct VSInput {
    float3 pos : POSITION;
};
struct VSOutput {
    float4 svPos : SV_Position;
    float3 dir   : TEXCOORD0;
};
struct PushConstants {
    float4x4 uView;
    float4x4 uProj;
};
[[vk::push_constant]] PushConstants pc;

[[vk::binding(0, 0)]] SamplerCube uSkybox;

[shader("vertex")]
VSOutput vertexMain(VSInput input) {
    VSOutput o;
    // 去掉 view 平移，只保留旋转
    float3 dir = mul((float3x3)pc.uView, input.pos);
    o.dir = dir;
    float4 clip = mul(pc.uProj, float4(dir, 0.0));
    o.svPos = clip.xyww; // depth = 1.0
    return o;
}

[shader("fragment")]
float4 fragmentMain(VSOutput input) : SV_Target {
    float3 d = normalize(input.dir);
    return uSkybox.Sample(d);
}