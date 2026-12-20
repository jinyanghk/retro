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

static const char* kModelHlsl = R"HLSL(
cbuffer ModelCB : register(b0) {
    float4x4 uMVP;
    float4x4 uModel;
    float4x4 uBones[100];
    float4   uSunDir;
    float4   uSunColor;
    float4   uAmbient;
    float4   uCameraPos;
};

Texture2D    uTex       : register(t0);
Texture2D    uNormalMap : register(t1);
SamplerState uSampler   : register(s0);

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
    float4 svPos    : SV_Position;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 normal   : NORMAL;
    float3 tangent  : TANGENT;
    float3 bitangent: BITANGENT;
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
    if (totalWeight < 0.0001) {
        skin = float4x4(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
    } else {
        skin /= totalWeight;
    }

    float4 localPos = mul(skin, float4(input.pos, 1.0));
    float4 worldPos = mul(uModel, localPos);
    o.worldPos = worldPos.xyz;
    o.svPos    = mul(uMVP, localPos);
    o.uv       = input.uv;

    float3x3 normalMat = (float3x3)skin;
    o.normal    = normalize(mul(normalMat, input.normal));
    o.tangent   = normalize(mul(normalMat, input.tangent));
    o.bitangent = normalize(mul(normalMat, input.bitangent));
    return o;
}

float4 PS(VSOutput input) : SV_Target {
    float3 albedo = uTex.Sample(uSampler, input.uv).rgb;
    float3 normalTex = uNormalMap.Sample(uSampler, input.uv).xyz;
    float3 tangentNormal = normalTex * 2.0 - 1.0;

    float3 N = normalize(input.normal);
    float3 T = normalize(input.tangent);
    float3 B = normalize(input.bitangent);
    float3x3 TBN = float3x3(T, B, N);
    float3 worldNormal = normalize(mul(tangentNormal, TBN));

    float3 L = normalize(-uSunDir.xyz);
    float NdotL = max(dot(worldNormal, L), 0.0);

    float3 V = normalize(uCameraPos.xyz - input.worldPos);
    float3 H = normalize(L + V);
    float spec = pow(max(dot(worldNormal, H), 0.0), 32.0) * 0.2;

    float3 color = albedo * (uAmbient.rgb + uSunColor.rgb * NdotL) + float3(spec, spec, spec);
    return float4(color, 1.0);
}
)HLSL";

static const char* kWeaponHlsl = R"HLSL(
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
)HLSL";