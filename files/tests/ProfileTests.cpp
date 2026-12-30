// Statistics of a player and saved profiles, also damaged ones.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "SavedGames.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("ProfileTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

class USavedThing : public UObject
{
	DECLARE_CLASS(USavedThing, UObject, 0, ProfileTests)
	NO_DEFAULT_CONSTRUCTOR(USavedThing)

public:
	INT				Number;
	FStringNoInit	Text;
	FName			Name1, Name2, Name3;
	UObject*		Other;
	INT				FromSettings;

	void StaticConstructor()
	{
		new(GetClass(), TEXT("Number"), RF_Public) UIntProperty(CPP_PROPERTY(Number), TEXT(""), 0);
		new(GetClass(), TEXT("Text"), RF_Public) UStrProperty(CPP_PROPERTY(Text), TEXT(""), 0);
		new(GetClass(), TEXT("Name1"), RF_Public) UNameProperty(CPP_PROPERTY(Name1), TEXT(""), 0);
		new(GetClass(), TEXT("Name2"), RF_Public) UNameProperty(CPP_PROPERTY(Name2), TEXT(""), 0);
		new(GetClass(), TEXT("Name3"), RF_Public) UNameProperty(CPP_PROPERTY(Name3), TEXT(""), 0);
		new(GetClass(), TEXT("Other"), RF_Public) UObjectProperty(CPP_PROPERTY(Other), TEXT(""), 0, UObject::StaticClass());
		new(GetClass(), TEXT("FromSettings"), RF_Public) UIntProperty(CPP_PROPERTY(FromSettings), TEXT(""), CPF_Automated);
	}
};
IMPLEMENT_CLASS(USavedThing);

static USavedThing* MakeThing(INT Number, const TCHAR* Text)
{
	USavedThing* const Thing = ConstructObject<USavedThing>(USavedThing::StaticClass());
	Thing->Number = Thing->FromSettings = Number;
	Thing->Text = Text;
	Thing->Name1 = Thing->Name3 = FName(TEXT("Twice"));
	Thing->Name2 = FName(Text);
	Thing->Other = Thing;
	return Thing;
}

static const TCHAR* const File = TEXT("Profiles/Some one/AVARIS_PROFILE.PRO");

static void TestFiles()
{
	ULoadSaveManager* const Saved = ConstructObject<ULoadSaveManager>(ULoadSaveManager::StaticClass());
	TArray<FString> Names;
	Expect(Saved->ListGameObjects(Names) && !Names.Num(), "no profiles at first");
	Expect(Saved->SaveGameObject(TEXT("Some one"), MakeThing(7, TEXT("seven"))) != 0, "save");
	Expect(Saved->SaveGameObject(TEXT("Another"), MakeThing(8, TEXT("eight"))) != 0, "save another");
	Expect(Saved->SaveGameObject(TEXT("Some one"), MakeThing(9, TEXT("nine"))) != 0, "save again");
	Expect(Saved->ListGameObjects(Names) && Names.Num() == 2 && Names(0) == TEXT("Another") && Names(1) == TEXT("Some one"), "list");
	Expect(GFileManager->FindFiles(TEXT("Profiles/Some one/*"), 1, 0).Num() == 1, "nothing but the profile is left");

	USavedThing* const Thing = MakeThing(1, TEXT("one"));
	Expect(Saved->LoadGameObject(TEXT("Some one"), Thing) && Thing->Number == 9 && Thing->Text == TEXT("nine"), "load");
	Expect(Thing->Name1 == FName(TEXT("Twice")) && Thing->Name2 == FName(TEXT("nine")) && Thing->Name3 == Thing->Name1, "names");
	Expect(!Thing->Other && Thing->FromSettings == 1, "objects and settings are not in the file");
	Expect(!Saved->LoadGameObject(TEXT("Nobody"), Thing), "no such profile");

	// Whatever is cut off or wrong, the object stays as it is.
	TArray<BYTE> Good;
	Expect(appLoadFileToArray(Good, File) != 0, "read the file");
	Thing->Number = 5;
	Thing->Text = TEXT("five");
	Thing->FromSettings = 6;
	bool Kept = true;
	for (INT Length = 0; Length < Good.Num(); ++Length)
	{
		TArray<BYTE> Cut;
		for (INT i = 0; i < Length; ++i)
			Cut.AddItem(Good(i));
		appSaveArrayToFile(Cut, File);
		Kept = !Saved->LoadGameObject(TEXT("Some one"), Thing) && Thing->Number == 5 && Thing->Text == TEXT("five") && Kept;
	}
	Expect(Kept, "files that are too short");
	for (INT Place = 0; Place < 4; ++Place)
	{
		TArray<BYTE> Bad = Good;
		Bad(Place) ^= 0x81;
		appSaveArrayToFile(Bad, File);
		Kept = !Saved->LoadGameObject(TEXT("Some one"), Thing) && Thing->Number == 5 && Thing->Text == TEXT("five") && Kept;
	}
	Expect(Kept && Thing->FromSettings == 6, "a wrong place of the names");

	GFileManager->MakeDirectory(TEXT("Precious"));
	for (const TCHAR* Name : { TEXT(""), TEXT("."), TEXT(".."), TEXT("../Precious"), TEXT("..\\Precious"), TEXT("a/b"), TEXT("c:") })
		Expect(!Saved->DeleteGameObject(Name) && !Saved->SaveGameObject(Name, Thing) && !Saved->LoadGameObject(Name, Thing), "names that are not those of a folder");
	Expect(GFileManager->FindFiles(TEXT("*"), 0, 1).Num() == 2, "nothing outside of the folder is touched");
	Expect(Saved->DeleteGameObject(TEXT("Some one")) && !Saved->DeleteGameObject(TEXT("Some one")), "delete");
	Expect(Saved->ListGameObjects(Names) && Names.Num() == 1, "one is left");
}

