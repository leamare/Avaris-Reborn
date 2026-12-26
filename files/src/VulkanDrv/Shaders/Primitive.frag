#version 450
layout(set = 0, binding = 0) uniform sampler2D Texture;
layout(set = 0, binding = 1) uniform sampler2D Texture2;
layout(set = 0, binding = 2) uniform sampler2D MaskTexture;
layout(set = 0, binding = 3) uniform sampler2D LightmapTexture;
layout(set = 0, binding = 4) uniform sampler2D SpecularTexture;
layout(set = 0, binding = 5) uniform sampler2D SelfIlluminationTexture;
layout(set = 0, binding = 6) uniform sampler2D SpecularMaskTexture;
layout(set = 0, binding = 7) uniform sampler2D OpacityTexture;
layout(set = 0, binding = 8) uniform samplerCube ReflectionCubeTexture;
layout(set = 0, binding = 9) uniform sampler2D CombinerTexture;
layout(push_constant) uniform Material
{
    vec4 Tint;
    vec4 Options;
    vec4 Options2;
    vec4 Options3;
    vec4 Options4;
    vec4 Options5;
    vec4 Options6;
    vec4 Options7;
};
layout(location = 0) in vec4 VertexColor;
layout(location = 1) in vec2 TextureUV;
layout(location = 2) in vec2 TextureUV2;
layout(location = 3) in vec2 TextureUV3;
layout(location = 4) in vec2 TextureUV4;
layout(location = 5) in vec2 TextureUV5;
layout(location = 6) in vec2 TextureUV6;
layout(location = 7) in vec2 TextureUV7;
layout(location = 8) in vec2 TextureUV8;
layout(location = 9) in vec4 ProjectorAtten;
layout(location = 10) in float FogDepth;
layout(location = 11) in vec3 ReflectionDirectionOut;
layout(location = 12) in vec2 TextureUV9;
layout(location = 0) out vec4 OutputColor;
vec4 ApplyFog(vec4 Color)
{
    float FogStart = Options6.w;
    float FogEnd = Options7.x;
    if (FogEnd > FogStart)
    {
        uint PackedColor = floatBitsToUint(Options2.y);
        vec3 FogColor = vec3(float(PackedColor & 255u), float((PackedColor >> 8) & 255u), float((PackedColor >> 16) & 255u)) / 255.0;
        float Factor = clamp((FogEnd - FogDepth) / (FogEnd - FogStart), 0.0, 1.0);
        Color.rgb = mix(FogColor, Color.rgb, Factor);
    }
    return Color;
}
vec4 CombinerSample(int Slot)
{
    return Slot == 1 ? texture(Texture2, TextureUV2) : Slot == 2 ? texture(MaskTexture, TextureUV3) : texture(CombinerTexture, TextureUV9);
}
// One UCombiner, blended like the texture stages of D3D8 HandleCombinedMaterial. The bits of Step are described
// at VulkanCombinerStep.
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
void main()
{
    vec4 Base = VertexColor * Tint;
    if ((int(Options5.x + 0.5) & 2048) != 0)
    {
        vec4 Projected = texture(Texture, TextureUV);
        Projected.rgb = mix(vec3(127.0 / 255.0), Projected.rgb, VertexColor.a);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((int(Options5.x + 0.5) & 4096) != 0)
    {
        vec4 Particle = mix(texture(Texture, TextureUV), texture(Texture2, TextureUV2), VertexColor.a);
        Particle.rgb *= VertexColor.rgb;
        if (Options.x >= 0.0 && Particle.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Particle);
        return;
    }
    int Flags = int(Options5.x + 0.5);
    if ((Flags & 16384) != 0)
    {
        vec4 Projected = texture(Texture, TextureUV);
        vec3 Direction = ProjectorAtten.xyz;
        float Facing = clamp(Direction.z * inversesqrt(max(dot(Direction, Direction), 1e-8)), 0.0, 1.0);
        float Fade = Facing * texture(Texture2, TextureUV2).a;
        Projected.rgb = mix(vec3(127.0 / 255.0), Projected.rgb, Fade);
        OutputColor = ApplyFog(Projected);
        return;
    }
    if ((Flags & 8192) != 0)
    {
        vec4 First = texture(Texture, TextureUV);
        vec4 Second = texture(Texture2, TextureUV2);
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
        vec4 Weights = texture(Texture, TextureUV);
        vec4 Layered = texture(Texture2, TextureUV2) * Weights.r;
        Layered += texture(MaskTexture, TextureUV3) * Weights.g;
        Layered += texture(LightmapTexture, TextureUV4) * Weights.b;
        if (TerrainLayers > 3)
            Layered += texture(SpecularTexture, TextureUV5) * Weights.a;
        OutputColor = ApplyFog(Layered * Base * 2.0);
        return;
    }
    if (SkinShader == 100)
    {
        vec4 Layered = texture(Texture, TextureUV) * texture(Texture2, TextureUV2);
        if (TerrainLayers > 1)
            Layered += texture(MaskTexture, TextureUV3) * texture(LightmapTexture, TextureUV4);
        if (TerrainLayers > 2)
            Layered += texture(SpecularTexture, TextureUV5) * texture(SelfIlluminationTexture, TextureUV6);
        if (TerrainLayers > 3)
            Layered += texture(SpecularMaskTexture, TextureUV7) * texture(OpacityTexture, TextureUV8);
        OutputColor = ApplyFog(vec4(Layered.rgb * Base.rgb * 2.0, Base.a));
        return;
    }
    if (SkinShader == 101)
    {
        vec4 Layer = texture(Texture, TextureUV);
        float Alpha = texture(Texture2, TextureUV2).a;
        if ((int(Options5.x + 0.5) & 256) != 0)
            Alpha *= Layer.a;
        Base.rgb = Layer.rgb * Base.rgb * Options3.y;
        Base.a = Alpha;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 13)
    {
        vec2 Distort = (texture(Texture, TextureUV).rg * 2.0 - 1.0) * Options7.x * VertexColor.a;
        vec2 ScreenUV = gl_FragCoord.xy * Options7.yz;
        Base = texture(Texture2, ScreenUV + Distort * Options7.yz);
        Base.a = texture(MaskTexture, TextureUV3).a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = Base;
        return;
    }
    if (SkinShader == 90)
    {
        vec4 Opacity = texture(Texture, TextureUV);
        vec4 First = texture(Texture2, TextureUV2);
        vec4 Second = texture(MaskTexture, TextureUV3);
        vec4 Third = texture(LightmapTexture, TextureUV4);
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
        vec4 Diffuse = texture(Texture, TextureUV);
        vec3 Specular = texture(SpecularTexture, TextureUV5).rgb;
        if (SkinShader >= 65)
            Specular *= texture(MaskTexture, TextureUV3).a;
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
        vec4 Diffuse = texture(Texture, TextureUV);
        Base.rgb = Diffuse.rgb * Base.rgb * 2.0;
        Base.a = texture(OpacityTexture, TextureUV8).a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 18 && SkinShader <= 26)
    {
        vec4 Diffuse = texture(Texture, TextureUV);
        vec4 Specular = texture(SpecularTexture, TextureUV5);
        vec4 Rim = SkinShader == 23 || SkinShader == 24
            ? texture(OpacityTexture, TextureUV8) : texture(SelfIlluminationTexture, TextureUV6);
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
            vec3 Highlight = Specular.rgb * texture(SpecularMaskTexture, TextureUV7).a;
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
        if (SkinShader >= 23)
            Base.a = texture(MaskTexture, TextureUV3).a + Options4.a - 0.5;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader >= 27 && SkinShader <= 30)
    {
        vec4 Diffuse = texture(Texture, TextureUV);
        vec4 Specular = texture(SpecularTexture, TextureUV5).rgba * texture(SelfIlluminationTexture, TextureUV6).a;
        float TeamMask = texture(SpecularMaskTexture, TextureUV7).a;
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
            Base.rgb *= texture(LightmapTexture, clamp(TextureUV4, vec2(0.0), vec2(1.0))).rgb;
        Base.a = Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if (SkinShader == 74)
    {
        vec4 Diffuse = texture(Texture, TextureUV);
        vec3 Specular = texture(SpecularTexture, TextureUV5).rgb * Options4.rgb;
        float EmissiveMask = texture(SpecularMaskTexture, TextureUV7).a;
        float Blend = clamp(EmissiveMask * 16.0, 0.0, 1.0);
        Base.rgb = mix(Diffuse.rgb * Base.rgb * 2.0, Specular, Blend);
        Base.a = EmissiveMask * Options4.a;
        if (Options.x >= 0.0 && Base.a <= Options.x)
            discard;
        OutputColor = ApplyFog(Base);
        return;
    }
    if ((SkinShader >= 68 && SkinShader <= 70) || SkinShader == 72 || SkinShader == 73)
    {
        vec4 Diffuse = texture(Texture, TextureUV);
        vec4 Specular = texture(SpecularTexture, TextureUV5).rgba;
        Specular.rgb *= texture(SelfIlluminationTexture, TextureUV6).a;
        vec4 Emissive = Diffuse * Options4;
        float EmissiveMask = texture(SpecularMaskTexture, TextureUV7).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        if (SkinShader == 69 || SkinShader == 70 || SkinShader == 73)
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
        Base *= texture(Texture, TextureUV);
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
        Base.rgb *= texture(LightmapTexture, clamp(TextureUV4, vec2(0.0), vec2(1.0))).rgb * Options3.y;
    }
    if (Options3.w > 70.5 && Options3.w < 71.5)
    {
        float EmissiveMask = texture(MaskTexture, TextureUV3).a;
        float Blend = clamp(EmissiveMask * 64.0, 0.0, 1.0);
        Blend = clamp(Blend * Blend * 4.0, 0.0, 1.0);
        vec3 Diffuse = Options.y > 0.5 ? texture(Texture, TextureUV).rgb : vec3(1.0);
        Base.rgb = mix(Base.rgb * 2.0, Diffuse * Options4.rgb, Blend);
        Base.a = EmissiveMask * Options4.a;
    }
    if ((Flags & 64) != 0)
    {
        float Mask = texture(MaskTexture, TextureUV3).a;
        Base.rgb = mix(Base.rgb, texture(SelfIlluminationTexture, TextureUV6).rgb, Mask);
        Base.a = Mask;
    }
    if (Options6.z > 0.5)
        Base.rgb *= texture(Texture2, TextureUV2).rgb * 2.0;
    if ((Flags & 2) != 0 || (Flags & 32768) != 0)
    {
        float SpecularMask = 1.0;
        if ((Flags & 4) != 0)
            SpecularMask = Base.a;
        else if ((Flags & 8) != 0)
            SpecularMask = texture(SpecularMaskTexture, TextureUV7).a;
        else if ((Flags & 32) != 0)
            SpecularMask = Options5.y;
        vec3 SpecularTerm = (Flags & 128) != 0 ? VertexColor.rgb : vec3(SpecularMask);
        vec3 SpecularSample = (Flags & 32768) != 0
            ? texture(ReflectionCubeTexture, ReflectionDirectionOut).rgb
            : texture(SpecularTexture, TextureUV5).rgb;
        Base.rgb += SpecularSample * SpecularTerm;
    }
    vec4 Second = texture(Texture2, TextureUV2);
    vec4 Mask = texture(MaskTexture, TextureUV3);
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
    if (Options6.x > 0.5)
    {
        float Opacity = Options6.y;
        if (Options6.x < 1.5)
            Opacity *= texture(OpacityTexture, TextureUV8).a;
        Alpha *= Opacity;
    }
    if (Options.x >= 0.0 && Alpha <= Options.x)
        discard;
    OutputColor = ApplyFog(vec4(Color, Alpha));
}
