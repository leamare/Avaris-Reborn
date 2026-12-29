// Original source: AMD FidelityFX Super Resolution 1, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license, see NOTICE.md.
// Reads a texture that is drawn larger than it is with a better filter than the bilinear one of the sampler.
// The other renderers share a copy in GLSL, src/Drivers/Video/Common/Shaders/TextureFilter.glsl. TextureFilter: 0 leaves the
// sampler alone, 1 is a bicubic (Catmull-Rom) filter, 2 the edge adaptive one of AMD FidelityFX Super
// Resolution 1 (EASU), here for a single texture with any mapping instead of a whole frame.
// Far below zero because Direct3D adds the bias of the sampler to it, which is positive for detail textures.
static const float FirstLevel = -16.0;
float4 FilterBicubic(Texture2D<float4> Source, SamplerState Sampler, float2 Position, float2 Size)
{
    float2 Center = floor(Position) + 0.5;
    float2 F = Position + 0.5 - Center;
    float2 W0 = F * (-0.5 + F * (1.0 - 0.5 * F));
    float2 W1 = 1.0 + F * F * (-2.5 + 1.5 * F);
    float2 W2 = F * (0.5 + F * (2.0 - 1.5 * F));
    float2 W3 = F * F * (-0.5 + 0.5 * F);
    float2 W12 = W1 + W2;
    float2 T0 = (Center - 1.0) / Size;
    float2 T12 = (Center + W2 / W12) / Size;
    float2 T3 = (Center + 2.0) / Size;
    float4 Color = Source.SampleLevel(Sampler, float2(T12.x, T0.y), FirstLevel) * W12.x * W0.y;
    Color += Source.SampleLevel(Sampler, float2(T0.x, T12.y), FirstLevel) * W0.x * W12.y;
    Color += Source.SampleLevel(Sampler, T12, FirstLevel) * W12.x * W12.y;
    Color += Source.SampleLevel(Sampler, float2(T3.x, T12.y), FirstLevel) * W3.x * W12.y;
    Color += Source.SampleLevel(Sampler, float2(T12.x, T3.y), FirstLevel) * W12.x * W3.y;
    Color /= W12.x * W0.y + W0.x * W12.y + W12.x * W12.y + W3.x * W12.y + W12.x * W3.y;
    // The negative lobes must not leave the range of the four texels around the position.
    float4 A = Source.SampleLevel(Sampler, Center / Size, FirstLevel);
    float4 B = Source.SampleLevel(Sampler, (Center + float2(1.0, 0.0)) / Size, FirstLevel);
    float4 C = Source.SampleLevel(Sampler, (Center + float2(0.0, 1.0)) / Size, FirstLevel);
    float4 D = Source.SampleLevel(Sampler, (Center + 1.0) / Size, FirstLevel);
    return clamp(Color, min(min(A, B), min(C, D)), max(max(A, B), max(C, D)));
}
// Glyphs and icons often have their shape in alpha only.
float FilterLuma(float4 Color)
{
    return dot(Color, float4(0.5, 1.0, 0.5, 2.0));
}
void FilterEdge(inout float2 Direction, inout float Length, float Weight, float Up, float Left, float Middle, float Right, float Down)
{
    float2 Slope = float2(Right - Left, Down - Up);
    float2 Peak = max(abs(float2(Right, Down) - Middle), abs(Middle - float2(Left, Up)));
    float2 Straight = clamp(abs(Slope) / max(Peak, (float2)(1.0 / 32768.0)), 0.0, 1.0);
    Direction += Slope * Weight;
    Length += dot(Straight, Straight) * Weight;
}
void FilterTap(inout float4 Color, inout float Total, float2 Offset, float2 Direction, float2 Stretch, float Lobe, float Limit, float4 Texel)
{
    float2 Turned = float2(dot(Offset, Direction), dot(Offset, float2(-Direction.y, Direction.x))) * Stretch;
    float Distance = min(dot(Turned, Turned), Limit);
    float Base = 0.4 * Distance - 1.0;
    float Window = Lobe * Distance - 1.0;
    float Weight = (1.5625 * Base * Base - 0.5625) * Window * Window;
    Color += Texel * Weight;
    Total += Weight;
}
float4 EdgeAdaptive(Texture2D<float4> Source, SamplerState Sampler, float2 Position, float2 Size, out float4 Low, out float4 High)
{
    float2 Origin = floor(Position);
    float2 P = Position - Origin;
    float2 F0 = (Origin + 0.5) / Size;
    float2 Texel = 1.0 / Size;
    //   b c
    // e f g h
    // i j k l
    //   n o
    float4 B = Source.SampleLevel(Sampler, F0 + float2(0.0, -1.0) * Texel, FirstLevel);
    float4 C = Source.SampleLevel(Sampler, F0 + float2(1.0, -1.0) * Texel, FirstLevel);
    float4 E = Source.SampleLevel(Sampler, F0 + float2(-1.0, 0.0) * Texel, FirstLevel);
    float4 F = Source.SampleLevel(Sampler, F0, FirstLevel);
    float4 G = Source.SampleLevel(Sampler, F0 + float2(1.0, 0.0) * Texel, FirstLevel);
    float4 H = Source.SampleLevel(Sampler, F0 + float2(2.0, 0.0) * Texel, FirstLevel);
    float4 I = Source.SampleLevel(Sampler, F0 + float2(-1.0, 1.0) * Texel, FirstLevel);
    float4 J = Source.SampleLevel(Sampler, F0 + float2(0.0, 1.0) * Texel, FirstLevel);
    float4 K = Source.SampleLevel(Sampler, F0 + float2(1.0, 1.0) * Texel, FirstLevel);
    float4 L = Source.SampleLevel(Sampler, F0 + float2(2.0, 1.0) * Texel, FirstLevel);
    float4 N = Source.SampleLevel(Sampler, F0 + float2(0.0, 2.0) * Texel, FirstLevel);
    float4 O = Source.SampleLevel(Sampler, F0 + float2(1.0, 2.0) * Texel, FirstLevel);
    float LB = FilterLuma(B), LC = FilterLuma(C), LE = FilterLuma(E), LF = FilterLuma(F), LG = FilterLuma(G), LH = FilterLuma(H);
    float LI = FilterLuma(I), LJ = FilterLuma(J), LK = FilterLuma(K), LL = FilterLuma(L), LN = FilterLuma(N), LO = FilterLuma(O);
    float2 Direction = (float2)(0.0);
    float Length = 0.0;
    FilterEdge(Direction, Length, (1.0 - P.x) * (1.0 - P.y), LB, LE, LF, LG, LJ);
    FilterEdge(Direction, Length, P.x * (1.0 - P.y), LC, LF, LG, LH, LK);
    FilterEdge(Direction, Length, (1.0 - P.x) * P.y, LF, LI, LJ, LK, LN);
    FilterEdge(Direction, Length, P.x * P.y, LG, LJ, LK, LL, LO);
    float Square = dot(Direction, Direction);
    Direction = Square < 1.0 / 32768.0 ? float2(1.0, 0.0) : Direction * rsqrt(Square);
    Length *= 0.5;
    Length *= Length;
    float Diagonal = 1.0 / max(abs(Direction.x), abs(Direction.y));
    float2 Stretch = float2(1.0 + (Diagonal - 1.0) * Length, 1.0 - 0.5 * Length);
    float Lobe = 0.5 - 0.29 * Length;
    float Limit = 1.0 / Lobe;
    float4 Color = (float4)(0.0);
    float Total = 0.0;
    FilterTap(Color, Total, float2(0.0, -1.0) - P, Direction, Stretch, Lobe, Limit, B);
    FilterTap(Color, Total, float2(1.0, -1.0) - P, Direction, Stretch, Lobe, Limit, C);
    FilterTap(Color, Total, float2(-1.0, 0.0) - P, Direction, Stretch, Lobe, Limit, E);
    FilterTap(Color, Total, -P, Direction, Stretch, Lobe, Limit, F);
    FilterTap(Color, Total, float2(1.0, 0.0) - P, Direction, Stretch, Lobe, Limit, G);
    FilterTap(Color, Total, float2(2.0, 0.0) - P, Direction, Stretch, Lobe, Limit, H);
    FilterTap(Color, Total, float2(-1.0, 1.0) - P, Direction, Stretch, Lobe, Limit, I);
    FilterTap(Color, Total, float2(0.0, 1.0) - P, Direction, Stretch, Lobe, Limit, J);
    FilterTap(Color, Total, float2(1.0, 1.0) - P, Direction, Stretch, Lobe, Limit, K);
    FilterTap(Color, Total, float2(2.0, 1.0) - P, Direction, Stretch, Lobe, Limit, L);
    FilterTap(Color, Total, float2(0.0, 2.0) - P, Direction, Stretch, Lobe, Limit, N);
    FilterTap(Color, Total, float2(1.0, 2.0) - P, Direction, Stretch, Lobe, Limit, O);
    Low = min(min(F, G), min(J, K));
    High = max(max(F, G), max(J, K));
    return Color / Total;
}
float4 FilterEdgeAdaptive(Texture2D<float4> Source, SamplerState Sampler, float2 Position, float2 Size, float4 Plain)
{
    float4 Low, High;
    float4 Color = EdgeAdaptive(Source, Sampler, Position, Size, Low, High);
    // In place of the sharpening pass of FSR edges get twice the step from the bilinear color to that of EASU.
    // Faint ones get less, they are mostly the steps of the compressed colors. The limits keep halos away.
    float Sharpen = clamp(FilterLuma(High - Low) * 6.0, 0.4, 2.0);
    return clamp(lerp(Plain, Color, Sharpen), Low, High);
}
// Plain is what the sampler gives at UV.
float4 FilterTexture(Texture2D<float4> Source, SamplerState Sampler, float2 UV, float4 Plain)
{
    if (TextureFilter == 0)
        return Plain;
    float2 Size;
    Source.GetDimensions(Size.x, Size.y);
    // White, bound where a draw has no texture.
    if (Size.x * Size.y <= 1.0)
        return Plain;
    float2 AcrossX = ddx(UV) * Size;
    float2 AcrossY = ddy(UV) * Size;
    // Texels per pixel. The filters take over between 1 and 0.75, where the mip levels end.
    float Step = sqrt(max(dot(AcrossX, AcrossX), dot(AcrossY, AcrossY)));
    float Weight = clamp((1.0 - Step) * 4.0, 0.0, 1.0);
    if (Weight <= 0.0)
        return Plain;
    float2 Position = UV * Size - 0.5;
    return lerp(Plain, TextureFilter == 1 ? FilterBicubic(Source, Sampler, Position, Size) : FilterEdgeAdaptive(Source, Sampler, Position, Size, Plain), Weight);
}
