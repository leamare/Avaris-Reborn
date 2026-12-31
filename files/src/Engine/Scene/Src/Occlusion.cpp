// What is hidden behind something else.
#include "Engine.h"

FOcclusionTests GOcclusionTests;

namespace
{

// From -1 to 1 in each direction.
class FBoxVertices : public FVertexStream
{
public:
	INT GetRevision() override									{ return 1; }
	INT GetStride() override									{ return sizeof(FVector); }
	INT GetSize() override										{ return 8 * sizeof(FVector); }
	INT GetComponents(FVertexComponent* Components) override
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		return 1;
	}
	void GetStreamData(void* Dest) override
	{
		for (INT Corner = 0; Corner < 8; ++Corner)
			((FVector*)Dest)[Corner] = FVector(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f, Corner & 4 ? 1.f : -1.f);
	}
	void GetRawStreamData(void** Dest, INT) override			{ *Dest = NULL; }
};

const _WORD BoxTriangles[] =
{
	0, 2, 1, 1, 2, 3,	4, 5, 6, 5, 7, 6,	0, 1, 4, 1, 5, 4,
	2, 6, 3, 3, 6, 7,	0, 4, 2, 2, 4, 6,	1, 3, 5, 3, 7, 5
};

class FBoxIndices : public FIndexBuffer
{
public:
	INT GetRevision() override									{ return 1; }
	INT GetSize() override										{ return sizeof(BoxTriangles); }
	INT GetIndexSize() override									{ return sizeof(_WORD); }
	void GetContents(void* Data) override						{ appMemcpy(Data, BoxTriangles, sizeof(BoxTriangles)); }
};

}

/*-----------------------------------------------------------------------------
	What is known about an actor.
-----------------------------------------------------------------------------*/

FOcclusionState::FOcclusionState() : bTested(0), bByDrawing(0), HiddenIn(0), CountedIn(0)
{
	for (INT& Question : Questions)
		Question = INDEX_NONE;
}

FOcclusionState::~FOcclusionState()
{
	for (INT View = 0; View < MAX_VIEWS; ++View)
		if (Questions[View] != INDEX_NONE)
			GOcclusionTests.Questions[View](Questions[View]).Drawn = NULL;
}

/*-----------------------------------------------------------------------------
	Questions and answers.
-----------------------------------------------------------------------------*/

INT FOcclusionTests::FindView(FSceneNode* SceneNode)
{
	const INT View = SceneNode->CanUseHardwareOcclusion() ? SceneNode->Viewport->GetViewportIndex() : INDEX_NONE;
	return View < FOcclusionState::MAX_VIEWS ? View : INDEX_NONE;
}

INT FOcclusionTests::TakeQuery()
{
	const INT Query = NextQuery;
	NextQuery = (NextQuery + 1) % NUM_QUERIES;
	return Query;
}

void FOcclusionTests::AddQuestion(INT View, FDynamicActor* Drawn, INT Query)
{
	FOcclusionState& State = Drawn->Occlusion;
	if (State.Questions[View] != INDEX_NONE)
		return;
	FQuestion Question = {Drawn, &State, Query};
	State.Questions[View] = Questions[View].AddItem(Question);
}

void FOcclusionTests::ReadAnswers(FSceneNode* SceneNode)
{
	guard(FOcclusionTests::ReadAnswers);
	const INT View = FindView(SceneNode);
	if (View == INDEX_NONE)
		return;
	FUNC_CLOCK(Tests, GStats.DWORDStats(GEngineStats.STATS_HWOcclusion_OcclusionTestCycles));
	for (INT Index = 0; Index < Questions[View].Num(); ++Index)
	{
		const FQuestion& Question = Questions[View](Index);
		if (!Question.Drawn)
			continue;
		DWORD Pixels = 1;
		const UBOOL bAnswered = Question.Query != INDEX_NONE && SceneNode->Viewport->RI->GetOcclusionQueryResults(Question.Query, Pixels);
		const UBOOL bHidden = bAnswered && !Pixels;
		if (bHidden)
			Question.State->HiddenIn |= 1 << View;
		else
			Question.State->HiddenIn &= ~(1 << View);
		Question.State->Questions[View] = INDEX_NONE;
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_HWOcclusion_OcclusionTests));
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_HWOcclusion_OccludedObjects), bHidden);
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_HWOcclusion_WaitingTests), !bAnswered);
	}
	Questions[View].Reset();
	unguard;
}

