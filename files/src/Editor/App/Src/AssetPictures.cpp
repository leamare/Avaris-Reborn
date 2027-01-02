// Small and large pictures of meshes. They are drawn into textures, by themselves and with a light of their own.
#include "AssetPictures.h"
#include "CanvasTiles.h"
#include "CharacterAssets.h"
#include "EditorTools.h"
#include "GuiDrawing.h"
#include "RenderFilter.h"

namespace
{

const INT MaxSmall = 400;		// A screen full of them and some more.
const DOUBLE TimePerFrame = 0.012;	// So that the window stays quick.

// The thing is lit from the side of the camera, wherever it is.
class FStudioLight : public FRenderFilter
{
public:
	FStudioLight(FRenderInterface* InRI, const FRotator& Camera, UBOOL bInLit) : FRenderFilter(InRI), bLit(bInLit)
	{
		const FCoords Axes = GMath.UnitCoords / Camera;
		Sun.Direction = (Axes.XAxis + Axes.YAxis * 0.45f - Axes.ZAxis * 0.6f).SafeNormal();
		Sun.Color = FPlane(0.85f, 0.83f, 0.8f, 1.f);
		Sun.LightEffect = LE_Sunlight;
		Sun.Radius = 65536.f;
		EnableLighting(0, 0, 0, NULL, 0, GMath.ZeroSphere);
	}

	void SetCullMode(ECullMode Mode) override			{ RI->SetCullMode(Mode); }
	ECullMode GetCullMode() override					{ return RI->GetCullMode(); }
	void SetGlobalColor(FColor Color) override			{ RI->SetGlobalColor(Color); }
	UBOOL IsDefaultRenderTarget() override				{ return 0; }
	void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL, FBaseTexture*, UBOOL, const FSphere&) override
	{
		if (!bLit || (UseStatic && !UseDynamic))		// The second is for lines, they have their own colors.
		{
			RI->EnableLighting(0, 1);
			return;
		}
		RI->EnableLighting(1, 0, 1);
		RI->SetAmbientLight(FColor(64, 66, 70));
		RI->SetLight(0, &Sun);
		for (INT Index = 1; Index < 4; ++Index)
			RI->SetLight(Index, NULL);
	}

private:
	FDynamicLight	Sun;
	const UBOOL		bLit;
};

// An actor that is in no level. It lives as long as the picture takes.
class FModel
{
public:
	AActor* Actor;

	FModel(UObject* Mesh)
	{
		const ULevel* const Level = GUnrealEd->Level;
		Actor = CastChecked<AActor>(UObject::StaticConstructObject(AMatDemoActor::StaticClass(), UObject::GetTransientPackage(), NAME_None, RF_Transient));
		Actor->XLevel = (ULevel*)Level;
		Actor->Level = ((ULevel*)Level)->GetLevelInfo();
		Actor->Region = FPointRegion(Actor->Level);
		Actor->PhysicsVolume = NULL;
		Actor->bHidden = Actor->bHiddenEd = Actor->bHiddenEdGroup = Actor->bStatic = Actor->bUnlit = 0;
		Actor->CullDistance = 0.f;
		Actor->SetDrawScale(1.f);
		Actor->DetailLevel = 0;
		Actor->Location = FVector(0, 0, 0);
		Actor->Rotation = FRotator(0, 0, 0);
		Actor->PrePivot = FVector(0, 0, 0);
		if (UStaticMesh* const StaticMesh = Cast<UStaticMesh>(Mesh))
		{
			Actor->DrawType = DT_StaticMesh;
			Actor->StaticMesh = StaticMesh;
		}
		else
		{
			Actor->DrawType = DT_Mesh;
			Actor->Mesh = CastChecked<UMesh>(Mesh);
		}
	}
	~FModel()
	{
		Actor->ClearRenderData();
		if (Actor->MeshInstance)
		{
			Actor->MeshInstance->SetActor(NULL);
			Actor->MeshInstance = NULL;
		}
		Actor->XLevel = NULL;
		Actor->Level = NULL;
		Actor->Region = FPointRegion();
		Actor->bDeleteMe = 1;
		Actor->ConditionalDestroy();
	}
};

