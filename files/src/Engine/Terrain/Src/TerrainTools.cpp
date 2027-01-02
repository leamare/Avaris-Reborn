// What the brushes of the editor do to a terrain.
//
// Lumix Engine by Mikulas Florek and contributors (https://github.com/nem0/LumixEngine, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

ENGINE_API FTerrainTools GTerrainTools;

namespace
{

enum EBrushOptions
{
	BO_ForceSoft		= 0x01,
	BO_AllowSoft		= 0x02,
	BO_Vertices			= 0x04,
	BO_InnerRadius		= 0x08,
	BO_Circles			= 0x10,
	BO_Rectangle		= 0x20,
	BO_PointedVertex	= 0x40,

	BO_Paint			= BO_ForceSoft | BO_AllowSoft | BO_Circles | BO_PointedVertex,
	BO_Texture			= BO_ForceSoft | BO_AllowSoft | BO_PointedVertex,
};

const struct
{
	INT				ID;
	const TCHAR*	Desc;
	const TCHAR*	Exec;
	DWORD			Options;
}
BrushTable[] =
{
	{TB_VertexEdit,		TEXT("Vertex Editing"),	TEXT("VERTEXEDIT"),	BO_AllowSoft | BO_Vertices | BO_InnerRadius | BO_Circles | BO_PointedVertex},
	{TB_Select,			TEXT("Select"),			TEXT("SELECT"),		BO_Rectangle | BO_PointedVertex},
	{TB_Paint,			TEXT("Painting"),		TEXT("PAINT"),		BO_Paint | BO_InnerRadius},
	{TB_Color,			TEXT("Color"),			TEXT("COLOR"),		BO_Paint},
	{TB_Smooth,			TEXT("Smoothing"),		TEXT("SMOOTH"),		BO_Paint},
	{TB_Noise,			TEXT("Noise"),			TEXT("NOISE"),		BO_Paint},
	{TB_Flatten,		TEXT("Flatten"),		TEXT("FLATTEN"),	BO_Paint},
	{TB_Visibility,		TEXT("Visibility"),		TEXT("VISIBILITY"),	BO_AllowSoft | BO_Circles | BO_Rectangle},
	{TB_EdgeTurn,		TEXT("Edge Turn"),		TEXT("EDGETURN"),	BO_Rectangle},
	{TB_TexturePan,		TEXT("Tex Pan"),		TEXT("TEXPAN"),		BO_Texture},
	{TB_TextureRotate,	TEXT("Tex Rotate"),		TEXT("TEXROTATE"),	BO_Texture},
	{TB_TextureScale,	TEXT("Tex Scale"),		TEXT("TEXSCALE"),	BO_Texture},
};

FLOAT GetStrengthPart()
{
	return GTerrainTools.GetStrength() / 100.f;
}

// Changes each selected vertex to what Change makes from the place and the value now.
// All values are read before the first one is written, so that neighbours can be used.
template <class Read, class Write> void ChangeVertices(ATerrainInfo* Terrain, Read NewValue, Write SetValue)
{
	TArray<INT> Values;
	for (INT Index = 0; Index < Terrain->SelectedVertices.Num(); ++Index)
		Values.AddItem(NewValue(Terrain->SelectedVertices(Index)));
	for (INT Index = 0; Index < Values.Num(); ++Index)
		SetValue(Terrain->SelectedVertices(Index), Values(Index));
}

template <class Read> void ChangeHeights(ATerrainInfo* Terrain, Read NewHeight)
{
	GTerrainTools.FindActorsToAlign();
	ChangeVertices(Terrain, NewHeight, [Terrain](const FSelectedTerrainVertex& Vertex, INT Height)
	{
		Terrain->SetHeightmap(Vertex.X, Vertex.Y, Clamp<INT>(Height, 0, MAXWORD));
	});
	Terrain->UpdateFromSelectedVertices();
	GTerrainTools.AdjustAlignedActors();
}

void FinishPicture(ATerrainInfo* Terrain, UTexture* Picture)
{
	Terrain->UpdateFromSelectedVertices();
	Picture->bRealtimeChanged = 1;
}

template <class Read> void ChangeAlpha(ATerrainInfo* Terrain, UTexture* Picture, Read NewAlpha)
{
	ChangeVertices(Terrain, NewAlpha, [Terrain, Picture](const FSelectedTerrainVertex& Vertex, INT Alpha)
	{
		Terrain->SetLayerAlpha(Vertex.X, Vertex.Y, Clamp(Alpha, 0, 255), Picture);
	});
	FinishPicture(Terrain, Picture);
}

// The value moved towards the mean of the 3x3 vertices around.
template <class Read> FLOAT Smooth(const ATerrainInfo* Terrain, const FSelectedTerrainVertex& Vertex, Read GetValue)
{
	FLOAT Sum = 0;
	for (INT Y = Vertex.Y - 1; Y <= Vertex.Y + 1; ++Y)
		for (INT X = Vertex.X - 1; X <= Vertex.X + 1; ++X)
			Sum += GetValue(Clamp(X, 0, Terrain->HeightmapX - 1), Clamp(Y, 0, Terrain->HeightmapY - 1));
	return Lerp((FLOAT)GetValue(Vertex.X, Vertex.Y), Sum / 9.f, GetStrengthPart());
}

INT Noise(INT Range)
{
	return Range > 0 ? (INT)((appRand() % (Range * 2) - Range) * GetStrengthPart()) : 0;
}

UBOOL TraceDown(ATerrainInfo* Terrain, const AActor* Actor, FCheckResult& Hit)
{
	const FVector Top = Actor->Location + FVector(0, 0, HALF_WORLD_MAX);
	return !Terrain->LineCheck(Hit, Top - FVector(0, 0, WORLD_MAX), Top, FVector(0, 0, 0), 0, 1);
}

}

