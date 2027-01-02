// Making terrains and their layers, and the mouse in the mode for them.
#include "AssetTools.h"
#include "EditModes.h"
#include "TerrainWork.h"

#include <memory>

#define STB_PERLIN_IMPLEMENTATION
#include "stb_perlin.h"

/*-----------------------------------------------------------------------------
	Steps for Undo.
-----------------------------------------------------------------------------*/

// What a stroke has changed. The transactor keeps one state of it, and it has the other one.
class UTerrainStep : public UObject
{
	DECLARE_CLASS(UTerrainStep, UObject, CLASS_Transient, UnrealEd)

	ATerrainInfo*	Terrain;
	UTexture*		Picture;
	INT				FirstByte;
	TArray<BYTE>	Texels;				// Empty if the picture is the same.
	TArray<DWORD>	Visible, Turned;	// As well.
	TArray<FLOAT>	Layers;
	TArray<AActor*>	Actors;
	TArray<FVector>	Places;

	void Serialize(FArchive& Ar)
	{
		Super::Serialize(Ar);
		Ar << Terrain << Picture << FirstByte << Texels << Visible << Turned << Layers << Actors << Places;
	}

	// Called after Undo and Redo.
	void PostEditChange()
	{
		guard(UTerrainStep::PostEditChange);
		Super::PostEditChange();
		if (!Terrain || Terrain->bDeleteMe)
			return;
		if (Texels.Num() && Picture && Picture->Mips.Num())
		{
			TArray<BYTE>& Data = Picture->Mips(0).DataArray;
			Picture->Mips(0).DataArray.Load();
			if (FirstByte + Texels.Num() <= Data.Num())
				appMemcpy(&Data(FirstByte), &Texels(0), Texels.Num());
			Picture->bRealtimeChanged = 1;
		}
		if (Visible.Num() == Terrain->QuadVisibilityBitmap.Num())
			Terrain->QuadVisibilityBitmap = Visible;
		if (Turned.Num() == Terrain->EdgeTurnBitmap.Num())
			Terrain->EdgeTurnBitmap = Turned;
		WriteLayers(Terrain, Layers);
		for (INT Index = 0; Index < Actors.Num(); ++Index)
			if (Actors(Index) && !Actors(Index)->bDeleteMe)
			{
				Actors(Index)->Location = Places(Index);
				Actors(Index)->PostEditChange();
			}
		// What is selected stays so, at its new height.
		for (INT Index = 0; Index < Terrain->SelectedVertices.Num(); ++Index)
		{
			FSelectedTerrainVertex& Vertex = Terrain->SelectedVertices(Index);
			Vertex.OldHeight = Terrain->GetHeightmap(Vertex.X, Vertex.Y);
			Vertex.Delta = 0.f;
		}
		Terrain->Update(0.f, 0, 0, 0, 0, Texels.Num() && Picture == Terrain->TerrainMap);
		unguard;
	}

	// The numbers that the brushes for the textures change.
	enum { NUMBERS_PER_LAYER = 5 };
	static void ReadLayers(ATerrainInfo* Terrain, TArray<FLOAT>& Numbers)
	{
		for (const FTerrainLayer& Layer : Terrain->Layers)
			for (const FLOAT Number : { Layer.UPan, Layer.VPan, Layer.UScale, Layer.VScale, Layer.TextureRotation })
				Numbers.AddItem(Number);
	}
	static void WriteLayers(ATerrainInfo* Terrain, const TArray<FLOAT>& Numbers)
	{
		if (Numbers.Num() != ATerrainInfo::MAX_LAYERS * NUMBERS_PER_LAYER)
			return;
		const FLOAT* Number = &Numbers(0);
		for (FTerrainLayer& Layer : Terrain->Layers)
			for (FLOAT* const Target : { &Layer.UPan, &Layer.VPan, &Layer.UScale, &Layer.VScale, &Layer.TextureRotation })
				*Target = *Number++;
	}
};
IMPLEMENT_CLASS(UTerrainStep);

