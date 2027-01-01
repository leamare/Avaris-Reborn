#version 450
// Upscale.frag for a scene whose depth has several samples.
layout(binding = 0) uniform sampler2D ColorTexture;
layout(binding = 1) uniform sampler2DMS DepthTexture;
layout(push_constant) uniform Parameters
{
    vec2 InvOutputResolution;
    vec2 InvSceneResolution;
};
layout(constant_id = 0) const int Stage = 0;
layout(location = 0) out vec4 OutputColor;
const int TextureFilter = 0;
//!include "TextureFilter.glsl"
//!include "Upscale.glsl"
void main()
{
    vec2 UV = gl_FragCoord.xy * InvOutputResolution;
    OutputColor = vec4(Upscale(UV), 1.0);
    gl_FragDepth = texelFetch(DepthTexture, ivec2(UV * vec2(textureSize(DepthTexture))), 0).r;
}
