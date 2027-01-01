// Finds out which texels of the walls each light reaches. The renderer draws the level as the light sees it, and what is
// still white then is lit.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "LightView.h"
#include "LightMapLayout.h"

namespace
{

const INT CanvasSize = 512;

// The hidden window in which the lights look at the level.
class FLightingViewport
{
public:
	FLightingViewport(ULevel* Level)
	:	Viewport(Level->Engine->Client->NewViewport(FName(TEXT("LightingViewport"))))
	{
		Level->SpawnViewActor(Viewport);
		Viewport->Input->Init(Viewport);
		Viewport->OpenWindow(0, 0, 128, 128, 64, 64);
		Viewport->Actor->RendMap = REN_PlainTex;
		Viewport->Actor->ShowFlags = (Viewport->Actor->ShowFlags | SHOW_PlayerCtrl) & ~SHOW_Backdrop;

		// The picture is larger than the window, it is only read back and never shown.
		Viewport->SizeX = Viewport->SizeY = CanvasSize;
	}
	~FLightingViewport()			{ delete Viewport; }

	UViewport* operator->() const	{ return Viewport; }
	operator UViewport*() const		{ return Viewport; }

private:
	UViewport* const Viewport;
};

// The sun shines past the walls that are painted as sky.
class FOpenSky
{
public:
	FOpenSky(UModel* InModel, UBOOL Open) : Model(InModel)
	{
		for (INT Index = 0; Open && Index < Model->Surfs.Num(); ++Index)
			if ((Model->Surfs(Index).PolyFlags & (PF_FakeBackdrop | PF_Invisible)) == PF_FakeBackdrop)
			{
				Model->Surfs(Index).PolyFlags |= PF_Invisible;
				Hidden.AddItem(Index);
			}
	}
	~FOpenSky()
	{
		for (INT Index : Hidden)
			Model->Surfs(Index).PolyFlags &= ~PF_Invisible;
	}

private:
	UModel*		Model;
	TArray<INT>	Hidden;
};

// Collects bitmaps in one picture as long as there is room, and fills them when it is read back.
class FLightPainter
{
public:
	FLightPainter(UModel* InModel, UViewport* InViewport)
	:	Model(InModel), Viewport(InViewport), Packer(CanvasSize, CanvasSize), Pixels(CanvasSize * CanvasSize), Drawing(0)
	{}
	~FLightPainter()	{ Finish(); }

	void Paint(INT iLightMap, INT iBitmap);
	void Finish();

private:
	struct FRequest
	{
		INT iLightMap, iBitmap, X, Y;
	};

	UModel*				Model;
	UViewport*			Viewport;
	FRectanglePacker	Packer;
	TArray<FRequest>	Requests;
	TArray<FColor>		Pixels;
	UBOOL				Drawing;

	void ReadBack(const FRequest& Request);
};

void FLightPainter::Paint(INT iLightMap, INT iBitmap)
{
	const FLightMap& LightMap = Model->LightMaps(iLightMap);
	const FLightBitmap& Bitmap = LightMap.Bitmaps(iBitmap);

	FRequest Request = {iLightMap, iBitmap, 0, 0};
	if (!Packer.Place(Bitmap.SizeX, Bitmap.SizeY, Request.X, Request.Y))
	{
		Finish();
		verify(Packer.Place(Bitmap.SizeX, Bitmap.SizeY, Request.X, Request.Y));
	}
	if (!Drawing)
	{
		while (!Viewport->Lock())		// Another program may have the screen for itself.
			appSleep(0.1f);
		Drawing = 1;
	}

	FRenderInterface* RI = Viewport->RI;
	RI->PushState();
	RI->SetViewport(Request.X, Request.Y, Bitmap.SizeX, Bitmap.SizeY);
	{
		const FOpenSky Sky(Model, Bitmap.LightActor->LightEffect == LE_Sunlight);
		FLightView(Viewport, Model->Surfs(LightMap.iSurf), LightMap, Bitmap).Render(RI);
	}
	RI->ResetViewport();
	RI->PopState();
	Requests.AddItem(Request);
}

void FLightPainter::Finish()
{
	if (!Drawing)
		return;

	Viewport->Unlock();
	Drawing = 0;
	Viewport->RenDev->ReadPixels(Viewport, &Pixels(0));
	for (const FRequest& Request : Requests)
		ReadBack(Request);
	Requests.Empty();
	Packer.Clear();
}

void FLightPainter::ReadBack(const FRequest& Request)
{
	const FLightMap& LightMap = Model->LightMaps(Request.iLightMap);
	FLightBitmap& Bitmap = Model->LightMaps(Request.iLightMap).Bitmaps(Request.iBitmap);
	const UBOOL Sun = Bitmap.LightActor->LightEffect == LE_Sunlight;
	const FVector Base = LightMap.LightMapBase + Model->Vectors(Model->Surfs(LightMap.iSurf).vNormal)
		+ Bitmap.MinX * LightMap.LightMapX + Bitmap.MinY * LightMap.LightMapY;

	for (INT Y = 0; Y < Bitmap.SizeY; ++Y)
	{
		const FColor* Row = &Pixels(Request.X + (Request.Y + Y) * CanvasSize);
		for (INT X = 0; X < Bitmap.SizeX; ++X)
		{
			if (Row[X].R != 255 || Row[X].G != 255 || Row[X].B != 255)
				continue;
			// Behind the outer walls there is nothing in the way of the sun, but no light either.
			if (Sun && !Model->PointRegion(Viewport->Actor->Level, Base + LightMap.LightMapX * X + LightMap.LightMapY * Y).ZoneNumber)
				continue;
			Bitmap.Mark(X, Y);
		}
	}
}

UBOOL IsHidden(const AActor* Light)
{
	return Light->bHiddenEd || Light->bHiddenEdGroup;
}

// Which lights could reach which wall, by the lists of the leaves in front of it.
class FLightFinder
{
public:
	FLightFinder(UModel* InModel);
	const TArray<AActor*>& GetLights(INT iSurf) const	{ return Walls(iSurf); }

private:
	typedef TArray<BYTE> FLightSet;		// one byte for each entry of All

