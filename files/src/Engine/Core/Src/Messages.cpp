// The log file and the messages on the console.
#include "CorePrivate.h"
#include "Messages.h"

#include <stdio.h>

/*-----------------------------------------------------------------------------
	The log file.
-----------------------------------------------------------------------------*/

// Collects the parts of a line and writes them together. It takes no memory: there may be none left when an error is logged.
class FLogLine
{
public:
	FLogLine(FArchive& InFile) : File(InFile), Used(0) {}
	FLogLine& operator<<(const TCHAR* Text)
	{
		for (; *Text; ++Text)
		{
			if (Used == ARRAY_COUNT(Buffer))
				Write();
			Buffer[Used++] = *Text;
		}
		return *this;
	}

	// The end of the line. Not in a destructor, which could not pass on an error.
	void Write()
	{
		if (Used)
			File.Serialize(Buffer, Used * sizeof(TCHAR));
		Used = 0;
	}

private:
	FArchive&	File;
	INT			Used;
	TCHAR		Buffer[2048];
};

FLogFile::FLogFile()
	: LogAr(NULL), bFailed(0), bInError(0)
{
	Filename[0] = 0;
}

FLogFile::~FLogFile()
{
	if (LogAr)
		Logf(TEXT("Log file closed, %s"), appTimestamp());
	delete LogAr;
	LogAr = NULL;
}

void FLogFile::Flush()
{
	if (LogAr)
		LogAr->Flush();
}

void FLogFile::Open()
{
	if (!Filename[0] && !Parse(appCmdLine(), TEXT("ABSLOG="), Filename, ARRAY_COUNT(Filename)))
	{
		TCHAR Name[ARRAY_COUNT(Filename)];
		if (!Parse(appCmdLine(), TEXT("LOG="), Name, ARRAY_COUNT(Name)))
			appSnprintf(Name, ARRAY_COUNT(Name), TEXT("%s.log"), appPackage());
#ifdef _WIN32
		const TCHAR* const Directory = appBaseDir();	// Elsewhere the file manager looks for the place.
#else
		const TCHAR* const Directory = TEXT("");
#endif
		appSnprintf(Filename, ARRAY_COUNT(Filename), TEXT("%s%s"), Directory, Name);
	}
	LogAr = GFileManager->CreateFileWriter(Filename, FILEWRITE_AllowRead | FILEWRITE_Unbuffered);
	bFailed = !LogAr;
	if (LogAr)
		Logf(TEXT("Log file open, %s"), appTimestamp());
}

void FLogFile::Write(const TCHAR* Text, EName Event)
{
	if (!LogAr && !bFailed)
		Open();
	if (LogAr && Event != NAME_Title)
		(FLogLine(*LogAr) << FName::SafeString(Event) << TEXT(": ") << Text << LINE_TERMINATOR).Write();
	if (GLogHook)
		GLogHook->Serialize(Text, Event);
}

void FLogFile::Serialize(const TCHAR* Text, EName Event)
{
	if (FName::SafeSuppressed(Event))
		return;
	if (!GIsCriticalError || bInError)
		Write(Text, Event);
	else
	{
		// An error while an error is reported would never come to an end.
		bInError = 1;
		try
		{
			Write(Text, Event);
		}
		catch (...)
		{
		}
		bInError = 0;
	}
	Flush();
}

/*-----------------------------------------------------------------------------
	Errors that end the program.
-----------------------------------------------------------------------------*/

FErrorReport::FErrorReport()
	: MessageLength(0), bFriendly(0)
{
}

