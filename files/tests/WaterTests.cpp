// Water surfaces without a level: the grid, how waves spread, still points, collision and the picture.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>
#include <vector>

extern "C" { TCHAR GPackage[] = TEXT("WaterTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ALevelInfo* Info;
static ULevel* Level;

static AFluidSurfaceInfo* MakeWater(BYTE Type, INT Width, INT Height)
{
	AFluidSurfaceInfo* Water = Make<AFluidSurfaceInfo>();
	Water->Level = Info;
	Water->XLevel = Level;
	Water->Region.Zone = Info;
	Water->FluidGridType = Type;
	Water->FluidGridSpacing = 10;
	Water->FluidXSize = Width;
	Water->FluidYSize = Height;
	Water->FluidHeightScale = 1;
	Water->FluidSpeed = 170;
	Water->FluidDamping = 0.5f;
	Water->UTiles = Water->VTiles = 1;
	Water->AlphaHeightScale = 10;
	Water->AlphaMax = 128;
	Water->UpdateRate = 50;
	Water->DrawScale = 1;
	Water->DrawScale3D = FVector(1, 1, 1);
	Water->PostEditChange();
	return Water;
}

static FLOAT Sum(const AFluidSurfaceInfo* Water, INT* Moved = NULL)
{
	FLOAT Total = 0;
	for (INT Index = 0; Index < Water->Verts0.Num(); ++Index)
	{
		Total += Abs(Water->Verts0(Index));
		if (Moved && Water->Verts0(Index) != 0)
			++*Moved;
	}
	return Total;
}

static void TestGrid()
{
	const AFluidSurfaceInfo* Square = MakeWater(FGT_Square, 21, 11);
	Expect(Square->Verts0.Num() == 231 && Square->VertAlpha.Num() == 231 && Square->ClampBitmap.Num() == 8, "arrays of the grid");
	Expect(Near(Square->FluidOrigin.X, -100) && Near(Square->FluidOrigin.Y, -50) && Near(Square->FluidBoundingBox.Max.Z, 5), "place of the grid");
	Expect(Near(MakeWater(FGT_Hexagonal, 21, 11)->FluidOrigin.Y, -43.30f), "rows of the hexagonal grid are closer");
	Expect(MakeWater(FGT_Square, 999, 3)->FluidXSize == 255, "largest size");

	// Loading a level again and again must not let the list of the still points grow.
	AFluidSurfaceInfo* Again = MakeWater(FGT_Square, 21, 11);
	Again->ClampBitmap(3) = 5;
	Again->Verts0.Empty();
	Again->PostEditChange();
	Expect(Again->ClampBitmap.Num() == 8 && Again->ClampBitmap(3) == 5, "still points stay when loaded");
}

static void TestWaves(BYTE Type)
{
	AFluidSurfaceInfo* Water = MakeWater(Type, 21, 21);
	Water->Tick(0.021f, LEVELTICK_All);
	Expect(Sum(Water) == 0, "quiet water stays flat");

	Water->Pling(FVector(0, 0, 0), 50, 0);
	INT Moved = 0;
	Water->Tick(0.02f, LEVELTICK_All);
	Water->Tick(0.02f, LEVELTICK_All);
	Water->Tick(0.02f, LEVELTICK_All);
	Expect(Sum(Water, &Moved) > 0 && Moved > 5, "a push spreads");

	for (INT Frame = 0; Frame < 2000; ++Frame)
		Water->Tick(0.02f, LEVELTICK_All);
	Expect(Sum(Water) < 0.01f, "waves die down");

	// The border and still points never move.
	Water = MakeWater(Type, 21, 21);
	Water->ClampBitmap(0) = 0xffffffff;
	Water->Pling(FVector(-100, -100, 0), 500, 60);
	for (INT Frame = 0; Frame < 10; ++Frame)
		Water->Tick(0.02f, LEVELTICK_All);
	FLOAT Border = 0;
	for (INT Index = 0; Index < 32; ++Index)
		Border += Abs(Water->Verts0(Index)) + Abs(Water->Verts1(Index));
	Expect(Border == 0 && Sum(Water) > 0, "still points do not move");
}

static void TestGuards()
{
	AFluidSurfaceInfo* Tiny = MakeWater(FGT_Square, 2, 2);
	Tiny->FluidNoiseFrequency = 100;
	Tiny->Tick(1, LEVELTICK_All);
	AFluidSurfaceInfo* Stopped = MakeWater(FGT_Square, 9, 9);
	Stopped->UpdateRate = 0;
	Stopped->WarmUpTime = 1;
	Stopped->Pling(FVector(0, 0, 0), 5, 20);
	Stopped->Tick(1, LEVELTICK_All);
	Expect(Sum(Stopped) == 0, "water without a rate");
}

static void TestCollision()
{
	AFluidSurfaceInfo* Water = MakeWater(FGT_Square, 21, 11);
	Water->Rotation = FRotator(0, 16384, 0);
	Water->Location = FVector(0, 0, 100);
	UPrimitive* Shape = Water->GetPrimitive();
	const FVector None(0, 0, 0);
	FCheckResult Hit(1.f);
	Expect(!Shape->LineCheck(Hit, Water, NULL, FVector(40, 90, 0), FVector(40, 90, 200), None, 0, 0) && Near(Hit.Location.Z, 105, 0.2f) && Near(Hit.Normal.Z, 1), "shot from above");
	Expect(Shape->LineCheck(Hit, Water, NULL, FVector(90, 40, 0), FVector(90, 40, 200), None, 0, 0) != 0, "shot beside the turned water");
	Expect(!Shape->LineCheck(Hit, Water, NULL, FVector(0, 0, 100), FVector(200, 0, 100), None, 0, 0) && Near(Hit.Normal.X, 1), "side of the turned water");
	Expect(!Shape->PointCheck(Hit, Water, FVector(0, 0, 120), FVector(20, 20, 40), 0) && Near(Hit.Location.Z, 80), "somebody stands in it");
	Expect(Shape->PointCheck(Hit, Water, FVector(0, 0, 160), FVector(20, 20, 40), 0) != 0, "somebody is over it");
}

struct FVertex { FVector Position, Normal; FColor Color; FLOAT U, V; };

static void TestPicture(BYTE Type)
{
	AFluidSurfaceInfo* Water = MakeWater(Type, 7, 5);
	Water->Pling(FVector(0, 0, 0), 500, 15);
	Water->Tick(0.021f, LEVELTICK_All);
	std::vector<FVertex> Vertices(35);
	std::vector<_WORD> Indices(6 * 4 * 6);
	Water->FillVertexBuffer(Vertices.data());
	Water->FillIndexBuffer(Indices.data());

	// Every triangle must turn the same way and all of them together cover the water.
	FLOAT Area = 0;
	bool Same = true;
	for (size_t Index = 0; Index < Indices.size(); Index += 3)
	{
		FVector A = Vertices[Indices[Index]].Position, B = Vertices[Indices[Index + 1]].Position, C = Vertices[Indices[Index + 2]].Position;
		A.Z = B.Z = C.Z = 0;
		const FLOAT Twice = ((B - A) ^ (C - A)).Z;
		Same = Same && Twice < 0;
		Area -= 0.5f * Twice;
	}
	Expect(Same && Near(Area, Type == FGT_Square ? 2400.f : 2078.46f, 0.1f), "triangles");
	Expect(Vertices[17].Position.Z > 1 && Vertices[17].Color.A > 0 && Vertices[0].Position.Z == 0 && Vertices[0].Color.A == 0, "wave in the middle");
	Expect(Vertices[16].Normal.X < 0 && Vertices[18].Normal.X > 0, "slopes");
	Expect(Near(Vertices[34].U, Type == FGT_Square ? 1.f : 6 / 6.5f) && Near(Vertices[34].V, 1), "place in the picture");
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

	Info = Make<ALevelInfo>();
	Info->TimeDilation = 1;
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Info);
	TestGrid();
	for (BYTE Type : { FGT_Square, FGT_Hexagonal })
	{
		TestWaves(Type);
		TestPicture(Type);
	}
	TestGuards();
	TestCollision();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
