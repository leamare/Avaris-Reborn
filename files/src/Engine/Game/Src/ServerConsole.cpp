// The terminal of a dedicated server.
#include "Engine.h"
#include "UnNet.h"
#include "FConfigCacheIni.h"
#include "ServerConsole.h"

#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

static const TCHAR Section[] = TEXT("Engine.ServerConsole");

/*-----------------------------------------------------------------------------
	The terminal.
-----------------------------------------------------------------------------*/

// The log, as it also goes into the file.
static class FTerminalLog : public FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* Text, EName Event)
	{
		if (Event == NAME_Title)
			return;
		printf("%s\n", Text);
		fflush(stdout);
	}
} TerminalLog;

#ifdef _WIN32
// A program with windows has no terminal of its own.
static void OpenTerminal()
{
	if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN)
		return;
	if (!AttachConsole(ATTACH_PARENT_PROCESS) && !AllocConsole())
		return;
	freopen("CONOUT$", "w", stdout);
	SetStdHandle(STD_INPUT_HANDLE, CreateFileA("CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL));
}

// A whole line at once: reading from a console waits for Enter. Keys are taken one by one for that reason.
INT FServerConsole::Receive(ANSICHAR* Data, INT Size)
{
	const HANDLE Input = GetStdHandle(STD_INPUT_HANDLE);
	DWORD Count = 0, Mode;
	if (GetConsoleMode(Input, &Mode))
	{
		INT Received = 0;
		INPUT_RECORD Record;
		while (Received < Size && PeekConsoleInputA(Input, &Record, 1, &Count) && Count)
		{
			ReadConsoleInputA(Input, &Record, 1, &Count);
			ANSICHAR Letter = Record.Event.KeyEvent.uChar.AsciiChar;
			if (Record.EventType != KEY_EVENT || !Record.Event.KeyEvent.bKeyDown || !Letter)
				continue;
			if (Letter == '\r')
				Letter = '\n';
			printf(Letter == '\b' ? "\b \b" : "%c", Letter);
			Data[Received++] = Letter;
		}
		fflush(stdout);
		return Received;
	}
	if (!PeekNamedPipe(Input, NULL, 0, NULL, &Count, NULL))
		return -1;
	if (Count && !ReadFile(Input, Data, Min<DWORD>(Count, Size), &Count, NULL))
		return -1;
	return Count;
}
#else
static void OpenTerminal()
{
}

// How much came, or -1 if nothing can come any more.
INT FServerConsole::Receive(ANSICHAR* Data, INT Size)
{
	// The system stops a program that reads the terminal while another one has it.
	if (isatty(STDIN_FILENO) && tcgetpgrp(STDIN_FILENO) != getpgrp())
		return 0;
	pollfd Input = { STDIN_FILENO, POLLIN, 0 };
	if (poll(&Input, 1, 0) <= 0)
		return 0;
	const ssize_t Count = read(STDIN_FILENO, Data, Size);
	return Count > 0 ? (INT)Count : -1;
}
#endif

FServerConsole::FServerConsole()
	: Length(0), bClosed(0)
{
	OpenTerminal();
	GLogHook = &TerminalLog;
}

FServerConsole::~FServerConsole()
{
	if (GLogHook == &TerminalLog)
		GLogHook = NULL;
}

void FServerConsole::Tick(UEngine* Engine)
{
	guard(FServerConsole::Tick);
	ANSICHAR Data[256];
	while (!bClosed && !GIsRequestingExit)
	{
		const INT Count = Receive(Data, sizeof(Data));
		bClosed = Count < 0;
		if (Count <= 0)
			return;
		for (INT Index = 0; Index < Count && !GIsRequestingExit; ++Index)
		{
			const ANSICHAR Letter = Data[Index];
			if (Letter == '\b')
				Length = Max(Length - 1, 0);
			else if (Letter != '\n' && Letter != '\r')
			{
				if (Length < ARRAY_COUNT(Typed) - 1)
					Typed[Length++] = Letter;
			}
			else if (Length)
			{
				Typed[Length] = 0;
				Length = 0;
				Run(Engine, appFromAnsi(Typed), *GLog);
			}
		}
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Settings.
-----------------------------------------------------------------------------*/

static FString GetSetting(const TCHAR* Key)
{
	FString Value;
	GConfig->GetString(Section, Key, Value);
	return Value;
}

static TArray<FString> GetBans()
{
	TArray<FString> Bans;
	GConfig->GetArray(Section, TEXT("Bans"), Bans);
	return Bans;
}

static void SetBans(const TArray<FString>& Bans)
{
	GConfig->SetArray(Section, TEXT("Bans"), Bans);
	GConfig->Flush(0);
}

static FString WithoutPort(const FString& Address)
{
	const INT Colon = Address.InStr(TEXT(":"));
	return Colon < 0 ? Address : Address.Left(Colon);
}

void FServerConsole::ReadOptions()
{
	guard(FServerConsole::ReadOptions);
	FString Value;
	if (Parse(appCmdLine(), TEXT("SERVERNAME="), Value))
		GConfig->SetString(TEXT("Engine.GameReplicationInfo"), TEXT("ServerName"), *Value);
	if (Parse(appCmdLine(), TEXT("PASSWORD="), Value))
		GConfig->SetString(Section, TEXT("Password"), *Value);
	if (ParseParam(appCmdLine(), TEXT("ADVERTISE")))
		GConfig->SetBool(TEXT("UCRevivedPatch.RevivedConsole"), TEXT("bAdvertiseServers"), 1);
	if (Parse(appCmdLine(), TEXT("RENDEZVOUS="), Value))
	{
		GConfig->SetString(TEXT("UCRevivedPatch.RevivedConsole"), TEXT("RendezvousServer"), *Value);
		GConfig->SetBool(TEXT("UCRevivedPatch.RevivedConsole"), TEXT("bAdvertiseServers"), 1);
	}
	GConfig->Flush(0);		// Else the first map takes it away again.
	unguard;
}

UBOOL FServerConsole::NeedsPassword()
{
	return GetSetting(TEXT("Password")).Len() > 0;
}

FString FServerConsole::Refuse(const TCHAR* Options, const FString& Address)
{
	guard(FServerConsole::Refuse);
	if (GetBans().FindItemIndex(WithoutPort(Address)) != INDEX_NONE)
		return TEXT("Engine.AccessControl.IPBanned");
	const FString Password = GetSetting(TEXT("Password"));
	if (!Password.Len())
		return TEXT("");
	const FURL Request(NULL, Options, TRAVEL_Absolute);
	const TCHAR* const Given = Request.GetOption(TEXT("Password="), TEXT(""));
	if (!*Given)
		return TEXT("Engine.AccessControl.NeedPassword");
	return Password == Given ? TEXT("") : TEXT("Engine.AccessControl.WrongPassword");
	unguard;
}

/*-----------------------------------------------------------------------------
	Commands.
-----------------------------------------------------------------------------*/

static APlayerController* FindPlayer(ALevelInfo* Info, const TCHAR* Name)
{
	for (AController* Controller = Info->ControllerList; Controller; Controller = Controller->nextController)
	{
		APlayerController* const Player = Cast<APlayerController>(Controller);
		const APlayerReplicationInfo* const Known = Player ? Player->PlayerReplicationInfo : NULL;
		if (Known && Cast<UNetConnection>(Player->Player)
			&& (!appStricmp(*Known->PlayerName, Name) || (appIsDigit(*Name) && Known->PlayerID == appAtoi(Name))))
			return Player;
	}
	return NULL;
}

static void ListPlayers(ALevelInfo* Info, FOutputDevice& Out)
{
	INT Count = 0;
	for (AController* Controller = Info->ControllerList; Controller; Controller = Controller->nextController)
	{
		const APlayerReplicationInfo* const Known = Controller->PlayerReplicationInfo;
		if (!Known)
			continue;
		APlayerController* const Player = Cast<APlayerController>(Controller);
		UNetConnection* const Connection = Player ? Cast<UNetConnection>(Player->Player) : NULL;
		Out.Logf(TEXT("%4i  %-24s score %i  %s"), Known->PlayerID, *Known->PlayerName, appRound(Known->Score),
			Connection ? *Connection->LowLevelGetRemoteAddress() : TEXT("bot"));
		++Count;
	}
	Out.Logf(TEXT("%i players on %s"), Count, *Info->GetLevel()->URL.Map);
}

// The client goes back to its menu and shows the reason.
static void Remove(APlayerController* Player, const TCHAR* Reason)
{
	UNetConnection* const Connection = CastChecked<UNetConnection>(Player->Player);
	Connection->Logf(TEXT("FAILURE %s"), Reason);
	Connection->FlushNet();
	Connection->State = USOCK_Closed;
}

// A slip of the keyboard must not end the match, or the server.
static void ChangeMap(ALevelInfo* Info, const TCHAR* Address, FOutputDevice& Out)
{
	const FURL Target(NULL, Address, TRAVEL_Absolute);
	const TCHAR* const Kind = Target.GetOption(TEXT("Game="), NULL);
	TCHAR File[1024];
	if (!Target.Valid || !appFindPackageFile(*Target.Map, NULL, File))
		Out.Logf(TEXT("There is no map %s"), Address);
	else if (Kind && *Kind && !UObject::StaticLoadClass(AGameInfo::StaticClass(), NULL, Kind, NULL, LOAD_NoWarn | LOAD_Quiet, NULL))
		Out.Logf(TEXT("There is no game %s"), Kind);
	else
		Info->eventServerTravel(FString(Address) + (Kind ? TEXT("") : TEXT("?Game=")), 0);		// Else the map says how it is played.
}

static void ShowCommands(FOutputDevice& Out)
{
	static const TCHAR* const Lines[] =
	{
		TEXT("players               who is here, with the number of each player"),
		TEXT("say TEXT              a message to all"),
		TEXT("map MAP?OPTION=...    another map, such as: map CTF-Aqueduct?NumBots=4"),
		TEXT("restart               the same map from the start"),
		TEXT("kick PLAYER           name or number"),
		TEXT("ban PLAYER            kick and keep the address out"),
		TEXT("bans                  the addresses that are kept out"),
		TEXT("unban ADDRESS"),
		TEXT("password [WORD]       what players have to enter, without a word nothing"),
		TEXT("exit"),
	};
	for (const TCHAR* Line : Lines)
		Out.Log(Line);
}

void FServerConsole::Run(UEngine* Engine, const TCHAR* Line, FOutputDevice& Out)
{
	guard(FServerConsole::Run);
	UGameEngine* const Game = CastChecked<UGameEngine>(Engine);
	ALevelInfo* const Info = Game->GLevel->GetLevelInfo();
	const TCHAR* Rest = Line;
	while (*Rest == ' ')
		++Rest;
	const UBOOL bBan = ParseCommand(&Rest, TEXT("BAN"));
	if (ParseCommand(&Rest, TEXT("HELP")))
		ShowCommands(Out);
	else if (ParseCommand(&Rest, TEXT("PLAYERS")))
		ListPlayers(Info, Out);
	else if (ParseCommand(&Rest, TEXT("MAP")))
		ChangeMap(Info, Rest, Out);
	else if (ParseCommand(&Rest, TEXT("RESTART")))
		Info->eventServerTravel(TEXT("?Restart"), 0);
	else if (bBan || ParseCommand(&Rest, TEXT("KICK")))
	{
		APlayerController* const Player = FindPlayer(Info, Rest);
		if (!Player)
		{
			Out.Logf(TEXT("There is no player %s"), Rest);
			return;
		}
		const FString Address = WithoutPort(CastChecked<UNetConnection>(Player->Player)->LowLevelGetRemoteAddress());
		if (bBan)
		{
			TArray<FString> Bans = GetBans();
			Bans.AddUniqueItem(Address);
			SetBans(Bans);
		}
		Out.Logf(TEXT("%s %s (%s)"), bBan ? TEXT("Banned") : TEXT("Kicked"), *Player->PlayerReplicationInfo->PlayerName, *Address);
		Remove(Player, bBan ? TEXT("Engine.AccessControl.IPBanned") : TEXT("Engine.Localizer.sKickedMessage"));
	}
	else if (ParseCommand(&Rest, TEXT("BANS")))
	{
		const TArray<FString> Bans = GetBans();
		for (INT Index = 0; Index < Bans.Num(); ++Index)
			Out.Log(*Bans(Index));
		Out.Logf(TEXT("%i banned addresses"), Bans.Num());
	}
	else if (ParseCommand(&Rest, TEXT("UNBAN")))
	{
		TArray<FString> Bans = GetBans();
		if (Bans.RemoveItem(Rest))
			SetBans(Bans);
		else
			Out.Logf(TEXT("%s is not banned"), Rest);
	}
	else if (ParseCommand(&Rest, TEXT("PASSWORD")))
	{
		GConfig->SetString(Section, TEXT("Password"), Rest);
		GConfig->Flush(0);
		Out.Log(*Rest ? TEXT("Players need the password now") : TEXT("Everybody can join now"));
	}
	else if (!Engine->Exec(Rest, Out))
		Out.Logf(TEXT("Unknown command: %s. Try help"), Rest);
	unguard;
}
