// Addresses of maps and servers.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

FString FURL::DefaultProtocol, FURL::DefaultName, FURL::DefaultMap, FURL::DefaultLocalMap, FURL::DefaultHost, FURL::DefaultPortal,
	FURL::DefaultMapExt, FURL::DefaultSaveExt;
INT FURL::DefaultPort = 0;

static const struct { const TCHAR* Key; FString* Value; } Defaults[] =
{
	{ TEXT("Protocol"),	&FURL::DefaultProtocol },
	{ TEXT("Name"),		&FURL::DefaultName },
	{ TEXT("Map"),		&FURL::DefaultMap },
	{ TEXT("LocalMap"),	&FURL::DefaultLocalMap },
	{ TEXT("Host"),		&FURL::DefaultHost },
	{ TEXT("Portal"),	&FURL::DefaultPortal },
	{ TEXT("MapExt"),	&FURL::DefaultMapExt },
	{ TEXT("SaveExt"),	&FURL::DefaultSaveExt },
};

void FURL::StaticInit()
{
	guard(FURL::StaticInit);
	for (const auto& Default : Defaults)
		*Default.Value = GConfig->GetStr(TEXT("URL"), Default.Key);
	DefaultPort = appAtoi(GConfig->GetStr(TEXT("URL"), TEXT("Port")));
	unguard;
}

// While the engine still can free the texts.
void FURL::StaticExit()
{
	for (const auto& Default : Defaults)
		Default.Value->Empty();
}

ENGINE_API FArchive& operator<<(FArchive& Ar, FURL& URL)
{
	return Ar << URL.Protocol << URL.Host << URL.Map << URL.Portal << URL.Op << URL.Port << URL.Valid;
}

/*-----------------------------------------------------------------------------
	Reading.
-----------------------------------------------------------------------------*/

FURL::FURL(const TCHAR* LocalMap)
	: Protocol(DefaultProtocol), Host(DefaultHost), Port(DefaultPort), Map(LocalMap ? FString(LocalMap) : DefaultMap), Portal(DefaultPortal), Valid(1)
{
}

FURL::FURL(const FURL* Base, const TCHAR* Text, ETravelType Type) : FURL()
{
	guard(FURL::FURL);
	if (!Parse(Base, Text, Type))
	{
		*this = FURL();
		Valid = 0;
	}
	unguard;
}

static UBOOL HasSpace(const FString& Text)
{
	return Text.InStr(TEXT(" ")) >= 0;
}

static UBOOL StartsWith(const FString& Text, const TCHAR* Start)
{
	return appStrnicmp(*Text, Start, appStrlen(Start)) == 0;
}

// Takes all before the separator out of Text. Without one that is everything, and Text is empty.
static FString TakeUntil(FString& Text, const TCHAR* Separator, UBOOL* bFound = NULL)
{
	const INT Place = Text.InStr(Separator);
	if (bFound)
		*bFound = Place >= 0;
	const FString Part = Place < 0 ? Text : Text.Left(Place);
	Text = Place < 0 ? FString() : Text.Mid(Place + 1);
	return Part;
}

UBOOL FURL::Parse(const FURL* Base, const TCHAR* Text, ETravelType Type)
{
	if (Type == TRAVEL_Relative)
	{
		Protocol = Base->Protocol;
		Host = Base->Host;
		Map = Base->Map;
		Portal = Base->Portal;
		Port = Base->Port;
	}
	if (Type != TRAVEL_Absolute)
	{
		// These say how to get to the old place.
		static const TCHAR* const OnlyOnce[] = { TEXT("PUSH"), TEXT("POP"), TEXT("PEER"), TEXT("LOAD"), TEXT("QUIET") };
		for (INT Index = 0; Index < Base->Op.Num(); ++Index)
		{
			UBOOL bLeaveOut = 0;
			for (const TCHAR* Word : OnlyOnce)
				bLeaveOut |= Base->Op(Index) == Word;
			if (!bLeaveOut)
				new(Op) FString(Base->Op(Index));
		}
	}

	while (*Text == ' ')
		++Text;
	const TCHAR* End = Text;
	const auto FindEnd = [&End]() { while (*End && *End != '?' && *End != '#') ++End; };
	FindEnd();
	const FString Place = FString(Text).Left(End - Text);
	while (*End)
	{
		const TCHAR Kind = *End++;
		const TCHAR* const Start = End;
		FindEnd();
		const FString Option = FString(Start).Left(End - Start);
		if (HasSpace(Option))
			return 0;
		if (Kind == '?')
			AddOption(*Option);
		else
			Portal = Option;
	}

	const INT bHasPlace = ParsePlace(Place, Type == TRAVEL_Absolute ? Base : NULL);
	return bHasPlace >= 0 && (bHasPlace || Op.Num()) && !HasSpace(Protocol) && !HasSpace(Host) && !HasSpace(Portal);
}

// A dot belongs to a host, unless what follows is the end of a map's file name.
static UBOOL IsExtension(const TCHAR* Text, const FString& Extension)
{
	return StartsWith(Text, *Extension) && !appIsAlnum(Text[Extension.Len()]);
}

