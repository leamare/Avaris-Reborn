// What is seen of a level from one place, and the drawing of it in the right order.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_VISIBLEFRAME_H
#define AVARIS_VISIBLEFRAME_H

#include "VisibleZones.h"
#include "BspDrawing.h"

class FVisibleFrame
{
public:
	FVisibleFrame(FLevelSceneNode* InSceneNode, FRenderInterface* InRI);
	~FVisibleFrame();

	void Find();
	void Draw();

private:
	// The moving lights and projectors that may reach a part of the level.
	struct FReaching
	{
		FDynamicLight**			Lights;
		INT						NumLights;
		FProjectorRenderInfo**	Projectors;
		INT						NumProjectors;
	};
	// All that moves. Pictures inside of this one, as in mirrors, have the same.
	struct FMoving
	{
		enum { MAX_EACH = 256 };

		TSceneList<FDynamicActor*>*	OfLeaf;		// for each leaf of the BSP tree
		TSceneList<FDynamicActor*>	Outside;	// where there are no leaves
		FReaching					All;
	};
	// Something with holes or half transparent, either an actor or a wall.
	struct FSortedThing
	{
		FDynamicActor*	Drawn;
		INT				iNode;
		FReaching		Reaching;
	};
	typedef TSceneList<FSortedThing>::FItem FSortedItem;
	// A mesh with a single material.
	struct FSimpleMesh
	{
		INT				Material, Mesh;		// what they are sorted by
		FDynamicActor*	Drawn;
	};

	FLevelSceneNode* const	SceneNode;
	FRenderInterface* const	RI;
	ULevel* const			Level;
	UModel* const			Model;
	UViewport* const		Viewport;
	const FVector			Eye;
	const INT				ViewZone;			// 0 outside of the level: then there are no zones
	const DWORD				ShowFlags, Tag;
	const UBOOL				bPrecaching, bLooksThrough;
	FLOAT					FovFactor;
	UBOOL					bFar;
	FPlane					FarPlane;			// Behind it everything is fog.

	const FMoving*			Moving;
	FMoving					OwnMoving;
	static FVisibleFrame*	Outermost;

	// What is found.
	FVisibleZone			Zones[64];
	QWORD					SeenZoneMask;
	TSceneList<INT>			SeenZones;
	BYTE*					SurfaceMarks;		// a bit for each surface that was looked through already
	const FReaching**		LeafReaching;
	TSceneList<FDynamicActor*>		Solid, Emissive;
	TSceneList<FSimpleMesh>			SimpleMeshes;
	TSceneList<FSortedThing>		Sorted;
	FBspDrawList**					WallsOfSection;
	TSceneList<FBspDrawList*>		Walls;
	TSceneList<FBspStencilList*>	Masks;
	TSceneList<FLevelSceneNode*>	Inner;

	// Before the search.
	void GatherMoving();
	void GatherProjectors();
	void ForgetMovingLightMaps();
	void ClearPicture();
	void SeeZone(INT iZone);

	// The BSP tree. (VisibleNodes.cpp)
	UBOOL IsZoneSeen(INT iZone) const
	{
		return iZone != SceneNode->InvisibleZone && (!ViewZone || (SeenZoneMask & ((QWORD)1 << iZone)));
	}
	FVisibleZone& GetZone(INT iZone)			{ return Zones[ViewZone ? iZone : 0]; }
	UBOOL IsSubtreeSeen(const FBspNode& Node);
	void Split(const FReaching& All, const FPlane& Plane, FReaching* Sides) const;
	void VisitNode(INT iNode, const FReaching& Reaching);
	void VisitSide(INT iNode, INT Side, const FReaching& Reaching);
	void AddWall(INT iNode, const FReaching& Reaching);
	void AddWallToLists(INT iNode, const FReaching& Reaching, DWORD StencilMask);
	void MarkLightMap(const FBspNode& Node, const FReaching& Reaching);
	UBOOL MarkSurface(INT iSurf);
	UBOOL GetWholeSurface(const FBspSurf& Surf, FPoly& Polygon) const;
	UBOOL SeesInnerPictures() const;
	UBOOL FindSky(INT iZone);
	DWORD FindMirror(const FBspNode& Node, INT Side);
	void LookThrough(const FBspNode& Node, const FBspSurf& Surf, INT Side);
	void HideBehind(const FBspNode& Node, const FBspSurf& Surf, INT Side);

	// Actors. (VisibleActors.cpp)
	UBOOL IsNearEnough(const FDynamicActor* Drawn) const;
	void VisitLeaf(INT iLeaf, const FReaching& Reaching);
	void AddActor(FDynamicActor* Drawn, INT iZone);
	void AddToLists(FDynamicActor* Drawn);
	void AddAttached(FDynamicActor* Drawn);
	void AddSorted(FDynamicActor* Drawn);
	void AddAntiPortals(INT iZone);
	void AddEditorAntiPortal(FDynamicActor* Drawn, INT iZone);
	void FindLights(FDynamicActor* Lit);
	void FindProjectors(FDynamicActor* Lit);

	// VisibleFrameDrawing.cpp
	void DrawActor(FDynamicActor* Drawn);
	void DrawTerrains();
	void DrawSolid();
	void DrawEmissive();
	void DrawInnerPictures();
	void DrawMasksAndInnerPictures();
	void DrawProjectorVolumes();
	void DrawDecorations();
	void DrawSorted();
	void DrawBuilderBrush();
	template <class TDraw> void ForEachTerrain(TDraw DrawOne);
};

#endif
