// A texture that a script draws, for screens and signs in the levels.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UScriptedTexture);

namespace
{

class FScriptedPicture : public FRenderTarget
{
public:
	explicit FScriptedPicture(UScriptedTexture* InTexture) : Texture(InTexture) {}

	virtual INT GetRevision()			{ return Texture->Revision; }
	virtual INT GetWidth()				{ return Texture->USize; }
	virtual INT GetHeight()				{ return Texture->VSize; }
	virtual INT GetFirstMip()			{ return 0; }
	virtual INT GetNumMips()			{ return 1; }
	virtual ETextureFormat GetFormat()	{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()	{ return TC_Wrap; }
	virtual ETexClampMode GetVClamp()	{ return TC_Wrap; }

private:
	UScriptedTexture*	Texture;
};

// A view into the level. The detail goes by the player who looks at the screen.
class FViewInTexture : public FCameraSceneNode
{
public:
	FViewInTexture(UViewport* InViewport, FRenderTarget* Target, AActor* Camera, FVector Place, FRotator Direction, FLOAT FOV)
		: FCameraSceneNode(InViewport, Target, Camera, Place, Direction, FOV) {}

	virtual FSceneNode* GetLodSceneNode()
	{
		return Viewport->LodSceneNode ? Viewport->LodSceneNode : this;
	}
};

FRenderTarget* TargetOf(UScriptedTexture* Texture)
{
	return (FRenderTarget*)appPointerFromIndex(Texture->RenderTarget);
}

// The functions for drawing work only in Client.RenderTexture().
UBOOL IsDrawing(UScriptedTexture* Texture)
{
	if (!Texture->RenderViewport)
		debugf(NAME_ScriptWarning, TEXT("%s is not being drawn now"), Texture->GetName());
	return Texture->RenderViewport != NULL;
}

// Shows that nobody draws this one.
void DrawPlaceholder(UScriptedTexture* Texture)
{
	FCanvasUtil Canvas(TargetOf(Texture), Texture->RenderViewport->RI);
	UMaterial* Background = Texture->DefaultMaterial;
	if (Background)
		Canvas.DrawTile(0, 0, Texture->USize, Texture->VSize, 0, 0, Background->MaterialUSize(), Background->MaterialVSize(), 0.f, Background, FColor(255, 255, 255, 128));

	if (UFont* Font = FindObject<UFont>(ANY_PACKAGE, TEXT("DefaultFont")))
	{
		const TCHAR* Text = TEXT("Detached client");
		FLOAT Width, Height;
		Font->StrLen(Text, Width, Height);
		Canvas.DrawString((INT)(0.5f * (Texture->USize - Width)), (INT)(0.5f * (Texture->VSize - Height)), Text, Font, FColor(0, 0, 0, 255));
	}
}

}

UBitmapMaterial* UScriptedTexture::Get(FTime Time, UViewport* Viewport)
{
	guard(UScriptedTexture::Get);

	// A screen that sees itself shows its last picture.
	if (!Viewport || RenderViewport)
		return this;
	if (!RenderTarget)
		RenderTarget = appPointerIndex(NEW FScriptedPicture(this));
	FRenderTarget* Target = TargetOf(this);

	// The video card may have lost it.
	if (!Viewport->RenDev->ResourceCached(Target->GetCacheId(), CH_Texture))
		++Revision;
	if (Revision == OldRevision || USize <= 0 || VSize <= 0)
		return this;

	OldRevision = Revision;
	RenderViewport = Viewport;
	Viewport->RI->PushState();
	Viewport->RI->SetRenderTarget(Target);
	Viewport->RI->Clear(1, FColor(0, 0, 0, 0), 0, 0.f, 0, 0);
	if (Client)
		Client->eventRenderTexture(this);
	else
		DrawPlaceholder(this);
	Viewport->RI->PopState();
	Viewport->RI->ResetRenderTarget();
	RenderViewport = NULL;
	return this;

	unguard;
}

FBaseTexture* UScriptedTexture::GetRenderInterface()
{
	return TargetOf(this);
}

void UScriptedTexture::Destroy()
{
	guard(UScriptedTexture::Destroy);
	Super::Destroy();
	delete TargetOf(this);
	appPointerClear(RenderTarget);
	RenderTarget = 0;
	unguard;
}

void UScriptedTexture::PostEditChange()
{
	Super::PostEditChange();
	USize = UClamp;
	VSize = VClamp;
	++Revision;
}

/*-----------------------------------------------------------------------------
	For scripts.
-----------------------------------------------------------------------------*/

namespace Natives
{

static void SetSize(UScriptedTexture* Texture, INT Width, INT Height)
{
	Texture->USize = Texture->UClamp = Width;
	Texture->VSize = Texture->VClamp = Height;
	Texture->UBits = appCeilLogTwo(Width);
	Texture->VBits = appCeilLogTwo(Height);
	++Texture->Revision;
}

static void DrawText(UScriptedTexture* Texture, INT StartX, INT StartY, FString Text, UFont* Font, FColor Color)
{
	if (!Font)
		debugf(NAME_ScriptWarning, TEXT("ScriptedTexture.DrawText(%s) without a font"), *Text);
	else if (IsDrawing(Texture))
		FCanvasUtil(TargetOf(Texture), Texture->RenderViewport->RI).DrawString(StartX, StartY, *Text, Font, Color);
}

static void TextSize(UScriptedTexture* Texture, FString Text, UFont* Font, INT& Width, INT& Height)
{
	if (!Font)
		debugf(NAME_ScriptWarning, TEXT("ScriptedTexture.TextSize(%s) without a font"), *Text);
	else if (IsDrawing(Texture))
	{
		// Drawn without being seen, so that the width is that of DrawText().
		Width = FCanvasUtil(TargetOf(Texture), Texture->RenderViewport->RI).DrawString(0, 0, *Text, Font, FColor(0, 0, 0, 0));
		Height = Font->Characters.Num() ? Font->Characters(0).VSize : 0;
	}
}

static void DrawTile(UScriptedTexture* Texture, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, UMaterial* Material, FColor Color)
{
	if (IsDrawing(Texture))
		FCanvasUtil(TargetOf(Texture), Texture->RenderViewport->RI).DrawTile(X, Y, X + XL, Y + YL, U, V, U + UL, V + VL, 0.f, Material, Color);
}

// ClearZ has never had an effect.
static void DrawPortal(UScriptedTexture* Texture, INT X, INT Y, INT Width, INT Height, AActor* Camera, FVector Place, FRotator Direction, Script::Optional<INT> FOV, UBOOL ClearZ)
{
	if (!IsDrawing(Texture))
		return;
	UViewport* Viewport = Texture->RenderViewport;
	FRenderInterface* RI = Viewport->RI;
	RI->PushState();
	const FLOAT PlayerFOV = Viewport->Actor->FovAngle;
	Viewport->Actor->FovAngle = FOV.Or(90);

	// Puts the depth of the part to the farthest without changing its colors.
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Black,
	{
		static FSolidColorTexture Color(FColor(0, 0, 0));
		Black->SetTextureInterface(&Color);
	});
	DECLARE_STATIC_UOBJECT(UFinalBlend, DepthOnly,
	{
		DepthOnly->Material = Black;
		DepthOnly->FrameBufferBlending = FB_Invisible;
		DepthOnly->ZWrite = 1;
		DepthOnly->ZTest = 0;
	});
	FCanvasUtil(TargetOf(Texture), RI).DrawTile(X, Y, X + Width, Y + Height, 0, 0, 0, 0, 1.f, DepthOnly, FColor(0, 0, 0));

	RI->SetViewport(X, Y, Width, Height);
	FViewInTexture(Viewport, TargetOf(Texture), Camera, Place, Direction, FOV.Or(90)).Render(RI);

	Viewport->Actor->FovAngle = PlayerFOV;
	RI->ResetViewport();
	RI->PopState();
}

}

SCRIPT_CODE(UScriptedTexture, SetSize);
SCRIPT_CODE(UScriptedTexture, DrawText);
SCRIPT_CODE(UScriptedTexture, TextSize);
SCRIPT_CODE(UScriptedTexture, DrawTile);
SCRIPT_CODE(UScriptedTexture, DrawPortal);
