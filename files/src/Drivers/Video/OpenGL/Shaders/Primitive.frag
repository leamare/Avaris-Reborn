#version 300 es
// The material formulas of the UC2 pixel shaders. The Vulkan renderer
// has its own copy, a change has to be made in both.
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp samplerCube;
uniform vec4 MaterialConstants[8];
uniform uint FogColorBits;
uniform float LodBias[10];
uniform int TextureFilter;
uniform sampler2D OcclusionTexture;
// 0 without ambient occlusion, otherwise pixels per texel of its texture.
uniform int OcclusionStep;
//!include "TextureFilter.glsl"
#define Tint MaterialConstants[0]
#define Options MaterialConstants[1]
#define Options2 MaterialConstants[2]
#define Options3 MaterialConstants[3]
#define Options4 MaterialConstants[4]
#define Options5 MaterialConstants[5]
#define Options6 MaterialConstants[6]
#define Options7 MaterialConstants[7]
uniform sampler2D Texture;
vec4 Plain_Texture(vec2 UV) { return texture(Texture, UV, LodBias[0]); }
uniform sampler2D Texture2;
vec4 Plain_Texture2(vec2 UV) { return texture(Texture2, UV, LodBias[1]); }
uniform sampler2D MaskTexture;
vec4 Plain_MaskTexture(vec2 UV) { return texture(MaskTexture, UV, LodBias[2]); }
uniform sampler2D LightmapTexture;
vec4 Plain_LightmapTexture(vec2 UV) { return texture(LightmapTexture, UV, LodBias[3]); }
uniform sampler2D SpecularTexture;
vec4 Plain_SpecularTexture(vec2 UV) { return texture(SpecularTexture, UV, LodBias[4]); }
uniform sampler2D SelfIlluminationTexture;
vec4 Plain_SelfIlluminationTexture(vec2 UV) { return texture(SelfIlluminationTexture, UV, LodBias[5]); }
uniform sampler2D SpecularMaskTexture;
vec4 Plain_SpecularMaskTexture(vec2 UV) { return texture(SpecularMaskTexture, UV, LodBias[6]); }
uniform sampler2D OpacityTexture;
vec4 Plain_OpacityTexture(vec2 UV) { return texture(OpacityTexture, UV, LodBias[7]); }
uniform samplerCube ReflectionCubeTexture;
vec4 Sample_ReflectionCubeTexture(vec3 UV) { return texture(ReflectionCubeTexture, UV, LodBias[8]); }
uniform sampler2D CombinerTexture;
vec4 Plain_CombinerTexture(vec2 UV) { return texture(CombinerTexture, UV, LodBias[9]); }
in vec4 VertexColor;
in vec2 TextureUV;
in vec2 TextureUV2;
in vec2 TextureUV3;
in vec2 TextureUV4;
in vec2 TextureUV5;
in vec2 TextureUV6;
in vec2 TextureUV7;
in vec2 TextureUV8;
in vec2 TextureUV9;
in vec4 ProjectorAtten;
in float FogDepthOut;
#define FogDepth FogDepthOut
in vec3 ReflectionDirectionOut;
layout(location = 0) out vec4 OutputColor;
// The filters are long, so main applies them once to every texture instead of at each place that reads one.
vec4 FilteredTexture;
vec4 FilteredTexture2;
vec4 FilteredMaskTexture;
vec4 FilteredLightmapTexture;
vec4 FilteredSpecularTexture;
vec4 FilteredSelfIlluminationTexture;
vec4 FilteredSpecularMaskTexture;
vec4 FilteredOpacityTexture;
vec4 FilteredCombinerTexture;
void FilterTextures(bool Layers)
{
    FilteredTexture = FilterTexture(Texture, TextureUV, Plain_Texture(TextureUV));
    FilteredTexture2 = FilterTexture(Texture2, TextureUV2, Plain_Texture2(TextureUV2));
    FilteredMaskTexture = FilterTexture(MaskTexture, TextureUV3, Plain_MaskTexture(TextureUV3));
    // Otherwise it is a lightmap, which stays as it is.
    if (Layers)
        FilteredLightmapTexture = FilterTexture(LightmapTexture, TextureUV4, Plain_LightmapTexture(TextureUV4));
    FilteredSpecularTexture = FilterTexture(SpecularTexture, TextureUV5, Plain_SpecularTexture(TextureUV5));
    FilteredSelfIlluminationTexture = FilterTexture(SelfIlluminationTexture, TextureUV6, Plain_SelfIlluminationTexture(TextureUV6));
    FilteredSpecularMaskTexture = FilterTexture(SpecularMaskTexture, TextureUV7, Plain_SpecularMaskTexture(TextureUV7));
    FilteredOpacityTexture = FilterTexture(OpacityTexture, TextureUV8, Plain_OpacityTexture(TextureUV8));
    FilteredCombinerTexture = FilterTexture(CombinerTexture, TextureUV9, Plain_CombinerTexture(TextureUV9));
}
vec4 Sample_Texture(vec2 UV) { return TextureFilter == 0 ? Plain_Texture(UV) : FilteredTexture; }
vec4 Sample_Texture2(vec2 UV) { return TextureFilter == 0 ? Plain_Texture2(UV) : FilteredTexture2; }
vec4 Sample_MaskTexture(vec2 UV) { return TextureFilter == 0 ? Plain_MaskTexture(UV) : FilteredMaskTexture; }
vec4 Sample_LightmapTexture(vec2 UV) { return TextureFilter == 0 ? Plain_LightmapTexture(UV) : FilteredLightmapTexture; }
vec4 Sample_SpecularTexture(vec2 UV) { return TextureFilter == 0 ? Plain_SpecularTexture(UV) : FilteredSpecularTexture; }
vec4 Sample_SelfIlluminationTexture(vec2 UV) { return TextureFilter == 0 ? Plain_SelfIlluminationTexture(UV) : FilteredSelfIlluminationTexture; }
vec4 Sample_SpecularMaskTexture(vec2 UV) { return TextureFilter == 0 ? Plain_SpecularMaskTexture(UV) : FilteredSpecularMaskTexture; }
vec4 Sample_OpacityTexture(vec2 UV) { return TextureFilter == 0 ? Plain_OpacityTexture(UV) : FilteredOpacityTexture; }
vec4 Sample_CombinerTexture(vec2 UV) { return TextureFilter == 0 ? Plain_CombinerTexture(UV) : FilteredCombinerTexture; }
// Called with the final color of every material.
vec4 ApplyFog(vec4 Color)
{
    if (OcclusionStep != 0)
    {
        // What glows needs no light from around.
        float Glow = smoothstep(0.6, 1.0, max(Color.r, max(Color.g, Color.b)));
        Color.rgb *= mix(texelFetch(OcclusionTexture, ivec2(gl_FragCoord.xy) / OcclusionStep, 0).r, 1.0, Glow);
    }
    float FogStart = Options6.w;
    float FogEnd = Options7.x;
    if (FogEnd > FogStart)
    {
        uint PackedColor = FogColorBits;
        vec3 FogColor = vec3(float(PackedColor & 255u), float((PackedColor >> 8) & 255u), float((PackedColor >> 16) & 255u)) / 255.0;
        float Factor = clamp((FogEnd - FogDepth) / (FogEnd - FogStart), 0.0, 1.0);
        Color.rgb = mix(FogColor, Color.rgb, Factor);
    }
    return Color;
}
vec4 CombinerSample(int Slot)
{
    return Slot == 1 ? Sample_Texture2( TextureUV2) : Slot == 2 ? Sample_MaskTexture( TextureUV3) : Sample_CombinerTexture( TextureUV9);
}
// One UCombiner, blended like the texture stages of D3D8 HandleCombinedMaterial. The bits of Step are described
// at OpenGLCombinerStep.
vec4 CombineStep(vec4 Current, int Step)
{
    vec4 Operand = CombinerSample((Step >> 6) & 3);
    bool Swapped = (Step & 1024) != 0;
    bool InvertMask = (Step & 2048) != 0;
    int MaskSource = (Step >> 12) & 7;
    int MaskValue = Step >> 15;
    vec4 MaskSample = MaskSource == 3 ? CombinerSample(MaskValue) : Swapped ? Current : Operand;
    float MaskAlpha = MaskSource == 3 ? MaskSample.a : MaskSource == 1 ? Operand.a : MaskSource == 2 ? VertexColor.a :
        MaskSource == 4 ? float(MaskValue) / 255.0 : Current.a;
    if (InvertMask)
        MaskAlpha = 1.0 - MaskAlpha;
    // Only a mask that takes a stage of its own replaces the current alpha.
    if (MaskSource == 3 || InvertMask)
        Current.a = MaskAlpha;
    vec4 First = Swapped ? Operand : Current;
    vec4 Second = Swapped ? Current : Operand;
    int Operation = Step & 7;
    int AlphaOperation = (Step >> 3) & 7;
    vec3 Color = First.rgb;
    if (Operation == 1)
        Color = Second.rgb;
    else if (Operation == 2)
        Color = First.rgb * Second.rgb * float(1 << ((Step >> 8) & 3));
    else if (Operation == 3)
        Color = First.rgb + Second.rgb;
    else if (Operation == 4)
        Color = Second.rgb - First.rgb;
    else if (Operation == 5)
        Color = mix(First.rgb, Second.rgb, MaskAlpha);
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
    return clamp(vec4(Color, Alpha), 0.0, 1.0);
}
// The steps are stored from the outermost combiner to the innermost one.
vec4 Combine(vec4 Current)
{
    ivec3 Steps = ivec3(Options4.xyz + 0.5);
    if (Steps.z != 0)
        Current = CombineStep(Current, Steps.z);
    if (Steps.y != 0)
        Current = CombineStep(Current, Steps.y);
    if (Steps.x != 0)
        Current = CombineStep(Current, Steps.x);
    return Current;
}
//!include "ScreenEffect.glsl"
void main()
{
    if (TextureFilter != 0)
    {
        int Kind = int(Options3.w + 0.5);
        FilterTextures(Kind == 1 || Kind == 2 || Kind == 90 || Kind == 100);
    }
    vec4 Base = VertexColor * Tint;
    if ((int(Options5.x + 0.5) & 2048) != 0)
    {
        vec4 Projected = Sample_Texture( TextureUV);
        Projected.rgb = mix(vec3(127.0 / 255.0), Projected.rgb, VertexColor.a * Sample_OpacityTexture( TextureUV8).a);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((int(Options5.x + 0.5) & 4096) != 0)
    {
        vec4 Particle = mix(Sample_Texture( TextureUV), Sample_Texture2( TextureUV2), VertexColor.a);
        Particle.rgb *= VertexColor.rgb;
        if (Options.x >= 0.0 && Particle.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Particle);
        return;
    }
    int Flags = int(Options5.x + 0.5);
    if ((Flags & 1048576) != 0)
    {
        vec4 Particle = mix(VertexColor, Sample_Texture( TextureUV), VertexColor.a);
        if (Options.x >= 0.0 && Particle.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Particle);
        return;
    }
    if ((Flags & 16384) != 0)
    {
        vec4 Projected = Sample_Texture( TextureUV);
        vec3 Direction = ProjectorAtten.xyz;
        float Facing = clamp(Direction.z * inversesqrt(max(dot(Direction, Direction), 1e-8)), 0.0, 1.0);
        float Fade = Facing * Sample_Texture2( TextureUV2).a * Sample_OpacityTexture( TextureUV8).a;
        Projected.rgb = mix(vec3(127.0 / 255.0), Projected.rgb, Fade);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((Flags & 8192) != 0)
    {
        vec4 First = Sample_Texture( TextureUV);
        vec4 Second = Sample_Texture2( TextureUV2);
        vec3 Color = clamp(Second.rgb + Second.a * First.rgb, 0.0, 1.0);
        if ((Flags & 1024) == 0)
            Color *= VertexColor.rgb * ((Flags & 512) != 0 ? 2.0 : 1.0);
        vec4 Combined = vec4(Color, First.a) * Tint;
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
        vec4 Weights = Plain_Texture( TextureUV);
        vec4 Layered = Sample_Texture2( TextureUV2) * Weights.r;
        Layered += Sample_MaskTexture( TextureUV3) * Weights.g;
        Layered += Sample_LightmapTexture( TextureUV4) * Weights.b;
        if (TerrainLayers > 3)
            Layered += Sample_SpecularTexture( TextureUV5) * Weights.a;
        OutputColor = ApplyFog(Layered * Base * 2.0);
        return;
    }
    if (SkinShader == 100)
    {
        vec4 Layered = Sample_Texture( TextureUV) * Sample_Texture2( TextureUV2);
        if (TerrainLayers > 1)
            Layered += Sample_MaskTexture( TextureUV3) * Sample_LightmapTexture( TextureUV4);
        if (TerrainLayers > 2)
            Layered += Sample_SpecularTexture( TextureUV5) * Sample_SelfIlluminationTexture( TextureUV6);
        if (TerrainLayers > 3)
            Layered += Sample_SpecularMaskTexture( TextureUV7) * Sample_OpacityTexture( TextureUV8);
        OutputColor = ApplyFog(vec4(Layered.rgb * Base.rgb * 2.0, Base.a));
        return;
    }
    if (SkinShader == 101)
    {
        vec4 Layer = Sample_Texture( TextureUV);
        float Alpha = Sample_Texture2( TextureUV2).a;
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
        vec4 Diffuse = Sample_MaskTexture( TextureUV3);
        // DistortionAccum.vsh and .psh: far away it fades, the alpha of the color softens its edge.
        float Far = clamp(FogDepth / 5000.0, 0.0, 1.0);
        vec2 Distort = abs(Sample_Texture( TextureUV).rg * 2.0 - 1.0) * Options7.x * (1.0 - Far * Far) * VertexColor.a * Diffuse.a;
        vec2 ScreenUV = gl_FragCoord.xy * Options7.yz;
        Base = Plain_Texture2( ScreenUV + Distort * Options7.yz);
        if (SkinShader != 13)
        {
            // The passes of Additive, Modulated and SubtractiveDistortion.psh in one, like on Direct3D 8.
            vec3 Color = Diffuse.rgb * Options4.rgb * mix(1.0, Diffuse.a * VertexColor.a, Options4.a);
            Base.rgb = SkinShader == 14 ? Base.rgb * Color * 2.0 : SkinShader == 15 ? Base.rgb + Color : Base.rgb - Color;
            Base.rgb = clamp(Base.rgb, 0.0, 1.0);
        }
        Base.a = Diffuse.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = Base;
        return;
    }
    if (SkinShader >= 102 && SkinShader <= 107)
    {
        OutputColor = vec4(ScreenEffect(SkinShader), 1.0);
        return;
    }
    if (SkinShader >= 91 && SkinShader <= 93)
    {
        // PlayerCam*.psh: a monitor. The view is squeezed into it, hence the average.
        vec2 AlongX = dFdx(TextureUV);
        vec2 AlongY = dFdy(TextureUV);
        vec3 Scene = vec3(0.0);
        for (int Index = 0; Index < 16; ++Index)
            Scene += textureLod(Texture2, clamp(TextureUV + AlongX * (float(Index % 4) - 1.5) / 4.0 + AlongY * (float(Index / 4) - 1.5) / 4.0, 0.0, 1.0), 0.0).rgb / 16.0;
        if (SkinShader > 91)
        {
            vec3 Noise = Sample_SpecularTexture( TextureUV5).rgb;
            if (SkinShader == 93)
                Noise = clamp(Noise + Sample_SelfIlluminationTexture( TextureUV6).rgb, 0.0, 1.0);
            Scene = mix(Scene, Noise, Sample_MaskTexture( TextureUV3).a);
        }
        OutputColor = vec4(Scene, 1.0);
        return;
    }
    if (SkinShader == 88)
    {
        // MaskedLuminance.psh: takes the color out of what is behind it.
        vec3 Scene = textureLod(Texture2, gl_FragCoord.xy * Options7.yz, 0.0).rgb;
        float Amount = Sample_MaskTexture( TextureUV3).a;
        float Brightness = dot(Scene, vec3(0.3, 0.59, 0.11));
        OutputColor = vec4(mix(Scene, vec3(Brightness, Brightness, Brightness), Amount), Amount);
        return;
    }
    if (SkinShader == 95 || SkinShader == 96)
    {
        // ColorRemap.psh: the brightness of the scene looks up a ramp of colors. The whole view is usually
        // squeezed into the small screen of a weapon, hence the average.
        vec2 AlongX = dFdx(TextureUV);
        vec2 AlongY = dFdy(TextureUV);
        vec3 Scene = vec3(0.0);
        for (int Index = 0; Index < 16; ++Index)
            Scene += textureLod(Texture2, clamp(TextureUV + AlongX * (float(Index % 4) - 1.5) / 4.0 + AlongY * (float(Index / 4) - 1.5) / 4.0, 0.0, 1.0), 0.0).rgb / 16.0;
        float Brightness = clamp(dot(Scene, vec3(0.3, 0.59, 0.11)), 0.002, 0.998);
        vec3 Color = textureLod(Texture, vec2(Brightness, Brightness), 0.0).rgb;
        if (SkinShader == 96)
            Color = mix(Scene, Color, Sample_MaskTexture( TextureUV3).a);
        OutputColor = vec4(mix(Scene, Color, Options4.a), 1.0);
        return;
    }
    if (SkinShader == 90)
    {
        vec4 Opacity = Sample_Texture( TextureUV);
        vec4 First = Sample_Texture2( TextureUV2);
        vec4 Second = Sample_MaskTexture( TextureUV3);
        vec4 Third = Sample_LightmapTexture( TextureUV4);
        int Count = int(Options5.z + 0.5);
        vec3 Attenuation = ProjectorAtten.xyz;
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
            vec3 Midpoint = vec3(127.0 / 255.0);
            vec3 FirstColor = (First.rgb * Attenuation.x + Midpoint * (1.0 - Attenuation.x)) * 2.0;
            vec3 SecondColor = Count >= 2 ? (Second.rgb * Attenuation.y + Midpoint * (1.0 - Attenuation.y)) * 2.0 : vec3(1.0);
            vec3 ThirdColor = Count >= 3 ? Third.rgb * Attenuation.z + Midpoint * (1.0 - Attenuation.z) : vec3(1.0);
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
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec3 Specular = Sample_SpecularTexture( TextureUV5).rgb;
        if (SkinShader >= 65)
            Specular *= Sample_MaskTexture( TextureUV3).a;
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
        vec4 Diffuse = Sample_Texture( TextureUV);
        Base.rgb = Diffuse.rgb * Base.rgb * 2.0;
        Base.a = Sample_OpacityTexture( TextureUV8).a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 18 && SkinShader <= 26)
    {
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec4 Specular = Sample_SpecularTexture( TextureUV5);
        vec4 Rim = Sample_SelfIlluminationTexture( TextureUV6);
        // The min() calls are the Xbox registers saturating between instructions.
        vec4 Shine = min(Specular * Diffuse.a + Rim, 1.0);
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
            vec3 Lighting = Base.rgb;
            float Team = clamp(Diffuse.a * 8.0, 0.0, 1.0);
            vec3 TeamColor = Options4.rgb * Diffuse.rgb;
            if (SkinShader == 22)
                TeamColor *= Diffuse.a;
            vec3 Highlight = Specular.rgb * Sample_SpecularMaskTexture( TextureUV7).a;
            if (SkinShader <= 22)
                Highlight += Rim.rgb;
            if (SkinShader == 21 || SkinShader == 26)
                Highlight = min(Highlight * 2.0, 1.0) * Lighting;
            else if (SkinShader == 22)
                Highlight = min(Highlight, 1.0) * Lighting;
            Base.rgb = mix(min(Diffuse.rgb * Lighting * 2.0, 1.0), TeamColor, Team) + Highlight;
            Base.a = SkinShader == 22 ? Options4.a : Team;
        }
        Base.rgb = min(Base.rgb, 1.0);
        if (SkinShader <= 19)
            Base.a = Options4.a;
        if (SkinShader >= 23)
            Base.a = Sample_MaskTexture( TextureUV3).a + Options4.a - 0.5;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 27 && SkinShader <= 30)
    {
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec4 Specular = Sample_SpecularTexture( TextureUV5).rgba * Sample_SelfIlluminationTexture( TextureUV6).a;
        float TeamMask = Sample_SpecularMaskTexture( TextureUV7).a;
        if (SkinShader == 27)
            Base = Diffuse * Base * 2.0 + Specular;
        else if (SkinShader == 28)
            Base = (Diffuse + Specular) * Base * 2.0;
        else if (SkinShader == 29)
            Base = Diffuse * Base * 2.0;
        else
            Base = Diffuse;
        Base = mix(Base, Options4 * Base, TeamMask);
        if (SkinShader == 30)
            Base.rgb *= Plain_LightmapTexture( clamp(TextureUV4, vec2(0.0), vec2(1.0))).rgb;
        Base.a = Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 74)
    {
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec3 Specular = Sample_SpecularTexture( TextureUV5).rgb * Options4.rgb;
        float EmissiveMask = Sample_SpecularMaskTexture( TextureUV7).a;
        float Blend = clamp(EmissiveMask * 16.0, 0.0, 1.0);
        Base.rgb = mix(Diffuse.rgb * Base.rgb * 2.0, Specular, Blend);
        Base.a = EmissiveMask * Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 68 && SkinShader <= 70)
    {
        // EmissiveSkinShader*.psh: the diffuse alpha masks the specular, a rim light comes on top.
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec3 Shine = min(Sample_SpecularTexture( TextureUV5).rgb * Diffuse.a + Sample_SelfIlluminationTexture( TextureUV6).rgb, 1.0);
        float EmissiveMask = Sample_SpecularMaskTexture( TextureUV7).a;
        float Blend = clamp(EmissiveMask * 8.0, 0.0, 1.0) * Options4.a;
        if (SkinShader != 68)
            Shine *= Base.rgb * 2.0;
        Base.rgb = min(mix(min(Diffuse.rgb * Base.rgb * 2.0, 1.0), Diffuse.rgb * Options4.rgb, Blend) + Shine, 1.0);
        Base.a = SkinShader == 70 ? Options4.a : SkinShader == 69 ? EmissiveMask : Blend;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 72 || SkinShader == 73)
    {
        vec4 Diffuse = Sample_Texture( TextureUV);
        vec4 Specular = Sample_SpecularTexture( TextureUV5).rgba;
        Specular.rgb *= Sample_SelfIlluminationTexture( TextureUV6).a;
        vec4 Emissive = Diffuse * Options4;
        float EmissiveMask = Sample_SpecularMaskTexture( TextureUV7).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        if (SkinShader == 73)
            Base = (Diffuse + Specular) * Base * 2.0;
        else
            Base = Diffuse * Base * 2.0 + Specular;
        Base.rgb = mix(Base.rgb, Emissive.rgb, Blend);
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
        Base *= Sample_Texture( TextureUV);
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
            Base = vec4(1.0);
        Base.rgb *= Plain_LightmapTexture( clamp(TextureUV4, vec2(0.0), vec2(1.0))).rgb * Options3.y;
    }
    if (Options3.w > 70.5 && Options3.w < 71.5)
    {
        float EmissiveMask = Sample_MaskTexture( TextureUV3).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        vec3 Diffuse = Options.y > 0.5 ? Sample_Texture( TextureUV).rgb : vec3(1.0);
        Base.rgb = mix(Base.rgb * 2.0, Diffuse * Options4.rgb, Blend);
        Base.a = EmissiveMask * Options4.a;
    }
    if ((Flags & 64) != 0)
    {
        float Mask = Sample_MaskTexture( TextureUV3).a;
        Base.rgb = mix(Base.rgb, Sample_SelfIlluminationTexture( TextureUV6).rgb, Mask);
        Base.a = Mask;
    }
    if (Options6.z > 0.5)
        Base.rgb *= Sample_Texture2( TextureUV2).rgb * 2.0;
    if ((Flags & 2) != 0 || (Flags & 32768) != 0)
    {
        float SpecularMask = 1.0;
        if ((Flags & 4) != 0)
            SpecularMask = Base.a;
        else if ((Flags & 8) != 0)
            SpecularMask = Sample_SpecularMaskTexture( TextureUV7).a;
        else if ((Flags & 32) != 0)
            SpecularMask = Options5.y;
        vec3 SpecularTerm = (Flags & 128) != 0 ? VertexColor.rgb : vec3(SpecularMask);
        vec3 SpecularSample = (Flags & 32768) != 0
            ? Sample_ReflectionCubeTexture( ReflectionDirectionOut).rgb
            : Sample_SpecularTexture( TextureUV5).rgb;
        Base.rgb += SpecularSample * SpecularTerm;
    }
    vec4 Second = Sample_Texture2( TextureUV2);
    vec4 Mask = Sample_MaskTexture( TextureUV3);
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
    vec3 Color = Base.rgb;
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
        Color = mix(Base.rgb, Second.rgb, MaskAlpha);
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
        Alpha = clamp(Sample_OpacityTexture( TextureUV8).a + Options6.y, 0.0, 1.0);
    else if (Options6.x > 0.5)
    {
        float Opacity = Options6.y;
        if (Options6.x < 1.5)
            Opacity *= Sample_OpacityTexture( TextureUV8).a;
        Alpha *= Opacity;
    }
    if ((Flags & 2097152) != 0)
        Alpha = VertexColor.a;
    if ((Flags & 524288) != 0)
        Alpha *= Sample_SpecularMaskTexture( TextureUV7).a;
    if (Options.x >= 0.0 && Alpha <= Options.x)
        discard;
    OutputColor = ApplyFog(vec4(Color, Alpha));
}
