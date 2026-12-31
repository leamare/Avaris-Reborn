// Actors as cylinders.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UPrimitive);

static FVector Flat(const FVector& V)
{
	return FVector(V.X, V.Y, 0.f);
}

void UPrimitive::Serialize(FArchive& Ar)
{
	guard(UPrimitive::Serialize);
	Super::Serialize(Ar);
	Ar << BoundingBox << BoundingSphere;
	unguard;
}

/*-----------------------------------------------------------------------------
	Size.
-----------------------------------------------------------------------------*/

UBOOL UPrimitive::UseCylinderCollision(const AActor* Owner)
{
	return 1;
}

FBox UPrimitive::GetCollisionBoundingBox(const AActor* Owner) const
{
	guard(UPrimitive::GetCollisionBoundingBox);
	if (!Owner)
		return BoundingBox;
	AActor* const Actor = const_cast<AActor*>(Owner);
	const FVector Extent = (Actor->bUseExtendedCollision ? Actor->GetExtendedCylinder() : Actor->GetCylinderExtent()) + FVector(1, 1, 1);
	return FBox(Actor->Location - Extent, Actor->Location + Extent);
	unguard;
}

FBox UPrimitive::GetRenderBoundingBox(const AActor* Owner)
{
	guard(UPrimitive::GetRenderBoundingBox);
	if (!Owner)
		return BoundingBox;
	const FVector Extent = const_cast<AActor*>(Owner)->GetCylinderExtent() + FVector(1, 1, 1);
	return FBox(-Extent, Extent);
	unguard;
}

FSphere UPrimitive::GetRenderBoundingSphere(const AActor* Owner)
{
	guard(UPrimitive::GetRenderBoundingSphere);
	if (!Owner)
		return BoundingSphere;
	return FSphere(FVector(0, 0, 0), appSqrt(Square(Owner->CollisionRadius) + Square(Owner->CollisionHeight)));
	unguard;
}

FVector UPrimitive::GetEncroachExtent(AActor* Owner)
{
	return Owner->GetCylinderExtent();
}

FVector UPrimitive::GetEncroachCenter(AActor* Owner)
{
	return Owner->Location;
}

/*-----------------------------------------------------------------------------
	Checks.
-----------------------------------------------------------------------------*/

// The box counts as a cylinder too.
UBOOL UPrimitive::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UPrimitive::PointCheck);
	if (!Owner)
		return 1;
	const FVector Away = Location - Owner->Location;
	if (!(Square(Away.Z) < Square(Owner->CollisionHeight + Extent.Z)) || !(Away.SizeSquared2D() < Square(Owner->CollisionRadius + Extent.X)))
		return 1;

	Result.Actor = Owner;
	Result.Normal = Away.SafeNormal();
	if (Abs(Result.Normal.Z) > 0.5f)
		Result.Location = FVector(Location.X, Location.Y, Owner->Location.Z - Extent.Z);
	else
		Result.Location = Owner->Location - Extent.X * Flat(Result.Normal).SafeNormal() + FVector(0, 0, Location.Z);
	return 0;
	unguard;
}

// The box counts as a cylinder. A line against both together is one against a single larger cylinder.
UBOOL UPrimitive::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UPrimitive::LineCheck);
	Result.Time = 1.f;
	if (!Owner)
		return 1;

	// Weapons and bullets can find an actor larger than it is for others.
	FVector Center = Owner->Location;
	FVector Size;
	if ((TraceFlags & TRACE_Weapon) && Owner->IsAPawn())
		Size = ((APawn*)Owner)->GetWeaponExtent(&Center);
	else
		Size = Owner->GetCylinderExtent();
	if (Owner->bUseExtendedCollision && (TraceFlags & TRACE_BulletTrace))
		Size = Owner->GetExtendedCylinder();
	Size = Extent + Size;

	const FVector Low = Center - Size;
	const FVector High = Center + Size;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		const FLOAT From = Start.Component(Axis);
		const FLOAT To = End.Component(Axis);
		if ((From > High.Component(Axis) && To > High.Component(Axis)) || (From < Low.Component(Axis) && To < Low.Component(Axis)))
			return 1;
	}

	// The part of the line between the top and the bottom.
	const FVector Way = End - Start;
	FLOAT Enter = 0.f;
	FLOAT Leave = 1.f;
	const FLOAT ToTop = (High.Z - Start.Z) / Way.Z;
	const FLOAT ToBottom = (Low.Z - Start.Z) / Way.Z;
	if (Start.Z > High.Z && End.Z < High.Z && ToTop > Enter)
	{
		Enter = ToTop;
		Result.Normal = FVector(0, 0, 1);
	}
	else if (Start.Z < High.Z && End.Z > High.Z)
		Leave = Min(Leave, ToTop);
	if (Start.Z < Low.Z && End.Z > Low.Z && ToBottom > Enter)
	{
		Enter = ToBottom;
		Result.Normal = FVector(0, 0, -1);
	}
	else if (Start.Z > Low.Z && End.Z < Low.Z)
		Leave = Min(Leave, ToBottom);
	if (Enter >= Leave)
		return 1;

	// Seen from above: |Away + Way * Time| = Radius.
	const FVector Away = Start - Center;
	const FLOAT A = Way.SizeSquared2D();
	const FLOAT B = 2.f * (Away.X * Way.X + Away.Y * Way.Y);
	const FLOAT C = Away.SizeSquared2D() - Square(Size.X);
	const FLOAT Discriminant = B * B - 4.f * A * C;

	// What is inside already can only move out.
	if (C < 1.f && Start.Z > Low.Z && Start.Z < High.Z)
	{
		if (!((Flat(Way) | Away) < -0.1f))
			return 1;
		Result.Time = 0.f;
		Result.Location = Start;
		Result.Normal = Flat(Away).SafeNormal();
		Result.Actor = Owner;
		Result.Primitive = NULL;
		Result.Material = Owner->Skins.Num() ? Owner->Skins(0) : NULL;
		return 0;
	}
	if (Discriminant < 0.f)
		return 1;
	if (A < Square(0.0001f))		// Straight up or down.
	{
		if (C > 0.f)
			return 1;
	}
	else
	{
		const FLOAT Root = appSqrt(Discriminant);
		const FLOAT Half = 0.5f / A;
		const FLOAT ToSide = -(Root + B) * Half;
		Leave = Min(Leave, (Root - B) * Half);
		if (ToSide > Enter)
		{
			Enter = ToSide;
			Result.Normal = Flat(Start + Way * Enter - Center);
			Result.Normal.Normalize();
		}
		if (Enter >= Leave)
			return 1;
	}

	Result.Time = Clamp(Enter - 0.001f, 0.f, 1.f);
	Result.Location = Start + Way * Result.Time;
	Result.Actor = Owner;
	Result.Primitive = NULL;
	return 0;
	unguard;
}
