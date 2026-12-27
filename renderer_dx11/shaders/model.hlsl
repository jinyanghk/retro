// model.hlsl —— entity_skinned.vert + entity_model.frag 的 DX11 版
cbuffer ModelCB : register(b0) {
    float4x4 uMVP;
    float4x4 uModel;
    float4x4 uBones[100];
    float4   uSunDir;
    float4   uSunColor;
    float4   uAmbient;
    float4   uCameraPos;

    int    uDynLightCount;
    int    _pad[3];
    float4 uDynLightPos[8];
    float4 uDynLightColor[8];
    float4 uDynLightRadius[8];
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

    for (int i = 0; i < uDynLightCount; ++i) {
        float3 toLight = uDynLightPos[i].xyz - input.worldPos;
        float d = length(toLight);
        float att = saturate(1.0 - d / max(uDynLightRadius[i].x, 1.0));
        att = att * att;
        float3 Ld = normalize(toLight);
        float ndl = max(dot(worldNormal, Ld), 0.0);
        float wrap = ndl * 0.85 + 0.15;
        color += albedo * uDynLightColor[i].rgb * att * uDynLightColor[i].a * wrap * 0.5;
    }

    return float4(color, 1.0);
}