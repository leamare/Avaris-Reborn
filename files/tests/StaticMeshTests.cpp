// Static meshes made from a few triangles: building, saving, collision and light.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("StaticMeshTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(const FVector& A, const FVector& B)	{ return (A - B).Size() < 0.01f; }

class FBytesReader : public FArchive
{
public:
	FBytesReader(TArray<BYTE>& InBytes) : Bytes(InBytes)	{ ArIsLoading = ArIsPersistent = 1; }
	void Serialize(void* Data, INT Num) override			{ appMemcpy(Data, &Bytes(Place), Num); Place += Num; }
	INT Tell() override										{ return Place; }
	INT TotalSize() override								{ return Bytes.Num(); }
	void Seek(INT To) override								{ Place = To; }

private:
	TArray<BYTE>&	Bytes;
	INT				Place = 0;
};

static void AddTriangle(UStaticMesh* Mesh, const FVector& A, const FVector& B, const FVector& C, INT Material, DWORD Smoothing)
{
	FStaticMeshTriangle& Triangle = Mesh->RawTriangles(Mesh->RawTriangles.AddZeroed());
	const FVector Corners[3] = { A, B, C };
	for (INT Corner = 0; Corner < 3; ++Corner)
	{
		Triangle.Vertices[Corner] = Corners[Corner];
		Triangle.Colors[Corner] = FColor(10, 20, 30, 40);
		Triangle.UVs[Corner][0].U = Corners[Corner].X / 100;
		Triangle.UVs[Corner][0].V = Corners[Corner].Y / 100;
	}
	Triangle.NumUVs = 1;
	Triangle.MaterialIndex = Material;
	Triangle.SmoothingMask = Smoothing;
}

// A roof: two slopes of two triangles each that meet above the X axis.
static UStaticMesh* MakeRoof(DWORD Smoothing, INT NumMaterials)
{
	UStaticMesh* Mesh = new(UObject::GetTransientPackage(), NAME_None, RF_Public) UStaticMesh;
	for (INT Index = 0; Index < NumMaterials; ++Index)
		new(Mesh->Materials) FStaticMeshMaterial(NULL);
	const FVector Ridge[2] = { FVector(0, 0, 50), FVector(100, 0, 50) };
	for (INT Side = 0; Side < 2; ++Side)
	{
		const FLOAT Y = Side ? 50 : -50;
		const FVector Low[2] = { FVector(0, Y, 0), FVector(100, Y, 0) };
		const INT Material = Side % NumMaterials;
		if (Side)
		{
			AddTriangle(Mesh, Low[0], Ridge[1], Ridge[0], Material, Smoothing);
			AddTriangle(Mesh, Low[0], Low[1], Ridge[1], Material, Smoothing);
		}
		else
		{
			AddTriangle(Mesh, Low[0], Ridge[0], Ridge[1], Material, Smoothing);
			AddTriangle(Mesh, Low[0], Ridge[1], Low[1], Material, Smoothing);
		}
	}
	return Mesh;
}

