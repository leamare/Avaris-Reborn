// Averages the 4x4 pattern of Occlusion.glsl away without crossing edges. Shared by the Vulkan and OpenGL ES renderers.
float BlurOcclusion(ivec2 Pixel)
{
    vec2 Middle = texelFetch(OcclusionTexture, Pixel, 0).rg;
    ivec2 Limit = textureSize(OcclusionTexture, 0) - 1;
    float Sum = 0.0;
    float Total = 0.0;
    float Tolerance = 1.0 / (4.0 + Middle.g * 0.02);
    for (int Y = -2; Y <= 2; ++Y)
        for (int X = -2; X <= 2; ++X)
        {
            vec2 Other = texelFetch(OcclusionTexture, clamp(Pixel + ivec2(X, Y), ivec2(0), Limit), 0).rg;
            float Weight = (abs(X) == 2 ? 0.5 : 1.0) * (abs(Y) == 2 ? 0.5 : 1.0) * max(1.0 - abs(Other.g - Middle.g) * Tolerance, 0.0);
            Sum += Other.r * Weight;
            Total += Weight;
        }
    return Sum / max(Total, 0.001);
}
