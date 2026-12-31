// Skeletal meshes: the picture.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRender.h"
#include "UnRenderPrivate.h"
#include "SkinningStream.h"

// =====================================================================================================================
//  Size and distance
// =====================================================================================================================

FBox USkeletalMeshInstance::GetRenderBoundingBox(const AActor* Owner)
{
	return OurMesh->BoundingBox;
}

FSphere USkeletalMeshInstance::GetRenderBoundingSphere(const AActor* Owner)
{
	return OurMesh->BoundingSphere;
}

void USkeletalMeshInstance::SetScale(FVector Scale)
{
	OurMesh->Scale = Scale;
	OurMesh->MeshScaleMax = 5.f / 128.f * OurMesh->BoundingSphere.W * Scale.GetAbsMax();
}

// Which model fits the distance. bImpostor: even the last one is too good.
INT USkeletalMeshInstance::ChooseLevel(FDynamicActor* Owner, FLevelSceneNode* SceneNode, UBOOL& bImpostor)
{
	USkeletalMesh* const Mesh = SkelMesh();
	const AActor* const Actor = Owner->Actor;
	const INT Last = Mesh->LODModels.Num() - 1;
	FVector Place = Actor->Location;
	if (Mesh->bImpostorPresent && SpaceBases.Num())
		Place = MeshToWorld().TransformFVector(SpaceBases(0).Origin);

	FSceneNode* const View = SceneNode->GetLodSceneNode();
	const FLOAT Zoom = appTan(View->Viewport->Actor->FovAngle * (PI / 360.f));
	const FLOAT Detail = 0.25f + 0.75f * Mesh->LODModels(0).SmoothStreamWedges / 250.f;
	const FLOAT Resolution = 0.3f + 0.7f * Max(820, View->RenderTarget->GetWidth()) / 640.f;
	const FLOAT Distance = Max(1.f, View->Project(Place).W - Mesh->LODZDisplace);
	const FLOAT Size = Actor->DrawScale3D.GetMax() * Actor->DrawScale * Mesh->MeshScaleMax;
	const FLOAT Factor = 420.f * Resolution * Size / (Mesh->LODStrength * Zoom * Distance * Detail);
	LastLodFactor = Factor;
	Owner->DistanceLODFactor = Factor;

	bImpostor = 0;
	if (ForcedLodModel > 0 && ForcedLodModel <= Mesh->LODModels.Num())
		return ForcedLodModel - 1;
	INT Level = 0;
	while (Level < Last && Mesh->LODModels(Level).DisplayFactor >= Factor)
		++Level;
	// A better model stays a little longer than it has to, so that the mesh does not flicker between two of them.
	if (CurrentLODLevel >= 0 && CurrentLODLevel < Level)
	{
		const FStaticLODModel& Old = Mesh->LODModels(CurrentLODLevel);
		if (Old.DisplayFactor <= Factor + Old.LODHysteresis)
			Level = CurrentLODLevel;
	}
	bImpostor = Mesh->bImpostorPresent && Level == Last && Mesh->LODModels(Last).DisplayFactor >= Factor;
	return Level;
}

// =====================================================================================================================
//  A flat picture instead of the mesh
// =====================================================================================================================

static UMaterial* ImpostorMaterial(UMaterial* Material, const AActor* Actor)
{
	UTexture* const Texture = Cast<UTexture>(Material);
	if (!Texture)
		return Material;
	DECLARE_STATIC_UOBJECT(UFinalBlend, Blend, { Blend->TwoSided = 1; Blend->ZTest = 1; });
	const UBOOL bMasked = Texture->bMasked || Actor->Style == STY_Masked;
	Blend->Material = Texture;
	Blend->ZWrite = 0;
	Blend->AlphaTest = bMasked || Texture->bAlphaTexture;
	Blend->AlphaRef = bMasked ? 127 : 0;
	if (bMasked)
	{
		Blend->FrameBufferBlending = FB_Overwrite;
		Blend->ZWrite = 1;
	}
	else if (Texture->bAlphaTexture)
		Blend->FrameBufferBlending = FB_AlphaBlend;
	else if (Actor->Style == STY_Translucent)
		Blend->FrameBufferBlending = FB_Translucent;
	else if (Actor->Style == STY_Modulated)
		Blend->FrameBufferBlending = FB_Modulate;
	else
	{
		Blend->FrameBufferBlending = FB_Overwrite;
		Blend->ZWrite = 1;
	}
	return Blend;
}

