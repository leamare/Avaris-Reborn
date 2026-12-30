// Projectors without a level: the lit volume, what it hits and which triangles of a mesh it covers.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("ProjectorTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }
static bool Near(const FVector& A, const FVector& B)		{ return (A - B).Size() < 0.01f; }

// The distance is measured along the edges, as if they were as steep as the sides. So the light ends earlier than it says.
static const FLOAT Reach = 100 * appSqrt(2.f / 3.f);

// Looks along X. With 90 degrees the light starts 32 units behind it.
static AProjector* MakeProjector(INT Angle)
{
	UTexture* const Picture = Make<UTexture>();
	Picture->USize = Picture->VSize = Picture->UClamp = Picture->VClamp = 64;
	AProjector* const Projector = Make<AProjector>();
	Projector->DrawScale = 1;
	Projector->ProjTexture = Picture;
	Projector->FOV = Angle;
	Projector->MaxTraceDistance = 100;
	Projector->bClipStaticMesh = 1;
	Projector->bProjectOnBackfaces = 1;
	Projector->CalcMatrix();
	return Projector;
}

static bool Contains(const AProjector* Projector, const FVector& Point)
{
	for (const FPlane& Side : Projector->FrustumPlanes)
		if (Side.PlaneDot(Point) < 0)
			return false;
	return true;
}

static void TestVolume()
{
	const AProjector* const Wide = MakeProjector(90);
	Expect(Contains(Wide, FVector(50, 0, 0)) && Contains(Wide, FVector(50, 80, 0)), "inside of the light");
	Expect(!Contains(Wide, FVector(-1, 0, 0)) && !Contains(Wide, FVector(Reach + 1, 0, 0)), "before and behind the light");
	Expect(!Contains(Wide, FVector(50, 84, 0)) && !Contains(Wide, FVector(5, 0, 40)), "beside the light");
	const FVector Middle = Wide->Matrix.TransformFVector(FVector(68, 0, 0));
	Expect(Near(Middle.X / Middle.Z, 0.5f) && Near(Middle.Y / Middle.Z, 0.5f) && Near(Middle.Z, 100), "the middle of the picture");
	Expect(Near(Wide->Box.Min.X, 0) && Near(Wide->Box.Max.X, Reach) && Near(Wide->Box.Max.Y, 32 + Reach), "the box around it");

	const AProjector* const Shaft = MakeProjector(0);
	Expect(Contains(Shaft, FVector(99, 0, 0)) && !Contains(Shaft, FVector(99, 33, 33)), "a shaft of light");
	const FVector Corner = Shaft->Matrix.TransformFVector(FVector(10, 32, 32));
	Expect(Near(Corner.X * Corner.Y * (1 - Corner.X) * (1 - Corner.Y), 0) && Near(Corner.Z, 10), "a corner of its picture");
}

static void TestCollision()
{
	AProjector* const Projector = MakeProjector(90);
	UPrimitive* const Shape = Projector->GetPrimitive();
	const FVector Point(0, 0, 0);
	FCheckResult Hit(1.f);
	Expect(Shape && Shape == MakeProjector(0)->GetPrimitive(), "one shape for all");
	Expect(!Shape->PointCheck(Hit, Projector, FVector(50, 0, 0), Point, 0) && Hit.Actor == Projector, "a point in the light");
	Expect(Shape->PointCheck(Hit, Projector, FVector(Reach + 5, 0, 0), Point, 0), "a point behind the light");
	Expect(!Shape->PointCheck(Hit, Projector, FVector(Reach + 5, 0, 0), FVector(10, 10, 10), 0), "a box that reaches into the light");

	Expect(!Shape->LineCheck(Hit, Projector, NULL, FVector(50, 0, 0), FVector(150, 0, 0), Point, 0, 0), "a line into the light");
	Expect(Near(Hit.Time, (150 - Reach) / 100) && Near(Hit.Location, FVector(Reach, 0, 0)) && Near(Hit.Normal, FVector(1, 0, 0)), "where it enters");
	Expect(!Shape->LineCheck(Hit, Projector, NULL, FVector(300, 0, 0), FVector(50, 0, 0), Point, 0, 0) && Hit.Time == 0, "a line out of the light");
	Expect(Shape->LineCheck(Hit, Projector, NULL, FVector(130, 0, 0), FVector(150, 0, 0), Point, 0, 0), "a line that ends before");
	Expect(Shape->LineCheck(Hit, Projector, NULL, FVector(90, 110, 0), FVector(60, 200, 0), Point, 0, 0), "a line past the edge");
	Expect(Shape->LineCheck(Hit, NULL, NULL, FVector(50, 0, 0), FVector(150, 0, 0), Point, 0, 0), "no projector");
}

