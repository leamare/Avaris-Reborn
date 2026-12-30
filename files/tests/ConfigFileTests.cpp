// The files with settings: how they are read, changed, and written.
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
#include <iterator>
#include <string>

namespace
{
    int Failures = 0;
    void Expect(bool Condition, const char* What)
    {
        if (!Condition)
        {
            std::fprintf(stderr, "ConfigFileTests: %s\n", What);
            ++Failures;
        }
    }
    void Put(const char* Name, const std::string& Text)
    {
        std::ofstream(Name, std::ios::binary) << Text;
    }
    std::string Get(const char* Name)
    {
        std::ifstream File(Name, std::ios::binary);
        std::string Text((std::istreambuf_iterator<char>(File)), {});
        std::string Plain;
        for (char Char : Text)
            if (Char != '\r')
                Plain += Char;
        return Plain;
    }
    std::string Value(FConfigCacheIni& Config, const char* Section, const char* Key, const char* File = NULL)
    {
        FString Text("untouched");
        return Config.GetString(Section, Key, Text, File) ? *Text : "none:" + std::string(*Text);
    }

    void Reading()
    {
        Put("Main.ini",
            "Early=1\n\n[One]\r\nPlain= two words \r\n;Note=kept\nList=a\nList=b\nlist=c\nno pair\nEmpty=\n"
            "Quoted=\" in \\\"quotes\\\" \\\\ \\41\" rest\nOpen=\"no end\nHex=\"\\4\n[Two]\nA=1=2\n[ONE]\nMore=x");
        FConfigCacheIni Config;
        Config.Init("Main.ini", "Player.ini", 0);
        Expect(Value(Config, "One", "Early") == "none:", "a line before the first section got into one");
        Expect(Value(Config, "one", "plain") == " two words ", "blanks of a value were lost");
        Expect(Value(Config, "One", "Quoted") == " in \"quotes\" \\ A", "a value in quotes is wrong");
        Expect(Value(Config, "One", "Open") == "no end", "a value without its second quote is wrong");
        Expect(Value(Config, "One", "Hex") == "", "half a character was read past the end of the line");
        Expect(Value(Config, "Two", "A") == "1=2", "a value with an equals sign is wrong");
        Expect(Value(Config, "One", "More") == "x", "a section that comes again was not added to the first");
        Expect(Value(Config, "One", "List") == "c", "not the last of several values was given");
        TArray<FString> List;
        Expect(Config.GetArray("One", "List", List) == 3 && List(0) == "a" && List(2) == "c", "a list is not in the order of the file");
        Expect(Config.GetArray("One", "None", List) == 0 && List.Num() == 0, "a missing list has values");
        Expect(Value(Config, "One", "Plain", "Missing.ini") == "none:", "a missing file has values");
        Expect(!std::filesystem::exists("Missing.ini"), "asking made a file");

        // The parts of a section, in room for all and for less.
        char Text[64];
        std::memset(Text, '#', sizeof(Text));
        Expect(Config.GetSection("Two", Text, 7) && std::memcmp(Text, "A=1=2\0\0#", 8) == 0, "a section is packed wrongly");
        std::memset(Text, '#', sizeof(Text));
        Expect(Config.GetSection("Two", Text, 6) && Text[0] == 0 && Text[1] == '#', "a section was written past its room");
        Expect(!Config.GetSection("Three", Text, sizeof(Text)) && Text[0] == 0, "a missing section was given");
    }