void FErrorReport::Serialize(const TCHAR* Text, EName Event)
{
#ifdef _WIN32
	const INT SystemError = GetLastError();
#endif
	if (GIsCriticalError)
		debugf(NAME_Critical, TEXT("Error reentered: %s"), Text);
	else
	{
		GIsCriticalError = 1;
		bFriendly = Event == NAME_FriendlyError;
		debugf(NAME_Critical, TEXT("appError called:"));
		debugf(NAME_Critical, TEXT("%s"), Text);
#ifdef _WIN32
		debugf(NAME_Critical, TEXT("Windows GetLastError: %s (%i)"), appGetSystemErrorMessage(SystemError), SystemError);
#endif
		UObject::StaticShutdownAfterError();

		appSnprintf(GErrorHist, ARRAY_COUNT(GErrorHist), TEXT("%s\r\n\r\n"), Text);
		GErrorHist[ARRAY_COUNT(GErrorHist) - 1] = 0;
		MessageLength = appStrlen(GErrorHist);
		if (GIsGuarded)
			appSnprintf(GErrorHist + MessageLength, ARRAY_COUNT(GErrorHist) - MessageLength, TEXT("%s: "), LocalizeError(TEXT("History"), TEXT("Core")));
		else
			HandleError();
	}
	if (GIsGuarded)
		throw 1;
	appRequestExit(1);
}

void FErrorReport::HandleError()
{
	try
	{
		GIsGuarded = 0;
		GIsRunning = 0;
		GIsCriticalError = 1;
		GLogHook = NULL;
		UObject::StaticShutdownAfterError();
		if (bFriendly)
			GErrorHist[MessageLength] = 0;
		Show(GErrorHist);
	}
	catch (...)
	{
	}
}

void FConsoleErrors::Show(const TCHAR* Text)
{
	printf("%s\n\nExiting due to error\n", Text);
	fflush(stdout);
}

/*-----------------------------------------------------------------------------
	Warnings and questions.
-----------------------------------------------------------------------------*/

FConsoleMessages::FConsoleMessages()
	: AuxOut(NULL), Context(NULL), SlowTasks(0)
{
}

void FConsoleMessages::Serialize(const TCHAR* Text, EName Event)
{
	guard(FConsoleMessages::Serialize);
	FString Line = Text;
	switch (Event)
	{
	case NAME_Title:
		return;
	case NAME_Progress:			// The next one is written over it.
		printf("%s\r", Text);
		fflush(stdout);
		return;
	case NAME_Heading:
		Line = FString::Printf(TEXT("--------------------%s--------------------"), Text);
		break;
	case NAME_SubHeading:
		Line += TEXT("...");
		break;
	case NAME_Error:
	case NAME_Warning:
	case NAME_ExecWarning:
	case NAME_ScriptWarning:
		++(Event == NAME_Error ? ErrorCount : WarningCount);
		if (Context)
			Line = Context->GetContext() + TEXT(" : ") + *FName(Event) + TEXT(", ") + Text;
		break;
	default:
		break;
	}
	printf("%s\n", *Line);
	fflush(stdout);
	if (GLog != this)
		GLog->Serialize(*Line, Event);
	if (AuxOut)
		AuxOut->Serialize(*Line, Event);
	unguard;
}

UBOOL FConsoleMessages::YesNof(const TCHAR* Format, ...)
{
	TCHAR Question[4096];
	GET_VARARGS(Question, ARRAY_COUNT(Question), Format, Format);
	if (!GIsClient && !GIsEditor)
		return 1;
	printf("%s (Y/N): ", Question);
	fflush(stdout);
	if (ParseParam(appCmdLine(), TEXT("Silent")))
	{
		puts("Y");
		return 1;
	}
	char Answer[256];
	return fgets(Answer, sizeof(Answer), stdin) && (Answer[0] == 'Y' || Answer[0] == 'y');
}

void FConsoleMessages::BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow)
{
	++SlowTasks;
	GIsSlowTask = 1;
}

void FConsoleMessages::EndSlowTask()
{
	check(SlowTasks > 0);
	GIsSlowTask = --SlowTasks > 0;
}

UBOOL VARARGS FConsoleMessages::StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...)
{
	return 1;
}

void FConsoleMessages::SetContext(FContextSupplier* Supplier)
{
	Context = Supplier;
}

/*-----------------------------------------------------------------------------
	How messages get to them.
-----------------------------------------------------------------------------*/

