#include "D3DDrv.h"
#include <cstdio>

static void SetComponent(FShaderDeclaration& Declaration, INT Index, EComponentType Type, EFixedVertexFunction Function)
{
    Declaration.Streams[0].Components[Index] = FVertexComponent(Type, Function);
    Declaration.Streams[0].NumComponents = Index + 1;
}

static FShaderDeclaration CanvasDeclaration()
{
    FShaderDeclaration Declaration;
    Declaration.NumStreams = 1;
    SetComponent(Declaration, 0, CT_Float3, FVF_Position);
    SetComponent(Declaration, 1, CT_Color, FVF_Diffuse);
    SetComponent(Declaration, 2, CT_Float2, FVF_TexCoord0);
    return Declaration;
}

static bool Check(bool Condition, const char* Name)
{
    if (!Condition)
        std::fprintf(stderr, "D3DFixedFunctionTests: FAIL: %s\n", Name);
    return Condition;
}

int main()
{
    FShaderDeclaration Declaration = CanvasDeclaration();
    bool Passed = Check(D3DFixedFunctionFVF(Declaration) == (D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1), "canvas FVF");

    Declaration.Streams[0].Components[1].Type = CT_Float4;
    Passed &= Check(D3DFixedFunctionFVF(Declaration) == 0, "reject unpacked diffuse");

    Declaration = CanvasDeclaration();
    Declaration.NumStreams = 2;
    Passed &= Check(D3DFixedFunctionFVF(Declaration) == 0, "reject split streams");

    Declaration = CanvasDeclaration();
    FVertexComponent Swap = Declaration.Streams[0].Components[0];
    Declaration.Streams[0].Components[0] = Declaration.Streams[0].Components[1];
    Declaration.Streams[0].Components[1] = Swap;
    Passed &= Check(D3DFixedFunctionFVF(Declaration) == 0, "reject noncanonical order");

    Declaration = CanvasDeclaration();
    Declaration.Streams[0].Components[2].Function = FVF_TexCoord1;
    Passed &= Check(D3DFixedFunctionFVF(Declaration) == 0, "reject UV gap");

    FShaderDeclaration Other;
    Other.NumStreams = 1;
    SetComponent(Other, 0, CT_Float3, FVF_Position);
    SetComponent(Other, 1, CT_Float2, FVF_Normal);
    Passed &= Check(D3DFixedFunctionFVF(Other) == 0, "reject non-float3 normal");

    Other.Streams[0].Components[1].Function = FVF_PSize;
    Passed &= Check(D3DFixedFunctionFVF(Other) == 0, "reject non-float1 point size");

    FShaderDeclaration Blend;
    Blend.NumStreams = 1;
    SetComponent(Blend, 0, CT_Float3, FVF_Position);
    SetComponent(Blend, 1, CT_Float3, FVF_BlendWeights);
    SetComponent(Blend, 2, CT_Float4, FVF_BlendIndices);
    Passed &= Check(D3DFixedFunctionFVF(Blend) == 0, "reject unpacked blend indices");
    Blend.Streams[0].Components[2].Type = CT_RGBA4;
    Passed &= Check(D3DFixedFunctionFVF(Blend) == (D3DFVF_XYZB3 | D3DFVF_LASTBETA_UBYTE4), "valid blended FVF");

    FShaderDeclaration NoPosition;
    NoPosition.NumStreams = 1;
    SetComponent(NoPosition, 0, CT_Float1, FVF_BlendWeights);
    Passed &= Check(D3DFixedFunctionFVF(NoPosition) == 0, "reject weights without position");

    FShaderDeclaration PreTransformed;
    PreTransformed.NumStreams = 1;
    SetComponent(PreTransformed, 0, CT_Float4, FVF_Position);
    SetComponent(PreTransformed, 1, CT_Float1, FVF_BlendWeights);
    Passed &= Check(D3DFixedFunctionFVF(PreTransformed) == 0, "reject XYZRHW blend weights");

    if (!Passed)
        return 1;
    std::printf("D3DFixedFunctionTests: valid canvas/blend layouts and invalid declarations passed\n");
    return 0;
}