// The window looks at the model until the end of the block.
class FStudioView
{
public:
	FStudioView(UViewport* InView, INT Size, const FVector& Location, const FRotator& Rotation, FLOAT Angle, const FMeshLook& Look)
	:	View(*InView), Viewer(*InView->Actor)
	,	OldLocation(Viewer.Location), OldRotation(Viewer.Rotation), OldFlags(Viewer.ShowFlags), OldMode(Viewer.RendMap), OldAngle(Viewer.FovAngle)
	,	OldSizeX(View.SizeX), OldSizeY(View.SizeY), OldBounds(View.bShowBounds), OldNormals(View.bShowNormals), OldHide(View.bHideSkin)
	{
		Viewer.Location = Location;
		Viewer.Rotation = Rotation;
		Viewer.ShowFlags = SHOW_Actors | SHOW_StaticMeshes | (Look.bCollision && Cast<USkeletalMesh>(Look.Mesh) ? SHOW_Collision : 0);
		Viewer.RendMap = Look.bWire ? REN_Wire : REN_MeshView;
		Viewer.FovAngle = Angle;
		View.SizeX = View.SizeY = Size;
		View.bShowBounds = Look.bBounds;
		View.bShowNormals = Look.bInfluences;
		View.bHideSkin = Look.bHideSkin;
	}
	~FStudioView()
	{
		Viewer.Location = OldLocation;
		Viewer.Rotation = OldRotation;
		Viewer.ShowFlags = OldFlags;
		Viewer.RendMap = OldMode;
		Viewer.FovAngle = OldAngle;
		View.SizeX = OldSizeX;
		View.SizeY = OldSizeY;
		View.bShowBounds = OldBounds;
		View.bShowNormals = OldNormals;
		View.bHideSkin = OldHide;
	}

private:
	UViewport&			View;
	APlayerController&	Viewer;
	const FVector		OldLocation;
	const FRotator		OldRotation;
	const DWORD			OldFlags;
	const INT			OldMode;
	const FLOAT			OldAngle;
	const INT			OldSizeX, OldSizeY;
	const UBOOL			OldBounds, OldNormals, OldHide;
};

// In the corners of the walls of a model.
void DrawEdges(const UModel* Model, FRenderInterface* RI)
{
	FLineBatcher Lines(RI);
	for (INT Index = 0; Model->Polys && Index < Model->Polys->Element.Num(); ++Index)
	{
		const FPoly& Poly = Model->Polys->Element(Index);
		for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
			Lines.DrawLine(Poly.Vertex[Corner], Poly.Vertex[(Corner + 1) % Poly.NumVertices], FColor(255, 120, 190));
	}
}

void DrawBones(USkeletalMesh* Mesh, AActor* Actor, FRenderInterface* RI)
{
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(Mesh->MeshGetInstance(Actor));
	if (!Instance)
		return;
	FLineBatcher Lines(RI, 0);
	for (INT Bone = 1; Bone < Mesh->RefSkeleton.Num(); ++Bone)
		Lines.DrawLine(Instance->GetBoneCoords(Mesh->RefSkeleton(Bone).ParentIndex).Origin, Instance->GetBoneCoords(Bone).Origin, FColor(255, 220, 90));
}

// Where the surface of an animated mesh is before it moves. The boxes inside the packages are far too large for a
// picture, and they know nothing about how the mesh is turned for its actor.
FSphere FindBounds(AActor* Actor)
{
	guard(FindBounds);
	static UObject* LastMesh = NULL;
	static FName LastName;
	static FSphere Last(FVector(0, 0, 0), 64.f);
	if (Actor->Mesh == LastMesh && Actor->Mesh->GetFName() == LastName)
		return Last;
	LastMesh = Actor->Mesh;
	LastName = Actor->Mesh->GetFName();

	UMeshInstance* const Any = Actor->Mesh->MeshGetInstance(Actor);
	const FMatrix ToWorld = Any->MeshToWorld();
	FBox Box(0);
	USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Actor->Mesh);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(Any);
	if (Mesh && Instance && Mesh->LODModels.Num())
	{
		const FStaticLODModel& Model = Mesh->LODModels(0);
		TArray<FVector> Points;
		INT Count = Model.SmoothStreamWedges;
		Points.AddZeroed(Count);
		if (Count)
			Instance->GetMeshVerts(Actor, &Points(0), sizeof(FVector), Count);
		for (INT Index = 0; Index < Count; ++Index)
			Box += ToWorld.TransformFVector(Points(Index));
		// Parts that hang on one bone each.
		if (Model.RigidSections.Num())
			for (INT Bone = 0; Bone < Mesh->RefSkeleton.Num(); ++Bone)
				Box += Instance->GetBoneCoords(Bone).Origin;
	}
	if (!Box.IsValid())
	{
		const FBox Own = Actor->Mesh->GetRenderBoundingBox(Actor);
		if (Own.IsValid())
			Box = Own.TransformBy(ToWorld);
	}
	Last = Box.IsValid() ? FSphere(Box.GetCenter(), Box.GetExtent().Size()) : FSphere(FVector(0, 0, 0), 64.f);
	return Last;
	unguard;
}

