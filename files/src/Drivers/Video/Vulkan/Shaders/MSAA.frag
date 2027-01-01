#version 450
layout(binding = 0) uniform sampler2DMS ColorTexture;
layout(binding = 1) uniform sampler2DMS DepthTexture;
layout(constant_id = 0) const int Samples = 4;
layout(location = 0) out vec4 OutputColor;

void main()
{
    ivec2 Pixel = ivec2(gl_FragCoord.xy);
    vec3 Color = vec3(0.0);
    float Depth = 1.0;
    for (int Index = 0; Index < Samples; ++Index)
    {
        Color += texelFetch(ColorTexture, Pixel, Index).rgb;
        Depth = min(Depth, texelFetch(DepthTexture, Pixel, Index).r);
    }
    OutputColor = vec4(Color / float(Samples), 1.0);
    gl_FragDepth = Depth;
}
