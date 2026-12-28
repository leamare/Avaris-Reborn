// Where everything in the picture was in the last frame.
cbuffer Parameters : register(b0)
{
    row_major float4x4 ToPrevious;  // From the clip space of this frame to that of the last one.
    float4 Area;            // Offset and inverse size of the view in pixels.
    float2 CameraJitter;    // Of this frame, in clip space.
    float2 CameraScale;     // From clip space to the size of the picture.
};
Texture2D<float> DepthTexture : register(t0);
// If only the camera moved.
float2 CameraMain(float4 Position : SV_Position) : SV_Target
{
    float2 Place = (Position.xy - Area.xy) * Area.zw * 2.0 - 1.0;
    Place = float2(Place.x, -Place.y) - CameraJitter;
    float4 Previous = mul(float4(Place, DepthTexture.Load(int3(Position.xy, 0)), 1.0), ToPrevious);
    // Behind the camera it was not in the picture.
    return Previous.w > 0.0 ? (Previous.xy / Previous.w - Place) * CameraScale : (float2)2.0;
}

// The vertices of a draw call that moves by itself, with those of the last frame.
cbuffer DrawParameters : register(b1)
{
    float2 Jitter;
    float2 PreviousJitter;
    float2 Scale;
};
struct FMotion
{
    // The depth has to be the same as in Primitive.hlsl.
    float4 Position : SV_Position;
    float4 Current : TEXCOORD0;
    float4 Previous : TEXCOORD1;
};
FMotion VertexMain(float4 Position : POSITION0, float4 PreviousPosition : POSITION1)
{
    FMotion Result;
    Result.Position = Position;
    Result.Current = float4(Position.xy - Jitter * Position.w, Position.zw);
    Result.Previous = float4(PreviousPosition.xy - PreviousJitter * PreviousPosition.w, PreviousPosition.zw);
    return Result;
}
float2 PixelMain(FMotion Input) : SV_Target
{
    return Input.Previous.w > 0.0 ? (Input.Previous.xy / Input.Previous.w - Input.Current.xy / Input.Current.w) * Scale : (float2)2.0;
}
