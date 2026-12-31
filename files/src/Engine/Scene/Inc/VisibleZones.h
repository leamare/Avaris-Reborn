// What can be seen of each zone: through which openings, and what is in the way.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_VISIBLEZONES_H
#define AVARIS_VISIBLEZONES_H

// Some things of one picture. They live in GSceneMem and are never destroyed.
template <class T> class TSceneList
{
public:
	struct FItem
	{
		T		Element;
		FItem*	Next;
	};
	struct FIterator
	{
		FItem*	Item;
		T& operator*() const						{ return Item->Element; }
		void operator++()							{ Item = Item->Next; }
		bool operator!=(const FIterator& Other) const	{ return Item != Other.Item; }
	};

	TSceneList() : First(NULL), Last(&First), Count(0) {}

	void Add(const T& Element)						{ Insert(Last, Element); }
	// Before what the link points to.
	void Insert(FItem** Link, const T& Element)
	{
		FItem* const Item = New<FItem>(GSceneMem);
		Item->Element = Element;
		Item->Next = *Link;
		*Link = Item;
		if (!Item->Next)
			Last = &Item->Next;
		++Count;
	}
	FItem** GetFirst()								{ return &First; }
	INT Num() const									{ return Count; }

	FIterator begin() const							{ return FIterator{First}; }
	FIterator end() const							{ return FIterator{NULL}; }

private:
	FItem*	First;
	FItem**	Last;		// the link that a new one is hung on
	INT		Count;

	TSceneList(const TSceneList&);
	void operator=(const TSceneList&);
};

class ENGINE_API FVisibleZone : public FVisibilityInterface
{
public:
	TSceneList<const FConvexVolume*>	Openings, Blockers;

	// Something in an opening is seen, unless it is completely behind something else.
	virtual UBOOL Visible(const FBox& Box);
	virtual UBOOL Visible(const FSphere& Sphere);

	void AddBlocker(const FConvexVolume* Volume);
};

// The volume behind something, away from the eye, in GSceneMem. NULL if there is none: the eye is inside, or sees the
// shape from its edge.
ENGINE_API FConvexVolume* VolumeBehind(const FVector& Eye, const FPoly& Shape);
ENGINE_API FConvexVolume* VolumeBehind(const FVector& Eye, const UConvexVolume& Shape, const FMatrix& LocalToWorld);

#endif
