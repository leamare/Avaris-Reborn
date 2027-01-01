// Draws the interface of the editor with the renderer of the engine.
#include "GuiDrawing.h"

#include <string.h>

#include "GuiText.h"
#include "SharedObjects.h"

// The two lowest bits tell materials and targets from the pictures of ImGui.
enum { PICTURE_Material = 1, PICTURE_Target = 2, PICTURE_Kinds = 3 };

ImTextureID GuiPicture(UMaterial* Material)
{
	return (ImTextureID)((UPTRINT)Material | PICTURE_Material);
}

ImTextureID GuiPicture(FRenderTarget* Target)
{
	return (ImTextureID)((UPTRINT)Target | PICTURE_Target);
}

namespace
{

// A picture that ImGui makes and changes: the letters that it has needed so far.
class FGuiTexture : public FTexture
{
public:
	INT				Width, Height, Revision;
	TArray<FColor>	Pixels;

	FGuiTexture() : Width(0), Height(0), Revision(0) {}

	void Update(const ImTextureData& Data)
	{
		check(Data.Format == ImTextureFormat_RGBA32);
		Width = Data.Width;
		Height = Data.Height;
		Pixels.Empty(Width * Height);
		Pixels.Add(Width * Height);
		const BYTE* Source = Data.Pixels;
		for (INT Index = 0; Index < Pixels.Num(); ++Index, Source += 4)
			Pixels(Index) = FColor(Source[0], Source[1], Source[2], Source[3]);
		++Revision;
	}

	virtual INT GetRevision()									{ return Revision; }
	virtual INT GetWidth()										{ return Width; }
	virtual INT GetHeight()										{ return Height; }
	virtual INT GetFirstMip()									{ return 0; }
	virtual INT GetNumMips()									{ return 1; }
	virtual ETextureFormat GetFormat()							{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()							{ return TC_Clamp; }
	virtual ETexClampMode GetVClamp()							{ return TC_Clamp; }
	virtual void* GetRawTextureData(INT MipIndex)				{ return &Pixels(0); }
	virtual void UnloadRawTextureData(INT MipIndex)				{}
	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips = 0)
	{
		check(!MipIndex && DestFormat == TEXF_RGBA8);
		for (INT Row = 0; Row < Height; ++Row)
			appMemcpy((BYTE*)Dest + Row * DestStride, &Pixels(Row * Width), Width * sizeof(FColor));
	}
	virtual UTexture* GetUTexture()								{ return NULL; }
};

struct FGuiVertex
{
	FVector	Position;
	FColor	Color;
	FLOAT	U, V;
};

class FGuiVertices : public FVertexStream
{
public:
	TArray<FGuiVertex> Vertices;

	virtual INT GetRevision()									{ return 1; }
	virtual INT GetSize()										{ return Vertices.Num() * sizeof(FGuiVertex); }
	virtual INT GetStride()										{ return sizeof(FGuiVertex); }
	virtual INT GetComponents(FVertexComponent* Components)
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Components[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		return 3;
	}
	virtual void GetStreamData(void* Dest)						{ appMemcpy(Dest, &Vertices(0), GetSize()); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)	{ *Dest = &Vertices(FirstVertex); }
};

class FGuiIndices : public FIndexBuffer
{
public:
	const ImVector<ImDrawIdx>* Indices = NULL;

	virtual INT GetRevision()									{ return 1; }
	virtual INT GetSize()										{ return Indices->Size * sizeof(ImDrawIdx); }
	virtual INT GetIndexSize()									{ return sizeof(ImDrawIdx); }
	virtual void GetContents(void* Data)						{ appMemcpy(Data, Indices->Data, GetSize()); }
};

void UpdateTextures(ImDrawData* Data)
{
	if (!Data->Textures)
		return;
	for (ImTextureData* const Texture : *Data->Textures)
	{
		FGuiTexture* Picture = (FGuiTexture*)Texture->BackendUserData;
		if (Texture->Status == ImTextureStatus_WantDestroy && Texture->UnusedFrames > 0)
		{
			delete Picture;
			Texture->BackendUserData = NULL;
			Texture->SetTexID(ImTextureID_Invalid);
			Texture->SetStatus(ImTextureStatus_Destroyed);
		}
		else if (Texture->Status == ImTextureStatus_WantCreate || Texture->Status == ImTextureStatus_WantUpdates)
		{
			if (!Picture)
				Texture->BackendUserData = Picture = new FGuiTexture;
			Picture->Update(*Texture);
			Texture->SetTexID((ImTextureID)(UPTRINT)Picture);
			Texture->SetStatus(ImTextureStatus_OK);
		}
	}
}

UMaterial* GetMaterial(ImTextureID Texture)
{
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Bitmap, {});
	DECLARE_STATIC_UOBJECT(UFinalBlend, Blend, { Blend->TwoSided = 1; Blend->ZTest = 0; Blend->ZWrite = 0; });
	const ImTextureID Address = Texture & ~(ImTextureID)PICTURE_Kinds;
	if (Texture & PICTURE_Material)
	{
		Blend->Material = (UMaterial*)(UPTRINT)Address;
		Blend->FrameBufferBlending = FB_Overwrite;
	}
	else if (Texture & PICTURE_Target)
	{
		Bitmap->SetTextureInterface((FRenderTarget*)(UPTRINT)Address);
		Blend->Material = Bitmap;
		Blend->FrameBufferBlending = FB_Overwrite;
	}
	else
	{
		Bitmap->SetTextureInterface((FGuiTexture*)(UPTRINT)Texture);
		Blend->Material = Bitmap;
		Blend->FrameBufferBlending = FB_AlphaBlend;
	}
	return Blend;
}

}

