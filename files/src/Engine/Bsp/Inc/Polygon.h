// Polygons that stand for themselves: what brushes are drawn as, and what a tree is built from.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

enum EPolyFlags
{
	PF_Invisible		= 0x00000001,
	PF_Masked			= 0x00000002,
	PF_Translucent		= 0x00000004,
	PF_NotSolid			= 0x00000008,
	PF_Environment		= 0x00000010,
	PF_Semisolid		= 0x00000020,	// Solid, but cuts nothing else.
	PF_Modulated		= 0x00000040,
	PF_FakeBackdrop		= 0x00000080,	// Shows the sky.
	PF_TwoSided			= 0x00000100,
	PF_NoSmooth			= 0x00000800,
	PF_AlphaTexture		= 0x00001000,
	PF_Flat				= 0x00004000,
	PF_NoMerge			= 0x00010000,
	PF_NoZTest			= 0x00020000,
	PF_SpecialLit		= 0x00100000,	// Only by lights that are special, too.
	PF_Wireframe		= 0x00200000,
	PF_Unlit			= 0x00400000,
	PF_Portal			= 0x04000000,	// Between two zones.
	PF_AntiPortal		= 0x08000000,
	PF_Mirrored			= 0x20000000,

	// The editor. Some bits have another meaning while a tree is built.
	PF_Memorized		= 0x01000000,
	PF_Selected			= 0x02000000,
	PF_FlatShaded		= 0x40000000,
	PF_EdProcessed		= 0x40000000,
	PF_EdCut			= 0x80000000,
	PF_Occlude			= 0x80000000,

	PF_NoOcclude		= PF_Masked | PF_Translucent | PF_Invisible | PF_Modulated | PF_AlphaTexture,
	PF_NoAddToBSP		= PF_EdCut | PF_EdProcessed | PF_Selected | PF_Memorized,
	PF_NoEdit			= PF_NoAddToBSP | PF_NoMerge,
	PF_NoImport			= PF_NoEdit,
	PF_AddLast			= PF_Semisolid | PF_NotSolid,
	PF_NoShadows		= PF_Unlit | PF_Invisible | PF_Environment | PF_FakeBackdrop,
};

// Where a polygon is to a plane.
enum ESplitType
{
	SP_Coplanar,
	SP_Front,
	SP_Back,
	SP_Split,
};

class ENGINE_API FPoly
{
public:
	enum { MAX_VERTICES = 16 };
	enum { VERTEX_THRESHOLD = MAX_VERTICES - 2 };		// With this many it has to be halved before it is cut.

	FVector		Base;						// The point where the texture starts,
	FVector		Normal;
	FVector		TextureU;					// and the directions in which it goes on.
	FVector		TextureV;
	FVector		Vertex[MAX_VERTICES];
	DWORD		PolyFlags;
	ABrush*		Actor;						// Where it comes from:
	UMaterial*	Material;
	FName		ItemName;
	INT			NumVertices;
	INT			iLink;						// The first one that lies in the same wall, or that wall.
	INT			iBrushPoly;					// this polygon of the brush.
	INT			SavePolyIndex;				// For the editing of vertices.
	FVector		SaveNormal;
	FVector		UV[3];						// Of the first three vertices, for the tools that align textures.
	DWORD		SmoothingMask;
	FLOAT		LightMapScale;

	// Shape.
	void Init();
	INT Fix();								// Takes out double vertices. Returns how many are left, 0 or at least 3.
	INT Finalize(INT NoError);				// Fills in what is still missing. Not 0 if that fails.
	INT CalcNormal(UBOOL bSilent = 0);		// Not 0 if that fails.
	INT RemoveColinears();					// 0 if the polygon is not convex.
	void Reverse();
	void Transform(const FModelCoords& Coords, const FVector& PreSubtract, const FVector& PostAdd, FLOAT Orientation);
	void InsertVertex(INT InPos, FVector InVtx);

	// Cutting. The results are only filled in for SP_Split, and may be left out.
	INT SplitWithPlane(const FVector& PlaneBase, const FVector& PlaneNormal, FPoly* FrontPoly, FPoly* BackPoly, INT VeryPrecise) const;
	INT SplitWithNode(const UModel* Model, INT iNode, FPoly* FrontPoly, FPoly* BackPoly, INT VeryPrecise) const;
	INT SplitWithPlaneFast(const FPlane Plane, FPoly* FrontPoly, FPoly* BackPoly) const;
	INT Split(const FVector& PlaneNormal, const FVector& PlaneBase, INT NoOverflow = 0);		// Keeps only the front. Returns its vertices.
	void SplitInHalf(FPoly* OtherHalf);

	// Questions.
	FLOAT Area() const;						// Twice of what it is.
	UBOOL DoesLineIntersect(FVector Start, FVector End, FVector* Intersect = NULL) const;
	UBOOL OnPoly(FVector InVtx) const;		// For a point in its plane.
	UBOOL OnPlane(FVector InVtx) const;
	UBOOL Faces(const FPoly& Test) const;	// Whether each has a part of the other in front of it.
	FVector GetTextureSize() const;
	UBOOL IsBackfaced(const FVector& Point) const	{ return ((Point - Base) | Normal) < 0.f; }
	UBOOL IsCoplanar(const FPoly& Test) const		{ return Abs((Base - Test.Base) | Normal) < 0.01f && Abs(Normal | Test.Normal) > 0.9999f; }
	UBOOL operator==(const FPoly& Other) const;
	UBOOL operator!=(const FPoly& Other) const		{ return !(*this == Other); }

	ENGINE_API friend FArchive& operator<<(FArchive& Ar, FPoly& Poly);

private:
	void AddVertex(const FVector& Point)
	{
		if (NumVertices < MAX_VERTICES)
			Vertex[NumVertices++] = Point;
	}
	void RemoveVertex(INT Index);
};

class ENGINE_API UPolys : public UObject
{
	DECLARE_CLASS(UPolys, UObject, CLASS_RuntimeStatic, Engine)

	TTransArray<FPoly>	Element;

	UPolys() : Element(this) {}
	void Serialize(FArchive& Ar);
};
