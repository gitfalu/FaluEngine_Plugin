// ポストプロセス

cbuffer PostCB : register(b0)
{
    float2 texelSize;
    float bloomThreshold;
    float bloomKnee;
    float bloomIntensity;
    float exposure;
    float contrast;
    float saturation;
    float vignetteIntensity;
    float vignetteSmoothness;
    int bloomEnabled;
    float _postPad;
};

Texture2D gSource : register(t0);
Texture2D gBloom : register(t1);
SamplerState gLinear : register(s0);

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

static const float3 kLuma = float3(0.299f, 0.587f, 0.114f);

static const float kTonemapExposure = 0.8f;

static const float kBloomClamp = 64.0f;

float3 ACESFilm(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));

}

float3 sampleSrc(float2 uv)
{
    return gSource.SampleLevel(gLinear, uv, 0).rgb;
}

float4 PSPrefilter(PSInput pin) : SV_Target
{
    float3 c = sampleSrc(pin.uv + texelSize * float2(-1.0f, -1.0f))
             + sampleSrc(pin.uv + texelSize * float2(1.0f, -1.0f))
             + sampleSrc(pin.uv + texelSize * float2(-1.0f, 1.0f))
             + sampleSrc(pin.uv + texelSize * float2(1.0f, 1.0f));
    c *= 0.25f;
    c = min(c * exposure * kTonemapExposure, kBloomClamp);
    
    // 閾値をなめらにする
    float brightness = max(c.r, max(c.g, c.b));
    float knee = max(bloomKnee, 1.0e-4f);
    float soft = clamp(brightness - bloomThreshold + knee, 0.0f, 2.0f * knee);
    soft = soft * soft / (4.0f * knee + 1.0e-4f);
    float contribution = max(soft, brightness - bloomThreshold) / max(brightness, 1.0e-4f);
    return float4(c * contribution, 1.0f);
}

float4 PSDownsample(PSInput pin) : SV_Target
{
    float3 c = sampleSrc(pin.uv + texelSize * float2(-1.0f,-1.0f))
             + sampleSrc(pin.uv + texelSize * float2(1.0f, -1.0f))
             + sampleSrc(pin.uv + texelSize * float2(-1.0f, 1.0f))
             + sampleSrc(pin.uv + texelSize * float2(1.0f, 1.0f));
    return float4(c * 0.25f, 1.0f);
}

float4 PSUpsample(PSInput pin) : SV_Target
{
    float3 c = sampleSrc(pin.uv) * 4.0f;
    c += (sampleSrc(pin.uv + texelSize * float2(-1.0f, 0.0f)) + sampleSrc(pin.uv + texelSize * float2(1.0f, 0.0f))
       + sampleSrc(pin.uv + texelSize * float2(0.0f, -1.0f)) + sampleSrc(pin.uv + texelSize * float2(0.0f, 1.0f))) * 2.0f;

    c += sampleSrc(pin.uv + texelSize * float2(-1.0f, -1.0f)) + sampleSrc(pin.uv + texelSize * float2(1.0f, -1.0f))
       + sampleSrc(pin.uv + texelSize * float2(-1.0f, 1.0f)) + sampleSrc(pin.uv + texelSize * float2(1.0f, 1.0f));

    return float4(c * (1.0f / 16.0f), 1.0f);
}

float3 fxaa(float2 uv)
{
    const float kReduceMin = 1.0f / 128.0f;
    const float kReduceMul = 1.0f / 8.0f;
    const float kSpanMax = 8.0f;
    
    float3 rgbNW = sampleSrc(uv + float2(-1.0f, -1.0f) * texelSize);
    float3 rgbNE = sampleSrc(uv + float2(1.0f, -1.0f) * texelSize);
    float3 rgbSW = sampleSrc(uv + float2(-1.0f, 1.0f) * texelSize);
    float3 rgbSE = sampleSrc(uv + float2(1.0f, 1.0f) * texelSize);
    float3 rgbM = sampleSrc(uv);
    
    float lumaNW = dot(rgbNW, kLuma);
    float lumaNE = dot(rgbNE, kLuma);
    float lumaSW = dot(rgbSW, kLuma);
    float lumaSE = dot(rgbSE, kLuma);
    float lumaM = dot(rgbM, kLuma);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    
    float2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y = ((lumaNW + lumaSW) - (lumaNE + lumaSE));
    
    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25f * kReduceMul), kReduceMin);
    float rcpDirMin = 1.0f / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, -kSpanMax, kSpanMax) * texelSize;

    float3 rgbA = 0.5f * (sampleSrc(uv + dir * (1.0f / 3.0f - 0.5f)) + sampleSrc(uv + dir * (2.0f / 3.0f - 0.5f)));
    float3 rgbB = rgbA * 0.5f + 0.25f * (sampleSrc(uv + dir * -0.5f) + sampleSrc(uv + dir * 0.5f));
    float lumaB = dot(rgbB, kLuma);
    return (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
}

float4 PSFxaa(PSInput pin) : SV_Target
{
    return float4(fxaa(pin.uv), 1.0f);
}

float4 PSComposite(PSInput pin) : SV_Target
{
    float3 c = sampleSrc(pin.uv) * exposure * kTonemapExposure;
    
    if (bloomEnabled != 0)
        c += gBloom.SampleLevel(gLinear, pin.uv, 0).rgb * bloomIntensity;
    
    c = ACESFilm(c);
    c = pow(c, 1.0f / 2.2f);
    c = (c - 0.5f) * contrast + 0.5f;
    c = lerp(dot(c, kLuma).xxx, c, saturation);
    
    float r = length(pin.uv - 0.5f) * 2.0f;
    float inner = lerp(0.9f, 0.2f, saturate(vignetteSmoothness));
    float vig = 1.0f - smoothstep(inner, 1.3f, r);
    c *= lerp(1.0f, vig, saturate(vignetteIntensity));
    
    // 8bitのバンディング対策の微小ディザ
    float n = frac(sin(dot(pin.position.xy, float2(12.9898f, 78.233f))) * 43758.5453f);
    c += (n - 0.5f) / 255.0f;
    
    return float4(saturate(c), 1.0f);
}