void USkeletalMeshInstance::RenderImpostor(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(USkeletalMeshInstance::RenderImpostor);
	const AActor* const Actor = Owner->Actor;
	const UViewport* const Viewport = SceneNode->Viewport;
	const FImpostorProps& Props = SkelMesh()->ImpostorProps;
	UMaterial* const Material = Props.Material ? Props.Material : Actor->Texture;
	if (!Material)
		return;

	// The picture stands across the view, or as the mesh does, or turns about one axis.
	const INT Mode = Props.ImpSpaceMode;
	const UBOOL bViewX = Mode == ISM_Sprite || Mode == ISM_PivotVertical;
	const UBOOL bViewY = Mode == ISM_Sprite || Mode == ISM_PivotHorizontal;
	const FCoords Turn = GMath.UnitCoords / Props.RelativeRotation;
	FVector X = bViewX ? SceneNode->CameraX.SafeNormal() : FVector(0, 1, 0);
	FVector Y = bViewY ? -SceneNode->CameraY.SafeNormal() : FVector(0, 0, -1);
	if (Mode != ISM_PivotVertical)
		X = X.TransformVectorBy(Turn);
	if (Mode != ISM_PivotHorizontal)
		Y = Y.TransformVectorBy(Turn);
	const FLOAT Size = 0.5f * Actor->DrawScale * (Actor->Texture ? Actor->Texture : Material)->MaterialUSize();
	X *= Size * Actor->DrawScale3D.X * Props.Scale3D.X;
	Y *= Size * Actor->DrawScale3D.Y * Props.Scale3D.Y;

	FPlane Color = Props.ImpColor;
	if (GIsEditor && Actor->bSelected && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight))
		Color = FPlane(0.5f, 0.9f, 0.5f, 1.f);
	Color.W = 1.f;

	FLitSpriteVertexStream Corners;
	const FVector Base = Actor->Location + Props.RelativeLocation * Actor->DrawScale;
	const FVector Straight = (X ^ Y).SafeNormal();
	for (INT Corner = 0; Corner < 4; ++Corner)
	{
		const UBOOL bRight = Corner == 1 || Corner == 2, bLow = Corner >= 2;
		const FVector Out = (bRight ? X : -X) + (bLow ? Y : -Y);
		FLitSpriteVertexStream::FLitSpriteVertex& Vertex = Corners.Vertices[Corner];
		Vertex.Position = Base + Out;
		Vertex.Normal = Props.ImpLightMode == ILM_PseudoShaded ? Out : Straight;
		Vertex.Diffuse = FColor(Color);
		Vertex.U = bRight ? 1.f : 0.f;
		Vertex.V = bLow ? 1.f : 0.f;
	}

	const INT BaseVertex = RI->SetDynamicStream(VS_FixedFunction, &Corners);
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	if (Props.ImpLightMode == ILM_Unlit)
		RI->EnableLighting(0, 1);
	else
	{
		RI->EnableLighting(1, 1, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly, Owner->BoundingSphere);
		RI->SetAmbientLight(Owner->AmbientColor);
		for (INT Light = 0; Lights; Lights = Lights->Next)
			RI->SetLight(Light++, Lights->Element);
	}
	RI->SetMaterial(ImpostorMaterial(Material, Actor));
	RI->SetIndexBuffer(NULL, 0);
	RI->DrawPrimitive(PT_TriangleFan, BaseVertex, 2);
	unguard;
}

// =====================================================================================================================
//  The vision of some players, which shows others in a colour of their own
// =====================================================================================================================

class FVisionSkin
{
public:
	FVisionSkin(AActor* Actor, const FSceneNode* SceneNode, FRenderInterface* RI) : Place(NULL), Saved(NULL)
	{
		APlayerController* const Viewer = SceneNode->Viewport->Actor;
		APawn* const Shown = Actor->IsAPawn() ? (APawn*)Actor : Actor->Owner && Actor->Owner->IsAPawn() ? (APawn*)Actor->Owner : NULL;
		if (!Shown || !Viewer->Pawn)
			return;
		if (Shown->Skins.Num() && Viewer->bVisionModeActive && Viewer->Pawn != Shown)
			Replace(Actor, Shown, Viewer->Pawn);
		else if (Viewer->ViewTarget == Shown)
			RI->ForceDefSphereMappingMode(1);
	}
	~FVisionSkin()
	{
		if (Place)
			*Place = Saved;
	}

private:
	UMaterial**	Place;
	UMaterial*	Saved;