	UModel*					Model;
	TArray<AActor*>			All;		// every light that is in the list of a leaf
	TArray<INT>				Numbers;	// the place in All of each entry of the lists
	TArray<TArray<AActor*>>	Walls;

	void AddLeaf(INT iLeaf, FLightSet& Set) const;
	FLightSet Visit(INT iNode);
	FLightSet VisitSide(const FBspNode& Node, INT Side);
	void Collect(INT iNode, const FLightSet& Set);
	static UBOOL Reaches(const AActor* Light, const FBspNode& Node, UBOOL TwoSided);
};

FLightFinder::FLightFinder(UModel* InModel) : Model(InModel)
{
	TMap<AActor*, INT> Known;
	for (INT Index = 0; Index < Model->Lights.Num(); ++Index)
	{
		AActor* Light = Model->Lights(Index);
		INT Number = INDEX_NONE;
		if (Light && Light != (AActor*)FLeaf::INVALID_LIGHT && !Light->bDeleteMe && !Light->bDynamicLight && Light->AffectType != AT_AffectSkeletal)
		{
			const INT* Found = Known.Find(Light);
			Number = Found ? *Found : All.AddItem(Light);
			if (!Found)
				Known.Set(Light, Number);
		}
		Numbers.AddItem(Number);
	}

	Walls.AddZeroed(Model->Surfs.Num());
	Visit(0);
}

void FLightFinder::AddLeaf(INT iLeaf, FLightSet& Set) const
{
	const INT First = Model->Leaves(iLeaf).iPermeating;
	for (INT Index = First; First >= 0 && Index < Numbers.Num() && Model->Lights(Index); ++Index)
		if (Numbers(Index) != INDEX_NONE)
			Set(Numbers(Index)) = 1;
}

FLightFinder::FLightSet FLightFinder::VisitSide(const FBspNode& Node, INT Side)
{
	const INT Child = Side ? Node.iFront : Node.iBack;
	if (Node.iLeaf[Side] == INDEX_NONE && Child != INDEX_NONE)
		return Visit(Child);

	FLightSet Set;
	Set.AddZeroed(All.Num());
	if (Node.iLeaf[Side] != INDEX_NONE)
		AddLeaf(Node.iLeaf[Side], Set);
	return Set;
}

// Answers the lights of all leaves below a node.
FLightFinder::FLightSet FLightFinder::Visit(INT iNode)
{
	const FBspNode& Node = Model->Nodes(iNode);
	FLightSet Front = VisitSide(Node, 1);
	const FLightSet Back = VisitSide(Node, 0);

	for (INT Index = iNode; Index != INDEX_NONE; Index = Model->Nodes(Index).iPlane)
	{
		Collect(Index, Front);
		if (Model->Surfs(Model->Nodes(Index).iSurf).PolyFlags & PF_TwoSided)
			Collect(Index, Back);
	}

	for (INT Number = 0; Number < All.Num(); ++Number)
		Front(Number) |= Back(Number);
	return Front;
}

void FLightFinder::Collect(INT iNode, const FLightSet& Set)
{
	const FBspNode& Node = Model->Nodes(iNode);
	const DWORD PolyFlags = Model->Surfs(Node.iSurf).PolyFlags;
	for (INT Number = 0; Number < All.Num(); ++Number)
	{
		AActor* Light = All(Number);
		if (Set(Number) && !Light->bSpecialLit == !(PolyFlags & PF_SpecialLit) && Reaches(Light, Node, (PolyFlags & PF_TwoSided) != 0))
			Walls(Node.iSurf).AddUniqueItem(Light);
	}
}

UBOOL FLightFinder::Reaches(const AActor* Light, const FBspNode& Node, UBOOL TwoSided)
{
	if (Light->LightEffect == LE_Sunlight)
	{
		// A sun in the sky zone is everywhere, any other one stays in its zone.
		const FLOAT Facing = -(Light->Rotation.Vector() | Node.Plane);
		if (Facing == 0.f || (Facing < 0.f && !TwoSided))
			return 0;
		return Node.iZone[Facing > 0.f] == Light->Region.ZoneNumber || Cast<ASkyZoneInfo>(Light->Region.Zone);
	}
	const FLOAT Reach = Light->WorldLightRadius() + Node.ExclusiveSphereBound.W;
	return (Light->Location - Node.ExclusiveSphereBound).SizeSquared() < Square(Reach)
		&& (TwoSided || Node.Plane.PlaneDot(Light->Location) > 0.f);
}

}

