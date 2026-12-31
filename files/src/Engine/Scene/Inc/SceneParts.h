// What the files that draw a level share.
#ifndef AVARIS_SCENEPARTS_H
#define AVARIS_SCENEPARTS_H

void RenderLevel(FLevelSceneNode* SceneNode, FRenderInterface* RI);
void RenderStaticMesh(FDynamicActor* Shown, FLevelSceneNode* SceneNode, FLightList* Lights, FProjectorList* Projectors, FRenderInterface* RI);
void CalculateStaticMeshLighting(UStaticMesh* Mesh, UStaticMeshInstance* Instance, FDynamicActor* Drawn);

// The texture of an actor, across the view.
void DrawActorSprite(AActor* Actor, FLevelSceneNode* SceneNode, FRenderInterface* RI);

// A picture that stands in the world.
class FSpriteCorners : public FVertexStream
{
public:
	struct FCorner
	{
		FVector	Position;
		FVector	Normal;
		FColor	Diffuse;
		FLOAT	U, V;
	};
	FCorner		Corners[4];			// From the left upper one to the right.

	// Right and Down go from the middle to the edges.
	FSpriteCorners(const FVector& Middle, const FVector& Right, const FVector& Down, FColor Color);

	void Draw(FRenderInterface* RI, UMaterial* Material);

	virtual INT GetRevision()									{ return 1; }
	virtual INT GetSize()										{ return sizeof(Corners); }
	virtual INT GetStride()										{ return sizeof(FCorner); }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest)						{ appMemcpy(Dest, Corners, sizeof(Corners)); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)	{ *Dest = &Corners[FirstVertex]; }
};

// Calls Add for everything that a skeletal mesh carries and that is to be shown, after moving it to its bone.
template <class TAdd> void ForEachAttached(FLevelSceneNode* SceneNode, AActor* Carrier, TAdd Add)
{
	USkeletalMesh* const Mesh = Carrier->IsDTMesh() ? Cast<USkeletalMesh>(Carrier->Mesh) : NULL;
	for (INT Index = 0; Mesh && Index < Carrier->Attached.Num(); ++Index)
	{
		AActor* const Attached = Carrier->Attached(Index);
		if (!Attached || Attached->bDeleteMe || !SceneNode->FilterAttachment(Attached) || !SceneNode->FilterActor(Attached, 1))
			continue;
		if (Attached->AttachmentBone != NAME_None && !Attached->bForceUpdateWhenAttached && !Mesh->SetAttachmentLocation(Carrier, Attached))
			continue;
		Attached->ClearRenderData();
		Add(Attached->GetActorRenderData());
	}
}

#endif
