// The start of the engine, whole files at once, the search for packages, and texts of a language.
#include "CorePrivate.h"
#include "SystemFiles.h"
#include "Messages.h"
#include "FConfigCacheIni.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
    int Failures = 0;
    void Expect(bool Condition, const char* What)
    {
        if (!Condition)
        {
            std::fprintf(stderr, "FileUtilityTests: %s\n", What);
            ++Failures;
        }
    }
    void Put(std::string Name, const std::string& Text)
    {
        for (char& Char : Name)
            if (Char == '\\')
                Char = '/';
        const std::filesystem::path Path(Name);
        if (Path.has_parent_path())
            std::filesystem::create_directories(Path.parent_path());
        std::ofstream(Name, std::ios::binary) << Text;
    }
    std::string Get(const char* Name)
    {
        std::ifstream File(Name, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(File)), {});
    }
    std::string Load(const std::string& Content)
    {
        Put("Text.txt", Content);
        FString Text = TEXT("before");
        return appLoadFileToString(Text, TEXT("Text.txt")) ? *Text : "failed";
    }

    void WholeFiles()
    {
        Expect(Load("one\r\ntwo") == "one\r\ntwo" && Load("") == "" && Load("x") == "x", "a text file is wrong");
        Expect(Load(std::string("\xff\xfe" "a\0b\0", 6)) == "ab" && Load(std::string("\xfe\xff" "\0a\0b", 6)) == "ab", "a file with wide letters is wrong");
        Expect(Load("\xff\xfe" "a") == "\xff\xfe" "a" && Load("\xff\xfe") == "", "a short file with a mark is wrong");
        Expect(Load("\xef\xbb\xbf" "a\xc3\xbc\xe2\x80\x94") == "a\xfc\x97" && Load("\xef\xbb\xbf") == "", "a file in UTF-8 is wrong");
        FString Text = TEXT("before");
        Expect(!appLoadFileToString(Text, TEXT("None.txt")) && Text == TEXT("before"), "a missing text was read");

        TArray<BYTE> Bytes;
        Put("Bytes.bin", std::string("\0\1\2", 3));
        Expect(appLoadFileToArray(Bytes, TEXT("Bytes.bin")) && Bytes.Num() == 3 && Bytes(2) == 2, "a file of bytes is wrong");
        Expect(!appLoadFileToArray(Bytes, TEXT("None.bin")) && Bytes.Num() == 3, "a missing file was read");
        Expect(appSaveArrayToFile(Bytes, TEXT("Copy.bin")) && Get("Copy.bin") == std::string("\0\1\2", 3), "bytes were not saved");
        Put("Bytes.bin", "");
        Expect(appLoadFileToArray(Bytes, TEXT("Bytes.bin")) && Bytes.Num() == 0, "an empty file is wrong");
        Expect(appSaveArrayToFile(Bytes, TEXT("Copy.bin")) && Get("Copy.bin").empty() && std::filesystem::exists("Copy.bin"), "no bytes were not saved");
        Expect(appSaveStringToFile(TEXT("a\nb"), TEXT("Copy.txt")) && Get("Copy.txt") == "a\nb", "a text was not saved");
        Expect(!appSaveStringToFile(TEXT(""), TEXT("Empty.txt")) && !std::filesystem::exists("Empty.txt"), "an empty text was saved");
        Expect(!appSaveStringToFile(TEXT("a"), TEXT("None/Copy.txt")), "a text was saved nowhere");
    }

    void Pictures()
    {
        DWORD Colors[6] = {0x010203, 0x040506, 0x070809, 0x0a0b0c, 0x0d0e0f, 0x101112};
        const std::string Wanted = std::string("BM\x4e\0\0\0\0\0\0\0\x36\0\0\0\x28\0\0\0\3\0\0\0\2\0\0\0\1\0\x18\0\0\0\0\0\x18\0\0\0", 38) + std::string(16, '\0') +
            std::string("\x0c\x0b\x0a\x0f\x0e\x0d\x12\x11\x10\0\0\0\3\2\1\6\5\4\x9\x8\x7\0\0\0", 24);
        Expect(appSaveBitmap(TEXT("One.bmp"), 3, 2, Colors) && Get("One.bmp") == Wanted, "a picture is wrong");
        Expect(!appSaveBitmap(TEXT("Two.bmp"), 0, 2, Colors) && !appSaveBitmap(TEXT("Two.bmp"), 3, 2, NULL), "no picture was saved");
        Put("Shot00000.bmp", "");
        Expect(appCreateBitmap(TEXT("Shot"), 3, 2, Colors) && Get("Shot00001.bmp") == Wanted, "a picture with a number is wrong");
        Expect(appCreateBitmap(TEXT("Shot"), 3, 2, Colors) && std::filesystem::exists("Shot00002.bmp"), "the second picture got no number");
    }

    std::string Find(const char* Name, const FGuid* Guid = NULL)
    {
        TCHAR Path[256] = TEXT("");
        if (!appFindPackageFile(Name, Guid, Path))
            return "none";
        std::string Found = Path;
        for (char& Char : Found)
            if (Char == '\\')
                Char = '/';
        return Found;
    }
    void Packages()
    {
        Put("Here.dat", "x");
        Put("Maps/One.unr", "x");
        Put("Textures/One.utx", "x");
        Put("Textures/Two.int_utx", "x");
        Put("Textures/Two.fra_utx", "x");
        Put("Textures/Two.utx", "x");
        const FGuid Guid(1, 2, 3, 4);
        Expect(Find("Here.dat") == "Here.dat", "a file with its whole name was not found");
        Expect(Find("One") == "Maps/One.unr", "the first of two packages was not found");
        Expect(Find("One.utx") == "Textures/One.utx", "a package with its extension was not found");
        Expect(Find("oNE") != "none", "the case of letters matters");
        Expect(Find("None") == "none" && Find("None", &Guid) == "none", "a package that is not there was found");
        Expect(Find("Two") == "Textures/Two.utx", "a package of another language was found");
        Put(std::string("One") + DLLEXT, "x");
        Expect(Find((std::string("One") + DLLEXT).c_str()) == "none", "a library was taken for a package");
        Expect(Find(std::string(300, 'x').c_str()) == "none", "a long name is wrong");

        UObject::SetLanguage(TEXT("fra"));
        Expect(Find("Two") == "Textures/Two.fra_utx" && Find("One") == "Maps/One.unr", "a package of the language was not found");
        UObject::SetLanguage(TEXT("int"));

        const std::string Cached = std::string("Cache/") + Guid.String() + ".uxx";
        Put(Cached, "x");
        const auto Old = std::filesystem::last_write_time(Cached) - std::chrono::hours(1000);
        std::filesystem::last_write_time(Cached, Old);
        Expect(Find("None", &Guid) == Cached, "a downloaded package was not found");
        Expect(std::filesystem::last_write_time(Cached) > Old + std::chrono::hours(900), "a downloaded package that is used gets old");
        Expect(Find("One", &Guid) == "Maps/One.unr" && Find("None") == "none", "a downloaded package was used without need");

        TCHAR First[256], Second[256];
        appCreateTempFilename(TEXT("Cache"), First);
        Put(First, "x");
        appCreateTempFilename(TEXT("Cache"), Second);
        Expect(std::strcmp(First, Second) && !std::strncmp(First, "Cache", 5) && !std::strcmp(First + std::strlen(First) - 4, ".tmp"), "a name for a short time is wrong");
    }

    void Languages()
    {
        const std::string Folder = UObject::GetDefaultLocalizationFolder();
        Put((Folder + "Game.int"), "[General]\nHello=Hello\nOnly=Only English\n[Errors]\nBad=Bad\n[Progress]\nBad=Slow\n[Query]\nBad=Really\n");
        Put((Folder + "Game.fra"), "[General]\nHello=Bonjour\n");
        Expect(!std::strcmp(LocalizeGeneral(TEXT("Hello"), TEXT("Game")), "Hello") && !std::strcmp(LocalizeError(TEXT("Bad"), TEXT("Game")), "Bad"), "a text was not found");
        Expect(!std::strcmp(LocalizeProgress(TEXT("Bad"), TEXT("Game")), "Slow") && !std::strcmp(LocalizeQuery(TEXT("Bad"), TEXT("Game")), "Really"), "a text of another kind was not found");
        Expect(!std::strcmp(Localize(TEXT("Errors"), TEXT("None"), TEXT("Game"), TEXT("int")), "<?int?Game.Errors.None?>"), "a missing text is wrong");
        Expect(!*Localize(TEXT("Errors"), TEXT("None"), TEXT("Game"), TEXT("int"), 1), "a missing text was not left out");
        TCHAR Text[16];
        Expect(LocalizePropertyValue(TEXT("General"), TEXT("Only"), TEXT("Game"), Text, 16, TEXT("int"), 0) && !std::strcmp(Text, "Only English"), "a text of a property is wrong");
        Expect(!LocalizePropertyValue(TEXT("General"), TEXT("None"), TEXT("Game"), Text, 16, TEXT("int"), 1) && !*Text, "a missing text of a property is wrong");

        UObject::SetLanguage(TEXT("fra"));
        const bool OneFolder = !std::strcmp(UObject::GetLocalizationFolder(), Folder.c_str());
        if (!OneFolder)
            Put((std::string(UObject::GetLocalizationFolder()) + "Game.fra"), "[General]\nHello=Bonjour\n");
        Expect(!std::strcmp(LocalizeGeneral(TEXT("Hello"), TEXT("Game")), "Bonjour"), "a text of the language was not found");
        Expect(!std::strcmp(LocalizeGeneral(TEXT("Only"), TEXT("Game")), "Only English"), "a text without translation was not found in English");

        // The names of maps can stay in English while the rest is translated.
        const std::string Texts = UObject::GetLocalizationFolder();
        Put((Folder + "DM-Fury.int"), "[LevelInfo0]\nTitle=Fury\n[LevelSummary]\nTitle=Fury\n[ZoneInfo0]\nLocationName=Hall\n");
        Put((Texts + "DM-Fury.fra"), "[LevelInfo0]\nTitle=Furie\n[LevelSummary]\nTitle=Furie\n[ZoneInfo0]\nLocationName=Salle\n");
        Put((Texts + "DM-Deck_16.fra"), "[LevelSummary]\nTitle=Pont\n");
        const auto Shows = [](const TCHAR* Section, const TCHAR* Key, const TCHAR* Map, const char* Wanted) { return !std::strcmp(Localize(Section, Key, Map), Wanted); };
        Expect(Shows(TEXT("LevelSummary"), TEXT("Title"), TEXT("DM-Fury"), "Furie") && Shows(TEXT("LevelInfo0"), TEXT("Title"), TEXT("DM-Fury"), "Furie"), "the name of a map is not translated");
        GConfig->SetBool(TEXT("Engine.Engine"), TEXT("TranslateMapNames"), 0);
        Expect(Shows(TEXT("LevelSummary"), TEXT("Title"), TEXT("DM-Fury"), "Fury") && Shows(TEXT("LevelInfo0"), TEXT("Title"), TEXT("DM-Fury"), "Fury"), "the name of a map is translated against the wish");
        Expect(Shows(TEXT("LevelSummary"), TEXT("Title"), TEXT("DM-Deck_16"), "Deck 16"), "a map without an English name has none");
        Expect(Shows(TEXT("ZoneInfo0"), TEXT("LocationName"), TEXT("DM-Fury"), "Salle") && Shows(TEXT("General"), TEXT("Hello"), TEXT("Game"), "Bonjour"), "more than the names of maps stays in English");
        GConfig->SetBool(TEXT("Engine.Engine"), TEXT("TranslateMapNames"), 1);
        UObject::SetLanguage(TEXT("int"));
    }
}

