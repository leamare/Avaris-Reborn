#version 450
layout(push_constant) uniform Parameters
{
    vec2 Jitter;
    vec2 PreviousJitter;
    vec2 Scale;
};
layout(location = 0) in vec4 Current;
layout(location = 1) in vec4 Previous;
layout(location = 0) out vec2 Motion;
void main()
{
    Motion = Previous.w > 0.0 ? (Previous.xy / Previous.w - Current.xy / Current.w) * Scale : vec2(2.0);
}
