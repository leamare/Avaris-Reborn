// The operating system: start and end, signals, time, modules, other programs, clipboard, names.
#include "CorePrivate.h"

#include <errno.h>
#include <time.h>
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>
#endif

#ifdef _WIN32
#include <shellapi.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <limits.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

ANSICHAR GModule[32];
#endif

CORE_API void (*GWriteClipboard)(const TCHAR*) = NULL;
CORE_API FString (*GReadClipboard)() = NULL;

/*-----------------------------------------------------------------------------
	Time.
-----------------------------------------------------------------------------*/

// Nanoseconds since the first call, by a clock that nobody can set back.
SQWORD appCycles64()
{
#ifdef _WIN32
	static const SQWORD Frequency = [] { LARGE_INTEGER Value; QueryPerformanceFrequency(&Value); return Value.QuadPart; }();
	LARGE_INTEGER Ticks;
	QueryPerformanceCounter(&Ticks);
	const SQWORD Now = Ticks.QuadPart / Frequency * 1000000000 + Ticks.QuadPart % Frequency * 1000000000 / Frequency;
#else
	timespec Time;
	clock_gettime(CLOCK_MONOTONIC, &Time);
	const SQWORD Now = Time.tv_sec * 1000000000LL + Time.tv_nsec;
#endif
	static const SQWORD First = Now;
	return Now - First;
}

DWORD appCycles()							{ return (DWORD)appCycles64(); }
DOUBLE appSeconds()							{ return appCycles64() * GSecondsPerCycle; }

void appSystemTime(INT& Year, INT& Month, INT& DayOfWeek, INT& Day, INT& Hour, INT& Minute, INT& Second, INT& Millisecond)
{
#ifdef _WIN32
	SYSTEMTIME Time;
	GetLocalTime(&Time);
	Year = Time.wYear;
	Month = Time.wMonth;
	DayOfWeek = Time.wDayOfWeek;
	Day = Time.wDay;
	Hour = Time.wHour;
	Minute = Time.wMinute;
	Second = Time.wSecond;
	Millisecond = Time.wMilliseconds;
#else
	timespec Now;
	tm Time;
	clock_gettime(CLOCK_REALTIME, &Now);
	localtime_r(&Now.tv_sec, &Time);
	Year = Time.tm_year + 1900;
	Month = Time.tm_mon + 1;
	DayOfWeek = Time.tm_wday;
	Day = Time.tm_mday;
	Hour = Time.tm_hour;
	Minute = Time.tm_min;
	Second = Time.tm_sec;
	Millisecond = Now.tv_nsec / 1000000;
#endif
}

void appSleep(FLOAT Seconds)
{
	if (!(Seconds > 0.f))
		Seconds = 0.f;
#ifdef _WIN32
	Sleep((DWORD)(Seconds * 1000.f));
#else
	timespec Time;
	Time.tv_sec = (time_t)Seconds;
	Time.tv_nsec = (long)((Seconds - Time.tv_sec) * 1000000000.0);
	nanosleep(&Time, NULL);
#endif
}

/*-----------------------------------------------------------------------------
	Names.
-----------------------------------------------------------------------------*/

// The directory of the program, with a separator at its end.
const TCHAR* appBaseDir()
{
	static TCHAR Directory[1024] = TEXT("");
	if (Directory[0])
		return Directory;
#ifdef _WIN32
	GetModuleFileNameA(hInstance, Directory, ARRAY_COUNT(Directory) - 1);
	TCHAR* End = Directory;
	for (TCHAR* Letter = Directory; *Letter; ++Letter)
		if (*Letter == '\\' || *Letter == '/')
			End = Letter + 1;
	*End = 0;
#else
	// The programs change to it before anything else, because the modules are looked for there.
	if (!getcwd(Directory, ARRAY_COUNT(Directory) - 1))
		appErrorf(TEXT("The path of the program is too long."));
	appStrcat(Directory, PATH_SEPARATOR);
#endif
	return Directory;
}

