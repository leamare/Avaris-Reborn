// What the renderer knows about an actor.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_DRAWNACTOR_H
#define AVARIS_DRAWNACTOR_H

typedef TList<FProjectorRenderInfo*> FProjectorList;
typedef TPooledList<FProjectorList> FProjectorListPool;

class ENGINE_API FDynamicActor
{
public:
	AActor*			Actor;
	INT				Revision;					// of the actor

	FMatrix			LocalToWorld;
	FLOAT			Determinant;
	FBox			BoundingBox;
	FBox			PredictedBox;				// where it may be before it looks for its leaves again
	FSphere			BoundingSphere;
	FColor			AmbientColor;
	FVector			AmbientVector;

	DWORD			VisibilityTag;				// of the picture that it was found for last
	FOcclusionState	Occlusion;
	FLOAT			DistanceLODFactor;			// 1 nearby, less for things far away

	// What shines on it. Something that is carried may have the light of its carrier.
	FActorLighting	Lighting;
	FLightList*		ActorLights;
	FProjectorList*	ActorProjectors;
	FLOAT			LastLightUpdateTime;

	BITFIELD		IsTranslucent : 1;			// Drawn after the others, from far to near.
	BITFIELD		IsEmissive : 1;				// Drawn after what is solid.
	BITFIELD		NeedsSortUpdate : 1;		// Its materials were changed.
	BITFIELD		NeedsLightUpdate : 1;		// Some get their light only once.

	FDynamicActor(AActor* InActor);
	~FDynamicActor();

	// Place and size, after the actor has changed.
	void Update();
	// The kind of its materials.
	void UpdateSorting();

	void EmptyLights();
	void RemoveLight(FDynamicLight* Light);		// The light is about to be deleted.
	void EmptyProjectors();
	void AddProjector(FProjectorRenderInfo* Projection);
	// Whether it would be on the actor and is not in the list yet.
	UBOOL Accepts(const FProjectorRenderInfo* Projection) const;

	void Render(FLevelSceneNode* SceneNode, FLightList* Lights, FProjectorList* Projectors, FRenderInterface* RI);

private:
	void RenderShape(FLevelSceneNode* SceneNode, FLightList* Lights, FProjectorList* Projectors, FRenderInterface* RI);
	void RenderAntiPortal(FLevelSceneNode* SceneNode, FRenderInterface* RI);
	void RenderSizes(FLevelSceneNode* SceneNode, FRenderInterface* RI);

	FDynamicActor(const FDynamicActor&);
	void operator=(const FDynamicActor&);
};

#endif
