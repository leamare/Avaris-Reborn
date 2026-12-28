// Original source: AMD FidelityFX Super Resolution 1, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license, see NOTICE.md.
// Reads a texture that is drawn larger than it is with a better filter than the bilinear one of the sampler.
// Shared by the Vulkan and OpenGL ES renderers, see cmake/MergeShader.cmake. TextureFilter: 0 leaves the
// sampler alone, 1 is a bicubic (Catmull-Rom) filter, 2 the edge adaptive one of AMD FidelityFX Super
// Resolution 1 (EASU), here for a single texture with any mapping instead of a whole frame.
// Far below zero because Vulkan adds the bias of the sampler to it, which is positive for detail textures.
const float FirstLevel = -16.0;
vec4 FilterBicubic(sampler2D Source, vec2 Position, vec2 Size)
{
    vec2 Center = floor(Position) + 0.5;
    vec2 F = Position + 0.5 - Center;
    vec2 W0 = F * (-0.5 + F * (1.0 - 0.5 * F));
    vec2 W1 = 1.0 + F * F * (-2.5 + 1.5 * F);
    vec2 W2 = F * (0.5 + F * (2.0 - 1.5 * F));
    vec2 W3 = F * F * (-0.5 + 0.5 * F);
    vec2 W12 = W1 + W2;
    vec2 T0 = (Center - 1.0) / Size;
    vec2 T12 = (Center + W2 / W12) / Size;
    vec2 T3 = (Center + 2.0) / Size;
    vec4 Color = textureLod(Source, vec2(T12.x, T0.y), FirstLevel) * W12.x * W0.y;
    Color += textureLod(Source, vec2(T0.x, T12.y), FirstLevel) * W0.x * W12.y;
    Color += textureLod(Source, T12, FirstLevel) * W12.x * W12.y;
    Color += textureLod(Source, vec2(T3.x, T12.y), FirstLevel) * W3.x * W12.y;
    Color += textureLod(Source, vec2(T12.x, T3.y), FirstLevel) * W12.x * W3.y;
    Color /= W12.x * W0.y + W0.x * W12.y + W12.x * W12.y + W3.x * W12.y + W12.x * W3.y;
    // The negative lobes must not leave the range of the four texels around the position.
    vec4 A = textureLod(Source, Center / Size, FirstLevel);
    vec4 B = textureLod(Source, (Center + vec2(1.0, 0.0)) / Size, FirstLevel);
    vec4 C = textureLod(Source, (Center + vec2(0.0, 1.0)) / Size, FirstLevel);
    vec4 D = textureLod(Source, (Center + 1.0) / Size, FirstLevel);
    return clamp(Color, min(min(A, B), min(C, D)), max(max(A, B), max(C, D)));
}
// Glyphs and icons often have their shape in alpha only.
float FilterLuma(vec4 Color)
{
    return dot(Color, vec4(0.5, 1.0, 0.5, 2.0));
}
void FilterEdge(inout vec2 Direction, inout float Length, float Weight, float Up, float Left, float Middle, float Right, float Down)
{
    vec2 Slope = vec2(Right - Left, Down - Up);
    vec2 Peak = max(abs(vec2(Right, Down) - Middle), abs(Middle - vec2(Left, Up)));
    vec2 Straight = clamp(abs(Slope) / max(Peak, vec2(1.0 / 32768.0)), 0.0, 1.0);
    Direction += Slope * Weight;
    Length += dot(Straight, Straight) * Weight;
}
void FilterTap(inout vec4 Color, inout float Total, vec2 Offset, vec2 Direction, vec2 Stretch, float Lobe, float Limit, vec4 Texel)
{
    vec2 Turned = vec2(dot(Offset, Direction), dot(Offset, vec2(-Direction.y, Direction.x))) * Stretch;
    float Distance = min(dot(Turned, Turned), Limit);
    float Base = 0.4 * Distance - 1.0;
    float Window = Lobe * Distance - 1.0;
    float Weight = (1.5625 * Base * Base - 0.5625) * Window * Window;
    Color += Texel * Weight;
    Total += Weight;
}
vec4 EdgeAdaptive(sampler2D Source, vec2 Position, vec2 Size, out vec4 Low, out vec4 High)
{
    vec2 Origin = floor(Position);
    vec2 P = Position - Origin;
    vec2 F0 = (Origin + 0.5) / Size;
    vec2 Texel = 1.0 / Size;
    //   b c
    // e f g h
    // i j k l
    //   n o
    vec4 B = textureLod(Source, F0 + vec2(0.0, -1.0) * Texel, FirstLevel);
    vec4 C = textureLod(Source, F0 + vec2(1.0, -1.0) * Texel, FirstLevel);
    vec4 E = textureLod(Source, F0 + vec2(-1.0, 0.0) * Texel, FirstLevel);
    vec4 F = textureLod(Source, F0, FirstLevel);
    vec4 G = textureLod(Source, F0 + vec2(1.0, 0.0) * Texel, FirstLevel);
    vec4 H = textureLod(Source, F0 + vec2(2.0, 0.0) * Texel, FirstLevel);
    vec4 I = textureLod(Source, F0 + vec2(-1.0, 1.0) * Texel, FirstLevel);
    vec4 J = textureLod(Source, F0 + vec2(0.0, 1.0) * Texel, FirstLevel);
    vec4 K = textureLod(Source, F0 + vec2(1.0, 1.0) * Texel, FirstLevel);
    vec4 L = textureLod(Source, F0 + vec2(2.0, 1.0) * Texel, FirstLevel);
    vec4 N = textureLod(Source, F0 + vec2(0.0, 2.0) * Texel, FirstLevel);
    vec4 O = textureLod(Source, F0 + vec2(1.0, 2.0) * Texel, FirstLevel);
    float LB = FilterLuma(B), LC = FilterLuma(C), LE = FilterLuma(E), LF = FilterLuma(F), LG = FilterLuma(G), LH = FilterLuma(H);
    float LI = FilterLuma(I), LJ = FilterLuma(J), LK = FilterLuma(K), LL = FilterLuma(L), LN = FilterLuma(N), LO = FilterLuma(O);
    vec2 Direction = vec2(0.0);
    float Length = 0.0;
    FilterEdge(Direction, Length, (1.0 - P.x) * (1.0 - P.y), LB, LE, LF, LG, LJ);
    FilterEdge(Direction, Length, P.x * (1.0 - P.y), LC, LF, LG, LH, LK);
    FilterEdge(Direction, Length, (1.0 - P.x) * P.y, LF, LI, LJ, LK, LN);
    FilterEdge(Direction, Length, P.x * P.y, LG, LJ, LK, LL, LO);
    float Square = dot(Direction, Direction);
    Direction = Square < 1.0 / 32768.0 ? vec2(1.0, 0.0) : Direction * inversesqrt(Square);
    Length *= 0.5;
    Length *= Length;
    float Diagonal = 1.0 / max(abs(Direction.x), abs(Direction.y));
    vec2 Stretch = vec2(1.0 + (Diagonal - 1.0) * Length, 1.0 - 0.5 * Length);
    float Lobe = 0.5 - 0.29 * Length;
    float Limit = 1.0 / Lobe;
    vec4 Color = vec4(0.0);
    float Total = 0.0;
    FilterTap(Color, Total, vec2(0.0, -1.0) - P, Direction, Stretch, Lobe, Limit, B);
    FilterTap(Color, Total, vec2(1.0, -1.0) - P, Direction, Stretch, Lobe, Limit, C);
    FilterTap(Color, Total, vec2(-1.0, 0.0) - P, Direction, Stretch, Lobe, Limit, E);
    FilterTap(Color, Total, -P, Direction, Stretch, Lobe, Limit, F);
    FilterTap(Color, Total, vec2(1.0, 0.0) - P, Direction, Stretch, Lobe, Limit, G);
    FilterTap(Color, Total, vec2(2.0, 0.0) - P, Direction, Stretch, Lobe, Limit, H);
    FilterTap(Color, Total, vec2(-1.0, 1.0) - P, Direction, Stretch, Lobe, Limit, I);
    FilterTap(Color, Total, vec2(0.0, 1.0) - P, Direction, Stretch, Lobe, Limit, J);
    FilterTap(Color, Total, vec2(1.0, 1.0) - P, Direction, Stretch, Lobe, Limit, K);
    FilterTap(Color, Total, vec2(2.0, 1.0) - P, Direction, Stretch, Lobe, Limit, L);
    FilterTap(Color, Total, vec2(0.0, 2.0) - P, Direction, Stretch, Lobe, Limit, N);
    FilterTap(Color, Total, vec2(1.0, 2.0) - P, Direction, Stretch, Lobe, Limit, O);
    Low = min(min(F, G), min(J, K));
    High = max(max(F, G), max(J, K));
    return Color / Total;
}
vec4 FilterEdgeAdaptive(sampler2D Source, vec2 Position, vec2 Size, vec4 Plain)
{
    vec4 Low, High;
    vec4 Color = EdgeAdaptive(Source, Position, Size, Low, High);
    // In place of the sharpening pass of FSR edges get twice the step from the bilinear color to that of EASU.
    // Faint ones get less, they are mostly the steps of the compressed colors. The limits keep halos away.
    float Sharpen = clamp(FilterLuma(High - Low) * 6.0, 0.4, 2.0);
    return clamp(mix(Plain, Color, Sharpen), Low, High);
}
// Plain is what the sampler gives at UV.
vec4 FilterTexture(sampler2D Source, vec2 UV, vec4 Plain)
{
    if (TextureFilter == 0)
        return Plain;
    vec2 Size = vec2(textureSize(Source, 0));
    // White, bound where a draw has no texture.
    if (Size.x * Size.y <= 1.0)
        return Plain;
    vec2 AcrossX = dFdx(UV) * Size;
    vec2 AcrossY = dFdy(UV) * Size;
    // Texels per pixel. The filters take over between 1 and 0.75, where the mip levels end.
    float Step = sqrt(max(dot(AcrossX, AcrossX), dot(AcrossY, AcrossY)));
    float Weight = clamp((1.0 - Step) * 4.0, 0.0, 1.0);
    if (Weight <= 0.0)
        return Plain;
    vec2 Position = UV * Size - 0.5;
    return mix(Plain, TextureFilter == 1 ? FilterBicubic(Source, Position, Size) : FilterEdgeAdaptive(Source, Position, Size, Plain), Weight);
}
