// Commands of the console that the game's engine knows.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "UnMovieScreen.h"
#include "GameParts.h"
#include "ServerConsole.h"

void UGameEngine::Disconnect(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UGameEngine::Disconnect);
	FString Error;
	if (!GetMainViewport())
	{
		if (!Browse(FURL(&LastURL, TEXT("?failed?disconnect"), TRAVEL_Absolute), NULL, Error) && Error.Len())
			Ar.Logf(TEXT("Disconnect failed: %s"), *Error);
		return;
	}

	CloseServerConnections();
	if (GLevel && GLevel->NetDriver)
		for (INT Index = 0; Index < GLevel->NetDriver->ClientConnections.Num(); ++Index)
		{
			// They shall not wait for a server that is gone.
			GLevel->NetDriver->ClientConnections(Index)->Logf(TEXT("FAILURE FORCED"));
			GLevel->NetDriver->ClientConnections(Index)->FlushNet();
		}
	if (!ParseCommand(&Cmd, TEXT("NOLOAD")))
		SetClientTravel(GetMainViewport(), *(FString(TEXT("?failed?disconnect")) + Cmd), 0, TRAVEL_Absolute);
	unguard;
}

// Stops connecting. Releasing the keys may give the same command again.
void UGameEngine::Cancel()
{
	guard(UGameEngine::Cancel);
	static UBOOL bInCancel = 0;
	if (bInCancel)
		return;
	bInCancel = 1;
	if (!GPendingLevel)
		SetProgress(TEXT(""), TEXT(""), 0.f);
	else if (!GPendingLevel->TrySkipFile())
	{
		SetProgress(LocalizeProgress(TEXT("CancelledConnect"), TEXT("Engine")), TEXT(""), 2.f);
		CancelPending();
	}
	bInCancel = 0;
	unguard;
}

// Commands that lead to another level.
UBOOL UGameEngine::ExecTravel(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UGameEngine::ExecTravel);
	static const struct { const TCHAR *Name, *Failed; ETravelType Type; } Travels[] =
	{
		{ TEXT("OPEN"),			TEXT("Open failed: %s"),		TRAVEL_Partial },		// Keeps the options of this game.
		{ TEXT("START"),		TEXT("Start failed: %s"),		TRAVEL_Absolute },
		{ TEXT("RECONNECT"),	TEXT("Reconnect failed: %s"),	TRAVEL_Absolute },
	};
	for (const auto& Travel : Travels)
	{
		if (!ParseCommand(&Cmd, Travel.Name))
			continue;
		const UBOOL bAgain = &Travel == &Travels[2];
		FString Error;
		if (GetMainViewport())
			SetClientTravel(GetMainViewport(), bAgain ? TEXT("?reconnect") : Cmd, 0, Travel.Type);
		else if (!Browse(bAgain ? LastURL : FURL(&LastURL, Cmd, Travel.Type), NULL, Error) && Error.Len())
			Ar.Logf(Travel.Failed, *Error);
		return 1;
	}

	if (GIsServer && ParseCommand(&Cmd, TEXT("SERVERTRAVEL")))
		GLevel->GetLevelInfo()->eventServerTravel(Cmd, 0);
	else if (ParseCommand(&Cmd, TEXT("DISCONNECT")))
		Disconnect(Cmd, Ar);
	else if (ParseCommand(&Cmd, TEXT("CANCEL")))
		Cancel();
	else if (ParseCommand(&Cmd, TEXT("EXIT")) || ParseCommand(&Cmd, TEXT("QUIT")))
	{
		CloseServerConnections();
		Ar.Log(TEXT("Closing by request"));
		appRequestExit(0);
	}
	else
		return 0;
	return 1;
	unguard;
}

UBOOL UGameEngine::ExecGame(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UGameEngine::ExecGame);
	if (ParseCommand(&Cmd, TEXT("PLAYMOVIE")))
		FMovieScreen::Request(Cmd);
	else if (GIsServer && !GIsClient && ParseCommand(&Cmd, TEXT("SAY")))
		GLevel->GetLevelInfo()->Game->eventBroadcast(NULL, Cmd, NAME_None);
	else if (ParseCommand(&Cmd, TEXT("GETCURRENTTICKRATE")))
		Ar.Logf(TEXT("%f"), CurrentTickRate);
	else if (ParseCommand(&Cmd, TEXT("NEEDSPASSWORD")))
		Ar.Log(FServerConsole::NeedsPassword() ? TEXT("True") : TEXT("False"));
	else if (ParseCommand(&Cmd, TEXT("GETMAXTICKRATE")))
		Ar.Logf(TEXT("%f"), GetMaxTickRate());
	else if (ParseCommand(&Cmd, TEXT("SAVEGAME")))
	{
		if (appIsDigit(*Cmd))
			SaveGame(appAtoi(Cmd));
	}
	else if (ParseCommand(&Cmd, TEXT("SOUND_REBOOT")))
	{
		UViewport* const Listener = Audio ? Audio->GetViewport() : NULL;
		delete Audio;
		Audio = NULL;
		InitAudio();
		if (Audio)
			Audio->SetViewport(Listener);
	}
	else
		return 0;
	return 1;
	unguard;
}

// Nobody may change the actors of a server's game, except for settings that are kept in files.
UBOOL UGameEngine::RefusesSet(const TCHAR* Cmd) const
{
	guard(UGameEngine::RefusesSet);
	if (!GLevel || GLevel->GetLevelInfo()->NetMode != NM_Client || !ParseCommand(&Cmd, TEXT("SET")))
		return 0;
	const FString ClassName = ParseToken(Cmd, 1), PropertyName = ParseToken(Cmd, 1);
	UClass* const Class = ClassName.Len() ? FindObject<UClass>(ANY_PACKAGE, *ClassName) : NULL;
	if (!Class || !Class->IsChildOf(AActor::StaticClass()) || Class->IsChildOf(AGameInfo::StaticClass()))
		return 0;
	const UProperty* const Property = FindField<UProperty>(Class, *PropertyName);
	if (!Property || (Property->PropertyFlags & (CPF_Config | CPF_GlobalConfig)))
		return 0;
	debugf(TEXT("Not allowing set command: %s %s"), *ClassName, *PropertyName);
	return 1;
	unguard;
}

UBOOL UGameEngine::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UGameEngine::Exec);
	if (ExecTravel(Cmd, Ar) || ExecGame(Cmd, Ar))
		return 1;
	if (GLevel)
	{
		if (GLevel->Exec(Cmd, Ar))
			return 1;
		AGameInfo* const Game = GLevel->GetLevelInfo()->Game;
		if (Game && Game->ScriptConsoleExec(Cmd, Ar, NULL))
			return 1;
	}
	return ExecObjectCommand(Cmd, Ar, GLevel != GEntry ? GLevel : NULL) || RefusesSet(Cmd) || UEngine::Exec(Cmd, Ar);
	unguard;
}