// The name of the program without its directory and ending.
const TCHAR* appPackage()
{
#ifdef _WIN32
	static TCHAR Name[256] = TEXT("");
	if (!Name[0])
	{
		TCHAR Path[1024];
		Path[GetModuleFileNameA(NULL, Path, ARRAY_COUNT(Path) - 1)] = 0;
		const TCHAR* Start = Path;
		for (const TCHAR* Letter = Path; *Letter; ++Letter)
			if (*Letter == '\\' || *Letter == '/')
				Start = Letter + 1;
		appStrncpy(Name, Start, ARRAY_COUNT(Name));
		if (TCHAR* Dot = appStrchr(Name, '.'))
			*Dot = 0;
	}
	return Name;
#else
	return GModule;
#endif
}

// Letters and digits only.
const TCHAR* appComputerName()
{
	static TCHAR Name[256] = TEXT("");
	if (!Name[0])
	{
#ifdef _WIN32
		DWORD Size = ARRAY_COUNT(Name);
		GetComputerNameA(Name, &Size);
#else
		gethostname(Name, ARRAY_COUNT(Name) - 1);
#endif
		TCHAR* End = Name;
		for (const TCHAR* Letter = Name; *Letter; ++Letter)
			if (appIsAlnum(*Letter))
				*End++ = *Letter;
		*End = 0;
	}
	return Name;
}

/*-----------------------------------------------------------------------------
	Modules.
-----------------------------------------------------------------------------*/

// Opens the module of a package. Most packages have none.
void* appGetDllHandle(const TCHAR* Filename)
{
	guard(appGetDllHandle);
	const TCHAR* Name = Filename;
	for (const TCHAR* Letter = Filename; *Letter; ++Letter)
		if (*Letter == '/' || *Letter == '\\')
			Name = Letter + 1;
	// A library of the system may have its version behind the extension.
	FString Path(Filename);
	if (FString(Name).Caps().InStr(FString(DLLEXT).Caps()) < 0)
		Path += DLLEXT;
#ifdef _WIN32
	void* Module = LoadLibraryA(*Path);
	if (!Module && GetLastError() != ERROR_MOD_NOT_FOUND)
		debugf(NAME_Warning, TEXT("%s cannot be loaded: %s"), *Path, appGetSystemErrorMessage());
#else
	// It may be a part of the program.
	FString Symbol = FString(TEXT("GLoaded")) + Name;
	const INT Dot = Symbol.InStr(TEXT("."));
	if (Dot >= 0)
		Symbol = Symbol.Left(Dot);
	void* Module = dlopen(NULL, RTLD_NOW | RTLD_GLOBAL);
	if (Module && dlsym(Module, *Symbol))
		return Module;

	Module = dlopen(*Path, RTLD_NOW | RTLD_GLOBAL);
	if (!Module)
	{
		const char* Error = dlerror();
		if (access(*Path, F_OK) == 0)
			debugf(NAME_Warning, TEXT("%s cannot be loaded: %s"), *Path, Error ? Error : TEXT("?"));
	}
#endif
	return Module;
	unguard;
}

void appFreeDllHandle(void* Module)
{
#ifdef _WIN32
	FreeLibrary((HMODULE)Module);
#else
	dlclose(Module);
#endif
}

void* appGetDllExport(void* Module, const TCHAR* Name)
{
	check(Module);
#ifdef _WIN32
	return (void*)GetProcAddress((HMODULE)Module, Name);
#else
	return dlsym(Module, Name);
#endif
}

/*-----------------------------------------------------------------------------
	Other programs.
-----------------------------------------------------------------------------*/

#ifndef _WIN32
// Opens an address with what the user has chosen for it. Fails if there is no such program.
static bool OpenAddress(const char* Address)
{
	// The address is an argument and never a part of the command. The libraries of the game are not for other programs.
	static const char Script[] = "command -v xdg-open >/dev/null || exit 1; unset LD_LIBRARY_PATH LD_PRELOAD; xdg-open \"$0\" >/dev/null 2>&1 &";
	char* const Arguments[] = { (char*)"sh", (char*)"-c", (char*)Script, (char*)Address, NULL };

	sigset_t Signals;
	sigemptyset(&Signals);
	sigaddset(&Signals, SIGPIPE);
	posix_spawnattr_t Attributes;
	posix_spawnattr_init(&Attributes);
	posix_spawnattr_setsigdefault(&Attributes, &Signals);
	posix_spawnattr_setflags(&Attributes, POSIX_SPAWN_SETSIGDEF);
	pid_t Shell;
	int Status = 1;
	if (posix_spawn(&Shell, "/bin/sh", NULL, &Attributes, Arguments, environ) == 0)
		while (waitpid(Shell, &Status, 0) < 0 && errno == EINTR);
	posix_spawnattr_destroy(&Attributes);
	return Status == 0;
}
#endif

