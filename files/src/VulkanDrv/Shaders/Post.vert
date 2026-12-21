#version 450
layout(location = 0) out vec2 UV;
void main()
{
    vec2 Position = gl_VertexIndex == 0 ? vec2(-1.0, 1.0) : gl_VertexIndex == 1 ? vec2(3.0, 1.0) : vec2(-1.0, -3.0);
    gl_Position = vec4(Position.x, -Position.y, 0.0, 1.0);
    UV = Position * 0.5 + 0.5;
}
