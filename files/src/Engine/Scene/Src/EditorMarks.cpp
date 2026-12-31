// What the views of the editor show beside the actors themselves.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

namespace
{

FColor GetMarkColor(const AActor* Actor)
{
	return Actor->bSelected ? FColor(128, 230, 128) : FColor(255, 255, 255);
}

// Lines to all actors with this tag.
void ConnectWithTag(AActor* Actor, FName Tag, FColor Color, FRenderInterface* RI, UBOOL bThroughWalls)
{
	if (Tag == NAME_None || Actor->IsHiddenEd())
		return;
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI, !bThroughWalls);
	const TArray<AActor*>& Actors = Actor->XLevel->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && Actors(Index)->Tag == Tag)
			Lines.DrawLine(Actor->Location, Actors(Index)->Location, Color);
}

void DrawArrow(const AActor* Actor, const FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher(RI).DrawDirectionalArrow(Actor->Location, Actor->Rotation, SceneNode->Viewport->GetOuterUClient()->Engine->C_ActorArrow, Actor->DrawScale);
}

// Its class, event and tag, beside the picture.
void DrawNames(const AActor* Actor, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	UViewport* const Viewport = SceneNode->Viewport;
	UCanvas* const Canvas = Viewport->Canvas;
	const FVector Edge = Actor->DrawScale3D * (Actor->Texture->MaterialUSize() * Actor->DrawScale / 2.f);
	const FPlane Screen = SceneNode->Project(Actor->Location + FVector(Edge.X, -Edge.Y, Edge.Z));
	const FVector Place = FCanvasUtil(&Viewport->RenderTarget, RI).ScreenToCanvas.TransformFVector(Screen);

	const FLOAT OldX = Canvas->OrgX, OldY = Canvas->OrgY, OldWidth = Canvas->ClipX, OldHeight = Canvas->ClipY;
	FLOAT Width, Height;
	Canvas->WrappedStrLenf(Canvas->SmallFont, Width, Height, TEXT("M"));
	Canvas->Color = GetMarkColor(Actor);
	const FString Texts[] = {Actor->GetClass()->GetName(), FString::Printf(TEXT("E:%s"), *Actor->Event), FString::Printf(TEXT("T:%s"), *Actor->Tag)};
	for (INT Index = 0; Index < ARRAY_COUNT(Texts); ++Index)
	{
		Canvas->SetClip(Place.X, Place.Y + Height * Index, Viewport->SizeX - Place.X, Viewport->SizeY - Place.Y);
		Canvas->WrappedPrintf(Canvas->SmallFont, 0, TEXT("%s"), *Texts[Index]);
	}
	Canvas->SetClip(OldX, OldY, OldWidth, OldHeight);
}

// The same small picture for each, however far away.
void DrawIcon(const AActor* Actor, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	UTexture* const Icon = Cast<UTexture>(UObject::StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("Engine.S_Actor")));
	if (!Icon)
		return;
	FCanvasUtil Tiles(&SceneNode->Viewport->RenderTarget, RI);
	const FVector Place = Tiles.ScreenToCanvas.TransformFVector(SceneNode->Project(Actor->Location));
	const FLOAT X = Icon->USize / 2, Y = Icon->VSize / 2;
	Tiles.DrawTile(Place.X - X, Place.Y - Y, Place.X + X, Place.Y + Y, 0, 0, Icon->UClamp, Icon->VClamp, Place.Z, Icon, GetMarkColor(Actor));
}

}

void AActor::RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(AActor::RenderEditorInfo);
	const DWORD ShowFlags = SceneNode->Viewport->Actor->ShowFlags;
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	if (bSelected)
		RenderEditorSelected(SceneNode, RI, FDA);
	if ((ShowFlags & SHOW_ActorInfo) && DrawType == DT_Sprite && Texture)
		DrawNames(this, SceneNode, RI);
	if (ShowFlags & SHOW_ActorIcons)
		DrawIcon(this, SceneNode, RI);
	unguard;
}

// The sizes are drawn for all actors, see FDynamicActor.
void AActor::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(AActor::RenderEditorSelected);
	if (bDirectional)
		DrawArrow(this, SceneNode, RI);
	if (SceneNode->Viewport->Actor->ShowFlags & SHOW_EventLines)
		ConnectWithTag(this, Event, SceneNode->Viewport->GetOuterUClient()->Engine->C_ActorArrow, RI, 0);
	unguard;
}

void ACamera::RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(ACamera::RenderEditorInfo);
	Super::RenderEditorInfo(SceneNode, RI, FDA);
	if (SceneNode->Viewport->IsOrtho())
		DrawArrow(this, SceneNode, RI);
	unguard;
}

void ACamera::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{}

void APawn::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(APawn::RenderEditorSelected);
	Super::RenderEditorSelected(SceneNode, RI, FDA);
	ConnectWithTag(this, AIScriptTag, FColor(0, 0, 255), RI, 1);
	unguard;
}

// What the camera of a cutscene will see from here.
void AInterpolationPoint::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(AInterpolationPoint::RenderEditorSelected);
	const FCoords Axes = GMath.UnitCoords / Rotation;
	const FColor White(255, 255, 255);
	const auto GetCorner = [&](INT Index, FLOAT Distance, FLOAT Size)
	{
		const FVector Side = (Index == 1 || Index == 2 ? Axes.YAxis : -Axes.YAxis) + (Index >= 2 ? -Axes.ZAxis : Axes.ZAxis);
		return Location + Axes.XAxis * Distance + Side.SafeNormal() * Size;
	};
	{
		FLineBatcher Lines(RI);
		for (INT Index = 0; Index < 4; ++Index)
		{
			const INT Next = (Index + 1) & 3;
			const FVector Near = GetCorner(Index, 24.f, 32.f), Far = GetCorner(Index, 128.f, 64.f);
			Lines.DrawLine(Near, GetCorner(Next, 24.f, 32.f), White);
			Lines.DrawLine(Far, GetCorner(Next, 128.f, 64.f), White);
			Lines.DrawLine(Near, Far, White);
		}
	}
	Super::RenderEditorSelected(SceneNode, RI, FDA);
	unguard;
}

// The way of someone who is thrown by it.
void AJumpPad::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	guard(AJumpPad::RenderEditorSelected);
	if (!PathList.Num() || !PathList(0) || !PathList(0)->End)
		return;
	const FLOAT Step = 0.03f, Ground = PathList(0)->End->Location.Z;
	const INT MaxSteps = 2000;		// Without gravity it would go on for ever.
	FLineBatcher Lines(RI, 0);
	FVector Velocity = JumpVelocity, Place = Location;
	for (INT Index = 0; Index < MaxSteps && (Velocity.Z > 0.f || Place.Z > Ground); ++Index)
	{
		const FVector Next = Place + Velocity * Step;
		Lines.DrawLine(Next, Place, FColor(255, 64, 255));
		Velocity += GetGravity() * Step;
		Place = Next;
	}
	unguard;
}
