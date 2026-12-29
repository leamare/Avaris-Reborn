// Ambient occlusion from the depth of the frame, after "Scalable Ambient Obscurance" (McGuire, Mara, Luebke 2012).
// Shared by the Vulkan and OpenGL ES renderers. Area: origin and size of the view in pixels, bottom up in OpenGL.
// Lens: view units across at distance 1, half the picture each, and where its middle is. Range: the two numbers that
// turn depth into distance, the radius and the strength.
const int Samples = 14;
const float Turns = 5.0;
const float Bias = 1.5;             // Units a surface may bend before it counts.
const float Farthest = 6000.0;      // Without effect from here on.

float DistanceAt(ivec2 Pixel)
{
    Pixel = clamp(Pixel, ivec2(Area.xy), ivec2(Area.xy + Area.zw) - 1);
    return Range.x / (texelFetch(DepthTexture, Pixel, 0).r - Range.y);
}
vec3 PositionAt(ivec2 Pixel, float Distance)
{
    vec2 Screen = (vec2(Pixel) + 0.5 - Area.xy) / Area.zw * 2.0 - 1.0;
    return vec3((Screen - Lens.zw) * Lens.xy, 1.0) * Distance;
}
vec3 PositionAt(ivec2 Pixel)
{
    return PositionAt(Pixel, DistanceAt(Pixel));
}
// The neighbour at the same surface, by the smaller step.
vec3 Slope(ivec2 Pixel, vec3 Position, ivec2 Step)
{
    vec3 Forward = PositionAt(Pixel + Step) - Position;
    vec3 Backward = Position - PositionAt(Pixel - Step);
    return abs(Forward.z) < abs(Backward.z) ? Forward : Backward;
}
// Light that arrives, and the distance for the blur.
vec2 Occlusion(ivec2 Pixel)
{
    float Distance = DistanceAt(Pixel);
    if (Distance >= Farthest)
        return vec2(1.0, Farthest);
    vec3 Position = PositionAt(Pixel, Distance);
    vec3 Normal = normalize(cross(Slope(Pixel, Position, ivec2(1, 0)), Slope(Pixel, Position, ivec2(0, 1))));
    if (dot(Normal, Position) > 0.0)
        Normal = -Normal;
    float PixelsPerUnit = 0.5 * Area.w / (Lens.y * Distance);
    float Reach = min(Range.z * PixelsPerUnit, Area.w * 0.125);
    if (Reach < 2.0)
        return vec2(1.0, Distance);
    float Radius = Reach / PixelsPerUnit;
    int Noise = (Pixel.x & 3) * 4 + ((Pixel.y & 3) ^ ((Pixel.x & 1) * 2));
    float Turn = float((Noise * 7) & 15) * (6.2831853 / 16.0);
    float Sum = 0.0;
    for (int Index = 0; Index < Samples; ++Index)
    {
        float Along = (float(Index) + 0.5) / float(Samples);
        float Angle = Along * Turns * 6.2831853 + Turn;
        ivec2 Offset = ivec2(round(vec2(cos(Angle), sin(Angle)) * Along * Reach));
        vec3 Way = PositionAt(Pixel + Offset) - Position;
        float Square = dot(Way, Way);
        float Up = dot(Way, Normal) - Bias - Distance * 0.002;
        float Falloff = max(1.0 - Square / (Radius * Radius), 0.0);
        Sum += Falloff * Falloff * max(Up, 0.0) / sqrt(Square + 1.0);
    }
    float Light = max(1.0 - Sum * Range.w / float(Samples), 0.0);
    // Small on the screen and far away the samples are too few to hold still.
    float Fade = clamp((Reach - 2.0) / 6.0, 0.0, 1.0) * clamp((Farthest - Distance) / (Farthest * 0.5), 0.0, 1.0);
    return vec2(mix(1.0, Light, Fade), Distance);
}
