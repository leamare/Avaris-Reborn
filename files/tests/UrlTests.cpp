// Addresses of maps and servers.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("UrlTests"); }

static INT Failures = 0;
#define CHECK(Condition) do { if (!(Condition)) { printf("line %d: %s\n", __LINE__, #Condition); ++Failures; } } while (0)

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	FURL::DefaultProtocol = TEXT("unreal");
	FURL::DefaultMap = TEXT("menu.unr");
	FURL::DefaultMapExt = TEXT("unr");
	FURL::DefaultSaveExt = TEXT("usa");
	FURL::DefaultPort = 7777;

	const FURL Start;
	CHECK(Start.Valid && Start.Map == TEXT("menu.unr") && Start.String() == TEXT("menu.unr"));

	const FURL Map(&Start, TEXT(" DM-Azure.unr?NumBots=3?Name=Leah?push#Red"), TRAVEL_Absolute);
	CHECK(Map.Valid && Map.IsLocalInternal() && Map.Map == TEXT("DM-Azure.unr") && Map.Portal == TEXT("Red"));
	CHECK(Map.Op.Num() == 3 && Map.HasOption(TEXT("PUSH")) && !Map.HasOption(TEXT("NumBots")));
	CHECK(FString(Map.GetOption(TEXT("numbots="), TEXT("0"))) == TEXT("3") && FString(Map.GetOption(TEXT("Team="), TEXT("9"))) == TEXT("9"));
	CHECK(Map.String() == TEXT("DM-Azure.unr?NumBots=3?Name=Leah?push#Red"));

	const FURL Server(&Map, TEXT("unreal://host.example.com:7778/CTF-SkyReach/Blue"), TRAVEL_Absolute);
	CHECK(Server.Valid && Server.IsInternal() && !Server.IsLocalInternal() && Server.Host == TEXT("host.example.com") && Server.Port == 7778);
	CHECK(Server.Map == TEXT("CTF-SkyReach") && Server.Portal == TEXT("Blue"));
	CHECK(Server.Op.Num() == 1 && Server.HasOption(TEXT("Name=Leah")));		// Only what belongs to the player.
	CHECK(FURL(&Start, *Server.String(1), TRAVEL_Absolute) == Server);
	CHECK(FURL(&Start, TEXT("10.0.0.1"), TRAVEL_Absolute).Map == TEXT("menu.unr"));
	CHECK(!FURL(&Map, TEXT("Other?Name="), TRAVEL_Absolute).HasOption(TEXT("Name=Leah")));

	const FURL Partial(&Map, TEXT("Other?numbots=5"), TRAVEL_Partial);
	CHECK(Partial.Map == TEXT("Other") && Partial.Op.Num() == 2 && Partial.HasOption(TEXT("NumBots=5")) && !Partial.HasOption(TEXT("push")));
	const FURL Relative(&Server, TEXT("?Listen"), TRAVEL_Relative);
	CHECK(Relative.Valid && Relative.Host == Server.Host && Relative.Port == 7778 && Relative.HasOption(TEXT("Listen")));

	const FURL Web(&Start, TEXT("http://www.example.com/a/b.html"), TRAVEL_Absolute);
	CHECK(Web.Valid && !Web.IsInternal() && Web.Host == TEXT("www.example.com") && Web.Map == TEXT("a/b.html"));
	const FURL File(&Server, TEXT("C:\\Maps\\My map.unr"), TRAVEL_Relative);
	CHECK(File.Valid && !File.Host.Len() && File.Map == TEXT("C:\\Maps\\My map.unr"));

	for (const TCHAR* Wrong : { TEXT(""), TEXT("/DM-Azure"), TEXT("Map?a b"), TEXT("Map#a b"), TEXT("Map/Portal/More") })
		CHECK(!FURL(&Start, Wrong, TRAVEL_Absolute).Valid);

	// A long list of mutators is not cut.
	FString Long = TEXT("Map?Mutator=");
	for (INT Index = 0; Index < 300; ++Index)
		Long += TEXT("Package.Class,");
	CHECK(FURL(&Start, *Long, TRAVEL_Absolute).String() == Long);

	printf(Failures ? "%d failures\n" : "all right\n", Failures);
	fflush(NULL);
	_exit(Failures != 0);
}
