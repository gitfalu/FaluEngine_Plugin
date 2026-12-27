#define MAX_LIGHTS 16
#define LIGHT_DIRECTIONAL 0
#define LIGHT_POINT 1
#define LIGHT_SPOT 2
#define PI 3.14159265359f

struct LightData
{
    float4 position;
    float4 direction;
    float4 color;
    int type;
    float range;
    float spotInner;
    float spotOuter;
};

cbuffer LightCB : register(b2)
{
    LightData lights[MAX_LIGHTS];
    int lightCount;
    int shadowLightIndex;
    float2 _pad0;
    float3 cameraPos;
    float _pad1;
    float4 ambientColor;
    float iblDiffuseIntensity;
    float iblSpecularIntensity;
    int lightingView;
    float _pad2;
};

cbuffer ShadowSettingsCB : register(b3)
{
    matrix lightSpaceMatrix[4];
    int useShadow;
    int useSoftShadow;
    float shadowBias;
    float pcfRadius;
    float shadowMapSize;
    float shadowNormalBias;
    int cascadeCount;
    float _shadowPad;
    float4 cascadeTexelWorld;
    float4 cascadeDepthRange;
};

cbuffer MaterialCB : register(b1)
{
    float4 albedoColor;
    float metallic;
    float roughness;
    int useAlbedoMap;
    int useMetallicMap;
    int useNormalMap;
    int useAOMap;
    int useEmissiveMap;
    float emissiveStrength;
    float3 emissiveColor;
    float alphaCutoff;
};

Texture2D gAlbedoMap : register(t0);
Texture2D gMetallicMap : register(t1);
Texture2D gNormalMap : register(t2);
Texture2D gAOMap : register(t3);
Texture2D gEmissiveMap : register(t4);
Texture2DArray gShadowMap : register(t5);
TextureCube gIrradianceMap : register(t6);
TextureCube gPrefilterMap : register(t7);
Texture2D gBRDFLut : register(t8);
Texture2D gDebugEnvMap : register(t9);

SamplerState gSampler : register(s0);
SamplerComparisonState gShadowSampler : register(s1);
SamplerState gLutSampler : register(s2);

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

//========= Cook-Torrance BRDF ============
/// GGX 分布
float distributionGGX(float3 N,float3 H,float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0f);
    float NdotH2 = NdotH * NdotH;
    
    float denom = (NdotH2 * (a2 - 1.0f) + 1.0f);
    denom = PI * denom * denom;
    
    return a2 / max(denom, 0.0000001f);
}

/// Smith's Geometry
float geometrySchlickGGX(float NdotV ,float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    
    float denom = NdotV * (1.0f - k) + k;
    return NdotV / max(denom, 0.0000001f);
}

float geometrySmith(float3 N,float3 V,float3 L , float roughness)
{
    float NdotV = max(dot(N, V), 0.0f);
    float NdotL = max(dot(N, L), 0.0f);
    float ggx2 = geometrySchlickGGX(NdotV, roughness);
    float ggx1 = geometrySchlickGGX(NdotL, roughness);
    
    return ggx1 * ggx2;
}

