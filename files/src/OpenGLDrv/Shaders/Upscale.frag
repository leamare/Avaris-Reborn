#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform sampler2D ColorTexture;
uniform sampler2D DepthTexture;
uniform struct FParameters
{
    vec2 InvOutputResolution;
    vec2 InvSceneResolution;
} Params;
uniform int Stage;
layout(location = 0) out vec4 OutputColor;
const int TextureFilter = 0;
//!include "TextureFilter.glsl"
//!include "Upscale.glsl"
void main()
{
    vec2 UV = gl_FragCoord.xy * Params.InvOutputResolution;
    OutputColor = vec4(Upscale(UV), 1.0);
    gl_FragDepth = textureLod(DepthTexture, UV, 0.0).r;
}
