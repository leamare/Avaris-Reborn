// Moves, turns and stretches textures on their surfaces.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UTexModifier);
IMPLEMENT_CLASS(UTexCoordSource);
IMPLEMENT_CLASS(UTexEnvMap);
IMPLEMENT_CLASS(UTexMatrix);
IMPLEMENT_CLASS(UTexOscillator);
IMPLEMENT_CLASS(UTexOscillatorTriggered);
IMPLEMENT_CLASS(UTexPanner);
IMPLEMENT_CLASS(UTexPannerTriggered);
IMPLEMENT_CLASS(UTexRotator);
IMPLEMENT_CLASS(UTexScaler);

namespace
{

FLOAT Fraction(FLOAT Value)
{
	return Value - appFloor(Value);
}

// The coordinates (u, v, 1) times this matrix.
FMatrix Shift(FLOAT U, FLOAT V)
{
	return FMatrix(FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(U, V, 1, 0), FPlane(0, 0, 0, 1));
}

// Pixels as a part of the texture.
FLOAT OfSize(FLOAT Pixels, INT Size)
{
	return Size ? Pixels / Size : 0.f;
}

// The same change with another point as the center.
FMatrix Around(const FMatrix& Change, UTexModifier* Modifier, FLOAT UOffset, FLOAT VOffset)
{
	if (UOffset == 0.f && VOffset == 0.f)
		return Change;
	const FLOAT U = OfSize(UOffset, Modifier->MaterialUSize()), V = OfSize(VOffset, Modifier->MaterialVSize());
	return Shift(-U, -V) * Change * Shift(U, V);
}

// The time for a movement that a trigger starts. It runs once, forwards or back to its start.
FLOAT TriggeredTimeOf(FLOAT Now, FLOAT Started, FLOAT Duration, UBOOL Back)
{
	if (GIsEditor)
		return Now;
	if (Started < 0.f)
		return 0.f;
	return Back ? Max(Duration - (Now - Started), 0.f) : Min(Now - Started, Duration);
}

// One direction of an oscillator.
struct FSwing
{
	BYTE	Type;
	FLOAT	Rate, Phase, Amplitude;
	FLOAT	&LastJump, &Jitter;

	void Apply(FLOAT TimeSeconds, FLOAT& Move, FLOAT& Stretch)
	{
		const FLOAT Turns = TimeSeconds * Rate;
		switch (Type)
		{
			case OT_Pan:
				Move = Wave(Turns, 2.f);
				break;
			case OT_Stretch:
				Stretch = 1.f + Wave(Turns, 2.f);
				break;
			case OT_StretchRepeat:	// Only grows, then starts again.
				Stretch = 1.f + Wave(Turns, 0.5f);
				break;
			case OT_Jitter:
				Jump(Turns);
				Move = Jitter;
				break;
		}
	}

private:
	FLOAT Wave(FLOAT Turns, FLOAT Part) const
	{
		return Amplitude * appSin(Part * PI * Fraction(Turns) + 2.f * PI * Phase);
	}

	// To another place at random after each turn.
	void Jump(FLOAT Turns)
	{
		if (LastJump < 1.f || LastJump > Turns + 1.f)
			LastJump = Phase + appFloor(Turns);
		if (Turns - LastJump > 1.f)
		{
			Jitter = Amplitude * appFrand();
			LastJump = Phase + appFloor(Turns);
		}
	}
};

}

void UTexModifier::SetValidated(UBOOL InValidated)
{
	if (Material)
		Material->SetValidated(InValidated);
}

BYTE UTexModifier::RequiredUVStreams()
{
	BYTE Streams = Super::RequiredUVStreams();
	if (TexCoordSource <= TCS_Stream7)
		Streams |= 1 << (TexCoordSource - TCS_Stream0);
	return Streams;
}

void UTexCoordSource::PostEditChange()
{
	Super::PostEditChange();
	SourceChannel = Clamp(SourceChannel, 0, 7);
	TexCoordSource = TCS_Stream0 + SourceChannel;
}

