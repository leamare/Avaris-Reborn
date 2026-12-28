#version 450
layout(binding = 0) uniform sampler2D DepthTexture;
layout(push_constant) uniform View
{
    vec4 Area;
    vec4 Lens;
    vec4 Range;
};
layout(location = 0) out vec2 Output;
//!include "Occlusion.glsl"
void main()
{
    Output = Occlusion(ivec2(gl_FragCoord.xy));
}