// All before the options. Gives 0 if it names neither a host nor a map, and -1 if it is wrong.
INT FURL::ParsePlace(FString Place, const FURL* Player)
{
	INT bHasPlace = 0;
	if (Place.Len() > 2 && Place[1] == ':')
	{
		// A file on a drive.
		Protocol = DefaultProtocol;
		Host.Empty();
		Map = Place;
		Portal = DefaultPortal;
		Place.Empty();
		bHasPlace = 1;
	}
	else
	{
		INT Dot = Place.InStr(TEXT("."));
		const INT Colon = Place.InStr(TEXT(":"));
		if (Colon > 1 && (Dot < 0 || Colon < Dot))
			Protocol = TakeUntil(Place, TEXT(":"));
		if (Place.Len() && Place[0] == '/')
		{
			if (Place.Len() < 2 || Place[1] != '/')
				return -1;
			Place = Place.Mid(2);
			Host.Empty();
			bHasPlace = 1;
		}
		Dot = Place.InStr(TEXT("."));
		if (Dot > 0 && !IsExtension(*Place + Dot + 1, DefaultMapExt) && !IsExtension(*Place + Dot + 1, DefaultSaveExt))
		{
			UBOOL bHasPort;
			FString Address = TakeUntil(Place, TEXT("/"));
			Host = TakeUntil(Address, TEXT(":"), &bHasPort);
			if (bHasPort)
				Port = appAtoi(*Address);
			Map = IsInternal() ? DefaultMap : FString();
			bHasPlace = 1;
		}
	}

	if (Player && IsInternal())
		AddPlayerOptions(*Player);

	if (Place.Len())
	{
		if (IsInternal())
		{
			UBOOL bHasPortal;
			Map = TakeUntil(Place, TEXT("/"), &bHasPortal);
			if (bHasPortal)
			{
				Portal = TakeUntil(Place, TEXT("/"));
				if (Place.Len())
					return -1;
			}
			bHasPlace = 1;
		}
		else Map = Place;
	}
	return bHasPlace;
}

// The player stays who they are on another server.
void FURL::AddPlayerOptions(const FURL& Player)
{
	static const TCHAR* const Names[] = { TEXT("Name="), TEXT("Team="), TEXT("Class="), TEXT("EnergyWeapon="), TEXT("ExplosiveWeapon=") };
	for (INT Index = 0; Index < Player.Op.Num(); ++Index)
		for (const TCHAR* Name : Names)
			// An empty value in the new address is meant so.
			if (StartsWith(Player.Op(Index), Name) && !*GetOption(*FString(Name).Left(appStrlen(Name) - 1), TEXT("")))
			{
				debugf(TEXT("URL: Adding default option %s"), *Player.Op(Index));
				new(Op) FString(Player.Op(Index));
			}
}

/*-----------------------------------------------------------------------------
	Options.
-----------------------------------------------------------------------------*/

UBOOL FURL::HasOption(const TCHAR* Option) const
{
	for (INT Index = 0; Index < Op.Num(); ++Index)
		if (Op(Index) == Option)
			return 1;
	return 0;
}

const TCHAR* FURL::GetOption(const TCHAR* Match, const TCHAR* Default) const
{
	for (INT Index = 0; Index < Op.Num(); ++Index)
		if (StartsWith(Op(Index), Match))
			return *Op(Index) + appStrlen(Match);
	return Default;
}

void FURL::AddOption(const TCHAR* Option)
{
	const TCHAR* const Value = appStrchr(Option, '=');
	const INT Length = Value ? Value + 1 - Option : appStrlen(Option) + 1;		// With the end of a word.
	for (INT Index = 0; Index < Op.Num(); ++Index)
		if (appStrnicmp(*Op(Index), Option, Length) == 0)
		{
			Op(Index) = Option;
			return;
		}
	new(Op) FString(Option);
}

void FURL::LoadURLConfig(const TCHAR* Section, const TCHAR* Filename)
{
	guard(FURL::LoadURLConfig);
	TArray<TCHAR> Lines(32000);
	Lines(0) = 0;
	GConfig->GetSection(Section, &Lines(0), Lines.Num(), Filename);
	for (const TCHAR* Line = &Lines(0); *Line; Line += appStrlen(Line) + 1)
		AddOption(Line);
	unguard;
}

void FURL::SaveURLConfig(const TCHAR* Section, const TCHAR* Item, const TCHAR* Filename) const
{
	guard(FURL::SaveURLConfig);
	for (INT Index = 0; Index < Op.Num(); ++Index)
	{
		UBOOL bHasValue;
		FString Value = Op(Index);
		const FString Name = TakeUntil(Value, TEXT("="), &bHasValue);
		if (bHasValue && Name == Item)
			GConfig->SetString(Section, *Name, *Value, Filename);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	As a whole.
-----------------------------------------------------------------------------*/

UBOOL FURL::IsInternal() const
{
	return Protocol == DefaultProtocol;
}

UBOOL FURL::IsLocalInternal() const
{
	return IsInternal() && !Host.Len();
}

FString FURL::String(UBOOL bWithProtocol) const
{
	FString Text;
	if (bWithProtocol || Protocol != DefaultProtocol)
	{
		Text = Protocol + TEXT(":");
		if (Host != DefaultHost)
			Text += TEXT("//");
	}
	if (Host != DefaultHost || Port != DefaultPort)
	{
		Text += Host;
		if (Port != DefaultPort)
			Text += FString::Printf(TEXT(":%i"), Port);
		Text += TEXT("/");
	}
	Text += Map;
	for (INT Index = 0; Index < Op.Num(); ++Index)
		Text += FString(TEXT("?")) + Op(Index);
	if (Portal.Len())
		Text += FString(TEXT("#")) + Portal;
	return Text;
}

UBOOL FURL::operator==(const FURL& Other) const
{
	if (Protocol != Other.Protocol || Host != Other.Host || Map != Other.Map || Port != Other.Port || Op.Num() != Other.Op.Num())
		return 0;
	for (INT Index = 0; Index < Op.Num(); ++Index)
		if (Op(Index) != Other.Op(Index))
			return 0;
	return 1;
}
