#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp samplerCube;
layout(location = 0) in vec4 Position;
layout(location = 1) in vec4 Color;
layout(location = 2) in vec2 UV;
layout(location = 3) in vec2 UV2;
layout(location = 4) in vec2 UV3;
layout(location = 5) in vec2 UV4;
layout(location = 6) in vec2 UV5;
layout(location = 7) in vec2 UV6;
layout(location = 8) in vec2 UV7;
layout(location = 9) in vec2 UV8;
layout(location = 10) in vec4 ProjectorAttenuation;
layout(location = 11) in float FogDepth;
layout(location = 12) in vec3 ReflectionDirection;
out vec4 VertexColor;
out vec2 TextureUV;
out vec2 TextureUV2;
out vec2 TextureUV3;
out vec2 TextureUV4;
out vec2 TextureUV5;
out vec2 TextureUV6;
out vec2 TextureUV7;
out vec2 TextureUV8;
out vec4 ProjectorAtten;
out float FogDepthOut;
out vec3 ReflectionDirectionOut;
void main()
{
    gl_Position = vec4(Position.x, -Position.y, Position.z, Position.w);
    VertexColor = Color.bgra;
    TextureUV = UV;
    TextureUV2 = UV2;
    TextureUV3 = UV3;
    TextureUV4 = UV4;
    TextureUV5 = UV5;
    TextureUV6 = UV6;
    TextureUV7 = UV7;
    TextureUV8 = UV8;
    ProjectorAtten = ProjectorAttenuation;
    FogDepthOut = FogDepth;
    ReflectionDirectionOut = ReflectionDirection;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
