#version 450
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
layout(location = 13) in vec2 UV9;
layout(location = 0) out vec4 VertexColor;
layout(location = 1) out vec2 TextureUV;
layout(location = 2) out vec2 TextureUV2;
layout(location = 3) out vec2 TextureUV3;
layout(location = 4) out vec2 TextureUV4;
layout(location = 5) out vec2 TextureUV5;
layout(location = 6) out vec2 TextureUV6;
layout(location = 7) out vec2 TextureUV7;
layout(location = 8) out vec2 TextureUV8;
layout(location = 9) out vec4 ProjectorAtten;
layout(location = 10) out float FogDepthOut;
layout(location = 11) out vec3 ReflectionDirectionOut;
layout(location = 12) out vec2 TextureUV9;
invariant gl_Position;
void main()
{
    gl_Position = vec4(Position.x, -Position.y, Position.z, Position.w);
    VertexColor = Color;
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
    TextureUV9 = UV9;
}