static void TestBuild()
{
	UStaticMesh* Mesh = MakeRoof(0, 2);
	Mesh->Build();
	Expect(Mesh->VertexStream.Vertices.Num() == 8, "flat slopes share no vertices");
	Expect(Mesh->Sections.Num() == 2 && Mesh->Sections(0).NumTriangles == 2 && Mesh->Sections(1).NumTriangles == 2, "a section for each material");
	Expect(Mesh->WireframeIndexBuffer.Indices.Num() == 20, "five lines on each slope");
	Expect(Mesh->CollisionTree.Triangles.Num() == 4, "all triangles can be hit");
	Expect(Near(Mesh->BoundingBox.Min, FVector(0, -50, 0)) && Near(Mesh->BoundingBox.Max, FVector(100, 50, 50)), "size");
	Expect(Mesh->UVStreams.Num() == 1 && Mesh->UVStreams(0).UVs.Num() == 8, "texture coordinates");
	Expect(Mesh->ColorStream.Colors(0).G == 20 && Mesh->AlphaStream.Colors(0).A == 40, "colors");
	Expect(Abs(Mesh->VertexStream.Vertices(0).Normal.Z) > 0.7f && Abs(Mesh->VertexStream.Vertices(0).Normal.X) < 0.01f, "normals of a slope");

	Mesh = MakeRoof(1, 1);
	Mesh->Build();
	Expect(Mesh->VertexStream.Vertices.Num() == 6, "round slopes share the ridge");
	INT Upright = 0;
	for (INT Vertex = 0; Vertex < Mesh->VertexStream.Vertices.Num(); ++Vertex)
		Upright += Abs(Mesh->VertexStream.Vertices(Vertex).Normal.Z) > 0.99f;
	Expect(Upright == 2, "the normals of the ridge go straight up or down");

	const INT Revision = Mesh->VertexStream.Revision;
	Mesh->PostEditChange();
	Expect(Mesh->VertexStream.Revision == Revision, "nothing changed, nothing built");
	Mesh->Materials(0).EnableCollision = 0;
	Mesh->UseTriStrips = 0;
	Mesh->PostEditChange();
	Expect(Mesh->VertexStream.Revision > Revision && !Mesh->CollisionTree.Triangles.Num(), "a material without collision");
	Expect(!Mesh->Sections(0).IsStrip && Mesh->Sections(0).NumPrimitives == 4 && Mesh->IndexBuffer.Indices.Num() == 12, "loose triangles");

	// One without an area is left out.
	AddTriangle(Mesh, FVector(5, 5, 5), FVector(5, 5, 5), FVector(9, 9, 9), 0, 0);
	Mesh->Build();
	Expect(Mesh->Sections(0).NumTriangles == 4, "a triangle without an area");
}

static void TestSaving()
{
	UStaticMesh* Mesh = MakeRoof(0, 2);
	Mesh->Build();
	TArray<BYTE> Bytes;
	FBufferWriter Writer(Bytes);
	Writer << Mesh->Sections << Mesh->VertexStream << Mesh->ColorStream << Mesh->UVStreams << (TArray<FStaticMeshTriangle>&)Mesh->RawTriangles;
	UStaticMesh* Copy = new(UObject::GetTransientPackage(), NAME_None, RF_Public) UStaticMesh;
	FBytesReader Reader(Bytes);
	Reader << Copy->Sections << Copy->VertexStream << Copy->ColorStream << Copy->UVStreams << (TArray<FStaticMeshTriangle>&)Copy->RawTriangles;
	Expect(Reader.Tell() == Bytes.Num(), "everything is read");
	Expect(Copy->Sections.Num() == 2 && Copy->Sections(1).FirstIndex == Mesh->Sections(1).FirstIndex, "sections come back");
	Expect(Copy->VertexStream.Vertices.Num() == 8 && Near(Copy->VertexStream.Vertices(7).Position, Mesh->VertexStream.Vertices(7).Position), "vertices come back");
	Expect(Copy->RawTriangles.Num() == 4 && Near(Copy->RawTriangles(3).Vertices[1], Mesh->RawTriangles(3).Vertices[1]), "triangles come back");

	// A damaged number of texture coordinates must not write past the triangle.
	Mesh->RawTriangles(0).NumUVs = 1;
	Bytes.Empty();
	FBufferWriter Damaged(Bytes);
	FStaticMeshTriangle Triangle = Mesh->RawTriangles(0);
	Damaged << Triangle;
	*(INT*)&Bytes(36) = 1000;
	FBytesReader DamagedReader(Bytes);
	UBOOL bRefused = 0;
	try { DamagedReader << Triangle; } catch (const TCHAR*) { bRefused = 1; }
	Expect(bRefused, "too many texture coordinates are refused");
}