// The part of a light map that is near enough to a light.
FLightBitmap MakeLightBitmap(AActor* Light, const FLightMap& LightMap, const FPlane& Wall)
{
	const INT LastX = LightMap.SizeX - 1, LastY = LightMap.SizeY - 1;
	if (Light->LightEffect == LE_Sunlight)
		return FLightBitmap(Light, 0, 0, LastX, LastY);

	const FLOAT Distance = Wall.PlaneDot(Light->Location);
	const FLOAT Radius = appSqrt(Max(Square(Light->WorldLightRadius()) * 1.05f - Square(Distance), 0.f));
	const FVector Center = LightMap.WorldToLightMap.TransformFVector(Light->Location - Wall * Distance);
	const FLOAT RadiusX = Radius / LightMap.LightMapX.Size(), RadiusY = Radius / LightMap.LightMapY.Size();
	return FLightBitmap(Light,
		Clamp((INT)(Center.X - RadiusX), 0, LastX), Clamp((INT)(Center.Y - RadiusY), 0, LastY),
		Clamp((INT)(Center.X + RadiusX), 0, LastX), Clamp((INT)(Center.Y + RadiusY), 0, LastY));
}

void UModel::Illuminate(AActor* Owner, UBOOL ChangedOnly)
{
	guard(UModel::Illuminate);

	ULevel* Level = Owner->XLevel;
	if (this != Level->Model || !Nodes.Num())
		return;

	const DOUBLE Start = appSeconds();
	INT Texels = 0;
	GWarn->BeginSlowTask(TEXT("Illuminating BSP"), 1);

	DynamicLightMaps.Empty();
	if (!Sections.Num() || bSectionsChanged)
		BuildRenderData();
	if (HasOnlyFinishedLight())		// Nothing is there that could be changed.
		ChangedOnly = 0;
	if (!ChangedOnly)
		LayOutLightMaps(Level);

	{
		FLightingViewport Viewport(Level);
		const FLightFinder Finder(this);
		FLightPainter Painter(this, Viewport);
		DOUBLE Told = 0.0;

		for (INT Index = 0; Index < LightMaps.Num(); ++Index)
		{
			FLightMap& LightMap = LightMaps(Index);
			INT& TextureRevision = LightMapTextures(LightMap.iTexture).Revision;
			if (appSeconds() - Told > 0.1)
			{
				Painter.Finish();		// The editor may draw its progress now.
				GWarn->StatusUpdatef(Index, LightMaps.Num(), TEXT("Illuminating BSP"));
				Told = appSeconds();
			}
			LightMap.DynamicLights.Empty();

			for (INT Bitmap = LightMap.Bitmaps.Num() - 1; ChangedOnly && Bitmap >= 0; --Bitmap)
			{
				const AActor* Light = LightMap.Bitmaps(Bitmap).LightActor;
				if (Light && !Light->bLightChanged && !Light->bDeleteMe)
					continue;
				LightMap.Bitmaps.Remove(Bitmap);
				LightMap.Revision++;
				TextureRevision++;
			}

			for (AActor* Light : Finder.GetLights(LightMap.iSurf))
			{
				if (IsHidden(Light) || (ChangedOnly && !Light->bLightChanged))
					continue;
				const INT Bitmap = LightMap.Bitmaps.AddItem(MakeLightBitmap(Light, LightMap, Surfs(LightMap.iSurf).Plane));
				Painter.Paint(Index, Bitmap);
				Texels += LightMap.Bitmaps(Bitmap).SizeX * LightMap.Bitmaps(Bitmap).SizeY;
				LightMap.Revision++;
				TextureRevision++;
			}
		}
	}

	for (FLightMap& LightMap : LightMaps)
		for (INT Bitmap = LightMap.Bitmaps.Num() - 1; Bitmap >= 0; --Bitmap)
			if (LightMap.Bitmaps(Bitmap).IsDark())
				LightMap.Bitmaps.Remove(Bitmap);

	// The vertices do not have the places in the new light maps yet.
	if (!ChangedOnly)
		ClearRenderData(NULL);

	GWarn->EndSlowTask();
	debugf(TEXT("Light of the BSP: %i texels in %.1f seconds"), Texels, appSeconds() - Start);

	unguard;
}
