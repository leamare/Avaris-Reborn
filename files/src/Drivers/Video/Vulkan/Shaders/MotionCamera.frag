#version 450
// Where each pixel was in the last frame if only the camera moved.
layout(binding = 0) uniform sampler2D DepthTexture;
layout(push_constant) uniform Parameters
{
    mat4 ToPrevious;    // From the clip space of this frame to that of the last one.
    vec4 Area;          // Offset and inverse size of the view in pixels.
    vec2 Jitter;        // Of this frame, in clip space.
    vec2 Scale;         // From clip space to the size of the picture.
};
layout(location = 0) out vec2 Motion;
void main()
{
    vec2 Place = (gl_FragCoord.xy - Area.xy) * Area.zw * 2.0 - 1.0;
    Place = vec2(Place.x, -Place.y) - Jitter;
    vec4 Previous = ToPrevious * vec4(Place, texelFetch(DepthTexture, ivec2(gl_FragCoord.xy), 0).r, 1.0);
    // Behind the camera it was not in the picture.
    Motion = Previous.w > 0.0 ? (Previous.xy / Previous.w - Place) * Scale : vec2(2.0);
}
