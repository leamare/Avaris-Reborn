// Full screen passes between the scene and the window.
cbuffer Parameters : register(b0)
{
    float2 InvOutputResolution;
    float2 InvSceneResolution;
    int Stage;
};
Texture2D<float4> ColorTexture : register(t0);
Texture2D<float> DepthTexture : register(t1);
// The same two where a pixel of the scene has several samples.
Texture2DMS<float4> ColorSamples : register(t2);
Texture2DMS<float> DepthSamples : register(t3);
SamplerState ColorSampler : register(s0);
SamplerState DepthSampler : register(s1);
struct FResult
{
    float4 Color : SV_Target;
    float Depth : SV_Depth;
};
float4 VertexMain(uint Index : SV_VertexID) : SV_Position
{
    return float4(Index == 1 ? 3.0 : -1.0, Index == 2 ? 3.0 : -1.0, 0.0, 1.0);
}

float Luma(float3 Color)
{
    return dot(Color, float3(0.299, 0.587, 0.114));
}

FResult FXAAMain(float4 Position : SV_Position)
{
    FResult Result;
    float2 UV = Position.xy * InvOutputResolution;
    Result.Depth = DepthTexture.SampleLevel(DepthSampler, UV, 0.0);
    float3 RGBNW = ColorTexture.SampleLevel(ColorSampler, UV + float2(-1.0, -1.0) * InvOutputResolution, 0.0).rgb;
    float3 RGBNE = ColorTexture.SampleLevel(ColorSampler, UV + float2(1.0, -1.0) * InvOutputResolution, 0.0).rgb;
    float3 RGBSW = ColorTexture.SampleLevel(ColorSampler, UV + float2(-1.0, 1.0) * InvOutputResolution, 0.0).rgb;
    float3 RGBSE = ColorTexture.SampleLevel(ColorSampler, UV + float2(1.0, 1.0) * InvOutputResolution, 0.0).rgb;
    float3 RGBM = ColorTexture.SampleLevel(ColorSampler, UV, 0.0).rgb;
    float LumaNW = Luma(RGBNW);
    float LumaNE = Luma(RGBNE);
    float LumaSW = Luma(RGBSW);
    float LumaSE = Luma(RGBSE);
    float LumaM = Luma(RGBM);
    float LumaMin = min(LumaM, min(min(LumaNW, LumaNE), min(LumaSW, LumaSE)));
    float LumaMax = max(LumaM, max(max(LumaNW, LumaNE), max(LumaSW, LumaSE)));
    if (LumaMax - LumaMin < max(0.0312, LumaMax * 0.125))
    {
        Result.Color = float4(RGBM, 1.0);
        return Result;
    }
    float2 Direction = float2(
        -((LumaNW + LumaNE) - (LumaSW + LumaSE)),
        (LumaNW + LumaSW) - (LumaNE + LumaSE));
    float Reduce = max((LumaNW + LumaNE + LumaSW + LumaSE) * 0.03125, 0.0078125);
    float Reciprocal = 1.0 / (min(abs(Direction.x), abs(Direction.y)) + Reduce);
    Direction = clamp(Direction * Reciprocal, (float2)(-8.0), (float2)(8.0)) * InvOutputResolution;
    float3 RGBA = 0.5 * (ColorTexture.SampleLevel(ColorSampler, UV + Direction * (-1.0 / 6.0), 0.0).rgb +
        ColorTexture.SampleLevel(ColorSampler, UV + Direction * (1.0 / 6.0), 0.0).rgb);
    float3 RGBB = RGBA * 0.5 + 0.25 * (ColorTexture.SampleLevel(ColorSampler, UV - Direction * 0.5, 0.0).rgb +
        ColorTexture.SampleLevel(ColorSampler, UV + Direction * 0.5, 0.0).rgb);
    Result.Color = float4(RGBB, 1.0);
    return Result;
}

FResult SSAAMain(float4 Position : SV_Position)
{
    FResult Result;
    float2 UV = Position.xy * InvOutputResolution;
    const float2 Offsets[4] = {float2(-0.5, -0.5), float2(0.5, -0.5), float2(-0.5, 0.5), float2(0.5, 0.5)};
    float3 Color = (float3)(0.0);
    float Depth = 1.0;
    int2 Base = int2(Position.xy * 2.0) - 1;
    for (int Index = 0; Index < 4; ++Index)
    {
        Color += ColorTexture.SampleLevel(ColorSampler, UV + Offsets[Index] * InvSceneResolution, 0.0).rgb;
        Depth = min(Depth, DepthTexture.Load(int3(Base + int2(Index & 1, Index >> 1), 0)));
    }
    Result.Color = float4(Color * 0.25, 1.0);
    Result.Depth = Depth;
    return Result;
}

