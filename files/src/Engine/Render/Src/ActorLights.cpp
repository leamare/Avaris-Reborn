// Chooses the lights for a thing that is not lit by light maps: the strongest ones that nothing hides.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

namespace
{

const FLOAT LookInterval	= 0.17f;	// seconds between two looks at a light
const FLOAT FadeSpeed		= 2.1f;		// per second
const FLOAT LongUnseen		= 1.f;		// Then it need not fade.

// How much a light matters to a thing. The sun comes before all others.
FLOAT Strength(const FDynamicLight* Light, const FSphere& Bounds)
{
	const FLOAT Brightness = Light->Actor->LightBrightness;
	if (Light->LightEffect == LE_Sunlight)
		return 1.e6f + Brightness;
	return Brightness * (1.f - (Light->Position - Bounds).SizeSquared() / Square(Light->Radius + Bounds.W));
}

void PrintLine(UCanvas* Canvas, const TCHAR* Format, ...)
{
	TCHAR Text[1024];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	Canvas->Color = FColor(255, 255, 0);
	Canvas->CurX = 4;
	Canvas->WrappedPrintf(Canvas->MedFont, 0, TEXT("%s"), Text);
	Canvas->CurY -= 4;
}

}

// Whoever was a candidate before keeps what is known about it.
void FActorLighting::Choose(const FSphere& Bounds, FDynamicLight* const* Lights, INT NumLights)
{
	FCandidate Next[MAX_CANDIDATES];
	FLOAT Strengths[MAX_CANDIDATES];
	INT NumNext = 0;
	for (INT Index = 0; Index < NumLights; ++Index)
	{
		const FLOAT Own = Strength(Lights[Index], Bounds);
		if (Own <= 0.f || (NumNext == MAX_CANDIDATES && Own <= Strengths[NumNext - 1]))
			continue;

		INT Place = NumNext < MAX_CANDIDATES ? NumNext++ : NumNext - 1;
		for (; Place > 0 && Strengths[Place - 1] < Own; --Place)
		{
			Strengths[Place] = Strengths[Place - 1];
			Next[Place] = Next[Place - 1];
		}
		Strengths[Place] = Own;
		Next[Place] = {Lights[Index], 0., 0, 0.f};
	}

	for (INT Index = 0; Index < NumNext; ++Index)
		for (INT Old = 0; Old < NumCandidates; ++Old)
			if (Candidates[Old].Light == Next[Index].Light)
				Next[Index] = Candidates[Old];
	for (INT Index = 0; Index < NumNext; ++Index)
		Candidates[Index] = Next[Index];
	NumCandidates = NumNext;
}

// Checks now and then whether something stands between the lights and the thing.
void FActorLighting::Look(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, DOUBLE Now)
{
	AActor* const Actor = Owner->Actor;
	if (!Actor->bLightingVisibility)
	{
		for (INT Index = 0; Index < Min<INT>(NumCandidates, MAX_LIGHTS); ++Index)
		{
			Candidates[Index].Visible = 1;
			Candidates[Index].LastLook = Now;
		}
		return;
	}

	// Less often for things that are far away or when the machine is too slow.
	const FLOAT Interval = LookInterval / Clamp(Owner->DistanceLODFactor, 0.2f, 1.f) * (Actor->Level->bDropDetail ? 1.5f : 1.f);
	INT NumFound = 0;
	for (INT Index = 0; Index < NumCandidates && NumFound < MAX_LIGHTS; ++Index)
	{
		FCandidate& Candidate = Candidates[Index];
		if (Candidate.LastLook + Interval > Now)
			continue;
		const FVector Source = Candidate.Light->LightEffect == LE_Sunlight ? Bounds - Candidate.Light->Direction * 10000.f : Candidate.Light->Position;
		FCheckResult Hit;
		Candidate.Visible = SceneNode->Viewport->Actor->XLevel->SingleLineCheck(Hit, Actor, Source, Bounds,
			TRACE_ShadowCast | TRACE_World | TRACE_StopAtFirstHit);
		Candidate.LastLook = Now;
		NumFound += Candidate.Visible;
	}
}

// Those beyond the lights in use wait, so that they do not appear at full strength later.
void FActorLighting::Fade(DOUBLE Elapsed, UBOOL AtOnce)
{
	const FLOAT Step = FadeSpeed * (FLOAT)Elapsed;
	INT NumUsed = 0;
	for (INT Index = 0; Index < NumCandidates && (AtOnce || NumUsed < MAX_LIGHTS); ++Index)
	{
		FCandidate& Candidate = Candidates[Index];
		if (AtOnce)
			Candidate.Alpha = Candidate.Visible ? 1.f : 0.f;
		else if (!Candidate.Visible)
			Candidate.Alpha = Max(0.f, Candidate.Alpha - Step);
		else
			Candidate.Alpha = Candidate.Light->Dynamic ? 1.f : Min(1.f, Candidate.Alpha + Step);
		NumUsed += Candidate.Alpha > 0.f;
	}
}