	void Replace(AActor* Actor, const APawn* Shown, const APawn* Viewer)
	{
		if (!Actor->Skins.Num())
			return;
		const AGameReplicationInfo* const Game = Viewer->Level->GRI;
		const APlayerReplicationInfo* const One = Shown->PlayerReplicationInfo;
		const APlayerReplicationInfo* const Other = Viewer->PlayerReplicationInfo;
		UMaterial* Vision = NULL;
		if (Game && Game->bTeamGame && One && Other && (Viewer->bForceTeamVisionMode || One->Team == Other->Team))
			Vision = Viewer->TeamVisionModeMaterial;
		// Friends keep the colour of the team.
		if (Vision)
			if (UColorModifier* const Colour = MaterialCast<UColorModifier, MRH_ColorModifier>(Actor->Skins(0)))
				Place = &Colour->Material;
		if (!Vision)
			Vision = Viewer->VisionModeMaterial;
		if (!Vision)
			return;
		if (!Place)
			Place = &Actor->Skins(0);
		Saved = *Place;
		*Place = Vision;
	}
};

// =====================================================================================================================
//  The mesh
// =====================================================================================================================

// One picture of one mesh.
class FSkeletonPicture
{
public:
	FSkeletonPicture(USkeletalMeshInstance* InInstance, FDynamicActor* InOwner, FLevelSceneNode* InSceneNode,
		TList<FDynamicLight*>* InLights, TList<FProjectorRenderInfo*>* InProjectors, FRenderInterface* InRI, const FMatrix& InToWorld)
	:	Instance(InInstance), Mesh(InInstance->SkelMesh()), Model(Mesh->LODModels(InInstance->CurrentLODLevel))
	,	Owner(InOwner), Actor(InOwner->Actor), SceneNode(InSceneNode), Viewport(InSceneNode->Viewport)
	,	Lights(InLights), Projectors(InProjectors), RI(InRI), ToWorld(InToWorld)
	,	bWire(Viewport->IsWire() || InInstance->bForceWireframe)
	,	bMarked(Actor->bSelected && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight))
	{}

	void Skin()
	{
		if (!Model.SmoothSections.Num() && !Model.RigidSections.Num())
			return;
		SetLights();
		const UBOOL bStencil = RI->IsDefaultRenderTarget()
			&& (Actor->bMaskBerserk || (Actor->bAnimByOwner && Actor->Owner && Actor->Owner->bMaskBerserk));
		if (bStencil)
			RI->SetStencilOp(CF_Always, 0xbe, 0xffffffff, SO_Keep, SO_Keep, SO_Replace, 0xff);
		{
			FVisionSkin Vision(Actor, SceneNode, RI);
			SmoothSections();
			RigidSections();
		}
		if (bStencil)
			RI->ResetStencilOp();
	}
	void Bones();
	void Bounds();
	void CollisionShapes();
	void Normals();
	void Channels();

private:
	USkeletalMeshInstance* const		Instance;
	USkeletalMesh* const				Mesh;
	FStaticLODModel&					Model;
	FDynamicActor* const				Owner;
	AActor* const						Actor;
	FLevelSceneNode* const				SceneNode;
	UViewport* const					Viewport;
	TList<FDynamicLight*>* const		Lights;
	TList<FProjectorRenderInfo*>* const	Projectors;
	FRenderInterface* const				RI;
	const FMatrix						ToWorld;
	const UBOOL							bWire;
	const UBOOL							bMarked;

	void SetLights();
	void SetWireColor(const FColor& Color)		{ RI->SetAmbientLight(bMarked ? FColor(120, 255, 75, 255) : FColor(Color.Plane())); }
	void SetVertices(FVertexStream* Stream);
	void SmoothSections();
	void RigidSections();
	void Section(const FSkelMeshSection& Section, INT FirstIndex);
	void Shadow(FProjectorRenderInfo* Projector, UMaterial* Material, const FSkelMeshSection& Section, INT FirstIndex);
	void Circles(FLineBatcher& Lines, const FVector& Middle, FLOAT Radius, const FColor& Color);
	FMatrix ShapeToWorld(INT Bone);
};