// Opens a page. The address may come from a server, so it cannot name a file or a program. The editor starts the game with it.
void appLaunchURL(const TCHAR* URL, const TCHAR* Options, FString* Error)
{
	guard(appLaunchURL);
	bool Opened = false;
	const bool IsPage = !appStrnicmp(URL, TEXT("http://"), 7) || !appStrnicmp(URL, TEXT("https://"), 8);
	debugf(TEXT("Opening %s"), URL);
	if (!IsPage && !GIsEditor)
		debugf(NAME_Warning, TEXT("Only pages can be opened."));
	else
#ifdef _WIN32
		Opened = (INT_PTR)ShellExecuteA(NULL, "open", URL, Options ? Options : "", "", SW_SHOWNORMAL) > 32;
#else
		Opened = OpenAddress(URL);
#endif
	if (Error)
		*Error = Opened ? TEXT("") : LocalizeError(TEXT("UrlFailed"), TEXT("Core"));
	unguard;
}

/*-----------------------------------------------------------------------------
	Clipboard.
-----------------------------------------------------------------------------*/

static FString LastCopied;

void appClipboardCopy(const TCHAR* Text)
{
	guard(appClipboardCopy);
	LastCopied = Text;
	if (GWriteClipboard)
	{
		GWriteClipboard(Text);
		return;
	}
#ifdef _WIN32
	if (!OpenClipboard(GetActiveWindow()))
		return;
	EmptyClipboard();
	const INT Size = appStrlen(Text) + 1;
	HGLOBAL Memory = GlobalAlloc(GMEM_MOVEABLE, Size);
	if (void* Data = Memory ? GlobalLock(Memory) : NULL)
	{
		appMemcpy(Data, Text, Size);
		GlobalUnlock(Memory);
		if (!SetClipboardData(CF_TEXT, Memory))
			GlobalFree(Memory);
	}
	CloseClipboard();
#endif
	unguard;
}

FString appClipboardPaste()
{
	guard(appClipboardPaste);
	if (GReadClipboard)
		return GReadClipboard();
#ifdef _WIN32
	FString Text;
	if (OpenClipboard(GetActiveWindow()))
	{
		HGLOBAL Memory = GetClipboardData(CF_TEXT);
		if (const ANSICHAR* Data = Memory ? (const ANSICHAR*)GlobalLock(Memory) : NULL)
		{
			Text = Data;
			GlobalUnlock(Memory);
		}
		CloseClipboard();
	}
	return Text;
#else
	return LastCopied;
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	Messages of the system and for the user.
-----------------------------------------------------------------------------*/

const TCHAR* appGetSystemErrorMessage(INT Error)
{
	static TCHAR Message[1024];
#ifdef _WIN32
	if (!Error)
		Error = GetLastError();
	Message[0] = 0;
	FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Error, 0, Message, ARRAY_COUNT(Message), NULL);
	Message[strcspn(Message, "\r\n")] = 0;
#else
	appStrncpy(Message, strerror(Error ? Error : errno), ARRAY_COUNT(Message));
#endif
	return Message;
}

// Type 1 asks yes or no, 2 asks whether to go on. Where nobody can be asked the answer is yes.
const UBOOL appMsgf(INT Type, const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
#ifdef _WIN32
	const INT Answer = MessageBoxA(NULL, Text, "Message", Type == 1 ? MB_YESNO : Type == 2 ? MB_OKCANCEL : MB_OK);
	return Answer != IDNO && Answer != IDCANCEL;
#else
	debugf(NAME_Warning, TEXT("%s"), Text);
	return 1;
#endif
}

const void appGetLastError()
{
#ifdef _WIN32
	const INT Error = GetLastError();
	appMsgf(0, TEXT("Error %i: %s"), Error, appGetSystemErrorMessage(Error));
#endif
}

