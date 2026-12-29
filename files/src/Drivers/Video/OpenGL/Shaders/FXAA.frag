#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp samplerCube;
uniform sampler2D ColorTexture;
uniform struct FParameters
{
    vec2 InvOutputResolution;
    vec2 InvSceneResolution;
} Params;
layout(location = 0) out vec4 OutputColor;

float Luma(vec3 Color)
{
    return dot(Color, vec3(0.299, 0.587, 0.114));
}

void main()
{
    vec2 UV = gl_FragCoord.xy * Params.InvOutputResolution;
    vec3 RGBNW = textureLod(ColorTexture, UV + vec2(-1.0, -1.0) * Params.InvOutputResolution, 0.0).rgb;
    vec3 RGBNE = textureLod(ColorTexture, UV + vec2(1.0, -1.0) * Params.InvOutputResolution, 0.0).rgb;
    vec3 RGBSW = textureLod(ColorTexture, UV + vec2(-1.0, 1.0) * Params.InvOutputResolution, 0.0).rgb;
    vec3 RGBSE = textureLod(ColorTexture, UV + vec2(1.0, 1.0) * Params.InvOutputResolution, 0.0).rgb;
    vec3 RGBM = textureLod(ColorTexture, UV, 0.0).rgb;
    float LumaNW = Luma(RGBNW);
    float LumaNE = Luma(RGBNE);
    float LumaSW = Luma(RGBSW);
    float LumaSE = Luma(RGBSE);
    float LumaM = Luma(RGBM);
    float LumaMin = min(LumaM, min(min(LumaNW, LumaNE), min(LumaSW, LumaSE)));
    float LumaMax = max(LumaM, max(max(LumaNW, LumaNE), max(LumaSW, LumaSE)));
    if (LumaMax - LumaMin < max(0.0312, LumaMax * 0.125))
    {
        OutputColor = vec4(RGBM, 1.0);
        return;
    }
    vec2 Direction = vec2(
        -((LumaNW + LumaNE) - (LumaSW + LumaSE)),
        (LumaNW + LumaSW) - (LumaNE + LumaSE));
    float Reduce = max((LumaNW + LumaNE + LumaSW + LumaSE) * 0.03125, 0.0078125);
    float Reciprocal = 1.0 / (min(abs(Direction.x), abs(Direction.y)) + Reduce);
    Direction = clamp(Direction * Reciprocal, vec2(-8.0), vec2(8.0)) * Params.InvOutputResolution;
    vec3 RGBA = 0.5 * (textureLod(ColorTexture, UV + Direction * (-1.0 / 6.0), 0.0).rgb +
        textureLod(ColorTexture, UV + Direction * (1.0 / 6.0), 0.0).rgb);
    vec3 RGBB = RGBA * 0.5 + 0.25 * (textureLod(ColorTexture, UV - Direction * 0.5, 0.0).rgb +
        textureLod(ColorTexture, UV + Direction * 0.5, 0.0).rgb);
    OutputColor = vec4(RGBB, 1.0);
}