void FSkeletonPicture::SetLights()
{
	const UBOOL bLightOnly = Viewport->Actor->RendMap == REN_LightingOnly;
	if (bWire || bMarked)
	{
		RI->EnableLighting(1, 0, 0, NULL, bLightOnly, Owner->BoundingSphere);
		if (bWire)
			SetWireColor(Viewport->GetOuterUClient()->Engine->C_AnimMesh);
		else
			RI->SetAmbientLight(FColor(128, 255, 128, 255));
	}
	else if (Actor->GetAmbientLightingActor()->bUnlit || !Viewport->IsLit())
		RI->EnableLighting(0, 0);
	else
	{
		// The first bone can be far from the actor.
		const FVector Move = Instance->SpaceBases.Num()
			? ToWorld.TransformFVector(Instance->SpaceBases(0).Origin) - Actor->Location : FVector(0, 0, 0);
		RI->EnableLighting(1, 0, 1, NULL, bLightOnly, FSphere(Owner->BoundingSphere + Move, Owner->BoundingSphere.W));
		RI->SetAmbientLight(Owner->AmbientColor);
		INT Index = 0;
		for (const TList<FDynamicLight*>* Light = Lights; Light; Light = Light->Next)
			RI->SetLight(Index++, Light->Element);
	}
}

void FSkeletonPicture::SetVertices(FVertexStream* Stream)
{
	const INT Size = RI->SetVertexStreams(0, &Stream, 1);
	if (Size && !Viewport->Precaching && Viewport->GetOuterUClient()->ReportDynamicUploads)
		debugf(TEXT("Uploading SkeletalMesh: Actor=[%s] Mesh=[%s], Size=[%i]"), Actor->GetPathName(), Mesh->GetPathName(), Size);
}

// Projector: picture of a shadow or a mark on the mesh.
void FSkeletonPicture::Shadow(FProjectorRenderInfo* Projector, UMaterial* Material, const FSkelMeshSection& Section, INT FirstIndex)
{
	RI->SetMaterial(Projector->GetMaterial(SceneNode, Material));
	RI->DrawPrimitive(PT_TriangleList, FirstIndex, Section.TotalFaces, Section.MinIndex, Section.MaxIndex);
}

void FSkeletonPicture::Section(const FSkelMeshSection& Section, INT FirstIndex)
{
	DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Wireframe = 1; });
	UMaterial* const Material = Instance->GetMaterial(Mesh->MeshMaterials(Section.MaterialIndex).MaterialIndex, Actor);
	RI->SetMaterial(bWire ? (UMaterial*)WireShader : Material);
	RI->DrawPrimitive(PT_TriangleList, FirstIndex, Section.TotalFaces, Section.MinIndex, Section.MaxIndex);

	auto& Own = Actor->GetProjectorBase()->Projectors;
	if ((!Own.Num() && !Projectors) || Viewport->IsWire() || !(Viewport->Actor->ShowFlags & SHOW_Projectors))
		return;
	const FLOAT Now = Actor->Level->TimeSeconds;
	RI->PushState();
	RI->SetZBias(1);
	RI->EnableLighting(0, 0);
	for (INT Index = 0; Index < Own.Num();)
	{
		if (Own(Index)->Render(Now))
			Shadow(Own(Index++), Material, Section, FirstIndex);
		else
			Own.Remove(Index);
	}
	for (TList<FProjectorRenderInfo*>* Item = Projectors; Item; Item = Item->Next)
		if (Item->Element->Render(Now))
			Shadow(Item->Element, Material, Section, FirstIndex);
	RI->PopState();
}

// Several bones move each vertex: the processor computes them.
void FSkeletonPicture::SmoothSections()
{
	if (!Model.SmoothSections.Num())
		return;
	{
		FUNC_CLOCK(Vertices, GStats.DWORDStats(GEngineStats.STATS_Mesh_RigidCycles));
		FSkinnedVertexStream* const Stream = &Instance->SkinStream;
		Stream->Instance = Instance;
		FVertexPool* const Pool = GetVertexPool(Stream);
		if (Pool->GetClient() != Stream)
			Pool->SetClient(Stream);
		Pool->LifeTimeFrames = 500;
		SetVertices(Pool);
	}
	{
		FUNC_CLOCK(Indices, GStats.DWORDStats(GEngineStats.STATS_Mesh_ResultCycles));
		// Some packages have 0, which means that nothing is there.
		if (Model.SmoothIndexBuffer.Revision <= 0)
			Model.SmoothIndexBuffer.Revision = 1;
		RI->SetIndexBuffer(&Model.SmoothIndexBuffer, 0);
	}
	FUNC_CLOCK(Drawing, GStats.DWORDStats(GEngineStats.STATS_Mesh_DrawCycles));
	INT FirstIndex = 0;
	for (INT Index = 0; Index < Model.SmoothSections.Num(); ++Index)
	{
		const FSkelMeshSection& Smooth = Model.SmoothSections(Index);
		if (Smooth.TotalFaces)
			Section(Smooth, FirstIndex);
		FirstIndex += Smooth.TotalFaces * 3;
	}
}

