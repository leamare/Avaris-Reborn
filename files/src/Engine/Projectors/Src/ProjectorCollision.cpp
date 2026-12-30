// Collision with the volume that a projector lights.
#include "Engine.h"

IMPLEMENT_CLASS(UProjectorPrimitive);

UProjectorPrimitive* UProjectorPrimitive::Shared = NULL;

UProjectorPrimitive* UProjectorPrimitive::GetStaticInstance()
{
	if (!Shared)
		Shared = ConstructObject<UProjectorPrimitive>(StaticClass());
	return Shared;
}

void UProjectorPrimitive::Destroy()
{
	if (Shared == this)
		Shared = NULL;
	Super::Destroy();
}

FBox UProjectorPrimitive::GetCollisionBoundingBox(const AActor* Owner) const
{
	return static_cast<const AProjector*>(Owner)->Box;
}

// The sides of the volume and of the box around it, all looking inwards, moved out by the extent of what is checked.
// The box cuts off the sharp edges that the sides get by that.
static void GetSides(const AProjector& Projector, const FVector& Extent, FPlane (&Sides)[12])
{
	for (INT Side = 0; Side < 6; ++Side)
	{
		Sides[Side] = Projector.FrustumPlanes[Side];
		Sides[Side].W -= FBoxPushOut(Sides[Side], Extent);
	}
	FVector Min = Projector.Box.Min - Extent, Max = Projector.Box.Max + Extent;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		FVector Inwards(0, 0, 0);
		Inwards[Axis] = 1;
		Sides[6 + 2 * Axis] = FPlane(Inwards, Min[Axis]);
		Sides[7 + 2 * Axis] = FPlane(-Inwards, -Max[Axis]);
	}
}

UBOOL UProjectorPrimitive::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UProjectorPrimitive::PointCheck);

	const AProjector* Projector = Cast<AProjector>(Owner);
	if (!Projector)
		return 1;

	FPlane Sides[12];
	GetSides(*Projector, Extent, Sides);
	for (const FPlane& Side : Sides)
		if (Side.PlaneDot(Location) < 0.f)
			return 1;

	Result.Actor = Owner;
	Result.Normal = Projector->Rotation.Vector();
	Result.Location = Location;
	return 0;

	unguard;
}

UBOOL UProjectorPrimitive::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UProjectorPrimitive::LineCheck);

	const AProjector* Projector = Cast<AProjector>(Owner);
	if (!Projector)
		return 1;

	const FVector Way = End - Start, Direction = Way.SafeNormal();
	const FLOAT Length = Way.Size();
	FPlane Sides[12];
	GetSides(*Projector, Extent, Sides);

	// Cut the line by one side after the other. What is left between Enter and Leave is inside of all.
	FLOAT Enter = -FLT_MAX, Leave = Length;
	FVector Normal = -Direction;
	for (const FPlane& Side : Sides)
	{
		const FLOAT Depth = Side.PlaneDot(Start), Speed = Side | Direction;
		if (Speed == 0.f)
		{
			if (Depth < 0.f)
				return 1;
			continue;
		}
		const FLOAT Crossing = -Depth / Speed;
		if (Speed > 0.f)
		{
			if (Crossing > Enter)
			{
				Enter = Crossing;
				if (Enter >= 0.f)
					Normal = -FVector(Side);
			}
		}
		else
			Leave = Min(Leave, Crossing);
	}
	if (Leave < 0.f || Enter > Leave)
		return 1;

	// Who starts inside is hit at once.
	Result.Time = Enter >= 0.f && Length > 0.f ? Enter / Length : 0.f;
	Result.Location = Start + Result.Time * Way;
	Result.Normal = Normal;
	Result.Actor = Owner;
	Result.Primitive = NULL;
	return 0;

	unguard;
}
