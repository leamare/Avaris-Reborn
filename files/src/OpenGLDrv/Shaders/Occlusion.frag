#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform sampler2D DepthTexture;
uniform vec4 View[3];
#define Area View[0]
#define Lens View[1]
#define Range View[2]
layout(location = 0) out vec2 Output;
//!include "Occlusion.glsl"
void main()
{
    Output = Occlusion(ivec2(gl_FragCoord.xy));
}
