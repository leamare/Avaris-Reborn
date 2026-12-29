// The answer that GameSpy servers want from a game. The scripts speak the rest of the protocol.
#include "UnIpDrv.h"

static const INT ChallengeSize = 6;
static const ANSICHAR SecretKey[] = "Lw7x0R";

FString GameSpyGameName()
{
	return TEXT("ut2");
}

// RC4 with the plain text mixed into the position, written in Base64.
IPDRV_API FString GameSpyValidate(const TCHAR* Challenge)
{
	guard(GameSpyValidate);
	BYTE State[256];
	for (INT Index = 0; Index < 256; ++Index)
		State[Index] = Index;
	BYTE Other = 0;
	for (INT Index = 0; Index < 256; ++Index)
	{
		Other += State[Index] + SecretKey[Index % (ARRAY_COUNT(SecretKey) - 1)];
		Exchange(State[Index], State[Other]);
	}

	// It comes from the network, so it can have any length.
	BYTE Text[ChallengeSize] = {};
	for (INT Index = 0; Index < ChallengeSize && Challenge[Index]; ++Index)
		Text[Index] = Challenge[Index];

	BYTE Position = 0;
	Other = 0;
	for (INT Index = 0; Index < ChallengeSize; ++Index)
	{
		Position += Text[Index] + 1;
		Other += State[Position];
		Exchange(State[Position], State[Other]);
		Text[Index] ^= State[(BYTE)(State[Position] + State[Other])];
	}

	static const TCHAR Digits[] = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/");
	TCHAR Answer[ChallengeSize / 3 * 4 + 1] = {};
	for (INT Index = 0; Index < ChallengeSize / 3; ++Index)
	{
		const BYTE* Three = &Text[Index * 3];
		const DWORD Bits = Three[0] << 16 | Three[1] << 8 | Three[2];
		for (INT Digit = 0; Digit < 4; ++Digit)
			Answer[Index * 4 + Digit] = Digits[Bits >> (18 - Digit * 6) & 63];
	}
	return Answer;
	unguard;
}