/*-----------------------------------------------------------------------------
	FTerrainBrush.
-----------------------------------------------------------------------------*/

FTerrainBrush::FTerrainBrush(INT InID, const TCHAR* InDesc, const TCHAR* InExec, DWORD Options)
:	Desc(InDesc)
,	Exec(InExec)
,	ID(InID)
,	bForceSoftSel((Options & BO_ForceSoft) != 0)
,	bAllowSoftSel((Options & BO_AllowSoft) != 0)
,	bShowVertices((Options & BO_Vertices) != 0)
,	bUseInnerRadius((Options & BO_InnerRadius) != 0)
,	bShowCircles((Options & BO_Circles) != 0)
,	bShowRectangle((Options & BO_Rectangle) != 0)
,	bShowPointedVertex((Options & BO_PointedVertex) != 0)
,	SelectionStart(0, 0, 0)
,	SelectionEnd(0, 0, 0)
{}

void FTerrainBrush::Execute(UBOOL bAdd)
{
	guard(FTerrainBrush::Execute);
	ATerrainInfo* Terrain = GTerrainTools.GetCurrentTerrainInfo();
	if (!Terrain)
		return;
	UTexture* Picture = GTerrainTools.CurrentAlphaMap;
	const UBOOL bHeights = !GTerrainTools.CurrentLayer;
	const INT Adjust = GTerrainTools.GetAdjust();
	const auto GetHeight = [=](INT X, INT Y) { return Terrain->GetHeightmap(X, Y); };
	const auto GetAlpha = [=](INT X, INT Y) { return Terrain->GetLayerAlpha(X, Y, Picture); };

	switch (ID)
	{
		case TB_Select:
			Terrain->SelectVerticesInBox(GetRect());
			break;

		case TB_Paint:
			if (!Picture)
			{
				GTerrainTools.FindActorsToAlign();
				Terrain->MoveVertices((bAdd ? -Adjust : Adjust) * GetStrengthPart());
				GTerrainTools.AdjustAlignedActors();
			}
			else
			{
				ChangeAlpha(Terrain, Picture, [=](const FSelectedTerrainVertex& Vertex)
				{
					const FLOAT Change = Adjust * Vertex.Weight;
					return (INT)(GetAlpha(Vertex.X, Vertex.Y) + (bAdd ? Change : -Change));
				});
			}
			break;

		case TB_Color:
			if (!Picture)
				Picture = Terrain->TerrainMap;
			for (INT Index = 0; Index < Terrain->SelectedVertices.Num(); ++Index)
				Terrain->SetTextureColor(Terrain->SelectedVertices(Index).X, Terrain->SelectedVertices(Index).Y, Picture, GTerrainTools.Color);
			FinishPicture(Terrain, Picture);
			break;

		case TB_Smooth:
			if (bHeights)
				ChangeHeights(Terrain, [=](const FSelectedTerrainVertex& Vertex) { return (INT)Smooth(Terrain, Vertex, GetHeight); });
			else if (Picture)
				ChangeAlpha(Terrain, Picture, [=](const FSelectedTerrainVertex& Vertex) { return (INT)Smooth(Terrain, Vertex, GetAlpha); });
			break;

		case TB_Noise:
			if (bHeights)
				ChangeHeights(Terrain, [=](const FSelectedTerrainVertex& Vertex) { return GetHeight(Vertex.X, Vertex.Y) + Noise(Adjust); });
			else if (Picture)
				ChangeAlpha(Terrain, Picture, [=](const FSelectedTerrainVertex& Vertex) { return GetAlpha(Vertex.X, Vertex.Y) + Noise(128); });
			break;

		case TB_Flatten:
			if (bHeights)
				ChangeHeights(Terrain, [](const FSelectedTerrainVertex&) { return (INT)GTerrainTools.RefHeight; });
			break;

		case TB_Visibility:
		case TB_EdgeTurn:
			for (INT Index = 0; Index < Terrain->SelectedVertices.Num(); ++Index)
			{
				const FSelectedTerrainVertex& Vertex = Terrain->SelectedVertices(Index);
				if (ID == TB_Visibility)
					Terrain->SetQuadVisibilityBitmap(Vertex.X, Vertex.Y, bAdd);
				else
					Terrain->SetEdgeTurnBitmap(Vertex.X, Vertex.Y, bAdd);
			}
			Terrain->UpdateFromSelectedVertices();
			break;
	}
	unguard;
}

