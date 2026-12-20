// weapon.hlsl —— entity_skinned.vert + game_weapon_skinned.frag 的 DX11 版
cbuffer WeaponCB : register(b0) {
    float4x4 uMVP;
    float4x4 uModel;
    float4x4 uBones[100];
    float4   uFakeLightDir;
};

Texture2D    uTex     : register(t0);
SamplerState uSampler : register(s0);

struct VSInput {
    float3 pos         : POSITION;
    float2 uv          : TEXCOORD0;
    int4   boneIDs     : BLENDINDICES;
    float4 weights     : BLENDWEIGHT;
    float3 normal      : NORMAL;
    float3 tangent     : TANGENT;
    float3 bitangent   : BITANGENT;
};
struct VSOutput {
    float4 svPos  : SV_Position;
    float2 uv     : TEXCOORD0;
    float3 normal : NORMAL;
};

VSOutput VS(VSInput input) {
    VSOutput o;
    float4x4 skin = float4x4(0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0);
    float totalWeight = 0.0;
    for (int i = 0; i < 4; ++i) {
        int boneID = input.boneIDs[i];
        float w = input.weights[i];
        if (boneID >= 0 && w > 0.0) {
            skin += uBones[boneID] * w;
            totalWeight += w;
        }
    }
    if (totalWeight < 0.0001)
        skin = float4x4(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
    else
        skin /= totalWeight;

    float4 localPos = mul(skin, float4(input.pos, 1.0));
    o.svPos  = mul(uMVP, localPos);
    o.uv     = input.uv;
    float3x3 normalMat = (float3x3)skin;
    o.normal = normalize(mul(normalMat, input.normal));
    return o;
}

float4 PS(VSOutput input) : SV_Target {
    float diff = max(dot(normalize(input.normal), normalize(uFakeLightDir.xyz)), 0.0);
    float3 light = float3(0.4, 0.4, 0.4) + float3(0.6, 0.6, 0.6) * diff;
    float4 texColor = uTex.Sample(uSampler, input.uv);
    return float4(texColor.rgb * light, texColor.a);
}