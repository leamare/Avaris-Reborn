// Names that the classes made from the scripts need before them.
#ifndef AVARIS_ACTORENUMS_H
#define AVARIS_ACTORENUMS_H

// What moves on in a tick of the level.
enum ELevelTick
{
	LEVELTICK_TimeOnly		= 0,
	LEVELTICK_ViewportsOnly	= 1,
	LEVELTICK_All			= 2
};

// What came of a step while a way is tried out.
enum ETestMoveResult
{
	TESTMOVE_Stopped	= 0,
	TESTMOVE_Moved		= 1,
	TESTMOVE_Fell		= 2,
	TESTMOVE_HitGoal	= 5
};

// What stands in the variables that are only a number "Ptr" for the scripts.
struct FProjectorRenderInfo;
struct FStaticProjectorInfo;
typedef INT										FActorRenderDataPtr;
typedef INT										FLightRenderDataPtr;
typedef FStaticProjectorInfo*					FStaticMeshProjectorRenderInfoPtr;
typedef TPointerHandle<FProjectorRenderInfo>	FProjectorRenderInfoPtr;

// Actor.BatchReference
struct FBatchReference
{
	INT	BatchIndex, ElementIndex;
};

class ENGINE_API APlayerController;

#endif
