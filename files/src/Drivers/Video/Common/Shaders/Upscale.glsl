// Original source: AMD FidelityFX Super Resolution 1, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license, see NOTICE.md.
// The picture at the size of the window. Stage 0 bilinear, 1 the upscaling (EASU) and 2 the sharpening pass (RCAS) of
// AMD FidelityFX Super Resolution 1.
const float Sharpness = 0.87;       // exp2(-0.2), the default of FSR.
vec3 Sharpen(ivec2 Pixel)
{
    ivec2 Limit = textureSize(ColorTexture, 0) - 1;
    vec3 B = texelFetch(ColorTexture, clamp(Pixel + ivec2(0, -1), ivec2(0), Limit), 0).rgb;
    vec3 D = texelFetch(ColorTexture, clamp(Pixel + ivec2(-1, 0), ivec2(0), Limit), 0).rgb;
    vec3 E = texelFetch(ColorTexture, Pixel, 0).rgb;
    vec3 F = texelFetch(ColorTexture, clamp(Pixel + ivec2(1, 0), ivec2(0), Limit), 0).rgb;
    vec3 H = texelFetch(ColorTexture, clamp(Pixel + ivec2(0, 1), ivec2(0), Limit), 0).rgb;
    const vec3 Weights = vec3(0.5, 1.0, 0.5);
    float LB = dot(B, Weights), LD = dot(D, Weights), LE = dot(E, Weights), LF = dot(F, Weights), LH = dot(H, Weights);
    float Spread = max(max(max(LB, LD), max(LF, LH)), LE) - min(min(min(LB, LD), min(LF, LH)), LE);
    float Noise = clamp(abs(0.25 * (LB + LD + LF + LH) - LE) / max(Spread, 1.0 / 32768.0), 0.0, 1.0);
    Noise = 1.0 - 0.5 * Noise;
    vec3 Low = min(min(B, D), min(F, H));
    vec3 High = max(max(B, D), max(F, H));
    vec3 HitLow = Low / max(4.0 * High, vec3(1.0 / 32768.0));
    vec3 HitHigh = (1.0 - High) / min(4.0 * Low - 4.0, vec3(-1.0 / 32768.0));
    vec3 Lobes = max(-HitLow, HitHigh);
    float Lobe = max(-0.1875, min(max(Lobes.r, max(Lobes.g, Lobes.b)), 0.0)) * Sharpness * Noise;
    return clamp((Lobe * (B + D + F + H) + E) / (4.0 * Lobe + 1.0), 0.0, 1.0);
}
vec3 Upscale(vec2 UV)
{
    vec2 Size = vec2(textureSize(ColorTexture, 0));
    if (Stage == 1)
    {
        vec4 Low, High;
        vec4 Color = EdgeAdaptive(ColorTexture, UV * Size - 0.5, Size, Low, High);
        return clamp(Color, Low, High).rgb;
    }
    if (Stage == 2)
        return Sharpen(ivec2(UV * Size));
    return textureLod(ColorTexture, UV, 0.0).rgb;
}
