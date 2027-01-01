// The passes of FScreenEffect (Engine/Inc/ScreenEffect.h), whose X to W are Options4. TextureUV is the place in the copy
// of the scene, TextureUV3 the one in the view, which is a part of the scene on a split screen.
vec4 SceneCopy(vec2 UV, float Level)
{
    return textureLod(Texture2, clamp(UV, 0.0, 1.0), Level);
}
vec3 RadialBlur(vec3 Scene, vec2 ViewToScene, float Aspect)
{
    vec3 Result = Scene;
    for (int Index = 1; Index <= int(Options4.y + 0.5); ++Index)
    {
        vec2 Inset = vec2(Aspect, 1.0) * Options4.x / float(Index);
        vec2 Place = (TextureUV3 - Inset) / (1.0 - 2.0 * Inset);
        if (Place != clamp(Place, 0.0, 1.0))
            continue;
        vec3 Copy = SceneCopy(TextureUV + (Place - TextureUV3) * ViewToScene, 0.0).rgb;
        Result = mix(Result, Copy, textureLod(MaskTexture, Place, 0.0).a * Options4.w);
    }
    return Result;
}
vec3 Glow(vec3 Scene, vec2 ViewToScene, float Aspect, float Height)
{
    // Sizes are of a screen with 480 lines, a texel of the copy is four of its pixels.
    float Level = max(log2(Height / 120.0), 0.0);
    vec2 Texel = vec2(Aspect, 1.0) / 120.0 * ViewToScene;
    vec3 Bright = vec3(0.0);
    vec3 Marked = vec3(0.0);
    for (int Index = 0; Index < 16; ++Index)
    {
        vec2 Offset = vec2(float(Index % 4), float(Index / 4)) - 1.5;
        float Weight = (abs(Offset.x) < 1.0 ? 1.0 : 0.5) * (abs(Offset.y) < 1.0 ? 1.0 : 0.5) / 9.0;
        Bright += Weight * clamp(SceneCopy(TextureUV + Offset * 1.5 * Texel, Level).rgb - Options4.x, 0.0, 1.0);
    }
    // Wider, but from small texels: in large ones the color and the mark of a small light mix with the dark around it.
    for (int Index = 0; Index < 64; ++Index)
    {
        vec2 Offset = vec2(float(Index % 8), float(Index / 8)) - 3.5;
        vec4 Place = SceneCopy(TextureUV + Offset * 1.6 * Texel, Level);
        Marked += exp(dot(Offset, Offset) * -0.1756) * Place.rgb * Place.a;
    }
    Marked *= 0.1155;
    return Scene + Bright * Options4.y * Options4.w + Marked * Options4.z;
}
// The picture with a quarter of the lines and columns of a screen with 480 lines, a little softer.
vec3 Blurred(vec2 ViewToScene, float Aspect, float Height)
{
    float Level = max(log2(Height / 120.0), 0.0);
    vec2 Offset = vec2(Aspect, 1.0) / 120.0 * ViewToScene * 0.25;
    return 0.25 * (SceneCopy(TextureUV + Offset, Level).rgb + SceneCopy(TextureUV - Offset, Level).rgb +
        SceneCopy(TextureUV + vec2(Offset.x, -Offset.y), Level).rgb + SceneCopy(TextureUV + vec2(-Offset.x, Offset.y), Level).rgb);
}
vec3 ScreenEffect(int Effect)
{
    vec3 Scene = SceneCopy(TextureUV, 0.0).rgb;
    vec2 ViewPixel = vec2(dFdx(TextureUV3.x), dFdy(TextureUV3.y));
    vec2 ScenePixel = vec2(dFdx(TextureUV.x), dFdy(TextureUV.y));
    float Aspect = abs(ViewPixel.x / ViewPixel.y);
    if (Effect == 102)
        return RadialBlur(Scene, ScenePixel / ViewPixel, Aspect);
    if (Effect == 103)
        return Glow(Scene, ScenePixel / ViewPixel, Aspect, 1.0 / abs(ViewPixel.y));
    if (Effect == 104)
    {
        vec4 Lines = texture(SelfIlluminationTexture, TextureUV6);
        vec3 Noise = Lines.a * (texture(MaskTexture, TextureUV3).rgb + texture(SpecularTexture, TextureUV5).rgb + Lines.rgb);
        return mix(Scene, dot(Scene, vec3(0.3, 0.59, 0.11)) + Noise, Options4.w);
    }
    if (Effect == 105)
        return SceneCopy(TextureUV, 0.0).rgb * Options4.x + SceneCopy(TextureUV2, 0.0).rgb * Options4.y +
            SceneCopy(TextureUV3, 0.0).rgb * Options4.z + SceneCopy(TextureUV5, 0.0).rgb * Options4.w;
    if (Effect == 107)
        return mix(Scene, Blurred(ScenePixel / ViewPixel, Aspect, 1.0 / abs(ViewPixel.y)) * Options4.xyz, VertexColor.a * Options4.w);
    return pow(clamp((Scene - Options4.x) * Options4.y, 0.0, 1.0), vec3(Options4.z));
}