// One bone moves all vertices: the graphics card does it.
void FSkeletonPicture::RigidSections()
{
	if (!Model.RigidSections.Num())
		return;
	if (bWire)
		SetWireColor(Viewport->GetOuterUClient()->Engine->C_BrushWire);
	RI->SetIndexBuffer(&Model.RigidIndexBuffer, 0);
	SetVertices(&Model.RigidVertexStream);
	TArray<FCoords> Bones;
	Instance->GetFinalBones(Bones);
	INT Last = INDEX_NONE;
	for (INT Index = 0; Index < Model.RigidSections.Num(); ++Index)
	{
		const FSkelMeshSection& Rigid = Model.RigidSections(Index);
		const INT Bone = Rigid.MaxInfluences;
		if (Bone != Last && Bone < Bones.Num())
		{
			const FCoords& C = Bones(Bone);
			Last = Bone;
			RI->SetTransform(TT_LocalToWorld, FMatrix(
				FPlane(C.XAxis.X, C.YAxis.X, C.ZAxis.X, 0.f),
				FPlane(C.XAxis.Y, C.YAxis.Y, C.ZAxis.Y, 0.f),
				FPlane(C.XAxis.Z, C.YAxis.Z, C.ZAxis.Z, 0.f),
				FPlane(C.Origin, 1.f)) * ToWorld);
		}
		if (Rigid.TotalFaces)
			Section(Rigid, Rigid.FirstIndex);
	}
}

// =====================================================================================================================
//  What the console can show of a mesh
// =====================================================================================================================

void FSkeletonPicture::Circles(FLineBatcher& Lines, const FVector& Middle, FLOAT Radius, const FColor& Color)
{
	const FVector X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
	Lines.DrawCircle(Middle, X, Y, Color, Radius, 16);
	Lines.DrawCircle(Middle, X, Z, Color, Radius, 16);
	Lines.DrawCircle(Middle, Y, Z, Color, Radius, 16);
}

void FSkeletonPicture::Bones()
{
	const TArray<FVector>& Pivots = Instance->DebugPivots;
	const TArray<INT>& Parents = Instance->DebugParents;
	if (!Pivots.Num())
		return;
	const FColor Color(bool(Actor->bSelected) ? FPlane(.3f, 1.2f, .3f, 0.f) : FPlane(2.f, 2.f, 2.f, 0.f));
	RI->SetTransform(TT_LocalToWorld, ToWorld);
	{
		FLineBatcher Lines(RI);
		for (INT Bone = 0; Bone < Pivots.Num(); ++Bone)
			if (Parents(Bone) != Bone)
				Lines.DrawLine(Pivots(Bone), Pivots(Parents(Bone)), Color);
		Lines.DrawLine(FVector(0, 0, 0), Pivots(0), FColor(220, 0, 245, 0));
	}
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI);
	for (INT Bone = 0; Bone < Pivots.Num(); ++Bone)
	{
		if (Parents(Bone) == Bone)
			continue;
		const FCoords Coords = Instance->GetBoneCoords(Bone);
		Lines.DrawLine(Coords.Origin, Coords.Origin + Coords.XAxis * 7.f, FColor(FPlane(1.f, 0.f, 0.f, 0.f)));
		Lines.DrawLine(Coords.Origin, Coords.Origin + Coords.YAxis * 7.f, FColor(FPlane(0.f, 1.f, 0.f, 0.f)));
		Lines.DrawLine(Coords.Origin, Coords.Origin + Coords.ZAxis * 7.f, FColor(FPlane(0.f, 0.f, 1.f, 0.f)));
	}
}

void FSkeletonPicture::Bounds()
{
	const FColor Color(72, 90, 255);
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI);
	Lines.DrawBox(Owner->BoundingBox, Color);
	Circles(Lines, Owner->BoundingSphere, Owner->BoundingSphere.W, Color);
}

