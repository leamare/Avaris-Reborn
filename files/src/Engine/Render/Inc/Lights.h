// The light of an actor as it is now, and which of them a thing that moves gets.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_LIGHTS_H
#define AVARIS_LIGHTS_H

class FDynamicActor;
class FSceneNode;

class ENGINE_API FDynamicLight
{
public:
	AActor*		Actor;			// may be NULL
	INT			Revision;		// of the actor
	FPlane		Color;			// with the brightness of this moment
	FVector		Position, Direction;
	FLOAT		Radius;
	FLOAT		Alpha;			// how far it is faded in, for the thing that is drawn
	UBOOL		Dynamic;		// can change at any time
	UBOOL		Changed;		// since the light maps were made
	BYTE		LightEffect;

	FDynamicLight(AActor* InActor = NULL);
	~FDynamicLight();

	// Reads the settings of the actor again.
	void Update();

	// How bright a surface gets, without the colour.
	FLOAT SampleIntensity(const FVector& Place, const FVector& Normal) const;
	// Only what the distance leaves of it.
	FLOAT SampleLightAtten(const FSphere& Bounds) const;

	// The fall of brightness over the distance, both as parts of the radius.
	static FLOAT Falloff(FLOAT Part)			{ return 1.f + (2.f * Part - 3.f) * Part * Part; }

	// While lights are gathered from several lists: whether this one has not been met yet.
	static void StartGathering()				{ ++Gathering; }
	UBOOL MeetFirst()
	{
		const UBOOL First = LastGathering != Gathering;
		LastGathering = Gathering;
		return First;
	}

	// The things that have it in their list. It takes itself out there at its end.
	void AddUser(FDynamicActor* User)			{ Users.AddItem(User); }
	void RemoveUser(FDynamicActor* User);

private:
	TArray<FDynamicActor*>	Users;
	DWORD					LastGathering;
	static DWORD			Gathering;

	FDynamicLight(const FDynamicLight&);
	void operator=(const FDynamicLight&);
};

typedef TList<FDynamicLight*> FLightList;
typedef TPooledList<FLightList> FLightListPool;

inline FLightList* AddLightListEntry(FDynamicLight* Light, FLightList* Next = NULL)
{
	FLightList* const Entry = &FLightListPool::GetInstance(NULL)->Element;
	Entry->Element = Light;
	Entry->Next = Next;
	return Entry;
}
inline void DestroyLightList(FLightList* Entry)
{
	FLightListPool::ReturnInstance((FLightListPool*)Entry);
}

// The strongest lights near a thing. It keeps them from frame to frame, so that they fade when something comes in between.
class ENGINE_API FActorLighting
{
public:
	enum
	{
		MAX_LIGHTS		= 5,	// at a time
		MAX_CANDIDATES	= 8		// The next ones step in for those that are hidden.
	};

	FActorLighting() : NumCandidates(0), LastUpdate(0.) {}

	void Update(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, FDynamicLight* const* Lights, INT NumLights);
	FLightList* MakeList(FDynamicActor* Owner) const;

	// While it exists, the lights of the list are as strong as they are for this thing.
	class ENGINE_API FInUse
	{
	public:
		FInUse(const FActorLighting& Lighting, FLightList* InLights);
		~FInUse();
	private:
		FLightList* const Lights;
	};

private:
	struct FCandidate
	{
		FDynamicLight*	Light;
		DOUBLE			LastLook;		// when it was last checked whether something is in between
		UBOOL			Visible;
		FLOAT			Alpha;
	};
	FCandidate	Candidates[MAX_CANDIDATES];
	INT			NumCandidates;
	DOUBLE		LastUpdate;

	void Choose(const FSphere& Bounds, FDynamicLight* const* Lights, INT NumLights);
	void Look(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, DOUBLE Now);
	void Fade(DOUBLE Elapsed, UBOOL AtOnce);
	void Show(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds) const;
};

// Those of the lights that are to be used for a thing, the strongest first.
FLightList* GetRelevantLights(FSceneNode* SceneNode, FDynamicActor* Owner, const FSphere& Bounds, FDynamicLight** Lights, INT NumLights);

#endif
