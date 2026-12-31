// Values that a filmed scene keeps in variables of the scripts. Their order and size are those of the structs there.
#pragma once

// What the camera looks at (Object.ECamOrientation).
enum ECamOrientation
{
	CAMORIENT_None,
	CAMORIENT_LookAtActor,
	CAMORIENT_FacePath,
	CAMORIENT_Interpolate,
	CAMORIENT_Dolly,
	CAMORIENT_MAX,
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,4)
#endif

// MatObject.Orientation
struct ENGINE_API FOrientation
{
	BYTE		CamOrientation;
	AActor*		LookAt;
	FLOAT		EaseInTime;
	INT			bReversePitch, bReverseYaw, bReverseRoll;		// Turn the long way round.
	FVector		LookAtOffset;
	BITFIELD	bLookAtByTag:1 GCC_PACK(4);
	FName		LookAtTag;

	INT			MA;												// The number of the step that this belongs to.
	FLOAT		PctInStart, PctInEnd, PctInDuration;
	FRotator	StartingRotation;								// Of the camera, when this began.

	// Leaves out the variables that a template has filled already.
	FOrientation() : LookAt(NULL), EaseInTime(0), bReversePitch(0), bReverseYaw(0), bReverseRoll(0), MA(0)	{}
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

// SceneManager.Interpolator: goes from 0 to 1, faster and faster in the first half of the time and slower in the second.
class FEasing
{
public:
	FEasing() : bDone(1), Value(1.f), Remaining(0), Total(0)	{}

	void Start(FLOAT Seconds)
	{
		bDone = Seconds <= 0;
		Value = bDone ? 1.f : 0.f;
		Remaining = Total = Seconds;
	}
	void Tick(FLOAT Seconds)
	{
		if (bDone)
			return;
		Remaining -= Seconds;
		bDone = Remaining <= 0;
		const FLOAT Left = bDone ? 0.f : Remaining / Total;
		Value = Left > 0.5f ? 2.f * Square(1.f - Left) : 1.f - 2.f * Square(Left);
	}
	FLOAT GetValue() const	{ return Value; }

private:
	INT		bDone;
	FLOAT	Value, Remaining, Total;
	FLOAT	Unused[2];
};
typedef FEasing FInterpolator;

// Places along a cubic curve, evenly spread over its parameter. The curve goes from Points[0] to Points[3] and is drawn
// towards the two between. Returns the length of the way.
ENGINE_API FLOAT SampleCurve(const FVector* Points, INT Count, TArray<FVector>& Places);