int main()
{
    static FSystemFileManager Files;
    static FLogFile Log;
    static FConsoleErrors Error;
    static FConsoleMessages Messages;
    const std::filesystem::path Start = std::filesystem::current_path();
    const std::filesystem::path Place = Start / "FileUtilityTests.dir";
    std::filesystem::remove_all(Place);
    std::filesystem::create_directories(Place / "System");
    std::filesystem::current_path(Place / "System");
    Put("Default.ini", "[Core.System]\nPurgeCacheDays=30\nCachePath=Cache\nCacheExt=.uxx\nPaths=Maps/*.unr\nPaths=Textures/*.utx\n[Engine.Engine]\nLanguage=int\n");
    Put("DefUser.ini", "[Player]\nName=x\n");

    GIsStarted = 1;
    appInit(TEXT("Test"), TEXT("Test -STRICT -NOHOMEDIR USERINI=Player.ini LOG=Test.log"), &Log, &Error, &Messages, &Files, FConfigCacheIni::Factory, 1);
    Expect(!std::strcmp(appCmdLine(), "Test -STRICT -NOHOMEDIR USERINI=Player.ini LOG=Test.log") && GIsStrict, "the command line is wrong");
    Expect(!std::strcmp(GIni, "Test.ini") && Get("Test.ini") == Get("Default.ini"), "the settings were not made");
    Expect(!std::strcmp(GUserIni, "Player.ini") && Get("Player.ini") == Get("DefUser.ini"), "the settings of the player were not made");
    Expect(GSys && GSys->Paths.Num() == 2 && GSys->PurgeCacheDays == 30, "the settings were not read");

    WholeFiles();
    Pictures();
    Packages();
    Languages();

    appPreExit();
    GIsGuarded = 0;
    appExit();
    Expect(!GConfig && Get("Test.log").find("Exiting.") != std::string::npos, "the engine did not end");

    std::filesystem::current_path(Start);
    std::filesystem::remove_all(Place);
    if (!Failures)
        std::puts("FileUtilityTests: passed");
    std::fflush(NULL);
    std::_Exit(Failures != 0);
}
