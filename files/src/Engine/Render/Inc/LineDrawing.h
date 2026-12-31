// Lines in the world: for the editor and for finding mistakes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_LINEDRAWING_H
#define AVARIS_LINEDRAWING_H

#include "ClipVolume.h"
#include "RenderInterface.h"

struct FLineVertex
{
	FVector		Position;
	FColor		Diffuse;

	FLineVertex() {}
	FLineVertex(const FVector& InPosition, FColor InDiffuse) : Position(InPosition), Diffuse(InDiffuse) {}
};

// Gathers lines and draws them when it goes out of scope.
class ENGINE_API FLineBatcher : public FVertexStream
{
public:
	TArray<FLineVertex>		Vertices;
	FRenderInterface*		RI;
	UBOOL					ZTest;

	explicit FLineBatcher(FRenderInterface* InRI, UBOOL InZTest = 1) : RI(InRI), ZTest(InZTest) {}
	~FLineBatcher()												{ Flush(); }

	void Flush();

	void DrawLine(const FVector& Start, const FVector& End, FColor Color);
	void DrawBox(const FBox& Box, FColor Color);
	// X and Y are the plane of the circle.
	void DrawCircle(const FVector& Base, const FVector& X, const FVector& Y, FColor Color, FLOAT Radius, INT NumSides);
	void DrawSphere(const FVector& Base, FLOAT Radius, FColor Color, INT NumDivisions);
	void DrawCylinder(const FVector& Base, const FVector& X, const FVector& Y, const FVector& Z, FColor Color, FLOAT Radius, FLOAT HalfHeight, INT NumSides);
	void DrawDirectionalArrow(const FVector& Location, FRotator Rotation, FColor Color, FLOAT DrawScale = 1.f);
	void DrawConvexVolume(const FConvexVolume& Volume, FColor Color);

	// FVertexStream interface.
	virtual INT GetRevision()									{ return 1; }
	virtual INT GetStride()										{ return sizeof(FLineVertex); }
	virtual INT GetSize()										{ return Vertices.Num() * sizeof(FLineVertex); }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest)						{ appMemcpy(Dest, Vertices.GetData(), GetSize()); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)	{ *Dest = Vertices.GetData() + FirstVertex; }
};

// Lines from code that has no renderer at hand. They wait for the next view, and may stay for several: a negative
// number of frames means for ever.
class ENGINE_API FTempLineBatcher
{
public:
	void AddLine(const FVector& Start, const FVector& End, FColor Color, INT NumFrames = 1);
	void AddBox(const FBox& Box, FColor Color, INT NumFrames = 1);
	void AddSphere(const FVector& Center, FLOAT Radius, FColor Color, INT NumDivisions, INT NumFrames = 1);

	UBOOL NeedsToRender() const									{ return Shapes.Num() != 0; }
	void Render(FRenderInterface* RI, UBOOL ZTest = 1);

private:
	enum EShape
	{
		SHAPE_Line,
		SHAPE_Box,
		SHAPE_Sphere
	};

	struct FShape
	{
		EShape		Kind;
		// The ends of the line, the corners of the box, or the middle of the sphere.
		FVector		Points[2];
		FLOAT		Radius;
		INT			NumDivisions;
		FColor		Color;
		INT			FramesLeft;
	};

	TArray<FShape>	Shapes;

	void Add(EShape Kind, const FVector& First, const FVector& Second, FLOAT Radius, INT NumDivisions, FColor Color, INT NumFrames);
};

#endif