void FTerrainStroke::Read(FState& State) const
{
	guard(FTerrainStroke::Read);
	if (Picture && Picture->Mips.Num())
	{
		Picture->Mips(0).DataArray.Load();
		State.Texels = Picture->Mips(0).DataArray;
	}
	State.Visible = Terrain->QuadVisibilityBitmap;
	State.Turned = Terrain->EdgeTurnBitmap;
	UTerrainStep::ReadLayers(Terrain, State.Layers);
	// Those that stand on the terrain go up and down with it.
	const TTransArray<AActor*>& Actors = Terrain->Level->XLevel->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && Actors(Index)->bAutoAlignToTerrain)
		{
			State.Actors.AddItem(Actors(Index));
			State.Places.AddItem(Actors(Index)->Location);
		}
	unguard;
}

FTerrainStroke::FTerrainStroke(ATerrainInfo* InTerrain, UTexture* InPicture)
:	Terrain(InTerrain), Picture(InPicture)
{
	Read(Before);
}

template<class T> static UBOOL AreEqual(const TArray<T>& A, const TArray<T>& B)
{
	return A.Num() == B.Num() && (!A.Num() || !appMemcmp(&A(0), &B(0), A.Num() * sizeof(T)));
}

void FTerrainStroke::Finish(const TCHAR* StepName)
{
	guard(FTerrainStroke::Finish);
	FState After;
	Read(After);

	// Only the part of the picture that has changed.
	INT First = 0, Last = Before.Texels.Num() == After.Texels.Num() ? Before.Texels.Num() : 0;
	while (First < Last && Before.Texels(First) == After.Texels(First))
		++First;
	while (Last > First && Before.Texels(Last - 1) == After.Texels(Last - 1))
		--Last;
	const UBOOL bTexels = Last > First, bVisible = !AreEqual(Before.Visible, After.Visible), bTurned = !AreEqual(Before.Turned, After.Turned);
	const UBOOL bLayers = !AreEqual(Before.Layers, After.Layers), bActors = !AreEqual(Before.Places, After.Places);
	if (!bTexels && !bVisible && !bTurned && !bLayers && !bActors)
		return;

	UTerrainStep* const Step = ConstructObject<UTerrainStep>(UTerrainStep::StaticClass(), UObject::GetTransientPackage(), NAME_None, RF_Transactional);
	Step->Terrain = Terrain;
	Step->Picture = Picture;
	Step->FirstByte = First;
	const auto Fill = [&](const FState& State)
	{
		Step->Texels.Empty();
		if (bTexels)
		{
			Step->Texels.Add(Last - First);
			appMemcpy(&Step->Texels(0), &State.Texels(First), Last - First);
		}
		if (bVisible)
			Step->Visible = State.Visible;
		if (bTurned)
			Step->Turned = State.Turned;
		if (bLayers)
			Step->Layers = State.Layers;
		if (bActors)
		{
			Step->Actors = State.Actors;
			Step->Places = State.Places;
		}
	};
	Fill(Before);
	GUnrealEd->Trans->Begin(StepName);
	Step->Modify();
	GUnrealEd->Trans->End();
	Fill(After);
	if (bTexels)
		MarkChanged(Picture);
	GUnrealEd->SetChanged(1);
	unguard;
}

/*-----------------------------------------------------------------------------
	Terrains and layers.
-----------------------------------------------------------------------------*/

std::vector<ATerrainInfo*> FindTerrains()
{
	std::vector<ATerrainInfo*> Result;
	const TTransArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (ATerrainInfo* const Terrain = Cast<ATerrainInfo>(Actors(Index)))
			if (!Terrain->bDeleteMe)
				Result.push_back(Terrain);
	return Result;
}