static UPlayerStats* MakeStats(UBOOL MultiPlayer)
{
	UPlayerStats* const Stats = ConstructObject<UPlayerStats>(UPlayerStats::StaticClass());
	Stats->bRecording = 1;
	Stats->bMultiPlayer = MultiPlayer;
	for (INT i = 0; i < 80; ++i)
		Stats->MapNames.AddItem(FName(*FString::Printf(TEXT("Map%i"), i)));
	Stats->ComboNames.AddItem(FName(TEXT("Combo")));
	Stats->RungNames.AddItem(FName(TEXT("Rung")));
	Stats->Initialize();
	return Stats;
}

static void TestStatistics()
{
	UPlayerStats* const Profile = MakeStats(0);
	UPlayerStats* const Match = MakeStats(1);
	Expect(Profile->StatsCache.Num() == 14016 && Match->StatsCache.Num() == 1216, "the size of the statistics is part of the file");

	const INT Kills = 19, Spree = 4, FirstMap = 64, Rung = 19 * 64;
	Profile->SetIntStat(Kills, 10, 0);
	Profile->SetIntStat(Kills, 5, 1);
	Profile->SetIntStat(27, 5, 0);
	Expect(Profile->GetIntStat(Kills) == 15 && !Profile->GetIntStat(27) && !Profile->StatsCache(27), "whole numbers");
	Profile->SetIntStatIfHigher(Spree, 6);
	Profile->SetIntStatIfHigher(Spree, 5);
	Expect(Profile->GetIntStat(Spree) == 6, "the highest one");
	Profile->bRecording = 0;
	Profile->SetIntStat(Kills, 1, 0);
	Expect(Profile->GetIntStat(Kills) == 15, "nothing is recorded");
	Profile->bRecording = 1;

	const auto Fraction = [](UPlayerStats* Stats, INT Place) -> FLOAT& { return *(FLOAT*)&Stats->StatsCache(Place); };
	const INT LastMap = 64 * 12 + 3 * 10, AfterMaps = 64 * 13;		// The 70th of six in a table.
	Match->SetIntStat(Kills, 3, 0);
	Match->SetIntStat(Spree, 4, 0);
	Match->StatsCache(LastMap) = 2;
	Match->StatsCache(FirstMap + 6) = 9;
	Fraction(Match, FirstMap + 7) = 80.5f;
	Fraction(Match, FirstMap + 9) = 1.5f;
	Fraction(Profile, FirstMap + 7) = 95.f;
	Fraction(Profile, FirstMap + 9) = 2.f;
	Fraction(Profile, FirstMap + 8) = 33.f;
	Profile->Merge(*Match, 0);
	Profile->Merge(*Match, 0);
	Expect(Profile->GetIntStat(Kills) == 21 && Profile->GetIntStat(Spree) == 6, "sums and records");
	Expect(Profile->StatsCache(LastMap) == 4 && Profile->StatsCache(FirstMap + 6) == 9 && !Profile->StatsCache(AfterMaps), "maps");
	Expect(Fraction(Profile, FirstMap + 7) == 80.5f && Fraction(Profile, FirstMap + 8) == 33.f && Fraction(Profile, FirstMap + 9) == 2.f, "times");

	UPlayerStats* const Ladder = MakeStats(0);
	Ladder->SetIntStat(Kills, 100, 0);
	Ladder->StatsCache(Rung) = 2;
	Ladder->StatsCache(Rung + 2) = 50;
	Fraction(Ladder, Rung + 4) = 60.f;
	Profile->StatsCache(Rung) = 3;
	Profile->StatsCache(Rung + 2) = 70;
	Fraction(Profile, Rung + 4) = 40.f;
	Profile->Merge(*Ladder, 1);
	Expect(Profile->GetIntStat(Kills) == 21, "challenges leave the rest alone");
	Expect(Profile->StatsCache(Rung) == 3 && Profile->StatsCache(Rung + 2) == 50 && Fraction(Profile, Rung + 4) == 60.f, "the best and the latest result");
	Profile->Merge(*Match, 1);
	Expect(Profile->StatsCache(Rung) == 3, "a match without challenges");
	Profile->ResetValues();
	Expect(!Profile->GetIntStat(Kills) && Profile->StatsCache.Num() == 14016, "reset");
}

int main()
{
	static FSystemFileManager Files;
	GFileManager = &Files;
	Files.DeleteDirectory(TEXT("ProfileTests"), 0, 1);
	Files.MakeDirectory(TEXT("ProfileTests"));
	Files.SetDefaultDirectory(TEXT("ProfileTests"));
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("ProfileTests.ini"), TEXT("ProfileTestsUser.ini"), 0);
	GLog = GNull;
	UObject::StaticInit();

	TestFiles();
	TestStatistics();
	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