void FTerrainBrush::MouseMove(FLOAT MouseX, FLOAT MouseY)
{
	guard(FTerrainBrush::MouseMove);
	ATerrainInfo* Terrain = GTerrainTools.GetCurrentTerrainInfo();
	if (ID == TB_Select)
		SelectionEnd = GTerrainTools.PointingAt;
	if (!Terrain || GTerrainTools.CurrentLayer < 1 || GTerrainTools.CurrentLayer > ATerrainInfo::MAX_LAYERS)
		return;

	FTerrainLayer& Layer = Terrain->Layers[GTerrainTools.CurrentLayer - 1];
	switch (ID)
	{
		case TB_TexturePan:
			Layer.UPan += MouseX;
			Layer.VPan += MouseY;
			break;
		case TB_TextureRotate:
			Layer.TextureRotation += MouseY;
			if (Layer.TextureRotation > 65536)
				Layer.TextureRotation -= 65536;
			if (Layer.TextureRotation < 0)
				Layer.TextureRotation += 65536;
			break;
		case TB_TextureScale:
			Layer.UScale += MouseX;
			Layer.VScale += MouseY;
			break;
		default:
			return;
	}
	Terrain->CalcLayerTexCoords();
	TArray<UViewport*>& Viewports = UTexture::__Client->Viewports;
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		if (Viewports(Index)->Current)
		{
			Viewports(Index)->Repaint(1);
			break;
		}
	}
	unguard;
}

void FTerrainBrush::StartSelection()
{
	SelectionStart = SelectionEnd = GTerrainTools.PointingAt;
}

void FTerrainBrush::MouseButtonDown(UViewport* Viewport)
{
	if (ID == TB_Select && Viewport->Input->KeyDown(IK_Ctrl) && Viewport->Input->KeyDown(IK_LeftMouse))
		StartSelection();
}

