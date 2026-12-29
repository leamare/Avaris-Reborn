#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp samplerCube;
out vec2 UV;
void main()
{
    vec2 Position = gl_VertexID == 0 ? vec2(-1.0, 1.0) : gl_VertexID == 1 ? vec2(3.0, 1.0) : vec2(-1.0, -3.0);
    gl_Position = vec4(Position.x, -Position.y, 0.0, 1.0);
    UV = Position * 0.5 + 0.5;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
