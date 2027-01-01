// The same as src/Drivers/Video/Common/Shaders/ScreenEffect.glsl, a change has to be made in both. The passes of FScreenEffect
// (Engine/Inc/ScreenEffect.h), whose X to W are Options4. TextureUV is the place in the copy of the scene, TextureUV3 the
// one in the view, which is a part of the scene on a split screen.
float4 SceneCopy(float2 UV, float Level)
{
    return Texture2.SampleLevel(Texture2Sampler, clamp(UV, 0.0, 1.0), Level);
}
float3 RadialBlur(float3 Scene, float2 ViewToScene, float Aspect)
{
    float3 Result = Scene;
    for (int Index = 1; Index <= int(Options4.y + 0.5); ++Index)
    {
        float2 Inset = float2(Aspect, 1.0) * Options4.x / float(Index);
        float2 Place = (TextureUV3 - Inset) / (1.0 - 2.0 * Inset);
        if (any(Place != clamp(Place, 0.0, 1.0)))
            continue;
        float3 Copy = SceneCopy(TextureUV + (Place - TextureUV3) * ViewToScene, 0.0).rgb;
        Result = lerp(Result, Copy, MaskTexture.SampleLevel(MaskTextureSampler, Place, 0.0).a * Options4.w);
    }
    return Result;
}
float3 Glow(float3 Scene, float2 ViewToScene, float Aspect, float Height)
{
    // Sizes are of a screen with 480 lines, a texel of the copy is four of its pixels.
    float Level = max(log2(Height / 120.0), 0.0);
    float2 Texel = float2(Aspect, 1.0) / 120.0 * ViewToScene;
    float3 Bright = (float3)0.0;
    float3 Marked = (float3)0.0;
    for (int Index = 0; Index < 16; ++Index)
    {
        float2 Offset = float2(float(Index % 4), float(Index / 4)) - 1.5;
        float Weight = (abs(Offset.x) < 1.0 ? 1.0 : 0.5) * (abs(Offset.y) < 1.0 ? 1.0 : 0.5) / 9.0;
        Bright += Weight * clamp(SceneCopy(TextureUV + Offset * 1.5 * Texel, Level).rgb - Options4.x, 0.0, 1.0);
    }
    // Wider, but from small texels: in large ones the color and the mark of a small light mix with the dark around it.
    for (int Index = 0; Index < 64; ++Index)
    {
        float2 Offset = float2(float(Index % 8), float(Index / 8)) - 3.5;
        float4 Place = SceneCopy(TextureUV + Offset * 1.6 * Texel, Level);
        Marked += exp(dot(Offset, Offset) * -0.1756) * Place.rgb * Place.a;
    }
    Marked *= 0.1155;
    return Scene + Bright * Options4.y * Options4.w + Marked * Options4.z;
}
// The picture with a quarter of the lines and columns of a screen with 480 lines, a little softer.
float3 Blurred(float2 ViewToScene, float Aspect, float Height)
{
    float Level = max(log2(Height / 120.0), 0.0);
    float2 Offset = float2(Aspect, 1.0) / 120.0 * ViewToScene * 0.25;
    return 0.25 * (SceneCopy(TextureUV + Offset, Level).rgb + SceneCopy(TextureUV - Offset, Level).rgb +
        SceneCopy(TextureUV + float2(Offset.x, -Offset.y), Level).rgb + SceneCopy(TextureUV + float2(-Offset.x, Offset.y), Level).rgb);
}
float3 ScreenEffect(int Effect)
{
    float3 Scene = SceneCopy(TextureUV, 0.0).rgb;
    float2 ViewPixel = float2(ddx(TextureUV3.x), ddy(TextureUV3.y));
    float2 ScenePixel = float2(ddx(TextureUV.x), ddy(TextureUV.y));
    float Aspect = abs(ViewPixel.x / ViewPixel.y);
    if (Effect == 102)
        return RadialBlur(Scene, ScenePixel / ViewPixel, Aspect);
    if (Effect == 103)
        return Glow(Scene, ScenePixel / ViewPixel, Aspect, 1.0 / abs(ViewPixel.y));
    if (Effect == 104)
    {
        float4 Lines = PlainSelfIlluminationTexture(TextureUV6);
        float3 Noise = Lines.a * (PlainMaskTexture(TextureUV3).rgb + PlainSpecularTexture(TextureUV5).rgb + Lines.rgb);
        return lerp(Scene, dot(Scene, float3(0.3, 0.59, 0.11)) + Noise, Options4.w);
    }
    if (Effect == 105)
        return SceneCopy(TextureUV, 0.0).rgb * Options4.x + SceneCopy(TextureUV2, 0.0).rgb * Options4.y +
            SceneCopy(TextureUV3, 0.0).rgb * Options4.z + SceneCopy(TextureUV5, 0.0).rgb * Options4.w;
    if (Effect == 107)
        return lerp(Scene, Blurred(ScenePixel / ViewPixel, Aspect, 1.0 / abs(ViewPixel.y)) * Options4.xyz, VertexColor.a * Options4.w);
    return pow(clamp((Scene - Options4.x) * Options4.y, 0.0, 1.0), (float3)Options4.z);
}
