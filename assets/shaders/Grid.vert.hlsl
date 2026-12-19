// シーンビュー用の地面グリッドシェーダー

cbuffer GridCB : register(b0)
{
    matrix viewProj;
    float3 cameraPos;
    float extent;
    float step;
    float3 _pad;
};

struct PSInput
{
    float4 position : SV_Position;
    float2 world : TEXCOORD0;
};

PSInput VS(uint vid : SV_VertexID)
{
    static const float2 corners[6] =
    {
        float2(-1.0f,-1.0f),float2(-1.0f,1.0f),float2(1.0f,1.0f),
        float2(-1.0f,-1.0f),float2(1.0f,1.0f),float2(1.0f,-1.0f)
    };

    float2 center = floor(cameraPos.xz / step) * step;
    float2 xz = center + corners[vid] * extent;
    
    PSInput output;
    
    float4 pos = mul(float4(xz.x, 0.0f, xz.y, 1.0f), viewProj);
    pos.z -= pos.w * 5.0e-6f;
    output.position = pos;
    output.world = xz;
    return output;
}