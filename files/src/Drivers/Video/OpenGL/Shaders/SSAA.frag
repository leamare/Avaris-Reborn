#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp samplerCube;
uniform sampler2D ColorTexture;
uniform sampler2D DepthTexture;
uniform struct FParameters
{
    vec2 InvOutputResolution;
    vec2 InvSceneResolution;
} Params;
layout(location = 0) out vec4 OutputColor;

void main()
{
    vec2 UV = gl_FragCoord.xy * Params.InvOutputResolution;
    vec2 Offsets[4] = vec2[4](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(-0.5, 0.5), vec2(0.5, 0.5));
    vec3 Color = vec3(0.0);
    float Depth = 1.0;
    ivec2 Base = ivec2(gl_FragCoord.xy * 2.0) - 1;
    for (int Index = 0; Index < 4; ++Index)
    {
        Color += textureLod(ColorTexture, UV + Offsets[Index] * Params.InvSceneResolution, 0.0).rgb;
        Depth = min(Depth, texelFetch(DepthTexture, Base + ivec2(Index & 1, Index >> 1), 0).r);
    }
    OutputColor = vec4(Color * 0.25, 1.0);
    gl_FragDepth = Depth;
}