void FActorLighting::Update(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, FDynamicLight* const* Lights, INT NumLights)
{
	const DOUBLE Now = SceneNode->Viewport->CurrentTime;
	const UBOOL Once = Owner->Actor->bSinglePassLighting;		// It is never lit again.

	Choose(Bounds, Lights, NumLights);
	Look(SceneNode, Owner, Bounds, Now);
	Fade(Now - LastUpdate, Once || Now >= LastUpdate + LongUnseen);
	LastUpdate = Now;
	if (Once)
		Owner->NeedsLightUpdate = 0;
	Show(SceneNode, Owner, Bounds);
}

FLightList* FActorLighting::MakeList(FDynamicActor* Owner) const
{
	FLightList* First = NULL;
	FLightList** End = &First;
	INT NumLights = 0;
	for (INT Index = 0; Index < NumCandidates && NumLights < MAX_LIGHTS; ++Index)
		if (Candidates[Index].Alpha > 0.f)
		{
			FDynamicLight* const Light = Candidates[Index].Light;
			Light->AddUser(Owner);
			*End = AddLightListEntry(Light);
			End = &(*End)->Next;
			++NumLights;
		}
	return First;
}

FActorLighting::FInUse::FInUse(const FActorLighting& Lighting, FLightList* InLights) : Lights(InLights)
{
	for (FLightList* Entry = Lights; Entry; Entry = Entry->Next)
		for (INT Index = 0; Index < Lighting.NumCandidates; ++Index)
			if (Lighting.Candidates[Index].Light == Entry->Element)
				Entry->Element->Alpha = Lighting.Candidates[Index].Alpha;
}

FActorLighting::FInUse::~FInUse()
{
	for (FLightList* Entry = Lights; Entry; Entry = Entry->Next)
		Entry->Element->Alpha = 1.f;
}

// Lines to the lights and their names, for those who look for the reason of a wrong light.
void FActorLighting::Show(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds) const
{
	UViewport* const Viewport = SceneNode->Viewport;
	AActor* const Actor = Owner->Actor;

	if (Viewport->Actor->GetLevel()->Engine->bShowLightStats && Actor->IsDTMesh() && Viewport->Canvas && Viewport->LodSceneNode == SceneNode)
	{
		UCanvas* const Canvas = Viewport->Canvas;
		Canvas->CurY += 86;
		PrintLine(Canvas, TEXT(" Lighting - actor:%s sphere:%3.2f,%3.2f,%3.2f,%3.2f time:%3.2f"), Actor->GetName(),
			Bounds.X, Bounds.Y, Bounds.Z, Bounds.W, Viewport->CurrentTime);
		Canvas->CurY += 3;
		for (INT Index = 0; Index < NumCandidates; ++Index)
		{
			const FCandidate& Candidate = Candidates[Index];
			const FPlane& Color = Candidate.Light->Color;
			PrintLine(Canvas, TEXT("(%s) Col %1.1f %1.1f %1.1f %1.1f] v=%u"), Candidate.Light->Actor->GetName(),
				Color.X, Color.Y, Color.Z, Candidate.Alpha, Candidate.Visible);
		}
	}

	if (Viewport->Actor->RendMap == REN_LightingOnly && Actor->IsAPawn())
	{
		FLineBatcher Lines(Viewport->RI);
		INT NumLights = 0;
		for (INT Index = 0; Index < NumCandidates && NumLights < MAX_LIGHTS; ++Index)
		{
			const FDynamicLight* const Light = Candidates[Index].Light;
			if (Candidates[Index].Alpha == 0.f || Light->LightEffect == LE_Ambient)
				continue;
			const FVector Source = Light->LightEffect == LE_Sunlight ? Bounds - Light->Direction * 10000.f : Light->Position;
			Lines.DrawLine(Bounds, Source, Light->Color * Candidates[Index].Alpha);
			++NumLights;
		}
	}
}

FLightList* GetRelevantLights(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, FDynamicLight** Lights, INT NumLights)
{
	guard(GetRelevantLights);
	FUNC_CLOCK(MeshLightCycles, GStats.DWORDStats(GEngineStats.STATS_Visibility_MeshLightCycles));

	Owner->Lighting.Update(SceneNode, Owner, Bounds, Lights, NumLights);
	return Owner->Lighting.MakeList(Owner);
	unguardf((TEXT("(%s)"), Owner->Actor->GetName()));
}
