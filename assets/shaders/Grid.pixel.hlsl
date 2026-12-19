// シーンビュー用の地面グリッドシェーダー
// 深度テストを入れ最前面描画を防ぐ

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

float lineMask(float2 coord)
{
    float2 d = abs(frac(coord - 0.5f) - 0.5f) / max(fwidth(coord), 1.0e-6f);
    return 1.0f - saturate(min(d.x, d.y));
}

float4 PS(PSInput input) : SV_Target
{
    const float2 w = input.world;
    const float2 c = w / step;
    
    // 太線を一定間隔ごとに入れる。斜めから見ても密になりすぎないようにする
    const float2 f = fwidth(c);
    const float2 density = 1.0f - smoothstep(0.25f, 0.5f, max(f.x, f.y));
    const float minor = lineMask(c) * density;
    const float major = lineMask(c / 10.0f);
    
    const float2 fw = max(fwidth(w), 1.0e-6f);
    const float axisX = 1.0f - saturate(abs(w.y) / fw.y);
    const float axisZ = 1.0f - saturate(abs(w.x) / fw.x);
    
    float3 color = float3(0.78f, 0.78f, 0.78f);
    float alpha = max(minor * 0.17f, major * 0.38f);
    
    color = lerp(color, float3(0.90f, 0.27f, 0.27f), axisX);
    color = lerp(color, float3(0.27f, 0.43f, 0.94f), axisZ);
    alpha = max(alpha, max(axisX, axisZ) * 0.9f);
    
    // 遠くの線を薄くする
    float fade = saturate(1.0f - length(w - cameraPos.xz) / extent);
    alpha *= fade * fade;
    
    if (alpha < 0.003f) discard;
    return float4(color, alpha);
}