// Stage is the amount of samples.
FResult MSAAMain(float4 Position : SV_Position)
{
    FResult Result;
    float3 Color = (float3)(0.0);
    Result.Depth = 1.0;
    for (int Index = 0; Index < Stage; ++Index)
    {
        Color += ColorSamples.Load(int2(Position.xy), Index).rgb;
        Result.Depth = min(Result.Depth, DepthSamples.Load(int2(Position.xy), Index));
    }
    Result.Color = float4(Color / float(Stage), 1.0);
    return Result;
}

static const int TextureFilter = 0;
#include "TextureFilter.hlsl"
// The picture at the size of the window. Stage 0 bilinear, 1 the upscaling (EASU) and 2 the sharpening pass (RCAS) of
// AMD FidelityFX Super Resolution 1. Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license, see NOTICE.md.
static const float Sharpness = 0.87;       // exp2(-0.2), the default of FSR.
float3 Sharpen(int2 Pixel)
{
    int2 Limit;
    ColorTexture.GetDimensions(Limit.x, Limit.y);
    Limit -= 1;
    float3 B = ColorTexture.Load(int3(clamp(Pixel + int2(0, -1), (int2)0, Limit), 0)).rgb;
    float3 D = ColorTexture.Load(int3(clamp(Pixel + int2(-1, 0), (int2)0, Limit), 0)).rgb;
    float3 E = ColorTexture.Load(int3(Pixel, 0)).rgb;
    float3 F = ColorTexture.Load(int3(clamp(Pixel + int2(1, 0), (int2)0, Limit), 0)).rgb;
    float3 H = ColorTexture.Load(int3(clamp(Pixel + int2(0, 1), (int2)0, Limit), 0)).rgb;
    const float3 Weights = float3(0.5, 1.0, 0.5);
    float LB = dot(B, Weights), LD = dot(D, Weights), LE = dot(E, Weights), LF = dot(F, Weights), LH = dot(H, Weights);
    float Spread = max(max(max(LB, LD), max(LF, LH)), LE) - min(min(min(LB, LD), min(LF, LH)), LE);
    float Noise = clamp(abs(0.25 * (LB + LD + LF + LH) - LE) / max(Spread, 1.0 / 32768.0), 0.0, 1.0);
    Noise = 1.0 - 0.5 * Noise;
    float3 Low = min(min(B, D), min(F, H));
    float3 High = max(max(B, D), max(F, H));
    float3 HitLow = Low / max(4.0 * High, (float3)(1.0 / 32768.0));
    float3 HitHigh = (1.0 - High) / min(4.0 * Low - 4.0, (float3)(-1.0 / 32768.0));
    float3 Lobes = max(-HitLow, HitHigh);
    float Lobe = max(-0.1875, min(max(Lobes.r, max(Lobes.g, Lobes.b)), 0.0)) * Sharpness * Noise;
    return clamp((Lobe * (B + D + F + H) + E) / (4.0 * Lobe + 1.0), 0.0, 1.0);
}
float3 Upscale(float2 UV)
{
    float2 Size;
    ColorTexture.GetDimensions(Size.x, Size.y);
    float3 Result;
    if (Stage == 1)
    {
        float4 Low, High;
        float4 Color = EdgeAdaptive(ColorTexture, ColorSampler, UV * Size - 0.5, Size, Low, High);
        Result = clamp(Color, Low, High).rgb;
    }
    else if (Stage == 2)
        Result = Sharpen(int2(UV * Size));
    else
        Result = ColorTexture.SampleLevel(ColorSampler, UV, 0.0).rgb;
    return Result;
}
FResult UpscaleMain(float4 Position : SV_Position)
{
    float2 UV = Position.xy * InvOutputResolution;
    FResult Result;
    Result.Color = float4(Upscale(UV), 1.0);
    Result.Depth = DepthTexture.SampleLevel(DepthSampler, UV, 0.0);
    return Result;
}
FResult UpscaleMSAAMain(float4 Position : SV_Position)
{
    float2 UV = Position.xy * InvOutputResolution;
    uint Width, Height, Count;
    DepthSamples.GetDimensions(Width, Height, Count);
    FResult Result;
    Result.Color = float4(Upscale(UV), 1.0);
    Result.Depth = DepthSamples.Load(int2(UV * float2(Width, Height)), 0);
    return Result;
}
