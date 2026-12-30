// The log file and the messages on the console.
#include <cerrno>

#include "CorePrivate.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "SystemMalloc.h"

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
            std::fprintf(stderr, "MessageTests: %s\n", What);
            ++Failures;
        }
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

    class FKeeper : public FOutputDevice
    {
    public:
        std::string Text;
        void Serialize(const TCHAR* Message, EName) { Text += Message; Text += '|'; }
    };
    class FBroken : public FArchive
    {
    public:
        void Serialize(void*, INT) { throw 1; }
    };
    class FReport : public FErrorReport
    {
    public:
        std::string Shown;
        void Show(const TCHAR* Text) { Shown = Text; }
    };
    class FPlace : public FContextSupplier
    {
    public:
        FString GetContext() { return TEXT("Pawn.uc(12)"); }
    };

    void LogFile()
    {
        FKeeper Hook;
        const std::string Long(9000, 'y');
        {
            FLogFile Log;
            std::strcpy(Log.Filename, "Test.log");
            Expect(!std::filesystem::exists("Test.log"), "the log was made before there was a message");
            GLogHook = &Hook;
            Log.Logf(TEXT("%s"), "100% %s");
            Log.Serialize(Long.c_str(), NAME_Warning);
            Log.Serialize(TEXT("window"), NAME_Title);
            const std::string Now = Get("Test.log");
            Expect(Now.find("Log: 100% %s\n") != std::string::npos, "a message is not in the file at once");

            // While an error is reported, an error of the log itself is swallowed.
            GIsCriticalError = 1;
            Log.Serialize(TEXT("last words"), NAME_Critical);
            GIsCriticalError = 0;
            GLogHook = NULL;
        }
        const std::string All = Get("Test.log");
        Expect(All.rfind("Log: Log file open, ", 0) == 0, "the first line is wrong");
        Expect(All.find("Warning: " + Long + "\n") != std::string::npos, "a long message was cut");
        Expect(All.find("Critical: last words\nLog: Log file closed, ") != std::string::npos, "the end of the log is wrong");
        Expect(All.find("window") == std::string::npos, "the title of the window is in the log");
        Expect(Hook.Text.find("100% %s|") != std::string::npos && Hook.Text.find("window|") != std::string::npos, "the hook did not get the messages");

        FLogFile Nowhere;
        std::strcpy(Nowhere.Filename, "no/such/directory/Test.log");
        Nowhere.Logf(TEXT("lost"));
        Nowhere.Logf(TEXT("lost too"));
        Expect(!Nowhere.LogAr, "a log was made in a missing directory");
    }

    // The names on the command line. A log that can not be written does not end the program while it reports an error.
    void LogNames()
    {
        const std::string Old = appCmdLine();
        TCHAR* const Line = const_cast<TCHAR*>(appCmdLine());
        std::strcpy(Line, "LOG=Second.log ABSLOG=First.log");
        {
            FLogFile Log;
            Log.Logf(TEXT("here"));
            Expect(!std::strcmp(Log.Filename, "First.log") && Get("First.log").find("here") != std::string::npos, "ABSLOG does not come before LOG");
        }
        std::strcpy(Line, "LOG=Second.log");
        {
            FLogFile Log;
            Log.Logf(TEXT("here"));
            Expect(Get("Second.log").find("here") != std::string::npos, "LOG does not name the log");
        }
        std::strcpy(Line, Old.c_str());

        FLogFile Log;
        FBroken Broken;
        Log.LogAr = &Broken;
        bool Thrown = false;
        try { Log.Serialize(TEXT("x"), NAME_Log); } catch (int) { Thrown = true; }
        Expect(Thrown, "an error of the log is lost");
        GIsCriticalError = 1;
        Log.Serialize(TEXT("x"), NAME_Critical);
        GIsCriticalError = 0;
        Log.LogAr = NULL;
    }

    void Report()
    {
        for (EName Event : {NAME_Error, NAME_FriendlyError})
        {
            FReport Error;
            FKeeper Log;
            FOutputDevice* const OldLog = GLog;
            GLog = &Log;
            GIsGuarded = 1;
            GIsCriticalError = 0;
            const std::string Long(5000, 'z');
            bool Thrown = false;
            try { Error.Serialize(Event == NAME_Error ? TEXT("it broke %s") : Long.c_str(), Event); } catch (int) { Thrown = true; }
            Expect(Thrown && GIsCriticalError, "an error does not go up");
            appStrncat(GErrorHist, TEXT("Tick"), ARRAY_COUNT(GErrorHist));
            try { Error.Serialize(TEXT("again"), NAME_Error); } catch (int) {}
            Error.HandleError();
            Expect(Log.Text.find("Error reentered: again|") != std::string::npos, "a second error is not in the log");
            if (Event == NAME_Error)
                Expect(Error.Shown.rfind("it broke %s\r\n\r\n", 0) == 0 && Error.Shown.find("Tick") != std::string::npos, "the report lacks a part");
            else
                Expect(Error.Shown.find("Tick") == std::string::npos && Error.Shown.rfind("zzz", 0) == 0, "the player sees names of functions");
            GLog = OldLog;
            GIsCriticalError = 0;
            GIsGuarded = 0;
        }
    }

    void Questions()
    {
        FConsoleMessages Messages;
        GIsClient = 1;
        const std::pair<const char*, UBOOL> Answers[] = {{"y\n", 1}, {"Yes\n", 1}, {"n\n", 0}, {"\n", 0}, {"", 0}};
        for (const auto& Answer : Answers)
        {
            std::ofstream("Answer.txt", std::ios::binary) << Answer.first;
            Expect(std::freopen("Answer.txt", "r", stdin) && Messages.YesNof(TEXT("Really?")) == Answer.second, "an answer is taken wrongly");
        }
        GIsClient = 0;
    }

    void Console()
    {
        FKeeper Log, Second;
        FPlace Place;
        FConsoleMessages Messages;
        FOutputDevice* const OldLog = GLog;
        GLog = &Log;
        Messages.AuxOut = &Second;
        Messages.Log(NAME_Heading, TEXT("Core"));
        Messages.Log(NAME_SubHeading, TEXT("Parsing"));
        Messages.Log(NAME_Warning, TEXT("odd"));
        Messages.SetContext(&Place);
        Messages.Log(NAME_ScriptWarning, TEXT("odd %s"));
        Messages.Log(NAME_Error, TEXT("bad"));
        Messages.Log(NAME_Progress, TEXT("50%"));
        Messages.Log(NAME_Title, TEXT("title"));
        GLog = OldLog;
        Expect(Log.Text == "--------------------Core--------------------|Parsing...|odd|Pawn.uc(12) : ScriptWarning, odd %s|Pawn.uc(12) : Error, bad|",
            "the messages in the log are wrong");
        Expect(Log.Text == Second.Text, "the second log did not get the messages");
        Expect(Messages.WarningCount == 2 && Messages.ErrorCount == 1, "warnings and errors are counted wrongly");
        Expect(Messages.YesNof(TEXT("Really?")) == 1, "a program without a user was asked");

        Messages.BeginSlowTask(TEXT("One"), 0);
        Messages.BeginSlowTask(TEXT("Two"), 0);
        Messages.EndSlowTask();
        Expect(GIsSlowTask, "the outer of two tasks ended with the inner one");
        Messages.EndSlowTask();
        Expect(!GIsSlowTask, "a task did not end");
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
    const std::filesystem::path Place = Start / "MessageTests.dir";
    std::filesystem::remove_all(Place);
    std::filesystem::create_directories(Place);
    std::filesystem::current_path(Place);
    LogFile();
    Console();
    LogNames();
    Questions();
    Report();
    std::filesystem::current_path(Start);
    std::filesystem::remove_all(Place);

    if (!Failures)
        std::puts("MessageTests: passed");
    std::fflush(NULL);
    std::_Exit(Failures != 0);
}
