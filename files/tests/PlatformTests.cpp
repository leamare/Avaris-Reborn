// The layer over the operating system: time, modules, clipboard, console commands, downloaded files, signals.
#include "CorePrivate.h"
#include "SystemFiles.h"
#include "SystemMalloc.h"
#include "Messages.h"
#include "FConfigCacheIni.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
    int Failures = 0;
    void Expect(bool Condition, const char* What)
    {
        if (!Condition)
        {
            std::fprintf(stderr, "PlatformTests: %s\n", What);
            ++Failures;
        }
    }
    void Put(const char* Name, const std::string& Text) { std::ofstream(Name, std::ios::binary) << Text; }
    std::string Get(const char* Name)
    {
        std::ifstream File(Name, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(File)), {});
    }

    class FLines : public FOutputDevice
    {
    public:
        std::string Text;
        void Serialize(const TCHAR* Line, EName) { Text += Line; Text += "\n"; }
    };
    std::string Run(const char* Command, bool Known = true)
    {
        FLines Lines;
        Expect((GSys->Exec(Command, Lines) != 0) == Known, Command);
        return Lines.Text;
    }

    void Time()
    {
        const DOUBLE Start = appSeconds();
        const SQWORD Cycles = appCycles64();
        appSleep(0.05f);
        const DOUBLE Passed = appSeconds() - Start;
        Expect(Passed >= 0.05 && Passed < 1.0, "a pause has the wrong length");
        const DOUBLE Counted = (appCycles64() - Cycles) * GSecondsPerCycle;
        Expect(Counted >= 0.05 && Counted - Passed < 0.1, "cycles and seconds differ");
        appSleep(-1.f);
        Expect(appSeconds() - Start < 2.0, "a negative pause waits");
        for (INT i = 0; i < 100000; ++i)
        {
            const SQWORD A = appCycles64(), B = appCycles64();
            if (B < A)
            {
                Expect(false, "the time went back");
                break;
            }
        }

        INT Year, Month, WeekDay, Day, Hour, Minute, Second, Part;
        const time_t Before = time(NULL);
        appSystemTime(Year, Month, WeekDay, Day, Hour, Minute, Second, Part);
        tm Value = {};
        Value.tm_year = Year - 1900;
        Value.tm_mon = Month - 1;
        Value.tm_mday = Day;
        Value.tm_hour = Hour;
        Value.tm_min = Minute;
        Value.tm_sec = Second;
        Value.tm_isdst = -1;
        const time_t Read = mktime(&Value);
        Expect(Read >= Before && Read <= Before + 2 && Value.tm_wday == WeekDay && Part >= 0 && Part < 1000, "the date is wrong");
    }

    void Modules()
    {
        void* Program = appGetDllHandle(TEXT("Some/Place/Core"));
        Expect(Program && appGetDllExport(Program, TEXT("GLoadedCore")), "a loaded module was not found");
        Expect(Program && !appGetDllExport(Program, TEXT("NoSuchThing")), "something was found in a module that is not there");
        void* Library = appGetDllHandle(TEXT("libm.so.6"));
        Expect(Library && appGetDllExport(Library, TEXT("cos")), "a library with a version was not found");
        appFreeDllHandle(Library);
        Expect(!appGetDllHandle(TEXT("NoSuchModule")), "a missing module was found");
        Put("Broken.so", "not a module");
        Expect(!appGetDllHandle(*(FString(appBaseDir()) + TEXT("Broken"))), "a broken module was loaded");
    }

    FString Shared;
    void Clipboard()
    {
        appClipboardCopy(TEXT("one"));
        Expect(appClipboardPaste() == TEXT("one"), "the copied text is lost");
        GWriteClipboard = [](const TCHAR* Text) { Shared = Text; };
        GReadClipboard = [] { return Shared + TEXT("!"); };
        appClipboardCopy(TEXT("two"));
        Expect(Shared == TEXT("two") && appClipboardPaste() == TEXT("two!"), "the clipboard of the window is not used");
        GWriteClipboard = NULL;
        GReadClipboard = NULL;
    }

    void Commands()
    {
        std::filesystem::create_directories("List/zeta");
        std::filesystem::create_directories("List/Alpha");
        for (const char* Name : { "List/b.txt", "List/C.txt", "List/a.txt" })
            Put(Name, "x");
        Expect(Run("DIR List/*") == "[Alpha]\n[zeta]\na.txt\nb.txt\nC.txt\n", "a directory is listed wrong");
        Expect(Run("MEMSTAT").find("Memory: ") == 0, "the memory is not shown");
        Expect(Run("CONFIGHASH").size() > 0 && Run("NAMEHASH").size() > 0, "a table is not shown");
        const std::string Last = Run("VIEWNAMES NUM=2");
        Expect(std::count(Last.begin(), Last.end(), '\n') == 2, "the wrong number of names is shown");
        Run("DUMPNAMES AlphaSort=True");
        Expect(Get("0-Names.log").find("ByteProperty\n") != std::string::npos, "the names were not saved");
        Run("NOTHINGLIKETHIS", false);
        Run("DEBUG NOTHING", false);
        Expect(!GIsRequestingExit, "the exit came too early");
        Run("QUIT");
        Expect(GIsRequestingExit, "QUIT does nothing");
        GIsRequestingExit = 0;
        GIsEditor = 1;
        Run("EXIT");
        Expect(!GIsRequestingExit, "the editor was ended by a command");
        GIsEditor = 0;
    }

    void Pages()
    {
        FString Error;
        for (const TCHAR* Address : { TEXT("file:///etc/passwd"), TEXT("sh"), TEXT("ut2004://1.2.3.4"), TEXT("httpx://a"), TEXT("--help") })
        {
            Error = TEXT("");
            appLaunchURL(Address, TEXT(""), &Error);
            Expect(Error.Len() > 0, "something else than a page was opened");
        }
        // A program of the test takes the place of the real one.
        std::filesystem::create_directories("bin");
        Put("bin/xdg-open", "#!/bin/sh\nprintf '%s|%s|%s' \"$#\" \"$1\" \"$LD_LIBRARY_PATH\" > opened.tmp; mv opened.tmp opened\n");
        std::filesystem::permissions("bin/xdg-open", std::filesystem::perms::owner_all);
        const std::string Path = getenv("PATH");
        setenv("PATH", (std::filesystem::current_path().string() + "/bin:" + Path).c_str(), 1);
        setenv("LD_LIBRARY_PATH", "/nowhere", 1);
        const TCHAR* Address = TEXT("https://example.org/?a=$(touch bad)&b=\"x\";touch bad");
        appLaunchURL(Address, TEXT(""), &Error);
        Expect(!Error.Len() && !GIsRequestingExit, "a page was not opened");
        for (INT i = 0; i < 100 && !std::filesystem::exists("opened"); ++i)
            appSleep(0.02f);
        Expect(Get("opened") == std::string("1|") + Address + "|" && !std::filesystem::exists("bad"), "the address was changed or run");
        setenv("PATH", "/nowhere", 1);
        appLaunchURL(Address, TEXT(""), &Error);
        Expect(Error.Len() > 0, "a missing program is not reported");
        setenv("PATH", Path.c_str(), 1);
        unsetenv("LD_LIBRARY_PATH");
    }

    void Cache()
    {
        std::filesystem::create_directories("Cache");
        for (const char* Name : { "Cache/new.uxx", "Cache/old.uxx", "Cache/half.tmp", "Cache/old.txt" })
            Put(Name, "x");
        const auto Old = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 31 + 1);
        std::filesystem::last_write_time("Cache/old.uxx", Old);
        std::filesystem::last_write_time("Cache/old.txt", Old);
        GSys->PurgeCacheDays = 0;
        appCleanFileCache();
        Expect(std::filesystem::exists("Cache/old.uxx") && !std::filesystem::exists("Cache/half.tmp"), "without a limit the wrong files are deleted");
        GSys->PurgeCacheDays = 30;
        appCleanFileCache();
        Expect(!std::filesystem::exists("Cache/old.uxx") && std::filesystem::exists("Cache/new.uxx") && std::filesystem::exists("Cache/old.txt"), "the wrong downloaded files are deleted");
    }

    // What a copy of the program does ends only the copy. Returns how it ended, or -1 after a signal.
    int InCopy(void (*Do)())
    {
        std::fflush(NULL);
        const pid_t Child = fork();
        if (!Child)
        {
            if (!freopen("copy.txt", "w", stderr))
                _exit(99);
            alarm(20);
            Do();
            _exit(98);
        }
        int Status = 0;
        waitpid(Child, &Status, 0);
        return WIFEXITED(Status) ? WEXITSTATUS(Status) : -1;
    }

    void Signals()
    {
        Expect(InCopy([] { raise(SIGTERM); _exit(GIsRequestingExit ? 50 : 51); }) == 50, "SIGTERM does not ask for the end");
        Expect(InCopy([] { raise(SIGTERM); raise(SIGTERM); }) == 128 + SIGTERM, "the second SIGTERM does not end the program");
        Expect(InCopy([] { raise(SIGINT); }) == 128 + SIGINT, "Ctrl+C does nothing while the program starts");
        Expect(InCopy([] { GIsRunning = 1; raise(SIGINT); _exit(GIsRequestingExit ? 50 : 51); }) == 50, "Ctrl+C does not ask for the end");
        Expect(InCopy([] { raise(SIGPIPE); _exit(50); }) == 50, "a closed connection ends the program");

        Expect(InCopy([] { GSys->Exec(TEXT("DEBUG GPF"), *GLog); }) == 1, "a crash ends in another way");
        Expect(Get("copy.txt").find("Crash: SIGSEGV") != std::string::npos, "a crash is not reported");
        const std::string Log = Get("Test.log");
        Expect(Log.find("Crash: SIGSEGV") != std::string::npos && Log.find("Core.so") != std::string::npos && Log.find("Exiting.") != std::string::npos, "a crash is not in the log");
        Expect(InCopy([] { GSys->Exec(TEXT("DEBUG RECURSE"), *GLog); }) == 1, "a full stack ends in another way");
        Expect(Get("copy.txt").find("Crash: SIGSEGV") != std::string::npos, "a full stack is not reported");
        Expect(InCopy([] { abort(); }) == 1, "abort ends in another way");
    }
}

