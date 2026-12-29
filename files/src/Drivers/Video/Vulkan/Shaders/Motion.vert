#version 450
// The vertices of a draw call that moves by itself, with those of the last frame.
layout(location = 0) in vec4 Position;
layout(location = 1) in vec4 PreviousPosition;
layout(push_constant) uniform Parameters
{
    vec2 Jitter;
    vec2 PreviousJitter;
    vec2 Scale;
};
layout(location = 0) out vec4 Current;
layout(location = 1) out vec4 Previous;
invariant gl_Position;
void main()
{
    // As in Primitive.vert, because the depth has to be the same.
    gl_Position = vec4(Position.x, -Position.y, Position.z, Position.w);
    Current = vec4(Position.xy - Jitter * Position.w, Position.zw);
    Previous = vec4(PreviousPosition.xy - PreviousJitter * PreviousPosition.w, PreviousPosition.zw);
}