void FOcclusionTests::Forget(UViewport* Viewport)
{
	const INT View = Viewport->GetViewportIndex();
	if (View < 0 || View >= FOcclusionState::MAX_VIEWS)
		return;
	for (INT Index = 0; Index < Questions[View].Num(); ++Index)
		if (Questions[View](Index).Drawn)
			Questions[View](Index).State->Questions[View] = INDEX_NONE;
	Questions[View].Empty();
}

UBOOL FOcclusionTests::IsHidden(FSceneNode* SceneNode, FDynamicActor* Drawn) const
{
	const INT View = FindView(SceneNode);
	return View != INDEX_NONE && Drawn->Occlusion.bTested && (Drawn->Occlusion.HiddenIn & (1 << View));
}

void FOcclusionTests::Ask(FSceneNode* SceneNode, FDynamicActor* Drawn)
{
	FOcclusionState& State = Drawn->Occlusion;
	// What shows up in the sky or in a mirror as well is not worth it.
	if (SceneNode->IsChildNode())
		State.bTested = 0;
	const INT View = FindView(SceneNode);
	if (View == INDEX_NONE)
		return;
	const BYTE Bit = 1 << View;
	State.CountedIn &= ~Bit;
	// From within the box nothing of it would be seen.
	if (!State.bTested || Drawn->BoundingBox.PointInBox(SceneNode->ViewOrigin, 64.f))
		State.HiddenIn &= ~Bit;
	else if (State.bByDrawing && !(State.HiddenIn & Bit))
		State.CountedIn |= Bit;
	else
		AddQuestion(View, Drawn, INDEX_NONE);
}

void FOcclusionTests::DrawBoxes(FSceneNode* SceneNode)
{
	guard(FOcclusionTests::DrawBoxes);
	const INT View = FindView(SceneNode);
	if (View == INDEX_NONE || !Questions[View].Num())
		return;
	FUNC_CLOCK(Tests, GStats.DWORDStats(GEngineStats.STATS_HWOcclusion_OcclusionTestCycles));

	static FBoxVertices Vertices;
	static FBoxIndices Indices;
	static FSolidColorTexture White(FColor(255, 255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, { Picture->SetTextureInterface(&White); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, Unseen,
	{
		Unseen->Material = Picture;
		Unseen->FrameBufferBlending = FB_Invisible;
		Unseen->ZTest = 1;
		Unseen->ZWrite = 0;
		Unseen->TwoSided = 1;
	});

	FRenderInterface* const RI = SceneNode->Viewport->RI;
	RI->PushState();
	RI->SetStencilOp(CF_Always, 1, 0xff, SO_Keep, SO_Keep, SO_Keep, 0xff);
	RI->EnableColorWrites(0);
	RI->EnableLighting(0, 0);
	RI->SetMaterial(Unseen);
	FVertexStream* Streams[] = {&Vertices};
	RI->SetVertexStreams(VS_FixedFunction, Streams, 1);
	RI->SetIndexBuffer(&Indices, 0);
	for (INT Index = 0; Index < Questions[View].Num(); ++Index)
	{
		FQuestion& Question = Questions[View](Index);
		if (!Question.Drawn || Question.Query != INDEX_NONE || !RI->BeginOcclusionQuery())
			continue;
		// A flat actor has a flat box in its own plane, and one with straight sides has them in the sides of its box.
		// The box has to be in front, or the actor hides itself.
		const FBox& Box = Question.Drawn->BoundingBox;
		RI->SetTransform(TT_LocalToWorld, FScaleMatrix(Box.GetExtent() + FVector(1.f, 1.f, 1.f)) * FTranslationMatrix(Box.GetCenter()));
		RI->DrawPrimitive(PT_TriangleList, 0, 12, 0, 7);
		const INT Query = TakeQuery();
		if (RI->EndOcclusionQuery(Query))
			Question.Query = Query;
	}
	RI->ResetStencilOp();
	RI->PopState();
	unguard;
}

FOcclusionTests::FCounting::FCounting(FSceneNode* InSceneNode, FDynamicActor* InDrawn)
:	SceneNode(InSceneNode), Drawn(InDrawn), View(INDEX_NONE)
{
	const INT ThisView = FindView(SceneNode);
	if (ThisView != INDEX_NONE && (Drawn->Occlusion.CountedIn & (1 << ThisView)) && SceneNode->Viewport->RI->BeginOcclusionQuery())
		View = ThisView;
}

FOcclusionTests::FCounting::~FCounting()
{
	if (View == INDEX_NONE)
		return;
	const INT Query = GOcclusionTests.TakeQuery();
	if (SceneNode->Viewport->RI->EndOcclusionQuery(Query))
		GOcclusionTests.AddQuestion(View, Drawn, Query);
}