int main()
{
    static FSystemMalloc Malloc;
    static FSystemFileManager Files;
    static FLogFile Log;
    static FConsoleErrors Error;
    static FConsoleMessages Messages;
    const std::filesystem::path Start = std::filesystem::current_path();
    const std::filesystem::path Place = Start / "PlatformTests.dir";
    std::filesystem::remove_all(Place);
    std::filesystem::create_directories(Place / "System");
    std::filesystem::current_path(Place / "System");
    Put("Default.ini", "[Core.System]\nPurgeCacheDays=30\nCachePath=Cache\nCacheExt=.uxx\nSuppress=DevNet\n");
    Put("DefUser.ini", "[Player]\nName=x\n");

    GIsStarted = 1;
    appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR LOG=Test.log"), &Malloc, &Log, &Error, &Messages, &Files, FConfigCacheIni::Factory, 1);
    const std::string Begin = Get("Test.log");
    Expect(Begin.find("System: Linux ") != std::string::npos && Begin.find("Processor: ") != std::string::npos && Begin.find("Memory: ") != std::string::npos, "the computer is not described");
    Expect(std::string(appBaseDir()) == std::filesystem::current_path().string() + "/", "the directory of the program is wrong");
    Expect(*appComputerName() && std::string(appComputerName()).find('-') == std::string::npos, "the name of the computer is wrong");
    Expect(FName::SafeSuppressed(NAME_DevNet) && !FName::SafeSuppressed(NAME_Log), "the wrong messages are suppressed");

    Time();
    Modules();
    Clipboard();
    Commands();
    Pages();
    Cache();
    Signals();

    appPreExit();
    GIsGuarded = 0;
    appExit();
    std::filesystem::current_path(Start);
    std::filesystem::remove_all(Place);
    if (!Failures)
        std::puts("PlatformTests: passed");
    std::fflush(NULL);
    std::_Exit(Failures != 0);
}