// The middle of the surface as it is posed now.
void CentreOnPose(AActor* Actor, USkeletalMeshInstance* Instance, FSphere& Bounds)
{
	USkeletalMesh* const Mesh = CastChecked<USkeletalMesh>(Actor->Mesh);
	INT Count = Mesh->LODModels.Num() ? Mesh->LODModels(0).SmoothStreamWedges : 0;
	if (!Count)
		return;
	TArray<FVector> Points;
	Points.AddZeroed(Count);
	Instance->GetMeshVerts(Actor, &Points(0), sizeof(FVector), Count);
	const FMatrix ToWorld = Instance->MeshToWorld();
	FBox Box(0);
	for (INT Index = 0; Index < Count; ++Index)
		Box += ToWorld.TransformFVector(Points(Index));
	const FVector Middle = Box.GetCenter();
	Bounds = FSphere(Middle, Bounds.W);
}

// From one edge of the picture to the other.
void DrawSheet(FAuxRenderTarget* Target, FRenderInterface* RI, UMaterial* Material)
{
	const INT Size = Target->GetWidth();
	FCanvasUtil Sheet(Target, RI);
	Sheet.SetSize(Size, Size);
	Sheet.DrawTile(0.f, 0.f, Size, Size, 0.f, 0.f, Material->MaterialUSize(), Material->MaterialVSize(), 0.5f, Material, FColor(255, 255, 255));
	Sheet.Flush();
}

// Without a mesh.
UBOOL DrawFlat(UViewport* Window, FAuxRenderTarget* Target, const FMeshLook& Look, FColor Background)
{
	guard(DrawFlatPicture);
	FRenderInterface* const RI = Window->RI;
	RI->PushState();
	const UBOOL bReady = RI->SetRenderTarget(Target);
	if (bReady)
	{
		RI->Clear(1, Background, 1, 1.f, 1, 0);
		RI->SetViewport(0, 0, Target->GetWidth(), Target->GetHeight());
		if (Look.Backdrop)
			DrawSheet(Target, RI, Look.Backdrop);
		if (Look.Skin)
			DrawSheet(Target, RI, Look.Skin);
		RI->ResetViewport();
	}
	RI->PopState();
	RI->ResetRenderTarget();
	return bReady;
	unguard;
}