ATerrainInfo* GetCurrentTerrain()
{
	guard(GetCurrentTerrain);
	const std::vector<ATerrainInfo*> All = FindTerrains();
	ATerrainInfo* Current = NULL;
	for (ATerrainInfo* const Terrain : All)
		if (Terrain == GTerrainTools.GetCurrentTerrainInfo())
			Current = Terrain;
	if (!Current && !All.empty())
		Current = All.front();
	GTerrainTools.SetCurrentTerrainInfo(Current);

	// Undo and the windows with the variables can take away what was chosen.
	INT& Layer = GTerrainTools.CurrentLayer;
	UTexture*& Picture = GTerrainTools.CurrentAlphaMap;
	if (!Current || Layer < 0 || Layer >= FIRST_DECORATION + Current->DecoLayers.Num())
		Layer = 0;
	if (!Layer)
		Picture = NULL;
	else if (Layer >= FIRST_DECORATION)
	{
		const FDecorationLayer& Chosen = Current->DecoLayers(Layer - FIRST_DECORATION);
		if (!Picture || (Picture != Chosen.DensityMap && Picture != Chosen.ScaleMap && Picture != Chosen.ColorMap))
			Picture = Chosen.DensityMap;
	}
	else
		Picture = Current->Layers[Layer - 1].AlphaMap;
	return Current;
	unguard;
}

static UTexture* MakePicture(const FPicturePlan& Plan, BYTE Format, FString& Problem)
{
	guard(MakePicture);
	if (!Plan.Package.Len() || !Plan.Name.Len())
		Problem = TEXT("A package and a name are needed");
	else if (Plan.SizeX < 2 || Plan.SizeY < 2 || (Plan.SizeX & (Plan.SizeX - 1)) || (Plan.SizeY & (Plan.SizeY - 1)))
		Problem = TEXT("The sizes have to be powers of two");
	else
	{
		UPackage* Package = UObject::CreatePackage(NULL, *Plan.Package);
		if (Plan.Group.Len())
			Package = UObject::CreatePackage(Package, *Plan.Group);
		if (!UObject::StaticFindObject(UObject::StaticClass(), Package, *Plan.Name))
		{
			UTexture* const Picture = ConstructObject<UTexture>(UTexture::StaticClass(), Package, *Plan.Name, RF_Public | RF_Standalone);
			Picture->Format = Format;
			Picture->Init(Plan.SizeX, Plan.SizeY);
			Picture->PostLoad();
			Picture->Clear(TCLEAR_Temporal | TCLEAR_Bitmap);
			MarkChanged(Picture);
			return Picture;
		}
		Problem = FString::Printf(TEXT("%s is there already"), *Plan.Name);
	}
	return NULL;
	unguard;
}

UTexture* MakeLayerPicture(const FPicturePlan& Plan, FColor Fill, FString& Problem)
{
	guard(MakeLayerPicture);
	UTexture* const Picture = MakePicture(Plan, TEXF_RGBA8, Problem);
	if (Picture)
	{
		FColor* const Texels = (FColor*)&Picture->Mips(0).DataArray(0);
		for (INT Index = 0; Index < Picture->USize * Picture->VSize; ++Index)
			Texels[Index] = Fill;
	}
	return Picture;
	unguard;
}