void appDebugBreak()
{
#ifdef _WIN32
	DebugBreak();
#endif
}

UBOOL appIsDebuggerPresent()
{
#ifdef _WIN32
	return IsDebuggerPresent();
#else
	return 0;
#endif
}

/*-----------------------------------------------------------------------------
	The computer.
-----------------------------------------------------------------------------*/

static FString ProcessorName()
{
#if defined(__i386__) || defined(__x86_64__)
	unsigned Name[13] = {};
	if (__get_cpuid_max(0x80000000, NULL) >= 0x80000004)
	{
		for (unsigned Part = 0; Part < 3; ++Part)
			__get_cpuid(0x80000002 + Part, Name + Part * 4, Name + Part * 4 + 1, Name + Part * 4 + 2, Name + Part * 4 + 3);
		// Some are filled up with spaces.
		const char* Start = (const char*)Name;
		while (*Start == ' ')
			++Start;
		INT Length = appStrlen(Start);
		while (Length > 0 && Start[Length - 1] == ' ')
			--Length;
		return FString(Start).Left(Length);
	}
#endif
	return TEXT("Unknown processor");
}

static void DescribeComputer()
{
	FString System;
	DWORD Processors;
	QWORD Memory;
#ifdef _WIN32
	// GetVersionEx says Windows 8 to programs that do not name the later ones.
	OSVERSIONINFOW Version;
	memset(&Version, 0, sizeof(Version));
	Version.dwOSVersionInfoSize = sizeof(Version);
	typedef LONG (WINAPI *FGetVersion)(OSVERSIONINFOW*);
	if (FGetVersion GetVersion = (FGetVersion)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion"))
		GetVersion(&Version);
	System = FString::Printf(TEXT("Windows %i.%i.%i"), (INT)Version.dwMajorVersion, (INT)Version.dwMinorVersion, (INT)Version.dwBuildNumber);

	SYSTEM_INFO Info;
	GetSystemInfo(&Info);
	Processors = Info.dwNumberOfProcessors;
	MEMORYSTATUSEX Status;
	Status.dwLength = sizeof(Status);
	GlobalMemoryStatusEx(&Status);
	Memory = Status.ullTotalPhys;
#else
	utsname Name;
	uname(&Name);
	System = FString::Printf(TEXT("%s %s"), Name.sysname, Name.release);
	Processors = sysconf(_SC_NPROCESSORS_ONLN);
	Memory = (QWORD)sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE);
#endif
	const FString Processor = ProcessorName();
	appStrncpy(GMachineOS, *System, ARRAY_COUNT(GMachineOS));
	appStrncpy(GMachineCPU, *Processor, ARRAY_COUNT(GMachineCPU));
	debugf(NAME_Init, TEXT("System: %s"), *System);
	debugf(NAME_Init, TEXT("Processor: %s, %i threads"), *Processor, Processors);
	debugf(NAME_Init, TEXT("Memory: %i MB"), (INT)(Memory >> 20));
}

/*-----------------------------------------------------------------------------
	Signals.
-----------------------------------------------------------------------------*/

#ifdef _WIN32

// Ctrl+C and a closed console, in a thread of its own. The second time nothing is saved.
static BOOL WINAPI ConsoleClosed(DWORD)
{
	if (GIsRequestingExit)
		ExitProcess(1);
	GIsRequestingExit = 1;
	return 1;
}

static void HandleSignals()
{
	SetConsoleCtrlHandler(ConsoleClosed, 1);
}

#else

static const char* SignalName(int Signal)
{
	switch (Signal)
	{
	case SIGHUP:	return "SIGHUP";
	case SIGINT:	return "SIGINT";
	case SIGQUIT:	return "SIGQUIT";
	case SIGTERM:	return "SIGTERM";
	case SIGILL:	return "SIGILL (illegal instruction)";
	case SIGTRAP:	return "SIGTRAP (trap)";
	case SIGABRT:	return "SIGABRT (aborted)";
	case SIGBUS:	return "SIGBUS (bus error)";
	case SIGFPE:	return "SIGFPE (arithmetic error)";
	case SIGSEGV:	return "SIGSEGV (segmentation fault)";
	default:		return "unknown signal";
	}
}

