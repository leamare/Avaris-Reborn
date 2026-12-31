// The glare around lights.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "Coronas.h"
#include "SceneParts.h"

FCoronas GCoronas;

namespace
{

// In the distance the glare is as large as nearby.
const FLOAT SizePerDistance = 0.512f;

// The full colour of a hue, without the brightness that FGetHSV gives it.
FVector GetHueColor(BYTE Hue)
{
	const FLOAT Part = Hue / 85.f;
	if (Part <= 1.f)
		return FVector(1.f - Part, Part, 0.f);
	if (Part <= 2.f)
		return FVector(0.f, 2.f - Part, Part - 1.f);
	return FVector(Part - 2.f, 0.f, 3.f - Part);
}

}

void FCoronas::Reset()
{
	NumCoronas = NextReplaced = 0;
}

void FCoronas::Add(UViewport* Viewport, AActor* Light)
{
	for (INT Index = 0; Index < NumCoronas; ++Index)
		if (Coronas[Index].Light == Light && Coronas[Index].Viewport == Viewport)
		{
			Coronas[Index].bInView = 1;
			return;
		}
	INT Place = NumCoronas;
	if (NumCoronas < MAX_CORONAS)
		++NumCoronas;
	else
	{
		Place = NextReplaced;
		NextReplaced = (NextReplaced + 1) % MAX_CORONAS;
	}
	const FCorona New = {Viewport, Light, Light->GetLevel()->GetActorIndex(Light), 1, 0., 0., 1, 1.f};
	Coronas[Place] = New;
}

UBOOL FCoronas::Exists(const ULevel* Level, const FCorona& Corona)
{
	return Level->Actors.IsValidIndex(Corona.iActor) && Level->Actors(Corona.iActor) == Corona.Light && !Corona.Light->bDeleteMe
		&& Corona.Light->bCorona && Corona.Light->Skins.Num() && Corona.Light->Skins(0) && Corona.Light->Skins(0)->IsA(UTexture::StaticClass());
}

void FCoronas::Update(FLevelSceneNode* SceneNode, FCorona& Corona, DOUBLE Now)
{
	guard(FCoronas::Update);
	// The faster the more it has faded. After a tenth of a second nothing is left.
	const DOUBLE Speed = 12.;
	const FLOAT Growth = appExp(Speed * Min(Now - Corona.LastDrawn, 1.));
	Corona.Faded = Min(1.f, Corona.Faded * Growth + (Growth - 1.f) * (FLOAT)(8. / Speed));
	Corona.LastDrawn = Now;

	// One that is not seen may come back at any time, the others are checked now and then.
	if (!Corona.bInView)
		Corona.bHidden = 1;
	else if (Corona.Faded >= 1.f || Now - Corona.LastLook >= appFrand() * 0.5f + 0.5f)
	{
		FUNC_CLOCK(Look, GStats.DWORDStats(GEngineStats.STATS_Corona_CollisionCycles));
		FCheckResult Hit;
		Corona.bHidden = !SceneNode->Level->SingleLineCheck(Hit, SceneNode->Viewport->Actor->bBehindView ? NULL : SceneNode->ViewActor,
			Corona.Light->Location, SceneNode->ViewOrigin, TRACE_Corona | TRACE_World | TRACE_StopAtFirstHit);
		Corona.LastLook = Now;
	}
	if (!Corona.bHidden)
		Corona.Faded = 0.f;
	Corona.bInView = 0;
	unguard;
}

void FCoronas::Draw(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	guard(FCoronas::Draw);
	FUNC_CLOCK(Drawing, GStats.DWORDStats(GEngineStats.STATS_Stats_CoronaRenderCycles));
	RI->SetDistanceFog(0, 0, 0, 0);
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	for (INT Index = 0; Index < NumCoronas; )
	{
		FCorona& Corona = Coronas[Index];
		if (Corona.Viewport == SceneNode->Viewport)
		{
			const UBOOL bLast = !Corona.bInView;
			if (Exists(SceneNode->Level, Corona))
				Update(SceneNode, Corona, SceneNode->Viewport->CurrentTime);
			else
				Corona.Faded = 1.f;
			if (Corona.Faded < 1.f)
				DrawOne(SceneNode, Corona, RI);
			else if (bLast || !Exists(SceneNode->Level, Corona))
			{
				Corona = Coronas[--NumCoronas];
				continue;
			}
		}
		++Index;
	}
	unguard;
}

void FCoronas::DrawOne(FLevelSceneNode* SceneNode, const FCorona& Corona, FRenderInterface* RI)
{
	AActor* const Actor = Corona.Light;
	const ALight* const Light = Cast<ALight>(Actor);
	UTexture* const Texture = (UTexture*)Actor->Skins(0);

	const FVector Hue = GetHueColor(Actor->LightHue);
	FVector Color = (Hue + (FVector(1.f, 1.f, 1.f) - Hue) * (Actor->LightSaturation / 255.f)) * (1.f - Corona.Faded);
	const FLOAT Distance = Clamp(FDist(SceneNode->ViewOrigin, Actor->Location), 10.f, 10000.f);

	FVector Right = SceneNode->CameraX.SafeNormal(), Down = -SceneNode->CameraY.SafeNormal();
	const FVector Ahead = (Right ^ Down).SafeNormal();
	if (Actor->DrawScale3D.X != Actor->DrawScale3D.Y && Actor->DrawScale3D.Z > 0.f)
	{
		// A long one, like that of a tube, lies in the world. It is weaker from its ends.
		const FCoords Axes = GMath.UnitCoords / Actor->Rotation;
		Right = Axes.XAxis;
		Down = Axes.YAxis;
		Color *= appSqrt(Max(0.f, 1.f - Abs(Ahead | Right)) * Max(0.f, 1.f - Abs(Ahead | Down)));
	}
	else if (Light && (Light->CoronaRotation || Light->CoronaRotationOffset))
	{
		// It turns when the player comes nearer.
		const FLOAT Angle = Light->CoronaRotation * 16.384f * Distance + Light->CoronaRotationOffset;
		Right = Right.RotateAngleAxis(Angle, Ahead);
		Down = Down.RotateAngleAxis(Angle, Ahead);
	}
	const auto GetSize = [&](FLOAT Scale)
	{
		const FLOAT Size = Actor->DrawScale * Scale * Distance * SizePerDistance;
		return Light ? Clamp(Size, Light->MinCoronaSize, Light->MaxCoronaSize) : Size;
	};
	FColor Shade(FPlane(Color, 1.f));
	Shade.A = 255;
	FSpriteCorners Corners(Actor->Location, Right * GetSize(Actor->DrawScale3D.X), Down * GetSize(Actor->DrawScale3D.Y), Shade);

	DECLARE_STATIC_UOBJECT(UFinalBlend, Glare,
	{
		Glare->TwoSided = 1;
		Glare->FrameBufferBlending = FB_Translucent;
		Glare->ZWrite = 0;
		Glare->ZTest = 0;
		Glare->AlphaRef = 0;
	});
	Glare->Material = Texture;
	Glare->AlphaTest = Texture->bAlphaTexture;
	PUSH_HIT(SceneNode->Viewport, HActor(Actor));
	RI->EnableLighting(0, 1);
	Corners.Draw(RI, Light && Light->UseOwnFinalBlend ? (UMaterial*)Texture : Glare);
	POP_HIT(SceneNode->Viewport);
}
