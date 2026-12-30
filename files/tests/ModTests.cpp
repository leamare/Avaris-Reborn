#include <cerrno>

#include "CorePrivate.h"
#include "SystemFiles.h"
#include "SystemMalloc.h"
#include "FConfigCacheIni.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace
{
    int Failures = 0;
    void Check(bool Passed, const char* What)
    {
        if (!Passed)
        {
            std::fprintf(stderr, "ModTests: %s\n", What);
            ++Failures;
        }
    }
    void Write(const std::filesystem::path& Path, const char* Text)
    {
        std::filesystem::create_directories(Path.parent_path());
        std::ofstream(Path) << Text;
    }
    std::string Values(FConfigFile& File, const TCHAR* Section, const TCHAR* Key)
    {
        std::string Text;
        TArray<FString> List;
        if (FConfigSection* Found = File.Find(Section))
            Found->MultiFind(FName(Key), List);
        for (INT i = List.Num() - 1; i >= 0; i--)
            Text += std::string(*List(i)) + (i ? " " : "");
        return Text;
    }
    std::string Joined(const TArray<FString>& List)
    {
        std::string Text;
        for (INT i = 0; i < List.Num(); i++)
            Text += (i ? " " : "") + std::string(*List(i));
        return Text;
    }
}

int main()
{
    static FSystemMalloc Malloc;
    FSystemFileManager Files;
    GMalloc = &Malloc;
    GFileManager = &Files;
    FName::StaticInit();

    char Name[] = "/tmp/avaris-mods-XXXXXX";
    if (!mkdtemp(Name))
        return 1;
    const std::filesystem::path Root = Name;
    Write(Root / "System/Default.ini", "[List]\nMap=A\nMap=B\nMap=C\n[Other]\nKept=1\n[Core.System]\nPaths=../System/*.u\n");
    Write(Root / "Good-Mod/UC2Mod.ini", "[MOD]\nModTitle=Good Mod\n");
    Write(Root / "Good-Mod/System/Default.ini", "[List]\n+Map=D\n+Map=A\n-Map=B\n[Other]\nNew=x\nNew=y\n");
    Write(Root / "Second/UC2Mod.ini", "[mod]\nmodtitle=Second\n");
    Write(Root / "Second/System/Default.ini", "[List]\nMap=X\nMap=Y\n");
    Write(Root / "NoTitle/UC2Mod.ini", "[MOD]\nModDesc=Nothing\n");
    Write(Root / "NoFile/Readme.txt", "");
    Write(Root / "Bad Name/UC2Mod.ini", "[MOD]\nModTitle=Bad\n");
    if (chdir((Root / "System").c_str()))
        return 1;

    Check(Joined(appFindMods()) == "Good-Mod Second", "found other mods than Good-Mod and Second");
    Check(appModValue("../Good-Mod", "ModTitle").Len() == 0, "accepted a path as the name of a mod");
    Check(appModValue("Good-Mod", "ModTitle") == FString("Good Mod"), "did not read the title");

    FConfigFile Added;
    Added.Read("Default.ini");
    Added.Combine("../Good-Mod/System/Default.ini");
    Check(Values(Added, "List", "Map") == "A C D", "adding and removing values failed");
    Check(Values(Added, "Other", "New") == "x y" && Values(Added, "Other", "Kept") == "1", "a new list or an old value is missing");
    FConfigFile Replaced;
    Replaced.Read("Default.ini");
    Replaced.Combine("../Second/System/Default.ini");
    Check(Values(Replaced, "List", "Map") == "X Y", "replacing a list failed");

    Check(appModFile("Default.ini").Len() == 0, "used files of a mod without a mod");
    std::strcpy(GModName, "Good-Mod");
    Check(appModFile("Default.ini") == FString("../Good-Mod/System/Default.ini"), "the file of the mod is elsewhere");
    Check(appModFile("../System/Default.ini").Len() == 0, "looked for a path in the mod");
    {
        FConfigCacheIni Config;
        FConfigFile* File = Config.Find("Default.ini", 0);
        Check(File && Values(*File, "List", "Map") == "A C D" && File->NoSave, "a file of the game and the mod is not read together or could be saved");
    }

    std::filesystem::remove_all(Root);
    if (Failures)
        return 1;
    std::puts("ModTests: mods are found by their title, their settings add to, remove from and replace those of the game");
    return 0;
}