FBox FTerrainBrush::GetRect() const
{
	FBox Box(0);
	if (ID == TB_Select)
	{
		Box += SelectionStart;
		Box += SelectionEnd;
	}
	else if (bShowRectangle)
	{
		// The quad under the mouse.
		Box += GTerrainTools.PointingAt;
		if (const ATerrainInfo* Terrain = GTerrainTools.GetCurrentTerrainInfo())
			Box += GTerrainTools.PointingAt + FVector(Terrain->TerrainScale.X, Terrain->TerrainScale.Y, 0);
	}
	return Box;
}

/*-----------------------------------------------------------------------------
	FTerrainTools.
-----------------------------------------------------------------------------*/

void FTerrainTools::Init()
{
	guard(FTerrainTools::Init);
	*this = FTerrainTools();
	WhiteCircle = Cast<UTexture>(UObject::StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("Engine.S_WhiteCircle")));
	EyeBall = Cast<UTexture>(UObject::StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("Engine.S_Camera")));
	for (INT Index = 0; Index < ARRAY_COUNT(BrushTable); ++Index)
		new(Brushes) FTerrainBrush(BrushTable[Index].ID, BrushTable[Index].Desc, BrushTable[Index].Exec, BrushTable[Index].Options);
	SetCurrentBrush(TB_VertexEdit);
	unguard;
}

void FTerrainTools::SetCurrentBrush(INT ID)
{
	guard(FTerrainTools::SetCurrentBrush);
	if (CurrentTerrain)
		CurrentTerrain->SelectedVertices.Empty();
	for (INT Index = 0; Index < Brushes.Num(); ++Index)
	{
		if (Brushes(Index).ID == ID)
		{
			CurrentBrush = &Brushes(Index);
			TerrainEditBrush = ID;
		}
	}
	unguard;
}

void FTerrainTools::SetCurrentTerrainInfo(ATerrainInfo* Terrain)
{
	if (CurrentTerrain == Terrain)
		return;
	CurrentTerrain = Terrain;
	CurrentLayer = 0;
	CurrentAlphaMap = NULL;
	LayerScrollPos = 0;
	DecoLayerScrollPos = 0;
}

FString FTerrainTools::GetExecFromBrushName(const FString& Name) const
{
	for (INT Index = 0; Index < Brushes.Num(); ++Index)
		if (Brushes(Index).Desc == Name)
			return Brushes(Index).Exec;
	return TEXT("NONE");
}

void FTerrainTools::FindActorsToAlign()
{
	guard(FTerrainTools::FindActorsToAlign);
	StandingActors.Empty();
	if (!bMoveActors || !CurrentTerrain->SelectedVertices.Num())
		return;
	FBox Changed(0);
	for (INT Index = 0; Index < CurrentTerrain->SelectedVertices.Num(); ++Index)
		Changed += FVector(CurrentTerrain->SelectedVertices(Index).X, CurrentTerrain->SelectedVertices(Index).Y, 0);
	Changed = Changed.ExpandBy(1);

	const TTransArray<AActor*>& Actors = CurrentTerrain->Level->XLevel->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		AActor* Actor = Actors(Index);
		if (!Actor || !Actor->bAutoAlignToTerrain)
			continue;
		const FVector Place = CurrentTerrain->WorldToHeightmap(Actor->Location);
		FCheckResult Hit(1.f);
		if (Place.X >= Changed.Min.X && Place.X <= Changed.Max.X && Place.Y >= Changed.Min.Y && Place.Y <= Changed.Max.Y && TraceDown(CurrentTerrain, Actor, Hit))
		{
			FStandingActor& Standing = StandingActors(StandingActors.Add());
			Standing.Actor = Actor;
			Standing.Height = Actor->Location.Z - Hit.Location.Z;
		}
	}
	unguard;
}

void FTerrainTools::AdjustAlignedActors()
{
	guard(FTerrainTools::AdjustAlignedActors);
	for (INT Index = 0; Index < StandingActors.Num(); ++Index)
	{
		AActor* Actor = StandingActors(Index).Actor;
		FCheckResult Hit(1.f);
		if (TraceDown(CurrentTerrain, Actor, Hit))
		{
			Actor->Location.Z = Hit.Location.Z + StandingActors(Index).Height;
			Actor->PostEditChange();
		}
	}
	StandingActors.Empty();
	unguard;
}
