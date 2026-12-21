/*
シャドウデプスにおけるマテリアルのインスタンス化を行う頂点シェーダー
親のシェーダーを統一しつつパラメーターの異なるインスタンスを作成する

*/

cbuffer InstanceVPCB : register(b5)
{
    matrix lightVP;
};

float4 VS(float3 position : POSITION,
    float4 w0 : INSTANCEWORLD0, float4 w1 : INSTANCEWORLD1,
    float4 w2 : INSTANCEWORLD2, float4 w3 : INSTANCEWORLD3) : SV_Position
{
    float4x4 world = float4x4(w0, w1, w2, w3);
    return mul(mul(float4(position, 1.0f), world), lightVP);
}