    void Changing()
    {
        Put("Main.ini", "[One]\nFlag=True\nCase=word\nNumber=5\n");
        std::filesystem::remove("Player.ini");
        {
            FConfigCacheIni Config;
            Config.Init("Main.ini", "Player.ini", 0);
            UBOOL Flag = 0;
            INT Number = 0;
            FLOAT Real = 0.f;
            Expect(Config.GetBool("One", "Flag", Flag) && Flag == 1, "a flag is wrong");
            Expect(Config.GetInt("One", "Number", Number) && Number == 5, "a number is wrong");
            Expect(!Config.GetInt("One", "Other", Number) && Number == 5, "a missing number changed the variable");
            Config.SetFloat("One", "Huge", 1e38f);
            Expect(Config.GetFloat("One", "Huge", Real) && Real == 1e38f, "a huge number did not come back");

            Config.Flush(0);
            const auto Before = std::filesystem::last_write_time("Main.ini");
            Config.SetString("One", "Case", "word");
            Config.SetInt("One", "Number", 5);
            Config.Flush(0);
            Expect(std::filesystem::last_write_time("Main.ini") == Before, "the same values were written again");
            Config.SetString("One", "Case", "Word");

            // All names of the file of the player are one file.
            Config.SetString("Input", "Space", "Jump", "User");
            Expect(Value(Config, "Input", "Space", "User.ini") == "Jump" && Value(Config, "Input", "Space", "player") == "Jump",
                "the short names of a file are not the same file");

            const std::string Long(6000, 'x');
            const char* const Texts[] = { " lead", "two\r\nlines", "\"half", " a\\b \"c\" ", "a\\b", Long.c_str() };
            for (int Index = 0; Index < 6; ++Index)
                Config.SetString("Texts", *FString::Printf("T%i", Index), Texts[Index]);
            Config.SetString("Texts", "Own", "\"in quotes\"");
            Config.Flush(1);
            for (int Index = 0; Index < 6; ++Index)
                Expect(Value(Config, "Texts", *FString::Printf("T%i", Index)) == Texts[Index], "a text changed on its way through the file");
            Expect(Value(Config, "Texts", "Own") == "in quotes", "the quotes of a tool were not kept as they are");
            Expect(Value(Config, "One", "Case") == "Word", "a change of capital letters was not written");
        }
        Expect(Get("Player.ini") == "[Input]\nSpace=Jump\n\n", "a file is not written as expected");
        Expect(Get("Main.ini").find("a\\b\n") != std::string::npos, "a path got quotes");
    }

    void Lists()
    {
        Put("Main.ini", "[One]\nMap=a\nOther=1\nMap=b\n");
        FConfigCacheIni Config;
        Config.Init("Main.ini", "Player.ini", 0);
        TArray<FString> Maps;
        new(Maps) FString("c");
        new(Maps) FString("d");
        Config.SetArray("One", "Map", Maps);
        Config.Flush(0, "Main", "Copy.ini");
        Expect(Get("Copy.ini") == "[One]\nOther=1\nMap=c\nMap=d\n\n", "a list was not replaced");
        Expect(Get("Main.ini").find("Map=a") != std::string::npos, "the file itself changed as well as the copy");
    }

    void Removing()
    {
        Put("Main.ini", "[One]\nA=1\n");
        Put("Tools.ini", "[One]\nA=1\n[Two]\nB=2\n");
        FConfigCacheIni Config;
        Config.Init("Main.ini", "Player.ini", 0);
        Config.SetString("One", "A", "2");
        Config.EmptySection("One", "Tools");
        Expect(Get("Tools.ini") == "[Two]\nB=2\n\n", "a section was not removed from the file");
        Expect(Get("Main.ini") == "[One]\nA=1\n", "removing a section wrote another file");
        Config.EmptySection("Two", "Tools");
        Expect(!std::filesystem::exists("Tools.ini"), "an empty file was left");

        Config.Detach("Main.ini");
        Config.EmptySection("One");
        Expect(Get("Main.ini") == "[One]\nA=1\n", "a file that is not to be written was changed");

        Put("Tools.ini", "[One]\nA=1\n");
        Expect(Value(Config, "One", "A", "Tools") == "none:", "an emptied file was read again unasked");
        Config.UnloadFile("Tools");
        Expect(Value(Config, "One", "A", "Tools") == "1", "a file was not forgotten by its short name");
    }

    void Comparing()
    {
        Put("A.ini", "[One]\nA=x\n");
        Put("B.ini", "[One]\nA=X\n");
        FConfigFile A, B, C;
        A.Read("A.ini");
        B.Read("B.ini");
        C.Read("A.ini");
        *C.Find("One")->Find(FName("A")) = "\"x\"";
        Expect(A != B && A == C, "files are compared wrongly");
        C.Read("Missing.ini");
        Expect(C.Num() == 0, "a missing file left old values");
    }
}

int main()
{
    static FSystemMalloc Malloc;
    static FSystemFileManager Files;
    GMalloc = &Malloc;
    GLog = GNull;
    GFileManager = &Files;
    FName::StaticInit();

    const std::filesystem::path Start = std::filesystem::current_path();
    const std::filesystem::path Place = Start / "ConfigFileTests.dir";
    std::filesystem::remove_all(Place);
    std::filesystem::create_directories(Place);
    std::filesystem::current_path(Place);
    Reading();
    Changing();
    Lists();
    Removing();
    Comparing();
    std::filesystem::current_path(Start);
    std::filesystem::remove_all(Place);

    if (!Failures)
        std::puts("ConfigFileTests: passed");
    std::fflush(NULL);
    std::_Exit(Failures != 0);
}