ATerrainInfo* MakeTerrain(const FPicturePlan& Plan, const FVector& Place, _WORD Height, FString& Problem)
{
	guard(MakeTerrain);
	UTexture* const Heights = MakePicture(Plan, TEXF_G16, Problem);
	if (!Heights)
		return NULL;
	_WORD* const Texels = (_WORD*)&Heights->Mips(0).DataArray(0);
	for (INT Index = 0; Index < Heights->USize * Heights->VSize; ++Index)
		Texels[Index] = Height;

	UUnrealEdEngine* const Editor = GUnrealEd;
	Editor->Trans->Begin(TEXT("New Terrain"));
	ATerrainInfo* const Terrain = Cast<ATerrainInfo>(Editor->AddActor(Editor->Level, ATerrainInfo::StaticClass(), Place));
	if (Terrain)
	{
		Terrain->TerrainMap = Heights;
		// It is drawn only in zones that are made for it.
		const TTransArray<AActor*>& Actors = Editor->Level->Actors;
		for (INT Index = 0; Index < Actors.Num(); ++Index)
		{
			AZoneInfo* const Zone = Cast<AZoneInfo>(Actors(Index));
			if (Zone && Terrain->IsInZone(Zone) && !Zone->bTerrainZone)
			{
				Zone->Modify();
				Zone->bTerrainZone = 1;
			}
		}
		Terrain->PostEditChange();
		GTerrainTools.SetCurrentTerrainInfo(Terrain);
	}
	else
		Problem = TEXT("There is no room for it at the camera");
	Editor->Trans->End();
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return Terrain;
	unguard;
}

UBOOL IsDrawn(const ATerrainInfo* Terrain)
{
	const AZoneInfo* const Zone = Terrain->Region.Zone;
	return Zone && Zone != Terrain->Level && Zone->bTerrainZone;
}

