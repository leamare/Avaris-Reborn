// Sounds that lie in packages.
#include "Engine.h"

IMPLEMENT_CLASS(UAudioSubsystem)
IMPLEMENT_CLASS(UNullAudioDevice)
IMPLEMENT_CLASS(UVoiceSubsystem)
IMPLEMENT_CLASS(USound)

void USound::Serialize(FArchive& Ar)
{
	guard(USound::Serialize);
	Super::Serialize(Ar);
	Ar << FileType;
	if (Ar.IsLoading() || Ar.IsSaving())
		Ar << Data;
	else
		Ar.CountBytes(Data.Num(), Data.Num());
	unguard;
}
