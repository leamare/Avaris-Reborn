// The material formulas of the UC2 pixel shaders. The Vulkan and OpenGL renderers
// have their own copies, a change has to be made in all of them.
struct FVertex
{
    float4 Position : POSITION;
    float4 Color : COLOR;
    float2 UV : TEXCOORD0;
    float2 UV2 : TEXCOORD1;
    float2 UV3 : TEXCOORD2;
    float2 UV4 : TEXCOORD3;
    float2 UV5 : TEXCOORD4;
    float2 UV6 : TEXCOORD5;
    float2 UV7 : TEXCOORD6;
    float2 UV8 : TEXCOORD7;
    float2 UV9 : TEXCOORD8;
    float4 ProjectorAttenuation : TEXCOORD9;
    float FogDepth : TEXCOORD10;
    float3 ReflectionDirection : TEXCOORD11;
};
struct FPixel
{
    float4 Position : SV_Position;
    float4 Color : COLOR;
    float2 UV : TEXCOORD0;
    float2 UV2 : TEXCOORD1;
    float2 UV3 : TEXCOORD2;
    float2 UV4 : TEXCOORD3;
    float2 UV5 : TEXCOORD4;
    float2 UV6 : TEXCOORD5;
    float2 UV7 : TEXCOORD6;
    float2 UV8 : TEXCOORD7;
    float2 UV9 : TEXCOORD8;
    float4 ProjectorAttenuation : TEXCOORD9;
    float FogDepth : TEXCOORD10;
    float3 ReflectionDirection : TEXCOORD11;
};
FPixel VertexMain(FVertex Vertex)
{
    FPixel Result;
    Result.Position = Vertex.Position;
    Result.Color = Vertex.Color.bgra;
    Result.UV = Vertex.UV;
    Result.UV2 = Vertex.UV2;
    Result.UV3 = Vertex.UV3;
    Result.UV4 = Vertex.UV4;
    Result.UV5 = Vertex.UV5;
    Result.UV6 = Vertex.UV6;
    Result.UV7 = Vertex.UV7;
    Result.UV8 = Vertex.UV8;
    Result.UV9 = Vertex.UV9;
    Result.ProjectorAttenuation = Vertex.ProjectorAttenuation;
    Result.FogDepth = Vertex.FogDepth;
    Result.ReflectionDirection = Vertex.ReflectionDirection;
    return Result;
}