FMatrix FSkeletonPicture::ShapeToWorld(INT Bone)
{
	const FMatrix Local = Instance->SpaceBases(Bone).Matrix();
	FMatrix Result = Local * ToWorld;
	const FMatrix Place = Local.Inverse() * ToWorld;
	for (INT Axis = 0; Axis < 3; ++Axis)
		Result.M[3][Axis] = Place.M[3][Axis];
	Result.RemoveScaling();
	return Result;
}

void FSkeletonPicture::CollisionShapes()
{
	const FVector Scale = Mesh->Scale * Actor->DrawScale3D * Actor->DrawScale;
	if (!Scale.IsUniform())
		return;
	const FColor Color(72, 255, 180);
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI);
	for (INT Index = 0; Index < Mesh->BoneCollisionSpheres.Num(); ++Index)
	{
		const FSkelBoneSphere& Sphere = Mesh->BoneCollisionSpheres(Index);
		const INT Bone = Instance->MatchRefBone(Sphere.BoneName);
		if (Bone != INDEX_NONE)
			Circles(Lines, ShapeToWorld(Bone).TransformFVector(Sphere.Offset * Scale), Sphere.Radius * Scale.X, Color);
	}
	for (INT Index = 0; Index < Mesh->BoneCollisionBoxes.Num(); ++Index)
	{
		const FSkelBoneBox& Box = Mesh->BoneCollisionBoxes(Index);
		const INT Bone = Instance->MatchRefBone(Box.BoneName);
		if (Bone == INDEX_NONE)
			continue;
		const FMatrix BoneToWorld = ShapeToWorld(Bone);
		FVector Corners[8];
		for (INT Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Side(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f, Corner & 4 ? 1.f : -1.f);
			Corners[Corner] = BoneToWorld.TransformFVector((Box.Offset + Box.Radii * Side) * Scale);
		}
		for (INT Corner = 0; Corner < 8; ++Corner)
			for (INT Axis = 1; Axis < 8; Axis *= 2)
				if (!(Corner & Axis))
					Lines.DrawLine(Corners[Corner], Corners[Corner | Axis], Color);
	}
}

// A short line for each vertex, whose colour tells how many bones move it.
void FSkeletonPicture::Normals()
{
	if (Viewport->IsOrtho() || !Model.SkinningStream.Num() || !Model.SmoothStreamWedges)
		return;
	static const FPlane Colors[5] =
	{
		FPlane(0.f, 0.8f, 0.f, 0.f), FPlane(0.8f, 0.2f, 0.f, 0.f), FPlane(0.8f, 0.f, 1.f, 0.f),
		FPlane(0.15f, 0.75f, 1.f, 0.f), FPlane(0.9f, 0.9f, 0.9f, 0.f)
	};
	TArray<FAnimMeshVertex> Vertices;
	Vertices.AddZeroed(Model.SmoothStreamWedges);
	Instance->SkinVertices(Instance->CurrentLODLevel, Vertices.GetData());
	RI->SetTransform(TT_LocalToWorld, ToWorld);
	FLineBatcher Lines(RI);
	const FAnimMeshVertex* Vertex = Vertices.GetData();
	for (const DWORD* Word = Model.SkinningStream.GetData(); *Word != SKIN_End; ++Vertex)
	{
		if (*Word >= SKIN_Again)
		{
			Word += 3;
			continue;
		}
		const INT Num = SkinInfluences(*Word);
		Word += Num + 2;
		const FVector Position = Vertex->Position, Normal = Vertex->Normal;
		Lines.DrawLine(Position, Position + Normal.SafeNormal() * 0.35f, FColor(Colors[Min(Num, 5) - 1]));
	}
}

static void PrintLine(UCanvas* Canvas, const TCHAR* Text)
{
	Canvas->Color = FColor(255, 255, 0);
	Canvas->CurX = 4;
	Canvas->WrappedPrintf(Canvas->SmallFont, 0, TEXT("%s"), Text);
	Canvas->CurY -= 4;
}

