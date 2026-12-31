// What was drawn at the point where somebody clicked. While a view is drawn for this, everything that can be clicked
// is put on a stack before it is drawn.
#pragma once

struct ENGINE_API FHitCause
{
	class FHitObserver*	Observer;
	UViewport*			Viewport;
	DWORD				Buttons;
	FLOAT				MouseX, MouseY;

	FHitCause(FHitObserver* InObserver, UViewport* InViewport, DWORD InButtons, FLOAT InMouseX, FLOAT InMouseY)
		: Observer(InObserver), Viewport(InViewport), Buttons(InButtons), MouseX(InMouseX), MouseY(InMouseY) {}
};

// Who wants to know about a click.
class ENGINE_API FHitObserver
{
public:
	virtual void Click(const FHitCause& Cause, const struct HHitProxy& Hit) {}
};

struct ENGINE_API HHitProxy
{
	union
	{
		mutable INT	Size;		// While it is on the stack,
		HHitProxy*	Parent;		// and in the end what was under it there.
	};
	FColor HitColor;

	virtual const TCHAR* GetName() const				{ return TEXT("HHitProxy"); }
	virtual UBOOL IsA(const TCHAR* Name) const			{ return !appStricmp(TEXT("HHitProxy"), Name); }
	virtual void Click(const FHitCause& Cause)			{ Cause.Observer->Click(Cause, *this); }
	virtual AActor* GetActor()							{ return NULL; }
};

#define DECLARE_HIT_PROXY(cls, parent) \
	const TCHAR* GetName() const						{ return TEXT(#cls); } \
	UBOOL IsA(const TCHAR* Name) const					{ return !appStricmp(TEXT(#cls), Name) || parent::IsA(Name); }

#define PUSH_HIT(Viewport, Proxy)	if ((Viewport)->HitTesting) (Viewport)->PushHit(Proxy, sizeof(Proxy));
#define POP_HIT(Viewport)			if ((Viewport)->HitTesting) (Viewport)->PopHit(0);
#define POP_HIT_FORCE(Viewport)		if ((Viewport)->HitTesting) (Viewport)->PopHit(1);
