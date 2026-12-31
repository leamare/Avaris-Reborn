// What is hidden behind something else. The video card counts how much of an actor is seen in one picture, the next one
// goes by the answer.
#ifndef AVARIS_OCCLUSION_H
#define AVARIS_OCCLUSION_H

class FDynamicActor;
class FSceneNode;

// What is known about an actor, for each view on its own.
class ENGINE_API FOcclusionState
{
public:
	enum { MAX_VIEWS = 5 };			// four players and one picture over them

	UBOOL	bTested;				// Otherwise it always counts as seen.
	UBOOL	bByDrawing;				// While it is seen, its own pixels are counted instead of those of its box.

	FOcclusionState();
	~FOcclusionState();

private:
	friend class FOcclusionTests;

	BYTE	HiddenIn, CountedIn;	// a bit for each view
	INT		Questions[MAX_VIEWS];	// its place in the list of the view

	FOcclusionState(const FOcclusionState&);
	void operator=(const FOcclusionState&);
};

class ENGINE_API FOcclusionTests
{
public:
	FOcclusionTests() : NextQuery(0) {}

	// An answer that is not there yet counts as seen, so that nothing flickers.
	void ReadAnswers(FSceneNode* SceneNode);
	UBOOL IsHidden(FSceneNode* SceneNode, FDynamicActor* Drawn) const;
	// For everything within the view, hidden or not. Goes before its drawing.
	void Ask(FSceneNode* SceneNode, FDynamicActor* Drawn);
	// The boxes of what cannot be counted while it is drawn. Everything solid has to be there already.
	void DrawBoxes(FSceneNode* SceneNode);

	// The view does not wait for its answers any more.
	void Forget(UViewport* Viewport);

	// Around the drawing of an actor.
	class ENGINE_API FCounting
	{
	public:
		FCounting(FSceneNode* InSceneNode, FDynamicActor* InDrawn);
		~FCounting();
	private:
		FSceneNode* const		SceneNode;
		FDynamicActor* const	Drawn;
		INT						View;		// INDEX_NONE if nothing is counted
	};

private:
	friend class FOcclusionState;

	enum { NUM_QUERIES = 4096 };	// that the renderers have
	struct FQuestion
	{
		FDynamicActor*		Drawn;		// NULL if it is gone
		FOcclusionState*	State;
		INT					Query;		// INDEX_NONE before the box is drawn
	};
	TArray<FQuestion>	Questions[FOcclusionState::MAX_VIEWS];
	INT					NextQuery;

	static INT FindView(FSceneNode* SceneNode);
	void AddQuestion(INT View, FDynamicActor* Drawn, INT Query);
	INT TakeQuery();
};

extern ENGINE_API FOcclusionTests GOcclusionTests;

#endif