/// Fresnel-Schlick
float3 fresnelSchlick(float cosTheta,float3 F0)
{
    return F0 + (1.0f - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float3 fresnelSchlickRoughness(float cosTheta,float3 F0,float roughness)
{
    return F0 + (max(float3(
    1.0f - roughness,
    1.0f - roughness, 
    1.0f - roughness),
    F0) - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

//====== Calclation Shadow ========
// 次のカスケードと混ぜる時の端の幅
static const float kCascadeBlend = 0.08f;

float sampleCascade(int cascade,float3 worldPos, float3 N, float NdotL,out float edge)
{
    float texelWorld = cascadeTexelWorld[cascade];
    float sinTheta = sqrt(saturate(1.0f - NdotL * NdotL));
    
    float3 offsetPos = worldPos + N * (shadowNormalBias * texelWorld * sinTheta);
    
    float4 lightSpacePos = mul(float4(offsetPos, 1.0f), lightSpaceMatrix[cascade]);
    float3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    float2 shadowUV = projCoords.xy * float2(0.5f, -0.5f) + 0.5f;
    
    edge = min(min(shadowUV.x, 1.0f - shadowUV.x), min(shadowUV.y, 1.0f - shadowUV.y));
    if (projCoords.z > 1.0f)
        edge = -1.0f;
    
    float result = 1.0f;
    if (edge >= 0.0f)
    {
        float tanTheta = sinTheta / max(NdotL, 0.05f);
        float biasWorld = shadowBias + texelWorld * min(tanTheta, 4.0f);
        float currentDepth = projCoords.z - biasWorld / max(cascadeDepthRange[cascade], 0.0001f);
        
        if (useSoftShadow == 0)
        {
            result = gShadowMap.SampleCmpLevelZero(gShadowSampler, float3(shadowUV, cascade), currentDepth);
        }
        else
        {
            float texelSize = 1.0f / shadowMapSize;
            float shadow = 0.0f;
            float weightSum = 0.0f;
            
            [unroll]
            for (int x = -1; x <= 1; ++x)
            {
                [unroll]
                for (int y = -1; y <= 1; ++y)
                {
                    float w = (2.0f - abs((float) x)) * (2.0f - abs((float) y));
                    float2 offset = float2(x, y) * texelSize * pcfRadius;
                    shadow += w * gShadowMap.SampleCmpLevelZero(gShadowSampler, float3(shadowUV + offset, cascade), currentDepth);
                    weightSum += w;
                }
            }
            result = shadow / weightSum;
        }
    }
    return result;
}

float calcShadow(float3 worldPos,float3 N,float NdotL)
{
    float result = 1.0f;
    bool found = (useShadow == 0);
    
    [loop]
    for (int i = 0; i < cascadeCount && !found;++i)
    {
        float edge;
        float shadow = sampleCascade(i, worldPos, N, NdotL, edge);
        
        if(edge >= 0.0f)
        {
            found = true;
            float weight = saturate(edge / kCascadeBlend);
            if(weight < 1.0f)
            {
                float nextShadow = 1.0f;
                float nextEdge = 0.0f;
                if(i + 1 < cascadeCount)
                    nextShadow = sampleCascade(i + 1, worldPos, N, NdotL, nextEdge);
                if(nextEdge >= 0.0f)
                    shadow = lerp(nextShadow, shadow, weight);
            }
            result = shadow;
        }
    }
    return result;
}

float3 toLinear(float3 c)
{
    return pow(max(c, 0.0f), 2.2f);
}

float4 PS(PSInput pin) : SV_TARGET
{
    // Calc Albedo
    float4 albedo = float4(toLinear(albedoColor.rgb), albedoColor.a);
    if(useAlbedoMap != 0)
        albedo *= gAlbedoMap.Sample(gSampler, pin.uv);
    const float surfaceAlpha = albedo.a;
    albedo.rgb *= toLinear(pin.color.rgb);
    albedo.a = surfaceAlpha;
    
    if (alphaCutoff > 0.0f)
        clip(albedo.a - alphaCutoff + 1e-4f);
    
    // Calc PBR
    float metal = metallic;
    float rough = roughness;
    if(useMetallicMap != 0)
    {
        float2 mr = gMetallicMap.Sample(gSampler, pin.uv).rg;
        metal = mr.r;
        rough = mr.g;
    }
    rough = clamp(rough, 0.04f, 1.0f);
    
    float ao = 1.0f;
    if(useAOMap != 0)
        ao = gAOMap.Sample(gSampler, pin.uv).r;
    
    float3 emissive = float3(0, 0, 0);
    if(useEmissiveMap != 0)
        emissive = gEmissiveMap.Sample(gSampler, pin.uv).rgb *
                    toLinear(emissiveColor) * emissiveStrength;
    else
        emissive = toLinear(emissiveColor) * emissiveStrength;
    
    // Get normal 
    float3 N = normalize(pin.normal);
    if(useNormalMap != 0)
    {
        float3 n = gNormalMap.Sample(gSampler, pin.uv).xyz * 2.0f - 1.0f;
        float3 T = normalize(pin.tangent);
        float3 B = normalize(pin.bitangent);
        float3x3 TBN = float3x3(T, B, N);
        N = normalize(mul(n, TBN));
    }
    
    float3 V = normalize(cameraPos - pin.worldPos);
    
    // 
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo.rgb, metal);
    
    float3 Lo = float3(0, 0, 0);
    float sunShadow = 1.0f; // デバッグ表示用パラメータ
    
    for (int i = 0; i < lightCount;++i)
    {
        LightData light = lights[i];
        float3 lightColorRaw = light.color.rgb;
        float intensity = light.color.w;
        float3 L = float3(0, 0, 0);
        float attenuation = 1.0f;
        
        if(light.type == LIGHT_DIRECTIONAL)
        {
            L = normalize(-light.direction.xyz);
        }
        else if(light.type == LIGHT_POINT)
        {
            float3 toLight = light.position.xyz - pin.worldPos;
            float dist = length(toLight);
            if (dist > light.range)
                continue;
            L = normalize(toLight);
            attenuation = 1.0f - saturate(dist / light.range);
            attenuation *= attenuation;
        }
        else if(light.type == LIGHT_SPOT)
        {
            float3 toLight = light.position.xyz - pin.worldPos;
            float dist = length(toLight);
            if (dist > light.range)
                continue;
            L = normalize(toLight);
            
            float cosAngle = dot(L, normalize(-light.direction.xyz));
            float cosInner = cos(light.spotInner);
            float cosOuter = cos(light.spotOuter);
            attenuation = saturate((cosAngle - cosOuter) / (cosInner - cosOuter));
            attenuation *= 1.0f - saturate(dist / light.range);
        }
        
        const bool castsShadow = (i == shadowLightIndex);
        
        float3 H = normalize(V + L);
        float NdotL = max(dot(N, L), 0.0f);
        if (NdotL <= 0.0f)
        {
            if(castsShadow)
                sunShadow = 0.0f;
            continue;
        }
        
        // Cook-Torrance BRDF
        float D = distributionGGX(N, H, rough);
        float G = geometrySmith(N, V, L, rough);
        float3 F = fresnelSchlick(max(dot(H, V), 0.0f), F0);
        
        float3 numerator = D * G * F;
        float denominator = 4.0f * max(dot(N, V), 0.0f) * NdotL + 0.0001f;
        float3 specular = numerator / denominator;
        
        float3 kS = F;
        float3 kD = (1.0f - kS) * (1.0f - metal);
        
        float3 radiance = lightColorRaw * intensity * attenuation;
        
        float shadow = 1.0f;
        if(castsShadow)
        {
            shadow = calcShadow(pin.worldPos, N, NdotL);
            sunShadow = shadow;
        }
        
        Lo += (kD * albedo.rgb / PI + specular) * radiance * NdotL * shadow;
    }
    
    //=== IBL ====
    float3 F_roughness = fresnelSchlickRoughness(max(dot(N, V), 0.0f), F0, rough);

    // Diffuse IBL
    float3 kS_ibl = F_roughness;
    float3 kD_ibl = (1.0f - kS_ibl) * (1.0f - metal);
    float3 irradiance = gIrradianceMap.Sample(gSampler, N).rgb;
    float3 diffuseIBL = kD_ibl * irradiance * albedo.rgb;
    
    // Specular IBL
    float3 R = reflect(-V, N);
    const float MAX_REFLECTION_LOD = 4.0f;
    float3 prefilterdColor = gPrefilterMap.SampleLevel(gSampler, R, rough * MAX_REFLECTION_LOD).rgb;
    float2 envBRDF = gBRDFLut.Sample(gLutSampler, float2(max(dot(N, V), 0.0f), rough)).rg;
    float3 specularIBL = prefilterdColor * (F_roughness * envBRDF.x + envBRDF.y);
    
    // ambient
    float3 ibl = diffuseIBL * iblDiffuseIntensity + specularIBL * iblSpecularIntensity;
    float3 ambient = (ibl + ambientColor.rgb * albedo.rgb) * ao;
    float3 color = ambient + Lo + emissive;
    
    if(lightingView == 1)
        color = Lo;
    else if(lightingView == 2)
        color = ambient;
    else if(lightingView == 3)
        color = sunShadow.xxx;
    
    // リニアHDRのまま出力を行う
    return float4(color, albedo.a);
}