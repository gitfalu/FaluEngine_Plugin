cbuffer SkySettingsCB : register(b1)
{
    float4 topColor;
    float4 bottomColor;
    float4 horizonColor;
    int useTexture;
    float exposure;
    int linearTexture;
    float _pad;
};

Texture2D gSkyTexture : register(t0);
SamplerState gSampler : register(s0);

struct PSInput
{
    float4 position : SV_Position;
    float3 localPos : TEXCOORD0;
};

float2 dirToEquirectUV(float3 dir)
{
    float3 d = normalize(dir);
    float u = 0.5f + atan2(d.z, d.x) / (2.0f * 3.14159265f);
    float v = 0.5f - asin(d.y) / 3.14159265f;
    return float2(u, v);
}

float3 toLinear(float3 c)
{
    return pow(max(c, 0.0f), 2.2f);
}

float4 PS(PSInput pin) : SV_TARGET
{
    float3 dir = normalize(pin.localPos);
    
    if(useTexture != 0)
    {
        float2 uv = dirToEquirectUV(dir);
        float3 rgb = gSkyTexture.Sample(gSampler, uv).rgb;
        if(linearTexture == 0)
            rgb = toLinear(rgb);
        return float4(rgb * exposure, 1.0f);
    }
    
    float t = dir.y * 0.5f + 0.5f;
    float3 color;
    
    if(t > 0.5f)
        color = lerp(horizonColor.rgb, topColor.rgb, (t - 0.5f) * 2.0f);
    else
        color = lerp(bottomColor.rgb, horizonColor.rgb, t * 2.0f);
    
    return float4(toLinear(color), 1.0f);
}