void FSkeletonPicture::Channels()
{
	UCanvas* const Canvas = Viewport->Canvas;
	if (!Instance->Blends.Num() || !Canvas)
		return;
	const AActor* const Player = Actor->bAnimByOwner && Actor->Owner && Actor->Owner->Mesh ? Actor->Owner : Actor;
	Canvas->CurY += 6;
	PrintLine(Canvas, *FString::Printf(TEXT(" Animation - mesh:%s actor:%s  instance:%s channels:"),
		Mesh->GetName(), Player->GetName(), Instance->GetName()));
	Canvas->CurY += 3;
	if (Player->bAnimByOwner)
	{
		PrintLine(Canvas, *FString::Printf(TEXT(" AnimByOwner: %s"), Player->GetName()));
		Canvas->CurY += 3;
	}
	for (INT Channel = 0; Channel < Instance->Blends.Num(); ++Channel)
	{
		const MeshAnimChannel& C = Instance->Blends(Channel);
		if (C.AnimSequence == NAME_None)
			continue;
		const HMeshAnim Movement = Instance->GetAnimNamed(C.AnimSequence);
		PrintLine(Canvas, *FString::Printf(
			TEXT(" Anim: [[%i] (%s) Seq:{%s} animframe: %4.2f frames: %i tweening %i alpha %2.1f rate %2.1f]"),
			Channel, Player->GetName(), *C.AnimSequence, C.AnimFrame, Movement ? (INT)Instance->AnimGetFrameCount(Movement) : 1,
			Instance->IsAnimTweening(Channel), C.BlendAlpha, C.AnimRate));
	}
	for (INT Index = 0; Index < Instance->Directors.Num(); ++Index)
	{
		const MeshBoneDirector& D = Instance->Directors(Index);
		PrintLine(Canvas, *FString::Printf(
			TEXT("director: %s trans alpha: %2.1f, trans: [%2.1f,%2.1f,%2.1f], turn alpha: %2.1f, turn [%d,%d,%d]"),
			*D.BoneName, D.TransAlpha, D.Trans.X, D.Trans.Y, D.Trans.Z, D.TurnAlpha, D.Turn.Pitch, D.Turn.Yaw, D.Turn.Roll));
	}
}

void USkeletalMeshInstance::Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights,
	TList<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI)
{
	guard(USkeletalMeshInstance::Render);
	FUNC_CLOCK(All, GStats.DWORDStats(GEngineStats.STATS_Mesh_SkelCycles));
	AActor* const Actor = Owner->Actor;
	const UViewport* const Viewport = SceneNode->Viewport;
	if (!SkelMesh()->LODModels.Num())
	{
		debugf(TEXT("%s has no models to draw"), OurMesh->GetFullName());
		return;
	}

	FMatrix ToWorld;
	{
		FUNC_CLOCK(Preparing, GStats.DWORDStats(GEngineStats.STATS_Mesh_LODCycles));
		// The bones are only needed for the distance if there may be a flat picture, which must not jump.
		INT Unused = 0;
		UBOOL bImpostor;
		const UBOOL bBonesFirst = SkelMesh()->bImpostorPresent;
		if (bBonesFirst)
			GetFrame(Actor, SceneNode, NULL, 0, Unused, GF_FullSkin);
		CurrentLODLevel = ChooseLevel(Owner, SceneNode, bImpostor);
		if (bImpostor)
		{
			RenderImpostor(Owner, SceneNode, Lights, RI);
			return;
		}
		if (!bBonesFirst)
			GetFrame(Actor, SceneNode, NULL, 0, Unused, GF_FullSkin);

		// Bones of the owner stand where the owner does, unless the actor wants its own place.
		USkeletalMeshInstance* const Other = OwnerInstance(Actor);
		if (!Other)
			ToWorld = MeshToWorld();
		else if (Actor->bAnimByOwnerOverrideL2W)
		{
			AActor* const Saved = Other->GetActor();
			Other->SetActor(Actor);
			ToWorld = Other->MeshToWorld();
			Other->SetActor(Saved);
		}
		else
			ToWorld = Other->MeshToWorld();
	}

	RI->SetTransform(TT_LocalToWorld, ToWorld);
	RI->EnableLighting(1, 0, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly, Owner->BoundingSphere);
	FSkeletonPicture Picture(this, Owner, SceneNode, Lights, Projectors, RI, ToWorld);
	if (!Viewport->bHideSkin)
		Picture.Skin();
	if (Viewport->bShowBones)
		Picture.Bones();
	if (Viewport->bShowBounds)
		Picture.Bounds();
	if (Viewport->Actor->ShowFlags & SHOW_Collision)
		Picture.CollisionShapes();
	if (Viewport->bShowNormals)
		Picture.Normals();
	if (Viewport->Actor->GetLevel()->Engine->bShowAnimStats)
		Picture.Channels();
	unguard;
}