// A square wall of two triangles at X = 68, where the picture is 200 units wide.
static AActor* MakeWall(FLOAT Size, UBOOL IsStrip, UMaterial* Skin = NULL)
{
	UStaticMesh* const Mesh = Make<UStaticMesh>();
	const FLOAT Places[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
	Mesh->VertexStream.Vertices.AddZeroed(4);
	FStaticMeshUVStream* const Picture = new(Mesh->UVStreams) FStaticMeshUVStream;
	Picture->UVs.AddZeroed(4);
	for (INT Index = 0; Index < 4; ++Index)
	{
		Mesh->VertexStream.Vertices(Index).Position = FVector(68, Places[Index][0] * Size, Places[Index][1] * Size);
		Mesh->VertexStream.Vertices(Index).Normal = FVector(-1, 0, 0);
		Picture->UVs(Index).U = Places[Index][0];
		Picture->UVs(Index).V = Places[Index][1];
	}
	for (INT Index : {0, 1, 2, 2, 1, 3})
		if (!IsStrip)
			Mesh->IndexBuffer.Indices.AddItem(Index);
	for (INT Index : {0, 1, 2, 3})
		if (IsStrip)
			Mesh->IndexBuffer.Indices.AddItem(Index);
	FStaticMeshSection* const Section = new(Mesh->Sections) FStaticMeshSection;
	Section->IsStrip = IsStrip;
	Section->NumPrimitives = Section->NumTriangles = 2;
	new(Mesh->Materials) FStaticMeshMaterial(Skin);

	AActor* const Wall = Make<AStaticMeshActor>();
	Wall->Level = Make<ALevelInfo>();
	Wall->Region.Zone = Wall->Level;
	Wall->bUnlit = 1;
	Wall->XLevel = Make<ULevel>();
	Wall->XLevel->Model = new(Wall->XLevel) UModel(NULL, 1);
	Wall->DrawType = DT_StaticMesh;
	Wall->StaticMesh = Mesh;
	Wall->DrawScale = 1;
	Wall->DrawScale3D = FVector(1, 1, 1);
	return Wall;
}

static FLOAT CoveredArea(const AActor* Wall)
{
	FLOAT Area = 0;
	for (INT Surface = 0; Surface < Wall->StaticMeshProjectors.Num(); ++Surface)
	{
		const FStaticProjectorInfo& Info = *Wall->StaticMeshProjectors(Surface);
		for (INT Index = 0; Index + 2 < Info.Indices.Num(); Index += 3)
		{
			const FVector& A = Info.Vertices(Info.Indices(Index)).WorldPosition;
			Area += 0.5f * ((Info.Vertices(Info.Indices(Index + 1)).WorldPosition - A) ^ (Info.Vertices(Info.Indices(Index + 2)).WorldPosition - A)).X;
		}
	}
	return Area;
}

static void TestMeshes()
{
	AProjector* const Projector = MakeProjector(90);
	FProjectorRenderInfo* const Picture = NEW FProjectorRenderInfo(Projector);
	Picture->AddReference();

	for (UBOOL IsStrip : {0, 1})
	{
		AActor* const Small = MakeWall(50, IsStrip);
		ProjectOnStaticMesh(Small, Picture);
		Expect(Small->StaticMeshProjectors.Num() == 1 && Small->StaticMeshProjectors(0)->Vertices.Num() == 4, "a wall inside of the picture");
		Expect(Near(CoveredArea(Small), 100 * 100, 1), "all of it, with one direction");
		Expect(!Small->StaticMeshProjectors(0)->BaseMaterial && !Small->StaticMeshProjectors(0)->BaseUVs.Num(), "a wall without holes");

		AActor* const Large = MakeWall(400, IsStrip);
		ProjectOnStaticMesh(Large, Picture);
		Expect(Near(CoveredArea(Large), 200 * 200, 5), "only the picture on a large wall");
	}

	UTexture* const Grid = Make<UTexture>();
	Grid->bMasked = 1;
	AActor* const Fence = MakeWall(400, 0, Grid);
	ProjectOnStaticMesh(Fence, Picture);
	const FStaticProjectorInfo* const Cut = Fence->StaticMeshProjectors.Num() ? Fence->StaticMeshProjectors(0) : NULL;
	Expect(Cut && Cut->BaseMaterial == Grid && Cut->BaseUVs.Num() == Cut->Vertices.Num(), "a wall with holes");
	bool Placed = Cut != NULL;
	for (INT Index = 0; Cut && Index < Cut->BaseUVs.Num(); ++Index)
		Placed = Placed && Near(Cut->BaseUVs(Index).U * 400, Cut->Vertices(Index).WorldPosition.Y, 0.1f)
			&& Near(Cut->BaseUVs(Index).V * 400, Cut->Vertices(Index).WorldPosition.Z, 0.1f);
	Expect(Placed, "the holes stay where they are");

	AActor* const Whole = MakeWall(400, 0);
	Projector->bClipStaticMesh = 0;
	ProjectOnStaticMesh(Whole, Picture);
	Expect(Near(CoveredArea(Whole), 800 * 800, 5), "without clipping");

	Picture->ProjectorFlags &= ~PRF_ProjectOnBackfaces;
	AActor* const Turned = MakeWall(50, 0);
	for (INT Index = 0; Index < 4; ++Index)
		Turned->StaticMesh->VertexStream.Vertices(Index).Normal = FVector(1, 0, 0);
	ProjectOnStaticMesh(Turned, Picture);
	Expect(!Turned->StaticMeshProjectors.Num(), "a wall that looks away");

	AProjector* const Shaft = MakeProjector(0);
	FProjectorRenderInfo* const Straight = NEW FProjectorRenderInfo(Shaft);
	AActor* const Untouched = MakeWall(10, 0);
	ProjectOnStaticMesh(Untouched, Straight);
	Expect(!Untouched->StaticMeshProjectors.Num(), "a shaft leaves meshes alone");

	const INT Before = Picture->ReferenceCount;
	Expect(Before == 7, "one reference for each surface");
	Picture->Expires = 5;
	RemoveExpiredProjections(Fence->StaticMeshProjectors, 10);
	Expect(!Fence->StaticMeshProjectors.Num() && Picture->ReferenceCount == Before - 1, "what is over goes");
}

static void TestPicture()
{
	AProjector* const Projector = MakeProjector(90);
	UBitmapMaterial* const Bitmap = (UBitmapMaterial*)Projector->ProjTexture;
	UCombiner* const Combiner = Make<UCombiner>();
	Combiner->Material2 = Bitmap;
	UFinalBlend* const Blend = Make<UFinalBlend>();
	Blend->Material = Combiner;
	Projector->ProjTexture = Blend;
	FProjectorRenderInfo Picture(Projector);
	Expect(Picture.GetProjectedBitmap() == Bitmap, "the bitmap below other materials");
	Expect(Picture.ProjectorFlags == (PRF_Projected | PRF_ProjectOnBackfaces), "how it is drawn");
	Expect(Picture.Render(3) && Picture.LastRenderTime == 3, "a picture without an end");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();

	TestVolume();
	TestCollision();
	TestMeshes();
	TestPicture();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