UBOOL Draw(UViewport* Window, FAuxRenderTarget* Target, const FMeshLook& Look, FColor Background, std::vector<FBoneLabel>* Labels = NULL)
{
	guard(DrawMeshPicture);
	FRenderInterface* const RI = Window->RI;
	const INT Size = Target->GetWidth();
	// A character is a body, and a head that takes its bones.
	FCharacterLook Character;
	const UBOOL bCharacter = GetCharacterLook(Look.Mesh, Character);
	if (!bCharacter && Look.Mesh->IsA(UClass::StaticClass()))
		return 0;
	FModel Model(bCharacter ? (UObject*)Character.Body : Look.Mesh);
	std::unique_ptr<FModel> Head;
	if (bCharacter)
		for (INT Index = 0; Index < Character.BodySkins.Num(); ++Index)
			Model.Actor->Skins.AddItem(Character.BodySkins(Index));
	if (bCharacter && Character.Head)
	{
		Head = std::make_unique<FModel>(Character.Head);
		Head->Actor->Owner = Model.Actor;
		Head->Actor->bAnimByOwner = 1;
		if (Character.HeadSkin)
			for (INT Index = 0; Index < 64; ++Index)
				Head->Actor->Skins.AddItem(Character.HeadSkin);
	}
	if (Look.Skin)
		for (INT Index = 0; Index < 64; ++Index)	// More parts than any mesh has.
			Model.Actor->Skins.AddItem(Look.Skin);
	FSphere Bounds;
	if (Model.Actor->DrawType == DT_StaticMesh)
		Bounds = Model.Actor->StaticMesh->GetRenderBoundingSphere(Model.Actor);
	else
	{
		Bounds = FindBounds(Model.Actor);
		UMeshInstance* const Instance = Model.Actor->Mesh->MeshGetInstance(Model.Actor);
		USkeletalMeshInstance* const Skeletal = Cast<USkeletalMeshInstance>(Instance);
		if (Skeletal)
		{
			if (Look.Set)
				Skeletal->SetSkelAnim(Look.Set, NULL);
			Skeletal->ForcedLodModel = Look.Lod;
			Skeletal->bForceRefpose = Look.bRefPose;
			Skeletal->bForceRawOffset = Look.bRawPlace;
		}
		if (Instance && Look.Animation != NAME_None)
		{
			// A movement can stand far from where the mesh does. Its start is looked at, so that the view does not follow it.
			if (Skeletal && Instance->AnimForcePose(Look.Animation, 0.f, 0.f, 0))
				CentreOnPose(Model.Actor, Skeletal, Bounds);
			Instance->AnimForcePose(Look.Animation, Look.Time, 0.f, 0);
		}
	}
	// Near and far walls of the view are made for things of the size of a house at most.
	const FLOAT Radius = Max<FLOAT>(Bounds.W, 1.f), Scale = Clamp(64.f / Radius, 0.001f, 50.f);
	Model.Actor->SetDrawScale(Scale);
	if (Head)
		Head->Actor->SetDrawScale(Scale);
	const FLOAT Angle = 30.f;
	const FCoords Axes = GMath.UnitCoords / Look.Turn;
	const FVector Middle = ((const FVector&)Bounds + Look.Aside * Radius) * Scale;
	const FVector Place = Middle - Axes.XAxis * (Radius * Scale * 0.92f * Look.Distance / appSin(Angle * PI / 360.f));

	RI->PushState();
	const UBOOL bReady = RI->SetRenderTarget(Target);
	if (bReady)
	{
		RI->Clear(1, Background, 1, 1.f, 1, 0);
		RI->SetViewport(0, 0, Size, Size);
		if (Look.Backdrop)
		{
			DrawSheet(Target, RI, Look.Backdrop);
			RI->Clear(0, Background, 1, 1.f, 0, 0);
		}
		const FStudioView View(Window, Size, Place, Look.Turn, Angle, Look);
		FStudioLight Light(RI, Look.Turn, !Look.bWire);
		FActorSceneNode Scene(Window, Target, Model.Actor, Window->Actor, Place, Look.Turn, Angle);
		Scene.Render(&Light);
		if (Head)
		{
			FActorSceneNode HeadScene(Window, Target, Head->Actor, Window->Actor, Place, Look.Turn, Angle);
			HeadScene.Render(&Light);
		}
		const UModel* const Solid = Look.bCollision && Model.Actor->StaticMesh ? Model.Actor->StaticMesh->CollisionModel : NULL;
		if (Solid)
		{
			RI->EnableLighting(0, 1);
			RI->SetTransform(TT_LocalToWorld, FScaleMatrix(FVector(Scale, Scale, Scale)));
			RI->SetTransform(TT_WorldToCamera, Scene.WorldToCamera);
			RI->SetTransform(TT_CameraToScreen, Scene.CameraToScreen);
			DrawEdges(Solid, RI);
		}
		USkeletalMesh* const Skeleton = Look.bBones ? Cast<USkeletalMesh>(Model.Actor->Mesh) : NULL;
		if (Skeleton)
		{
			RI->EnableLighting(0, 1);
			RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
			RI->SetTransform(TT_WorldToCamera, Scene.WorldToCamera);
			RI->SetTransform(TT_CameraToScreen, Scene.CameraToScreen);
			DrawBones(Skeleton, Model.Actor, RI);
		}
		USkeletalMesh* const Named = Labels && Look.bBoneNames ? Cast<USkeletalMesh>(Model.Actor->Mesh) : NULL;
		if (USkeletalMeshInstance* const Instance = Named ? Cast<USkeletalMeshInstance>(Named->MeshGetInstance(Model.Actor)) : NULL)
			for (INT Bone = 0; Bone < Named->RefSkeleton.Num(); ++Bone)
			{
				const FPlane Screen = Scene.Project(Instance->GetBoneCoords(Bone).Origin);
				if (Screen.W > 0.f)
					Labels->push_back({ Named->RefSkeleton(Bone).Name, ImVec2(0.5f + Screen.X * 0.5f, 0.5f - Screen.Y * 0.5f) });
			}
		RI->ResetViewport();
	}
	RI->PopState();
	RI->ResetRenderTarget();
	return bReady;
	unguard;
}

}

