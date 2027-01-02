// The canvas of 640 x 480 for menus and the HUD, in a window of any size.
#include "Engine.h"

void FCanvasUtil::BeginScaledCanvas(UCanvas* Canvas, INT Width, INT Height)
{
	if (bScaledCanvas || !Canvas || Width <= 0 || Height <= 0 || Canvas->SizeX <= 0 || Canvas->SizeY <= 0)
		return;

	SavedCanvasToScreen = CanvasToScreen;
	SavedSizeX = Canvas->SizeX;
	SavedSizeY = Canvas->SizeY;
	SavedClipX = Canvas->ClipX;
	SavedClipY = Canvas->ClipY;
	SavedOrgX = Canvas->OrgX;
	SavedOrgY = Canvas->OrgY;
	SavedCurX = Canvas->CurX;
	SavedCurY = Canvas->CurY;
	VirtualScale = Min<FLOAT>(SavedSizeX / FLOAT(Width), SavedSizeY / FLOAT(Height));
	VirtualOffsetX = (SavedSizeX - Width * VirtualScale) * 0.5f;
	VirtualOffsetY = (SavedSizeY - Height * VirtualScale) * 0.5f;

	Canvas->SizeX = Width;
	Canvas->SizeY = Height;
	Canvas->ClipX = Width;
	Canvas->ClipY = Height;
	Canvas->OrgX = Canvas->OrgY = Canvas->CurX = Canvas->CurY = 0.f;
	SetCanvasToScreen(FScaleMatrix(FVector(VirtualScale, VirtualScale, 1.f)) *
		FTranslationMatrix(FVector(VirtualOffsetX, VirtualOffsetY, 0.f)) * SavedCanvasToScreen);
	bScaledCanvas = 1;

	// On a very wide window the HUD stays where an eye still finds it: 21:9 is the widest it uses.
	const UClient* Client = Canvas->Viewport ? Canvas->Viewport->GetOuterUClient() : NULL;
	const FLOAT PartX = Canvas->Viewport ? Canvas->Viewport->ScaleX : 1.f, PartY = Canvas->Viewport ? Canvas->Viewport->ScaleY : 1.f;
	const FLOAT Widest = (Height / PartY * 64.f / 27.f * PartX - Width) * 0.5f;
	Side = HUD_Middle;
	SideMargin = Client && Client->WideHud ? Clamp(VirtualOffsetX / VirtualScale, 0.f, Max(Widest, 0.f)) : 0.f;
}

void FCanvasUtil::EndScaledCanvas(UCanvas* Canvas)
{
	if (!bScaledCanvas || !Canvas)
		return;

	SetSide(HUD_Middle);
	SetCanvasToScreen(SavedCanvasToScreen);
	Canvas->SizeX = SavedSizeX;
	Canvas->SizeY = SavedSizeY;
	Canvas->ClipX = SavedClipX;
	Canvas->ClipY = SavedClipY;
	Canvas->OrgX = SavedOrgX;
	Canvas->OrgY = SavedOrgY;
	Canvas->CurX = SavedCurX;
	Canvas->CurY = SavedCurY;
	bScaledCanvas = 0;
	bHudCanvas = 0;
}

void FCanvasUtil::SetTransform(const UCanvas* Canvas, const FVector& Scale, const FRotator& Rotation)
{
	Flush();
	if (bScaledCanvas)
		SetCanvasToScreen(FScaleMatrix(FVector(VirtualScale, VirtualScale, 1.f)) *
			FTranslationMatrix(FVector(VirtualOffsetX, VirtualOffsetY, 0.f)) * SavedCanvasToScreen);
	else
		SetSize(Canvas->SizeX, Canvas->SizeY);

	const FVector Middle(Canvas->SizeX * 0.5f, Canvas->SizeY * 0.5f, 0.f);
	SetCanvasToScreen(FRotationMatrix(Rotation) * FTranslationMatrix(-Middle) * FScaleMatrix(Scale) * FTranslationMatrix(Middle) * CanvasToScreen);
}