// FD3D11Material in D3D11Context.cpp.
cbuffer Material : register(b0)
{
    float4 Tint;
    float4 Options;
    float4 Options2;
    float4 Options3;
    float4 Options4;
    float4 Options5;
    float4 Options6;
    float4 Options7;
    uint FogColorBits;
    int OcclusionStep;      // 0 without ambient occlusion, otherwise pixels per texel of its texture.
    int Reactive;           // Instead of the color how much it covers what is behind, for FD3D11Context::GetReactive.
};
// Given to the compiler, because the filters make the shader much longer.
static const int TextureFilter = TEXTURE_FILTER;
#include "TextureFilter.hlsl"
static float4 Pixel;
static float4 VertexColor;
static float2 TextureUV;
static float2 TextureUV2;
static float2 TextureUV3;
static float2 TextureUV4;
static float2 TextureUV5;
static float2 TextureUV6;
static float2 TextureUV7;
static float2 TextureUV8;
static float2 TextureUV9;
static float4 ProjectorAtten;
static float FogDepth;
static float3 ReflectionDirection;
static float4 OutputColor;
// The filters are long, so Shade applies them once to every texture instead of at each place that reads one.
#define DECLARE_TEXTURE(Name, Slot) \
    Texture2D<float4> Name : register(t##Slot); \
    SamplerState Name##Sampler : register(s##Slot); \
    static float4 Filtered##Name; \
    float4 Plain##Name(float2 UV) { return Name.Sample(Name##Sampler, UV); } \
    float4 Sample##Name(float2 UV) { return TextureFilter == 0 ? Plain##Name(UV) : Filtered##Name; }
DECLARE_TEXTURE(BaseTexture, 0)
DECLARE_TEXTURE(Texture2, 1)
DECLARE_TEXTURE(MaskTexture, 2)
DECLARE_TEXTURE(LightmapTexture, 3)
DECLARE_TEXTURE(SpecularTexture, 4)
DECLARE_TEXTURE(SelfIlluminationTexture, 5)
DECLARE_TEXTURE(SpecularMaskTexture, 6)
DECLARE_TEXTURE(OpacityTexture, 7)
DECLARE_TEXTURE(CombinerTexture, 9)
TextureCube<float4> ReflectionCubeTexture : register(t8);
SamplerState ReflectionCubeTextureSampler : register(s8);
Texture2D<float> OcclusionTexture : register(t10);
void FilterTextures(bool Layers)
{
    FilteredBaseTexture = FilterTexture(BaseTexture, BaseTextureSampler, TextureUV, PlainBaseTexture(TextureUV));
    FilteredTexture2 = FilterTexture(Texture2, Texture2Sampler, TextureUV2, PlainTexture2(TextureUV2));
    FilteredMaskTexture = FilterTexture(MaskTexture, MaskTextureSampler, TextureUV3, PlainMaskTexture(TextureUV3));
    // Otherwise it is a lightmap, which stays as it is.
    if (Layers)
        FilteredLightmapTexture = FilterTexture(LightmapTexture, LightmapTextureSampler, TextureUV4, PlainLightmapTexture(TextureUV4));
    FilteredSpecularTexture = FilterTexture(SpecularTexture, SpecularTextureSampler, TextureUV5, PlainSpecularTexture(TextureUV5));
    FilteredSelfIlluminationTexture = FilterTexture(SelfIlluminationTexture, SelfIlluminationTextureSampler, TextureUV6, PlainSelfIlluminationTexture(TextureUV6));
    FilteredSpecularMaskTexture = FilterTexture(SpecularMaskTexture, SpecularMaskTextureSampler, TextureUV7, PlainSpecularMaskTexture(TextureUV7));
    FilteredOpacityTexture = FilterTexture(OpacityTexture, OpacityTextureSampler, TextureUV8, PlainOpacityTexture(TextureUV8));
    FilteredCombinerTexture = FilterTexture(CombinerTexture, CombinerTextureSampler, TextureUV9, PlainCombinerTexture(TextureUV9));
}
// Called with the final color of every material.
float4 ApplyFog(float4 Color)
{
    if (OcclusionStep != 0)
    {
        // What glows needs no light from around.
        float Glow = smoothstep(0.6, 1.0, max(Color.r, max(Color.g, Color.b)));
        Color.rgb *= lerp(OcclusionTexture.Load(int3(uint2(Pixel.xy) / uint(OcclusionStep), 0)).r, 1.0, Glow);
    }
    float FogStart = Options6.w;
    float FogEnd = Options7.x;
    if (FogEnd > FogStart)
    {
        uint PackedColor = FogColorBits;
        float3 FogColor = float3(float(PackedColor & 255u), float((PackedColor >> 8) & 255u), float((PackedColor >> 16) & 255u)) / 255.0;
        float Factor = clamp((FogEnd - FogDepth) / (FogEnd - FogStart), 0.0, 1.0);
        Color.rgb = lerp(FogColor, Color.rgb, Factor);
    }
    if (Reactive != 0)
    {
        float Brightness = max(Color.r, max(Color.g, Color.b));
        float3 Change = abs(Color.rgb * 2.0 - 1.0);
        float Amount = Reactive == 1 ? Color.a : Reactive == 2 ? Brightness : Reactive == 3 ? max(Change.r, max(Change.g, Change.b)) : Color.a * Brightness;
        return (float4)clamp(Amount, 0.0, 0.9);
    }
    return Color;
}
float4 CombinerSample(int Slot)
{
    return Slot == 1 ? SampleTexture2(TextureUV2) : Slot == 2 ? SampleMaskTexture(TextureUV3) : SampleCombinerTexture(TextureUV9);
}
// One UCombiner, blended like the texture stages of D3D8 HandleCombinedMaterial. The bits of Step are described
// at D3D11CombinerStep.
float4 CombineStep(float4 Current, int Step)
{
    float4 Operand = CombinerSample((Step >> 6) & 3);
    bool Swapped = (Step & 1024) != 0;
    bool InvertMask = (Step & 2048) != 0;
    int MaskSource = (Step >> 12) & 7;
    int MaskValue = Step >> 15;
    float4 MaskSample = MaskSource == 3 ? CombinerSample(MaskValue) : Swapped ? Current : Operand;
    float MaskAlpha = MaskSource == 3 ? MaskSample.a : MaskSource == 1 ? Operand.a : MaskSource == 2 ? VertexColor.a :
        MaskSource == 4 ? float(MaskValue) / 255.0 : Current.a;
    if (InvertMask)
        MaskAlpha = 1.0 - MaskAlpha;
    // Only a mask that takes a stage of its own replaces the current alpha.
    if (MaskSource == 3 || InvertMask)
        Current.a = MaskAlpha;
    float4 First = Swapped ? Operand : Current;
    float4 Second = Swapped ? Current : Operand;
    int Operation = Step & 7;
    int AlphaOperation = (Step >> 3) & 7;
    float3 Color = First.rgb;
    if (Operation == 1)
        Color = Second.rgb;
    else if (Operation == 2)
        Color = First.rgb * Second.rgb * float(1 << ((Step >> 8) & 3));
    else if (Operation == 3)
        Color = First.rgb + Second.rgb;
    else if (Operation == 4)
        Color = Second.rgb - First.rgb;
    else if (Operation == 5)
        Color = lerp(First.rgb, Second.rgb, MaskAlpha);
    else if (Operation == 6)
        Color = Second.rgb + First.rgb * Second.a;
    else if (Operation == 7)
        Color = MaskSample.rgb;
    float Alpha = Current.a;
    if (AlphaOperation == 1)
        Alpha = First.a * Second.a;
    else if (AlphaOperation == 2)
        Alpha = First.a + Second.a;
    else if (AlphaOperation == 3)
        Alpha = First.a;
    else if (AlphaOperation == 4)
        Alpha = Second.a;
    return clamp(float4(Color, Alpha), 0.0, 1.0);
}
// The steps are stored from the outermost combiner to the innermost one.
float4 Combine(float4 Current)
{
    int3 Steps = int3(Options4.xyz + 0.5);
    if (Steps.z != 0)
        Current = CombineStep(Current, Steps.z);
    if (Steps.y != 0)
        Current = CombineStep(Current, Steps.y);
    if (Steps.x != 0)
        Current = CombineStep(Current, Steps.x);
    return Current;
}
#include "ScreenEffect.hlsl"
void Shade()
{
    if (TextureFilter != 0)
    {
        int Kind = int(Options3.w + 0.5);
        FilterTextures(Kind == 1 || Kind == 2 || Kind == 90 || Kind == 100);
    }
    float4 Base = VertexColor * Tint;
    if ((int(Options5.x + 0.5) & 2048) != 0)
    {
        float4 Projected = SampleBaseTexture(TextureUV);
        Projected.rgb = lerp((float3)(127.0 / 255.0), Projected.rgb, VertexColor.a * SampleOpacityTexture(TextureUV8).a);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((int(Options5.x + 0.5) & 4096) != 0)
    {
        float4 Particle = lerp(SampleBaseTexture(TextureUV), SampleTexture2(TextureUV2), VertexColor.a);
        Particle.rgb *= VertexColor.rgb;
        if (Options.x >= 0.0 && Particle.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Particle);
        return;
    }
    int Flags = int(Options5.x + 0.5);
    if ((Flags & 1048576) != 0)
    {
        float4 Particle = lerp(VertexColor, SampleBaseTexture(TextureUV), VertexColor.a);
        if (Options.x >= 0.0 && Particle.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Particle);
        return;
    }
    if ((Flags & 16384) != 0)
    {
        float4 Projected = SampleBaseTexture(TextureUV);
        float3 Direction = ProjectorAtten.xyz;
        float Facing = clamp(Direction.z * rsqrt(max(dot(Direction, Direction), 1e-8)), 0.0, 1.0);
        float Fade = Facing * SampleTexture2(TextureUV2).a * SampleOpacityTexture(TextureUV8).a;
        Projected.rgb = lerp((float3)(127.0 / 255.0), Projected.rgb, Fade);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((Flags & 8192) != 0)
    {
        float4 First = SampleBaseTexture(TextureUV);
        float4 Second = SampleTexture2(TextureUV2);
        float3 Color = clamp(Second.rgb + Second.a * First.rgb, 0.0, 1.0);
        if ((Flags & 1024) == 0)
            Color *= VertexColor.rgb * ((Flags & 512) != 0 ? 2.0 : 1.0);
        float4 Combined = float4(Color, First.a) * Tint;
        if (Options.x >= 0.0 && Combined.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Combined);
        return;
    }
    if ((Flags & 1024) != 0)
        Base = Tint;
    int SkinShader = int(Options3.w + 0.5);
    int TerrainLayers = int(Options7.w + 0.5);
    if (SkinShader == 1 || SkinShader == 2)
    {
        float4 Weights = PlainBaseTexture(TextureUV);
        float4 Layered = SampleTexture2(TextureUV2) * Weights.r;
        Layered += SampleMaskTexture(TextureUV3) * Weights.g;
        Layered += SampleLightmapTexture(TextureUV4) * Weights.b;
        if (TerrainLayers > 3)
            Layered += SampleSpecularTexture(TextureUV5) * Weights.a;
        OutputColor = ApplyFog(Layered * Base * 2.0);
        return;
    }
    if (SkinShader == 100)
    {
        float4 Layered = SampleBaseTexture(TextureUV) * SampleTexture2(TextureUV2);
        if (TerrainLayers > 1)
            Layered += SampleMaskTexture(TextureUV3) * SampleLightmapTexture(TextureUV4);
        if (TerrainLayers > 2)
            Layered += SampleSpecularTexture(TextureUV5) * SampleSelfIlluminationTexture(TextureUV6);
        if (TerrainLayers > 3)
            Layered += SampleSpecularMaskTexture(TextureUV7) * SampleOpacityTexture(TextureUV8);
        OutputColor = ApplyFog(float4(Layered.rgb * Base.rgb * 2.0, Base.a));
        return;
    }
    if (SkinShader == 101)
    {
        float4 Layer = SampleBaseTexture(TextureUV);
        float Alpha = SampleTexture2(TextureUV2).a;
        if ((int(Options5.x + 0.5) & 256) != 0)
            Alpha *= Layer.a;
        Base.rgb = Layer.rgb * Base.rgb * Options3.y;
        Base.a = Alpha;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 13 && SkinShader <= 16)
    {
        float4 Diffuse = SampleMaskTexture(TextureUV3);
        // DistortionAccum.vsh and .psh: far away it fades, the alpha of the color softens its edge.
        float Far = clamp(FogDepth / 5000.0, 0.0, 1.0);
        float2 Distort = abs(SampleBaseTexture(TextureUV).rg * 2.0 - 1.0) * Options7.x * (1.0 - Far * Far) * VertexColor.a * Diffuse.a;
        float2 ScreenUV = Pixel.xy * Options7.yz;
        Base = PlainTexture2(ScreenUV + Distort * Options7.yz);
        if (SkinShader != 13)
        {
            // The passes of Additive, Modulated and SubtractiveDistortion.psh in one, like on Direct3D 8.
            float3 Color = Diffuse.rgb * Options4.rgb * lerp(1.0, Diffuse.a * VertexColor.a, Options4.a);
            Base.rgb = SkinShader == 14 ? Base.rgb * Color * 2.0 : SkinShader == 15 ? Base.rgb + Color : Base.rgb - Color;
            Base.rgb = clamp(Base.rgb, 0.0, 1.0);
        }
        Base.a = Diffuse.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = Base;
        return;
    }
    if (SkinShader >= 102 && SkinShader <= 106)
    {
        OutputColor = float4(ScreenEffect(SkinShader), 1.0);
        return;
    }
    if (SkinShader >= 91 && SkinShader <= 93)
    {
        // PlayerCam*.psh: a monitor. The view is squeezed into it, hence the average.
        float2 AlongX = ddx(TextureUV);
        float2 AlongY = ddy(TextureUV);
        float3 Scene = (float3)0.0;
        for (int Index = 0; Index < 16; ++Index)
            Scene += Texture2.SampleLevel(Texture2Sampler, clamp(TextureUV + AlongX * (float(Index % 4) - 1.5) / 4.0 + AlongY * (float(Index / 4) - 1.5) / 4.0, 0.0, 1.0), 0.0).rgb / 16.0;
        if (SkinShader > 91)
        {
            float3 Noise = SampleSpecularTexture(TextureUV5).rgb;
            if (SkinShader == 93)
                Noise = clamp(Noise + SampleSelfIlluminationTexture(TextureUV6).rgb, 0.0, 1.0);
            Scene = lerp(Scene, Noise, SampleMaskTexture(TextureUV3).a);
        }
        OutputColor = float4(Scene, 1.0);
        return;
    }
    if (SkinShader == 88)
    {
        // MaskedLuminance.psh: takes the color out of what is behind it.
        float3 Scene = Texture2.SampleLevel(Texture2Sampler, Pixel.xy * Options7.yz, 0.0).rgb;
        float Amount = SampleMaskTexture(TextureUV3).a;
        float Brightness = dot(Scene, float3(0.3, 0.59, 0.11));
        OutputColor = float4(lerp(Scene, float3(Brightness, Brightness, Brightness), Amount), Amount);
        return;
    }
    if (SkinShader == 95 || SkinShader == 96)
    {
        // ColorRemap.psh: the brightness of the scene looks up a ramp of colors. The whole view is usually
        // squeezed into the small screen of a weapon, hence the average.
        float2 AlongX = ddx(TextureUV);
        float2 AlongY = ddy(TextureUV);
        float3 Scene = (float3)0.0;
        for (int Index = 0; Index < 16; ++Index)
            Scene += Texture2.SampleLevel(Texture2Sampler, clamp(TextureUV + AlongX * (float(Index % 4) - 1.5) / 4.0 + AlongY * (float(Index / 4) - 1.5) / 4.0, 0.0, 1.0), 0.0).rgb / 16.0;
        float Brightness = clamp(dot(Scene, float3(0.3, 0.59, 0.11)), 0.002, 0.998);
        float3 Color = BaseTexture.SampleLevel(BaseTextureSampler, float2(Brightness, Brightness), 0.0).rgb;
        if (SkinShader == 96)
            Color = lerp(Scene, Color, SampleMaskTexture(TextureUV3).a);
        OutputColor = float4(lerp(Scene, Color, Options4.a), 1.0);
        return;
    }
    if (SkinShader == 90)
    {
        float4 Opacity = SampleBaseTexture(TextureUV);
        float4 First = SampleTexture2(TextureUV2);
        float4 Second = SampleMaskTexture(TextureUV3);
        float4 Third = SampleLightmapTexture(TextureUV4);
        int Count = int(Options5.z + 0.5);
        float3 Attenuation = ProjectorAtten.xyz;
        if (Count < 2)
            Attenuation.y = 0.0;
        if (Count < 3)
            Attenuation.z = 0.0;
        float FirstAlpha = First.a * Attenuation.x;
        float SecondAlpha = Second.a * Attenuation.y;
        float ThirdAlpha = Third.a * Attenuation.z;
        int Mode = int(Options5.w + 0.5);
        if (Mode == 3)
        {
            Base.rgb = (First.rgb * Attenuation.x + Second.rgb * Attenuation.y + Third.rgb * Attenuation.z) * Opacity.a;
            Base.a = clamp(FirstAlpha + SecondAlpha + ThirdAlpha, 0.0, 1.0);
        }
        else if (Mode == 1)
        {
            float3 Midpoint = (float3)(127.0 / 255.0);
            float3 FirstColor = (First.rgb * Attenuation.x + Midpoint * (1.0 - Attenuation.x)) * 2.0;
            float3 SecondColor = Count >= 2 ? (Second.rgb * Attenuation.y + Midpoint * (1.0 - Attenuation.y)) * 2.0 : (float3)(1.0);
            float3 ThirdColor = Count >= 3 ? Third.rgb * Attenuation.z + Midpoint * (1.0 - Attenuation.z) : (float3)(1.0);
            Base.rgb = FirstColor * SecondColor * ThirdColor;
            Base.a = Opacity.a;
        }
        else
        {
            Base.rgb = First.rgb * FirstAlpha + Second.rgb * SecondAlpha + Third.rgb * ThirdAlpha;
            Base.a = clamp(FirstAlpha + SecondAlpha + ThirdAlpha, 0.0, 1.0) * Opacity.a;
        }
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 63 && SkinShader <= 66)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float3 Specular = SampleSpecularTexture(TextureUV5).rgb;
        if (SkinShader >= 65)
            Specular *= SampleMaskTexture(TextureUV3).a;
        if ((SkinShader & 1) == 0)
            Base.rgb = (Diffuse.rgb + Specular) * Base.rgb * 2.0;
        else
            Base.rgb = Diffuse.rgb * Base.rgb * 2.0 + Specular;
        Base.a = Diffuse.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 94)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        Base.rgb = Diffuse.rgb * Base.rgb * 2.0;
        Base.a = SampleOpacityTexture(TextureUV8).a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 18 && SkinShader <= 26)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float4 Specular = SampleSpecularTexture(TextureUV5);
        float4 Rim = SampleSelfIlluminationTexture(TextureUV6);
        // The min() calls are the Xbox registers saturating between instructions.
        float4 Shine = min(Specular * Diffuse.a + Rim, 1.0);
        if (SkinShader == 18 || SkinShader == 23)
            Base = min(Diffuse * Base * 2.0, 1.0) * Options4 + Shine;
        else if (SkinShader == 19)
            Base = min((Diffuse + Shine) * Base, 1.0) * 2.0 * Options4;
        else if (SkinShader == 24)
            Base = min(min(Diffuse + Shine, 1.0) * Base * 2.0, 1.0) * Options4;
        else
        {
            // Team skins (TeamSkinShader*.psh): any diffuse alpha selects the unlit
            // team color, the rest is lit diffuse; specular is masked by stage 3.
            // c1 is 16 in the engine, but Xbox constants end at 1.
            float3 Lighting = Base.rgb;
            float Team = clamp(Diffuse.a * 8.0, 0.0, 1.0);
            float3 TeamColor = Options4.rgb * Diffuse.rgb;
            if (SkinShader == 22)
                TeamColor *= Diffuse.a;
            float3 Highlight = Specular.rgb * SampleSpecularMaskTexture(TextureUV7).a;
            if (SkinShader <= 22)
                Highlight += Rim.rgb;
            if (SkinShader == 21 || SkinShader == 26)
                Highlight = min(Highlight * 2.0, 1.0) * Lighting;
            else if (SkinShader == 22)
                Highlight = min(Highlight, 1.0) * Lighting;
            Base.rgb = lerp(min(Diffuse.rgb * Lighting * 2.0, 1.0), TeamColor, Team) + Highlight;
            Base.a = SkinShader == 22 ? Options4.a : Team;
        }
        Base.rgb = min(Base.rgb, 1.0);
        if (SkinShader <= 19)
            Base.a = Options4.a;
        if (SkinShader >= 23)
            Base.a = SampleMaskTexture(TextureUV3).a + Options4.a - 0.5;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 27 && SkinShader <= 30)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float4 Specular = SampleSpecularTexture(TextureUV5).rgba * SampleSelfIlluminationTexture(TextureUV6).a;
        float TeamMask = SampleSpecularMaskTexture(TextureUV7).a;
        if (SkinShader == 27)
            Base = Diffuse * Base * 2.0 + Specular;
        else if (SkinShader == 28)
            Base = (Diffuse + Specular) * Base * 2.0;
        else if (SkinShader == 29)
            Base = Diffuse * Base * 2.0;
        else
            Base = Diffuse;
        Base = lerp(Base, Options4 * Base, TeamMask);
        if (SkinShader == 30)
            Base.rgb *= PlainLightmapTexture(clamp(TextureUV4, (float2)(0.0), (float2)(1.0))).rgb;
        Base.a = Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 74)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float3 Specular = SampleSpecularTexture(TextureUV5).rgb * Options4.rgb;
        float EmissiveMask = SampleSpecularMaskTexture(TextureUV7).a;
        float Blend = clamp(EmissiveMask * 16.0, 0.0, 1.0);
        Base.rgb = lerp(Diffuse.rgb * Base.rgb * 2.0, Specular, Blend);
        Base.a = EmissiveMask * Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 68 && SkinShader <= 70)
    {
        // EmissiveSkinShader*.psh: the diffuse alpha masks the specular, a rim light comes on top.
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float3 Shine = min(SampleSpecularTexture(TextureUV5).rgb * Diffuse.a + SampleSelfIlluminationTexture(TextureUV6).rgb, 1.0);
        float EmissiveMask = SampleSpecularMaskTexture(TextureUV7).a;
        float Blend = clamp(EmissiveMask * 8.0, 0.0, 1.0) * Options4.a;
        if (SkinShader != 68)
            Shine *= Base.rgb * 2.0;
        Base.rgb = min(lerp(min(Diffuse.rgb * Base.rgb * 2.0, 1.0), Diffuse.rgb * Options4.rgb, Blend) + Shine, 1.0);
        Base.a = SkinShader == 70 ? Options4.a : SkinShader == 69 ? EmissiveMask : Blend;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 72 || SkinShader == 73)
    {
        float4 Diffuse = SampleBaseTexture(TextureUV);
        float4 Specular = SampleSpecularTexture(TextureUV5).rgba;
        Specular.rgb *= SampleSelfIlluminationTexture(TextureUV6).a;
        float4 Emissive = Diffuse * Options4;
        float EmissiveMask = SampleSpecularMaskTexture(TextureUV7).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        if (SkinShader == 73)
            Base = (Diffuse + Specular) * Base * 2.0;
        else
            Base = Diffuse * Base * 2.0 + Specular;
        Base.rgb = lerp(Base.rgb, Emissive.rgb, Blend);
        Base.a = Specular.a * Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    bool Combined = (Flags & 131072) != 0;
    bool CombinedLit = Combined && (Flags & 262144) != 0;
    if (CombinedLit)
        Base = Tint;
    if (Options.y > 0.5)
        Base *= SampleBaseTexture(TextureUV);
    if (CombinedLit)
    {
        Base = Combine(Base);
        if ((Flags & 1024) == 0)
            Base.rgb *= VertexColor.rgb;
    }
    if ((Flags & 512) != 0)
    {
        Base.rgb *= 2.0;
        if (Options6.z > 0.5)
            Base.rgb = clamp(Base.rgb, 0.0, 1.0);
    }
    // Without a shader D3D8 SetSimpleMaterial lights only the innermost operand.
    if (Combined && !CombinedLit)
        Base = Combine(clamp(Base, 0.0, 1.0));
    if (Options3.x > 0.5 && (Options3.w < 70.5 || Options3.w > 71.5))
    {
        if (Options3.z > 0.5)
            Base = (float4)(1.0);
        Base.rgb *= PlainLightmapTexture(clamp(TextureUV4, (float2)(0.0), (float2)(1.0))).rgb * Options3.y;
    }
    if (Options3.w > 70.5 && Options3.w < 71.5)
    {
        float EmissiveMask = SampleMaskTexture(TextureUV3).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        float3 Diffuse = Options.y > 0.5 ? SampleBaseTexture(TextureUV).rgb : (float3)(1.0);
        Base.rgb = lerp(Base.rgb * 2.0, Diffuse * Options4.rgb, Blend);
        Base.a = EmissiveMask * Options4.a;
    }
    if ((Flags & 64) != 0)
    {
        float Mask = SampleMaskTexture(TextureUV3).a;
        Base.rgb = lerp(Base.rgb, SampleSelfIlluminationTexture(TextureUV6).rgb, Mask);
        Base.a = Mask;
    }
    if (Options6.z > 0.5)
        Base.rgb *= SampleTexture2(TextureUV2).rgb * 2.0;
    if ((Flags & 2) != 0 || (Flags & 32768) != 0)
    {
        float SpecularMask = 1.0;
        if ((Flags & 4) != 0)
            SpecularMask = Base.a;
        else if ((Flags & 8) != 0)
            SpecularMask = SampleSpecularMaskTexture(TextureUV7).a;
        else if ((Flags & 32) != 0)
            SpecularMask = Options5.y;
        float3 SpecularTerm = (Flags & 128) != 0 ? VertexColor.rgb : (float3)SpecularMask;
        float3 SpecularSample = (Flags & 32768) != 0
            ? ReflectionCubeTexture.Sample(ReflectionCubeTextureSampler, ReflectionDirection).rgb
            : SampleSpecularTexture(TextureUV5).rgb;
        Base.rgb += SpecularSample * SpecularTerm;
    }
    float4 Second = SampleTexture2(TextureUV2);
    float4 Mask = SampleMaskTexture(TextureUV3);
    int Operation = int(Options.z + 0.5);
    int AlphaOperation = int(Options2.x + 0.5);
    float MaskAlpha = Options2.z > 0.5 ? Mask.a : Second.a;
    if (Operation == 5 && Options2.z <= 0.5 &&
        (int(Options5.x + 0.5) & 65536) != 0)
        MaskAlpha = Second.a;
    else if (Operation == 5 && Options2.z <= 0.5)
        MaskAlpha = Base.a;
    if (Options2.w > 0.5)
        MaskAlpha = 1.0 - MaskAlpha;
    float3 Color = Base.rgb;
    if (Combined || Operation == 0)
        Color = Base.rgb;
    else if (Operation == 1)
        Color = Second.rgb;
    else if (Operation == 2)
        Color = Base.rgb * Second.rgb * Options.w;
    else if (Operation == 3)
        Color = Base.rgb + Second.rgb;
    else if (Operation == 4)
        Color = Base.rgb - Second.rgb;
    else if (Operation == 5)
        Color = lerp(Base.rgb, Second.rgb, MaskAlpha);
    else if (Operation == 6)
        Color = Base.rgb + Second.rgb * MaskAlpha;
    else if (Operation == 7)
        Color = Options2.z > 0.5 ? Mask.rgb : Second.rgb;
    float Alpha = Base.a;
    if (Combined)
        Alpha = Base.a;
    else if (Operation == 5 && AlphaOperation == 4 &&
        (int(Options5.x + 0.5) & 65536) != 0)
        Alpha = Second.a;
    else if (AlphaOperation == 0 && Options2.z > 0.5 && Options3.w < 70.5)
        Alpha = MaskAlpha;
    else if (AlphaOperation == 1)
        Alpha = Base.a * MaskAlpha;
    else if (AlphaOperation == 2)
        Alpha = Base.a + MaskAlpha;
    else if (AlphaOperation == 4)
        Alpha = Second.a;
    if (Options6.x > 2.5)
        Alpha = clamp(SampleOpacityTexture(TextureUV8).a + Options6.y, 0.0, 1.0);
    else if (Options6.x > 0.5)
    {
        float Opacity = Options6.y;
        if (Options6.x < 1.5)
            Opacity *= SampleOpacityTexture(TextureUV8).a;
        Alpha *= Opacity;
    }
    if ((Flags & 2097152) != 0)
        Alpha = VertexColor.a;
    if ((Flags & 524288) != 0)
        Alpha *= SampleSpecularMaskTexture(TextureUV7).a;
    if (Options.x >= 0.0 && Alpha <= Options.x)
        discard;
    OutputColor = ApplyFog(float4(Color, Alpha));
}
float4 PixelMain(FPixel Input) : SV_Target
{
    Pixel = Input.Position;
    VertexColor = Input.Color;
    TextureUV = Input.UV;
    TextureUV2 = Input.UV2;
    TextureUV3 = Input.UV3;
    TextureUV4 = Input.UV4;
    TextureUV5 = Input.UV5;
    TextureUV6 = Input.UV6;
    TextureUV7 = Input.UV7;
    TextureUV8 = Input.UV8;
    TextureUV9 = Input.UV9;
    ProjectorAtten = Input.ProjectorAttenuation;
    FogDepth = Input.FogDepth;
    ReflectionDirection = Input.ReflectionDirection;
    Shade();
    return OutputColor;
}
