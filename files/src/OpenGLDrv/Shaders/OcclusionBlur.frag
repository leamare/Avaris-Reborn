#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform sampler2D OcclusionTexture;
layout(location = 0) out float Output;
//!include "OcclusionBlur.glsl"
void main()
{
    Output = BlurOcclusion(ivec2(gl_FragCoord.xy));
}