void FCanvasUtil::SetSide(INT NewSide)
{
	if (!bScaledCanvas || SideMargin <= 0.f || NewSide == Side)
		return;

	// What is waiting to be drawn belongs to the old place.
	Flush();
	const FLOAT Shift = (NewSide - Side) * SideMargin;
	SetCanvasToScreen(FTranslationMatrix(FVector(Shift, 0.f, 0.f)) * CanvasToScreen);
	VirtualOffsetX += Shift * VirtualScale;
	Side = NewSide;
}

FLOAT FCanvasUtil::GetSideBar() const
{
	return bScaledCanvas && VirtualScale > 0.f ? Max(VirtualOffsetX / VirtualScale, 0.f) : 0.f;
}

void FCanvasUtil::Shift(FLOAT X)
{
	if (!bScaledCanvas || X == 0.f)
		return;
	Flush();
	SetCanvasToScreen(FTranslationMatrix(FVector(X, 0.f, 0.f)) * CanvasToScreen);
	VirtualOffsetX += X * VirtualScale;
}

FHudSide::FHudSide(UCanvas* Canvas, INT Side)
	: Util(Canvas ? Canvas->GetCanvasUtil() : NULL)
	, Before(HUD_Middle)
{
	if (Util)
	{
		Before = Util->Side;
		Util->SetSide(Side);
	}
}

FHudSide::~FHudSide()
{
	if (Util)
		Util->SetSide(Before);
}

//
// The bars and effects of the HUD end at the edges of a 4:3 television picture. A wider window shows these ends.
// The television also hid the outermost lines: the message bar stops one line above the bottom,
// and the glow behind a reward announcement gets dark in the last 4 % at the right.
//
void FCanvasUtil::ExtendToWindow(FLOAT& X, FLOAT& Y, FLOAT& XL, FLOAT& YL) const
{
	if (!bHudCanvas || !bScaledCanvas || VirtualScale <= 0.f || XL <= 0.f || YL <= 0.f)
		return;

	const FLOAT Width = (SavedSizeX - 2.f * VirtualOffsetX) / VirtualScale + 2.f * Side * SideMargin;
	const FLOAT Height = (SavedSizeY - 2.f * VirtualOffsetY) / VirtualScale;
	FLOAT MinX, MinY, MaxX, MaxY, Right = X + XL, Bottom = Y + YL;
	GetLogicalViewBounds(MinX, MinY, MaxX, MaxY);
	const UBOOL bLeft = Abs(X) < 0.5f, bRight = Abs(Right - Width) < 0.5f;
	if (bLeft && bRight)
		X = MinX;
	if (bRight)
		Right = bLeft ? MaxX : MaxX + 0.04f * (MaxX - X);
	if (Abs(Y) < 0.5f)
		Y = MinY;
	if (Bottom > Height - 1.5f && Bottom < Height + 0.5f)
		Bottom = MaxY;
	XL = Right - X;
	YL = Bottom - Y;
}

void FCanvasUtil::MapToLogical(FLOAT& X, FLOAT& Y) const
{
	if (VirtualScale > 0.f)
	{
		X = (X - VirtualOffsetX) / VirtualScale;
		Y = (Y - VirtualOffsetY) / VirtualScale;
	}
}

void FCanvasUtil::MapToPhysical(FLOAT& X, FLOAT& Y) const
{
	if (VirtualScale > 0.f)
	{
		X = X * VirtualScale + VirtualOffsetX;
		Y = Y * VirtualScale + VirtualOffsetY;
	}
}

void FCanvasUtil::ScaleLogicalDelta(FLOAT& X, FLOAT& Y) const
{
	if (VirtualScale > 0.f)
	{
		X /= VirtualScale;
		Y /= VirtualScale;
	}
}

void FCanvasUtil::GetLogicalViewBounds(FLOAT& MinX, FLOAT& MinY, FLOAT& MaxX, FLOAT& MaxY) const
{
	MinX = MinY = 0.f;
	MaxX = SavedSizeX;
	MaxY = SavedSizeY;
	MapToLogical(MinX, MinY);
	MapToLogical(MaxX, MaxY);
}