// Safe in a signal.
static void Say(const char* Text)
{
	if (write(STDERR_FILENO, Text, strlen(Text)) < 0)
		return;
}

// The game ends after the frame. The second time, or while it still starts, it ends at once.
static void ExitAsked(int Signal)
{
	static volatile sig_atomic_t Asked = 0;
	Say(SignalName(Signal));
	if (Asked || (Signal == SIGINT && !GIsRunning))
	{
		Say(": ending at once\n");
		_exit(128 + Signal);
	}
	Say(": ending\n");
	Asked = 1;
	GIsRequestingExit = 1;
}

static void Crashed(int Signal)
{
	static volatile sig_atomic_t Crashes = 0;
	static pthread_t Thread;
	if (Crashes++)
	{
		// Another crash on the way out ends it. Other threads wait for the first one.
		if (pthread_equal(Thread, pthread_self()))
			_exit(1);
		for (;;)
			pause();
	}
	Thread = pthread_self();
	GIsCriticalError = 1;

	void* Calls[64];
	const int Count = backtrace(Calls, ARRAY_COUNT(Calls));
	Say("\nCrash: ");
	Say(SignalName(Signal));
	Say("\n");
	backtrace_symbols_fd(Calls, Count, STDERR_FILENO);

	// What follows is not safe in a signal, but it saves the log and the settings if it works.
	signal(SIGALRM, SIG_DFL);
	alarm(10);
	debugf(NAME_Critical, TEXT("Crash: %s"), SignalName(Signal));
	if (char** Names = backtrace_symbols(Calls, Count))
		for (int i = 0; i < Count; ++i)
			debugf(NAME_Critical, TEXT("%s"), Names[i]);
	appExit();
	exit(1);	// Gives the screen back. Should it crash, that is the end too.
}

static void HandleSignals()
{
	// The first call loads a library, which must not happen in a signal.
	void* Call;
	backtrace(&Call, 1);

	// A stack that is full needs another one to report it.
	static char SpareStack[256 * 1024];
	stack_t Stack;
	memset(&Stack, 0, sizeof(Stack));
	Stack.ss_sp = SpareStack;
	Stack.ss_size = sizeof(SpareStack);
	sigaltstack(&Stack, NULL);

	struct sigaction Action;
	memset(&Action, 0, sizeof(Action));
	sigemptyset(&Action.sa_mask);
	Action.sa_handler = ExitAsked;
	Action.sa_flags = SA_RESTART;
	for (int Signal : { SIGHUP, SIGINT, SIGQUIT, SIGTERM })
		sigaction(Signal, &Action, NULL);
	Action.sa_handler = Crashed;
	Action.sa_flags = SA_ONSTACK | SA_NODEFER;
	for (int Signal : { SIGILL, SIGTRAP, SIGABRT, SIGBUS, SIGFPE, SIGSEGV })
		sigaction(Signal, &Action, NULL);
	signal(SIGPIPE, SIG_IGN);
}

char* strupr(char* Text)
{
	for (char* Letter = Text; *Letter; ++Letter)
		*Letter = toupper(*Letter);
	return Text;
}

#endif

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

void appPlatformPreInit()
{
#ifdef _WIN32
	GRunningOS = OS_WINNT;
	GUnicodeOS = 1;
#elif defined(__x86_64__)
	GRunningOS = OS_LINUX_X86_64;
#elif defined(__i386__)
	GRunningOS = OS_LINUX_X86;
#endif
}

void appPlatformInit()
{
	guard(appPlatformInit);
	GSys = new USystem;
	GSys->AddToRoot();
	for (INT i = 0; i < GSys->Suppress.Num(); ++i)
		GSys->Suppress(i).SetFlags(RF_Suppress);

	srand(GIsBenchmarking ? 0 : (unsigned)time(NULL));
	DescribeComputer();
	HandleSignals();
	unguard;
}

void appRequestExit(UBOOL Force)
{
	debugf(TEXT("appRequestExit(%i)"), Force);
	if (Force)
	{
#ifdef _WIN32
		fflush(NULL);
		ExitProcess(1);
#else
		exit(1);
#endif
	}
#ifdef _WIN32
	PostQuitMessage(0);		// For the editor.
#endif
	GIsRequestingExit = 1;
}