// Kinds of messages that the settings suppress are not even put together.
void FOutputDevice::Log(EName Event, const TCHAR* Text)
{
	if (!FName::SafeSuppressed(Event))
		Serialize(Text, Event);
}
void FOutputDevice::Log(const TCHAR* Text)							{ Log(NAME_Log, Text); }
void FOutputDevice::Log(const FString& Text)						{ Log(NAME_Log, *Text); }
void FOutputDevice::Log(EName Event, const FString& Text)			{ Log(Event, *Text); }

void FOutputDevice::Logf(EName Event, const TCHAR* Format, ...)
{
	if (!FName::SafeSuppressed(Event))
	{
		TCHAR Text[4096];
		GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
		Text[ARRAY_COUNT(Text) - 1] = 0;
		Serialize(Text, Event);
	}
}
void FOutputDevice::Logf(const TCHAR* Format, ...)
{
	if (!FName::SafeSuppressed(NAME_Log))
	{
		TCHAR Text[4096];
		GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
		Text[ARRAY_COUNT(Text) - 1] = 0;
		Serialize(Text, NAME_Log);
	}
}

/*-----------------------------------------------------------------------------
	Errors.
-----------------------------------------------------------------------------*/

void VARARGS appFailAssert(const ANSICHAR* Expression, const ANSICHAR* File, INT Line)
{
	appErrorf(TEXT("Assertion failed: %s [File:%s] [Line: %i]"), Expression, File, Line);
}

// Throws the text. Those who catch it get the text of the last error.
void VARARGS appThrowf(const TCHAR* Format, ...)
{
	static TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	Text[ARRAY_COUNT(Text) - 1] = 0;
	throw(Text);
}

// Is called for each function that an error leaves, to tell the way to it.
void VARARGS appUnwindf(const TCHAR* Format, ...)
{
	static UBOOL Several = 0;
	TCHAR Text[4096];
	GIsCriticalError = 1;
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	Text[ARRAY_COUNT(Text) - 1] = 0;
	if (Several)
		appStrncat(GErrorHist, TEXT(" <- "), ARRAY_COUNT(GErrorHist));
	Several = 1;
	appStrncat(GErrorHist, Text, ARRAY_COUNT(GErrorHist));
	debugf(NAME_Critical, TEXT("%s"), Text);
}

// Suppressed kinds are left out before their text is made.
static void Write(FOutputDevice* Device, EName Type, const TCHAR* Format, va_list Arguments)
{
	TCHAR Text[4096];
	if (!Device || FName::SafeSuppressed(Type))
		return;
	VSNPRINTF(Text, ARRAY_COUNT(Text), Format, Arguments);
	Text[ARRAY_COUNT(Text) - 1] = 0;
	Device->Serialize(Text, Type);
}
#define WRITE_TO(Device, Type) \
{ \
	va_list Arguments; \
	va_start(Arguments, Format); \
	Write(Device, Type, Format, Arguments); \
	va_end(Arguments); \
}
void VARARGS debugf(const TCHAR* Format, ...)					WRITE_TO(GLog, NAME_Log)
void VARARGS debugf(EName Event, const TCHAR* Format, ...)		WRITE_TO(GLog, Event)
void VARARGS appErrorf(const TCHAR* Format, ...)				WRITE_TO(GError, NAME_Log)
void VARARGS appErrorf(EName Event, const TCHAR* Format, ...)	WRITE_TO(GError, Event)
#undef WRITE_TO

/*-----------------------------------------------------------------------------
	What the editor could not load. Each is listed once.
-----------------------------------------------------------------------------*/

void EdClearLoadErrors()
{
	GEdLoadErrors.Empty();
}

void EdLoadErrorf(INT Type, const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	const FEdLoadError Error(Type, Text);
	for (INT i = 0; i < GEdLoadErrors.Num(); ++i)
		if (GEdLoadErrors(i) == Error)
			return;
	new(GEdLoadErrors) FEdLoadError(Type, Text);
}