void MakeTerrainZone(ATerrainInfo* Terrain)
{
	guard(MakeTerrainZone);
	UUnrealEdEngine* const Editor = GUnrealEd;
	ULevel* const Level = Editor->Level;
	const INT Number = Terrain->Region.ZoneNumber;
	if (!Number)
	{
		GWarn->Logf(NAME_Warning, TEXT("The actor of the terrain is not in a room. Move it into one, or build the geometry"));
		return;
	}
	Editor->Trans->Begin(TEXT("Terrain Zone"));
	AZoneInfo* Zone = Terrain->Region.Zone;
	if (!Zone || Zone == Terrain->Level)
	{
		Zone = Cast<AZoneInfo>(Editor->AddActor(Level, AZoneInfo::StaticClass(), Terrain->Location));
		if (Zone)
			Level->Model->Zones[Number].ZoneActor = Zone;		// As the next build of the geometry would do it.
	}
	if (Zone)
	{
		Zone->Modify();
		Zone->bTerrainZone = 1;
		for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
			if (AActor* const Actor = Level->Actors(Index))
				Actor->SetZone(1, 0);
		Level->UpdateTerrainArrays();
	}
	Editor->Trans->End();
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

void ChangeTerrain(ATerrainInfo* Terrain, const TCHAR* StepName, const std::function<void()>& Change)
{
	guard(ChangeTerrain);
	GUnrealEd->Trans->Begin(StepName);
	Terrain->Modify();
	Change();
	GUnrealEd->Trans->End();
	Terrain->PostEditChange();
	GUnrealEd->SetChanged(1);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

void MakeHills(ATerrainInfo* Terrain, INT Steps, FLOAT Strength, UBOOL bEverywhere)
{
	guard(MakeHills);
	if (!Terrain->TerrainMap)
		return;
	INT FromX = 0, FromY = 0, ToX = Terrain->HeightmapX, ToY = Terrain->HeightmapY;
	if (!bEverywhere)
	{
		const FBox Box = GTerrainTools.CurrentBrush->GetRect();
		const FVector From = Terrain->WorldToHeightmap(Box.Min), To = Terrain->WorldToHeightmap(Box.Max);
		FromX = Clamp(appRound(From.X), 0, ToX);
		FromY = Clamp(appRound(From.Y), 0, ToY);
		ToX = Clamp(appRound(To.X) + 1, 0, ToX);
		ToY = Clamp(appRound(To.Y) + 1, 0, ToY);
	}
	FTerrainStroke Stroke(Terrain, Terrain->TerrainMap);
	const INT Seed = appRand() & 255;					// Others each time.
	const FLOAT Scale = (bEverywhere ? 84.5f : 8.45f) * Strength;	// As strong as they have always been.
	for (INT Y = FromY; Y < ToY; ++Y)
		for (INT X = FromX; X < ToX; ++X)
		{
			const FLOAT Hill = Scale * stb_perlin_noise3_seed(X * (FLOAT)Steps / Terrain->HeightmapX, Y * (FLOAT)Steps / Terrain->HeightmapY, 0.f, 0, 0, 0, Seed);
			Terrain->SetHeightmap(X, Y, Clamp(appRound((bEverywhere ? 32768.f : (FLOAT)Terrain->GetHeightmap(X, Y)) + Hill), 0, MAXWORD));
		}
	Terrain->Update(0.f, 0, 0, 0, 0, 1);
	Stroke.Finish(TEXT("Make Hills"));
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	The mouse.
-----------------------------------------------------------------------------*/

static std::unique_ptr<FTerrainStroke> Stroke;

static UBOOL PointAtTerrain(UViewport* View, FLOAT X, FLOAT Y)
{
	guard(PointAtTerrain);
	ATerrainInfo* const Terrain = GetCurrentTerrain();
	if (!Terrain || !Terrain->TerrainMap || !View->Actor)
		return 0;
	APlayerController* const Camera = View->Actor;
	FCameraSceneNode Scene(View, &View->RenderTarget, Camera, Camera->Location, Camera->Rotation, Camera->FovAngle);
	const FLOAT ScreenX = X * 2.f / View->SizeX - 1.f, ScreenY = 1.f - Y * 2.f / View->SizeY;
	FVector From, Direction(0, 0, 0);
	if (View->IsOrtho())
	{
		const INT Depth = FFlatAxes(View).Depth;
		From = Scene.Deproject(FPlane(ScreenX, ScreenY, 0.f, 1.f));
		const FLOAT Side = Depth == 0 ? -1.f : 1.f;		// Where the view looks from.
		From.Component(Depth) = HALF_WORLD_MAX * Side;
		Direction.Component(Depth) = -Side;
	}
	else
	{
		From = Scene.ViewOrigin;
		Direction = (Scene.Deproject(FPlane(ScreenX, ScreenY, 0.f, NEAR_CLIPPING_PLANE)) - From).SafeNormal();
	}
	FCheckResult Hit(1.f);
	if (Terrain->LineCheck(Hit, From + Direction * WORLD_MAX, From, FVector(0, 0, 0), 0, !GTerrainTools.bIgnoreInvisibleQuads))
		return 0;
	Terrain->GetClosestVertex(Hit.Location, &GTerrainTools.PointingAt, NULL, NULL);
	View->TerrainPointAtLocation = Hit.Location;
	return 1;
	unguard;
}

// Whether the brush works under the pointer and not with its motion.
static UBOOL FollowsPointer()
{
	switch (GTerrainTools.CurrentBrush->ID)
	{
		case TB_VertexEdit:
		case TB_TexturePan:
		case TB_TextureRotate:
		case TB_TextureScale:
			return 0;
		default:
			return 1;
	}
}

static void BeginStroke(ATerrainInfo* Terrain)
{
	if (!Stroke)
		Stroke.reset(new FTerrainStroke(Terrain, GTerrainTools.CurrentLayer ? GTerrainTools.CurrentAlphaMap : Terrain->TerrainMap));
}

static void UseBrush(UUnrealEdEngine* Editor, UViewport* View, ATerrainInfo* Terrain, UBOOL bAdd)
{
	guard(UseBrush);
	FTerrainBrush& Brush = *GTerrainTools.CurrentBrush;
	const INT Layer = GTerrainTools.CurrentLayer;
	// A layer without a picture has nothing to paint on. The heights are not meant then.
	if (Brush.ID == TB_Color ? !GTerrainTools.CurrentAlphaMap : Layer && !GTerrainTools.CurrentAlphaMap && (Brush.ID == TB_Paint || Brush.ID == TB_Smooth || Brush.ID == TB_Noise))
		return;
	Terrain->SelectedVertices.Empty();
	Terrain->SelectVertex(View->TerrainPointAtLocation);
	if (Brush.bAllowSoftSel && (GTerrainTools.bAutoSoftSel || Brush.bForceSoftSel))
		Terrain->SoftSelect(GTerrainTools.GetInnerRadius(), GTerrainTools.GetOuterRadius());
	Brush.Execute(bAdd);
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

UBOOL BeginTerrainPaint(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y)
{
	guard(BeginTerrainPaint);
	if (Editor->Mode != EM_TerrainEdit || !(Buttons & MOUSE_Ctrl) || !(Buttons & (MOUSE_Left | MOUSE_Right)) || !FollowsPointer() || !PointAtTerrain(View, X, Y))
		return 0;
	GTerrainTools.bFirstClick = 1;
	if (GTerrainTools.CurrentBrush->ID == TB_Select)
		GTerrainTools.CurrentBrush->StartSelection();
	else
	{
		BeginStroke(GTerrainTools.GetCurrentTerrainInfo());
		UseBrush(Editor, View, GTerrainTools.GetCurrentTerrainInfo(), (Buttons & MOUSE_Left) != 0);
	}
	return 1;
	unguard;
}

void PaintTerrain(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons)
{
	guard(PaintTerrain);
	if (!PointAtTerrain(View, View->MouseClientPos.X, View->MouseClientPos.Y))
		return;
	if (GTerrainTools.CurrentBrush->ID != TB_Select)
		UseBrush(Editor, View, GTerrainTools.GetCurrentTerrainInfo(), (Buttons & MOUSE_Left) != 0);
	else
	{
		GTerrainTools.CurrentBrush->MouseMove(0.f, 0.f);
		Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	unguard;
}

void EndTerrainPaint(UUnrealEdEngine* Editor)
{
	guard(EndTerrainPaint);
	if (GTerrainTools.CurrentBrush->ID == TB_Select && GetCurrentTerrain())
		GTerrainTools.CurrentBrush->Execute(1);
	EndTerrainStroke();
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

// Vertices go up and down, textures go aside.
void DragOnTerrain(UUnrealEdEngine* Editor, DWORD Buttons, FLOAT DX, FLOAT DY)
{
	guard(DragOnTerrain);
	ATerrainInfo* const Terrain = GetCurrentTerrain();
	if (!Terrain || FollowsPointer())
		return;
	FTerrainBrush& Brush = *GTerrainTools.CurrentBrush;
	const FLOAT Left = Buttons & MOUSE_Left ? 1.f : 0.f, Right = Buttons & MOUSE_Right ? 1.f : 0.f;
	BeginStroke(Terrain);
	switch (Brush.ID)
	{
		case TB_VertexEdit:
			GTerrainTools.FindActorsToAlign();
			Terrain->MoveVertices(DY);
			GTerrainTools.AdjustAlignedActors();
			break;
		case TB_TexturePan:
			Brush.MouseMove(DX / 1000.f * Left, DY / 1000.f * Right);
			break;
		case TB_TextureRotate:
			Brush.MouseMove(0.f, DX * 10.f);
			break;
		case TB_TextureScale:
			Brush.MouseMove(DX / 100.f * Left, -DY / 100.f * Right);
			break;
	}
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

UBOOL EndTerrainStroke()
{
	guard(EndTerrainStroke);
	if (!Stroke)
		return 0;
	const std::unique_ptr<FTerrainStroke> Ended = std::move(Stroke);
	if (GetCurrentTerrain())
		Ended->Finish(*(FString(TEXT("Terrain: ")) + GTerrainTools.CurrentBrush->Desc));
	return 1;
	unguard;
}

// What was chosen stays if the terrain is still there, as after Undo.
void CheckTerrain()
{
	Stroke.reset();
	GetCurrentTerrain();
}

void ForgetTerrain(INT Mode)
{
	guard(ForgetTerrain);
	Stroke.reset();
	GTerrainTools.SetCurrentTerrainInfo(NULL);
	if (!GTerrainTools.Brushes.Num())
		GTerrainTools.Init();
	GTerrainTools.EditorMode = Mode;
	unguard;
}

// Selects a vertex. With Ctrl it comes to the others, or goes if it was one of them.
UBOOL ClickOnTerrain(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, AActor* Actor)
{
	guard(ClickOnTerrain);
	if (GTerrainTools.CurrentBrush->ID != TB_VertexEdit || !(Buttons & MOUSE_Left) || (Actor && !Actor->IsA(ATerrainInfo::StaticClass())))
		return 0;
	if (Actor)
		GTerrainTools.SetCurrentTerrainInfo((ATerrainInfo*)Actor);
	if (!PointAtTerrain(View, View->MouseClientPos.X, View->MouseClientPos.Y))
		return 0;
	ATerrainInfo* const Terrain = GTerrainTools.GetCurrentTerrainInfo();
	TArray<FSelectedTerrainVertex>& Selected = Terrain->SelectedVertices;
	const TArray<FSelectedTerrainVertex> Before = Selected;
	Selected.Empty();
	Terrain->SelectVertex(View->TerrainPointAtLocation);
	if (!Selected.Num())
		return 1;
	const INT X = Selected(0).X, Y = Selected(0).Y;
	if (GTerrainTools.bAutoSoftSel)
		Terrain->SoftSelect(GTerrainTools.GetInnerRadius(), GTerrainTools.GetOuterRadius());
	if (Buttons & MOUSE_Ctrl)
	{
		TMap<INT, INT> Places;
		for (INT Index = 0; Index < Selected.Num(); ++Index)
			Places.Set(Terrain->GetGlobalVertex(Selected(Index).X, Selected(Index).Y), Index);
		UBOOL bWasSelected = 0;
		for (INT Index = 0; Index < Before.Num(); ++Index)
		{
			FSelectedTerrainVertex Vertex = Before(Index);
			bWasSelected |= Vertex.X == X && Vertex.Y == Y && Vertex.Weight >= GTerrainTools.GetStrength() / 100.f;
			if (const INT* const Place = Places.Find(Terrain->GetGlobalVertex(Vertex.X, Vertex.Y)))
				Selected(*Place).Weight = Max(Selected(*Place).Weight, Vertex.Weight);
			else
			{
				Vertex.OldHeight = Terrain->GetHeightmap(Vertex.X, Vertex.Y);		// All of them begin here.
				Vertex.Delta = 0.f;
				Selected.AddItem(Vertex);
			}
		}
		if (bWasSelected)
		{
			Selected = Before;
			Terrain->SelectVertex(View->TerrainPointAtLocation);
		}
	}
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

void UUnrealEdEngine::MousePosition(UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y)
{
	guard(UUnrealEdEngine::MousePosition);
	if (Mode != EM_TerrainEdit || Buttons)
		return;
	const FVector Before = View->TerrainPointAtLocation;
	if (PointAtTerrain(View, X, Y) && Before != View->TerrainPointAtLocation)
	{
		// The circles are around one place in all views.
		for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
			Client->Viewports(Index)->TerrainPointAtLocation = View->TerrainPointAtLocation;
		EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	unguard;
}

// The engine knows these commands. Here is what it needs for them.
UBOOL UUnrealEdEngine::ExecTerrain(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecTerrain);
	ATerrainInfo* const Terrain = GetCurrentTerrain();
	if (!ParseCommand(&Command, TEXT("RESETMOVE")))
		return 0;
	if (Terrain && Terrain->TerrainMap && Mode == EM_TerrainEdit)
	{
		FTerrainStroke Reset(Terrain, Terrain->TerrainMap);
		GTerrainTools.FindActorsToAlign();
		Terrain->ResetMove();
		GTerrainTools.AdjustAlignedActors();
		Reset.Finish(TEXT("Reset Terrain Vertices"));
		EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	return 1;
	unguard;
}
