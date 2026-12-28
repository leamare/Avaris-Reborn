// Ambient occlusion from the depth of the frame, after "Scalable Ambient Obscurance" (McGuire, Mara, Luebke 2012).
// The other renderers share a copy in GLSL. Area: origin and size of the view in pixels.
// Lens: view units across at distance 1, half the picture each, and where its middle is. Range: the two numbers that
// turn depth into distance, the radius and the strength.
cbuffer View : register(b0)
{
    float4 Area;
    float4 Lens;
    float4 Range;
};
Texture2D<float> DepthTexture : register(t0);
static const int Samples = 14;
static const float Turns = 5.0;
static const float Bias = 1.5;             // Units a surface may bend before it counts.
static const float Farthest = 6000.0;      // Without effect from here on.

float DistanceAt(int2 Pixel)
{
    Pixel = clamp(Pixel, int2(Area.xy), int2(Area.xy + Area.zw) - 1);
    return Range.x / (DepthTexture.Load(int3(Pixel, 0)) - Range.y);
}
float3 PositionAt(int2 Pixel, float Distance)
{
    float2 Screen = (float2(Pixel) + 0.5 - Area.xy) / Area.zw * 2.0 - 1.0;
    return float3((Screen - Lens.zw) * Lens.xy, 1.0) * Distance;
}
float3 PositionAt(int2 Pixel)
{
    return PositionAt(Pixel, DistanceAt(Pixel));
}
// The neighbour at the same surface, by the smaller step.
float3 Slope(int2 Pixel, float3 Position, int2 Step)
{
    float3 Forward = PositionAt(Pixel + Step) - Position;
    float3 Backward = Position - PositionAt(Pixel - Step);
    return abs(Forward.z) < abs(Backward.z) ? Forward : Backward;
}
// Light that arrives, and the distance for the blur.
float2 GetOcclusion(int2 Pixel)
{
    float Distance = DistanceAt(Pixel);
    if (Distance >= Farthest)
        return float2(1.0, Farthest);
    float3 Position = PositionAt(Pixel, Distance);
    float3 Normal = normalize(cross(Slope(Pixel, Position, int2(1, 0)), Slope(Pixel, Position, int2(0, 1))));
    if (dot(Normal, Position) > 0.0)
        Normal = -Normal;
    float PixelsPerUnit = 0.5 * Area.w / (Lens.y * Distance);
    float Reach = min(Range.z * PixelsPerUnit, Area.w * 0.125);
    if (Reach < 2.0)
        return float2(1.0, Distance);
    float Radius = Reach / PixelsPerUnit;
    int Noise = (Pixel.x & 3) * 4 + ((Pixel.y & 3) ^ ((Pixel.x & 1) * 2));
    float Turn = float((Noise * 7) & 15) * (6.2831853 / 16.0);
    float Sum = 0.0;
    for (int Index = 0; Index < Samples; ++Index)
    {
        float Along = (float(Index) + 0.5) / float(Samples);
        float Angle = Along * Turns * 6.2831853 + Turn;
        int2 Offset = int2(round(float2(cos(Angle), sin(Angle)) * Along * Reach));
        float3 Way = PositionAt(Pixel + Offset) - Position;
        float Square = dot(Way, Way);
        float Up = dot(Way, Normal) - Bias - Distance * 0.002;
        float Falloff = max(1.0 - Square / (Radius * Radius), 0.0);
        Sum += Falloff * Falloff * max(Up, 0.0) / sqrt(Square + 1.0);
    }
    float Light = max(1.0 - Sum * Range.w / float(Samples), 0.0);
    // Small on the screen and far away the samples are too few to hold still.
    float Fade = clamp((Reach - 2.0) / 6.0, 0.0, 1.0) * clamp((Farthest - Distance) / (Farthest * 0.5), 0.0, 1.0);
    return float2(lerp(1.0, Light, Fade), Distance);
}
float2 OcclusionMain(float4 Position : SV_Position) : SV_Target
{
    return GetOcclusion(int2(Position.xy));
}

Texture2D<float2> OcclusionTexture : register(t0);
// Averages the 4x4 pattern of GetOcclusion away without crossing edges.
float BlurOcclusion(int2 Pixel)
{
    float2 Middle = OcclusionTexture.Load(int3(Pixel, 0));
    int2 Limit;
    OcclusionTexture.GetDimensions(Limit.x, Limit.y);
    Limit -= 1;
    float Sum = 0.0;
    float Total = 0.0;
    float Tolerance = 1.0 / (4.0 + Middle.g * 0.02);
    for (int Y = -2; Y <= 2; ++Y)
        for (int X = -2; X <= 2; ++X)
        {
            float2 Other = OcclusionTexture.Load(int3(clamp(Pixel + int2(X, Y), (int2)0, Limit), 0));
            float Weight = (abs(X) == 2 ? 0.5 : 1.0) * (abs(Y) == 2 ? 0.5 : 1.0) * max(1.0 - abs(Other.g - Middle.g) * Tolerance, 0.0);
            Sum += Other.r * Weight;
            Total += Weight;
        }
    return Sum / max(Total, 0.001);
}
float BlurMain(float4 Position : SV_Position) : SV_Target
{
    return BlurOcclusion(int2(Position.xy));
}