void DrawGui(UViewport* Window, ImDrawData* Data)
{
	guard(DrawGui);
	UpdateTextures(Data);
	if (!Window->Lock())
		return;
	FRenderInterface* const RI = Window->RI;
	RI->PushState();
	RI->SetDistanceFog(0, 0.f, 0.f, FColor(0, 0, 0));
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	RI->SetTransform(TT_WorldToCamera, FMatrix::Identity);
	RI->EnableLighting(0, 1);

	static FGuiVertices Stream;
	static FGuiIndices Buffer;
	const ImVec2 Scale = Data->FramebufferScale;
	for (const ImDrawList* const List : Data->CmdLists)
	{
		if (!List->VtxBuffer.Size || !List->IdxBuffer.Size)
			continue;
		Stream.Vertices.Empty(List->VtxBuffer.Size);
		for (const ImDrawVert& Vertex : List->VtxBuffer)
		{
			FGuiVertex& Result = Stream.Vertices(Stream.Vertices.Add());
			Result.Position = FVector((Vertex.pos.x - Data->DisplayPos.x) * Scale.x, (Vertex.pos.y - Data->DisplayPos.y) * Scale.y, 0.f);
			Result.Color = FColor(Vertex.col & 255, (Vertex.col >> 8) & 255, (Vertex.col >> 16) & 255, Vertex.col >> 24);
			Result.U = Vertex.uv.x;
			Result.V = Vertex.uv.y;
		}
		Buffer.Indices = &List->IdxBuffer;
		const INT FirstVertex = RI->SetDynamicStream(VS_FixedFunction, &Stream);
		for (const ImDrawCmd& Command : List->CmdBuffer)
		{
			if (Command.UserCallback)
			{
				if (Command.UserCallback != ImDrawCallback_ResetRenderState)
					Command.UserCallback(List, &Command);
				continue;
			}
			// The part that may be painted becomes the viewport, which cuts off what is outside.
			const INT Left = Max(appFloor((Command.ClipRect.x - Data->DisplayPos.x) * Scale.x), 0);
			const INT Top = Max(appFloor((Command.ClipRect.y - Data->DisplayPos.y) * Scale.y), 0);
			const INT Width = Min(appCeil((Command.ClipRect.z - Data->DisplayPos.x) * Scale.x), Window->SizeX) - Left;
			const INT Height = Min(appCeil((Command.ClipRect.w - Data->DisplayPos.y) * Scale.y), Window->SizeY) - Top;
			if (Width <= 0 || Height <= 0 || !Command.ElemCount || Command.GetTexID() == ImTextureID_Invalid)
				continue;
			RI->SetViewport(Left, Top, Width, Height);
			RI->SetTransform(TT_CameraToScreen, FTranslationMatrix(FVector(-Left - Width / 2.f, -Top - Height / 2.f, 0.f))
				* FScaleMatrix(FVector(2.f / Width, -2.f / Height, 1.f)));
			RI->SetMaterial(GetMaterial(Command.GetTexID()));
			RI->SetCullMode(CM_None);
			const INT FirstIndex = RI->SetDynamicIndexBuffer(&Buffer, FirstVertex + Command.VtxOffset);
			RI->DrawPrimitive(PT_TriangleList, FirstIndex + Command.IdxOffset, Command.ElemCount / 3, 0, List->VtxBuffer.Size - Command.VtxOffset - 1);
		}
	}
	RI->PopState();
	Window->Unlock();
	unguard;
}

/*-----------------------------------------------------------------------------
	Texts.
-----------------------------------------------------------------------------*/

std::string ToUtf8(const std::string& Text)
{
	std::string Result;
	Result.reserve(Text.size());
	for (const char Letter : Text)
	{
		const DWORD Code = (BYTE)Letter < 128 ? (BYTE)Letter : appLetterToUnicode(Letter);
		if (Code < 0x80)
			Result += (char)Code;
		else if (Code < 0x800)
		{
			Result += (char)(0xc0 | Code >> 6);
			Result += (char)(0x80 | (Code & 0x3f));
		}
		else
		{
			Result += (char)(0xe0 | Code >> 12);
			Result += (char)(0x80 | ((Code >> 6) & 0x3f));
			Result += (char)(0x80 | (Code & 0x3f));
		}
	}
	return Result;
}

std::string FromUtf8(const char* Text)
{
	std::string Result;
	for (const BYTE *Place = (const BYTE*)Text, *End = Place + strlen(Text); Place < End; )
	{
		const INT Code = appDecodeUtf8(Place, End);
		const TCHAR Letter = Code < 128 ? (TCHAR)Code : appLetterFromUnicode(Code);
		Result += Letter ? Letter : '?';
	}
	return Result;
}