static void TestLight()
{
	ULevel* Level = (ULevel*)UObject::StaticConstructObject(ULevel::StaticClass(), UObject::GetTransientPackage());
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Engine = (UEngine*)UObject::StaticConstructObject(UGameEngine::StaticClass());
	Level->Engine->Cylinder = (UPrimitive*)UObject::StaticConstructObject(UPrimitive::StaticClass());
	ALevelInfo* Info = (ALevelInfo*)UObject::StaticConstructObject(ALevelInfo::StaticClass(), Level);
	Info->XLevel = Level;
	Info->Level = Info;
	Info->Region.Zone = Info;
	Level->Actors.AddItem(Info);

	AStaticMeshActor* Actor = (AStaticMeshActor*)UObject::StaticConstructObject(AStaticMeshActor::StaticClass(), Level);
	AActor* Lamp = (AActor*)UObject::StaticConstructObject(ALight::StaticClass(), Level);
	for (AActor* Each : { (AActor*)Actor, Lamp })
	{
		Each->XLevel = Level;
		Each->Level = Info;
		Each->Region.Zone = Info;
		Each->DrawScale = 1;
		Each->DrawScale3D = FVector(1, 1, 1);
		Level->Actors.AddItem(Each);
	}
	UStaticMesh* Mesh = MakeRoof(0, 1);
	Mesh->Build();
	Actor->DrawType = DT_StaticMesh;
	Actor->StaticMesh = Mesh;
	Actor->bStatic = 1;
	Actor->bStaticLighting = 0;
	Lamp->LightType = LT_Steady;
	Lamp->LightBrightness = 255;
	Lamp->LightSaturation = 255;
	Lamp->LightRadius = 60;
	Lamp->bStatic = 1;
	Lamp->bNoDelete = 1;

	// On the side of the first slope that its normals show.
	const FStaticMeshVertex& Vertex = Mesh->VertexStream.Vertices(0);
	Lamp->Location = Vertex.Position + Vertex.Normal * 200.f;
	Level->Model->Lights.AddItem(Lamp);
	Level->Model->Lights.AddItem(NULL);
	Level->Model->Leaves.AddZeroed();
	Level->Model->Leaves(0).iPermeating = 0;
	Actor->GetActorRenderData();		// This looks for the leaves itself, and there is no tree to look in.
	Actor->Leaves.AddItem(0);

	Mesh->Illuminate(Actor, 0);
	Expect(Actor->StaticMeshInstance && Actor->StaticMeshInstance->Lights.Num() == 1, "the lamp is found");
	if (!Actor->StaticMeshInstance || Actor->StaticMeshInstance->Lights.Num() != 1)
		return;
	const TArray<BYTE>& Bits = Actor->StaticMeshInstance->Lights(0).VisibilityBits;
	Expect(Bits.Num() == 1 && (Bits(0) & 1), "it shines on the first slope");
	Expect(Actor->StaticMeshInstance->ColorStream.Colors.Num() == Mesh->VertexStream.Vertices.Num(), "a color for each vertex");
	Expect(Actor->StaticMeshInstance->ColorStream.Colors(0).A == 40, "the transparency is that of the mesh");

	// A light that is gone disappears from the list too.
	Actor->StaticMeshInstance->Lights(0).LightActor = NULL;
	Level->Model->Lights(0) = NULL;
	Mesh->Illuminate(Actor, 1);
	Expect(!Actor->StaticMeshInstance->Lights.Num(), "a light that is gone");

	Actor->bStatic = 0;
	Mesh->Illuminate(Actor, 0);
	Expect(!Actor->StaticMeshInstance, "what moves keeps no light");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GIsEditor = 1;
	GMem.Init(65536);
	GEngineMem.Init(65536);
	TestBuild();
	TestSaving();
	TestLight();
	fprintf(stderr, "StaticMeshTests: %i failures\n", Failures);
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
