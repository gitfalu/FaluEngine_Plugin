/*
PBRにおけるマテリアルのインスタンス化を行う頂点シェーダー
親のシェーダーを統一しつつパラメーターの異なるインスタンスを作成する

*/
cbuffer InstanceVPCB : register(b5)
{
    matrix viewProj;
};

struct VSInput
{
    float3 positoin : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float3 bitangent : BINORMAL;
    float4 w0 : INSTANCEWORLD0;
    float4 w1 : INSTANCEWORLD1;
    float4 w2 : INSTANCEWORLD2;
    float4 w3 : INSTANCEWORLD3;
    float4 n0 : INSTANCENORMAL0;
    float4 n1 : INSTANCENORMAL1;
    float4 n2 : INSTANCENORMAL2;
    float4 n3 : INSTANCENORMAL3;
};

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float3 tangent : TEXCOORD3;
    float3 bitangent : TEXCOORD4;
    float4 color : COLOR0;
};

PSInput VS(VSInput vin)
{
    float4x4 world = float4x4(vin.w0, vin.w1, vin.w2, vin.w3);
    float4x4 normalMatrix = float4x4(vin.n0, vin.n1, vin.n2, vin.n3);
    
    PSInput vout;
    float4 wp = mul(float4(vin.positoin, 1.0f), world);
    vout.position = mul(wp, viewProj);
    vout.uv = vin.uv;
    vout.color = vin.color;
    vout.worldPos = wp.xyz;
    vout.normal = normalize(mul(float4(vin.normal, 0.0f), normalMatrix).xyz);
    vout.tangent = normalize(mul(float4(vin.tangent, 0.0f), normalMatrix).xyz);
    vout.bitangent = normalize(mul(float4(vin.bitangent, 0.0f), normalMatrix).xyz);
    return vout;
}