FMatrix* UTexEnvMap::GetMatrix(FLOAT TimeSeconds)
{
	// From -1..1 with y up to 0..1 with v down.
	static FMatrix ToPicture(FPlane(0.5f, 0, 0, 0), FPlane(0, -0.5f, 0, 0), FPlane(0, 0, 1, 0), FPlane(0.5f, 0.5f, 0, 0));

	TexCoordCount = EnvMapType == EM_ProjectSpace ? TCN_4DCoords : TCN_3DCoords;
	switch (EnvMapType)
	{
		// The reflected direction, for cube maps.
		case EM_WorldSpace:
			TexCoordSource = TCS_WorldEnvMapCoords;
			return NULL;
		case EM_CameraSpace:
			TexCoordSource = TCS_CameraEnvMapCoords;
			return NULL;

		// The normal as the camera sees it, for pictures of a sphere. The newer kind turns the camera to the object.
		case EM_SphereMapOld:
			TexCoordSource = TCS_CameraEnvMapNormals;
			TexCoordProjected = 0;
			return &ToPicture;
		case EM_SphereMap:
			TexCoordSource = TCS_CameraToActorEnvMapNormals;
			TexCoordProjected = 0;
			return &ToPicture;

		// The place on the screen.
		case EM_ProjectSpace:
			TexCoordSource = TCS_CameraProjCoords;
			TexCoordProjected = 1;
			return &ToPicture;
	}
	return NULL;
}

FMatrix* UTexScaler::GetMatrix(FLOAT TimeSeconds)
{
	M = Shift(OfSize(UOffset, MaterialUSize()), OfSize(VOffset, MaterialVSize()));
	M.M[0][0] = 1.f / UScale;
	M.M[1][1] = 1.f / VScale;
	return &M;
}

// The shift starts again after 1024 textures, long before the numbers lose their precision.
FMatrix* UTexPanner::GetMatrix(FLOAT TimeSeconds)
{
	const FLOAT Range = 1024.f;
	const FVector Direction = PanDirection.Vector();
	const FLOAT Way = TimeSeconds * PanRate;
	M = Shift(Range * Fraction(Way * Direction.X / Range), Range * Fraction(Way * Direction.Y / Range));
	return &M;
}

FMatrix* UTexPannerTriggered::GetMatrix(FLOAT TimeSeconds)
{
	return Super::GetMatrix(TriggeredTimeOf(TimeSeconds, TriggeredTime, StopAfterPeriod / PanRate, Reverse));
}

void UTexRotator::PostLoad()
{
	Super::PostLoad();

	// Older packages know only this flag.
	if (ConstantRotation)
	{
		ConstantRotation = 0;
		TexRotationType = TR_ConstantlyRotating;
	}
}

FMatrix* UTexRotator::GetMatrix(FLOAT TimeSeconds)
{
	FRotator Angles = Rotation;
	if (TexRotationType == TR_ConstantlyRotating)
	{
		Angles = Rotation * TimeSeconds;
		Angles.Pitch &= 65535;
		Angles.Yaw &= 65535;
		Angles.Roll &= 65535;
	}
	else if (TexRotationType == TR_OscillatingRotation)
	{
		const auto Swing = [TimeSeconds](INT Rate, INT Amplitude, INT Phase) -> INT
		{
			return Amplitude * appSin(2.f * PI * (Fraction(TimeSeconds * Rate / 65535) + Phase));
		};
		Angles += FRotator(
			Swing(OscillationRate.Pitch, OscillationAmplitude.Pitch, OscillationPhase.Pitch),
			Swing(OscillationRate.Yaw, OscillationAmplitude.Yaw, OscillationPhase.Yaw),
			Swing(OscillationRate.Roll, OscillationAmplitude.Roll, OscillationPhase.Roll));
	}
	M = Around(FRotationMatrix(Angles), this, UOffset, VOffset);
	return &M;
}

void UTexOscillator::PostEditChange()
{
	Super::PostEditChange();
	LastSu = LastSv = 0.f;
}

FMatrix* UTexOscillator::GetMatrix(FLOAT TimeSeconds)
{
	FMatrix Change = FMatrix::Identity;
	FSwing U = {UOscillationType, UOscillationRate, UOscillationPhase, UOscillationAmplitude, LastSu, CurrentUJitter};
	FSwing V = {VOscillationType, VOscillationRate, VOscillationPhase, VOscillationAmplitude, LastSv, CurrentVJitter};
	U.Apply(TimeSeconds, Change.M[2][0], Change.M[0][0]);
	V.Apply(TimeSeconds, Change.M[2][1], Change.M[1][1]);
	M = Around(Change, this, UOffset, VOffset);
	return &M;
}

FMatrix* UTexOscillatorTriggered::GetMatrix(FLOAT TimeSeconds)
{
	const FLOAT Duration = StopAfterPeriod / Max(UOscillationRate, VOscillationRate);
	return Super::GetMatrix(TriggeredTimeOf(TimeSeconds, TriggeredTime, Duration, Reverse));
}
