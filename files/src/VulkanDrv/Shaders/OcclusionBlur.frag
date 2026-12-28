#version 450
layout(binding = 0) uniform sampler2D OcclusionTexture;
layout(location = 0) out float Output;
//!include "OcclusionBlur.glsl"
void main()
{
    Output = BlurOcclusion(ivec2(gl_FragCoord.xy));
}