ImTextureID FAssetPictures::GetSmall(UObject* Mesh)
{
	guard(FAssetPictures::GetSmall);
	FSmall* Picture = NULL;
	const auto Known = ByMesh.find(Mesh);
	if (Known != ByMesh.end())
		Picture = Known->second;
	else
	{
		if (Small.size() < MaxSmall)
		{
			Small.push_back(std::make_unique<FSmall>());
			Picture = Small.back().get();
			Picture->Target = std::make_unique<FAuxRenderTarget>(SmallSize, SmallSize, TEXF_RGBA8);
		}
		else
		{
			for (const auto& Old : Small)
				if (!Picture || Old->LastUse < Picture->LastUse)
					Picture = Old.get();
			ByMesh.erase(Picture->Mesh);
		}
		Picture->Mesh = Mesh;
		Picture->Name = NAME_None;
		ByMesh[Mesh] = Picture;
	}
	if (Picture->Name != Mesh->GetFName())
	{
		Picture->Name = Mesh->GetFName();
		Picture->bReady = 0;
	}
	Picture->LastUse = Frame;
	bWaiting |= !Picture->bReady;
	return Picture->bReady ? GuiPicture(Picture->Target.get()) : 0;
	unguard;
}

ImTextureID FAssetPictures::GetLarge(const FMeshLook& Look, FLOAT Size)
{
	// As many dots as there are on the screen. Thin lines would get holes otherwise.
	const INT Wanted = Clamp(appRound(Size), 32, 2048);
	if (!Large || Large->GetWidth() != Wanted)
		Large = std::make_unique<FAuxRenderTarget>(Wanted, Wanted, TEXF_RGBA8);
	LargeLook = Look;
	bLarge = 1;
	return GuiPicture(Large.get());
}

void FAssetPictures::Forget(UObject* Mesh)
{
	const auto Known = ByMesh.find(Mesh);
	if (Known != ByMesh.end())
		Known->second->bReady = 0;
}

void FAssetPictures::Draw(USDLViewport* Window)
{
	guard(FAssetPictures::Draw);
	bWaiting = 0;
	if (NumFlushes != URenderDevice::NumFlushes)	// As after the change of the map.
		for (const auto& Picture : Small)
			Picture->bReady = 0;
	NumFlushes = URenderDevice::NumFlushes;
	const DOUBLE End = appSeconds() + TimePerFrame;
	UBOOL bFirst = 1;
	for (const auto& Picture : Small)
	{
		if (Picture->bReady || Picture->LastUse != Frame)
			continue;
		if (!bFirst && appSeconds() > End)
		{
			bWaiting = 1;
			break;
		}
		bFirst = 0;
		FMeshLook Look;
		Look.Mesh = Picture->Mesh;
		::Draw(Window, Picture->Target.get(), Look, FColor(24, 32, 32));
		Picture->bReady = 1;
		bWaiting = 1;			// It is seen in the next frame.
	}
	Labels.clear();
	if (bLarge && LargeLook.Mesh)
		::Draw(Window, Large.get(), LargeLook, FColor(20, 27, 27), &Labels);
	else if (bLarge)
		DrawFlat(Window, Large.get(), LargeLook, FColor(20, 27, 27));
	NumPasses = 0;
	if (bLarge && LargeLook.Skin)
	{
		Window->RI->PushState();
		Window->RI->SetMaterial(LargeLook.Skin, NULL, NULL, &NumPasses);
		Window->RI->PopState();
	}
	bLarge = 0;
	++Frame;
	unguard;
}
