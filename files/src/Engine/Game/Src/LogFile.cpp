// Text files that scripts write.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(AFileLog);

static FArchive* GetArchive(const AFileLog* Log)
{
	return (FArchive*)appPointerFromIndex(Log->LogAr);
}

// Scripts may not leave the folder.
static FString GetPlainName(const FString& Name)
{
	FString Plain = Name;
	for (INT Index = 0; Index < Plain.Len(); ++Index)
		if (Plain[Index] == '\\' || Plain[Index] == '/' || Plain[Index] == ':' || Plain[Index] == '.')
			Plain[Index] = '_';
	return Plain;
}

// Settings and programs are files, too.
static UBOOL IsForTexts(const FString& Extension)
{
	for (const TCHAR* Known : { TEXT("txt"), TEXT("log"), TEXT("htm"), TEXT("html"), TEXT("xml"), TEXT("csv") })
		if (!appStricmp(*Extension, Known))
			return 1;
	return 0;
}

namespace Natives
{

static void CloseLog(AFileLog* Log)
{
	if (!Log->LogAr)
		return;
	delete GetArchive(Log);
	appPointerClear(Log->LogAr);
	Log->LogAr = 0;
}

static void OpenLog(AFileLog* Log, FString Name, Script::Optional<FString> Extension, Script::Optional<UBOOL> bAppend, FFrame& Stack)
{
	CloseLog(Log);
	if (IsScriptOfServer(Stack))
	{
		debugf(NAME_Warning, TEXT("A script of the server may not write the file %s"), *Name);
		return;
	}
	const FString Kind = Extension.Value.Len() ? GetPlainName(Extension.Value) : FString(TEXT("txt"));
	Log->LogFileName = GetPlainName(Name) + TEXT(".") + (IsForTexts(Kind) ? Kind : Kind + TEXT(".txt"));
	debugf(TEXT("Opening user log %s"), *Log->LogFileName);
	Log->LogAr = appPointerIndex(GFileManager->CreateFileWriter(*Log->LogFileName, FILEWRITE_EvenIfReadOnly | (bAppend.Or(1) ? FILEWRITE_Append : 0)));
	if (!Log->LogAr)
		debugf(NAME_Warning, TEXT("%s could not create log file '%s'!"), Log->GetName(), *Log->LogFileName);
}

static void FlushLog(AFileLog* Log)
{
	if (Log->LogAr)
		GetArchive(Log)->Flush();
}

static void Logf(AFileLog* Log, FString Text)
{
	if (!Log->LogAr)
		return;
	const FString Line = Text + TEXT("\r\n");
	GetArchive(Log)->Serialize((void*)TCHAR_TO_ANSI(*Line), Line.Len());
}

}

SCRIPT_CODE(AFileLog, OpenLog)
SCRIPT_CODE(AFileLog, CloseLog)
SCRIPT_CODE(AFileLog, FlushLog)
SCRIPT_CODE(AFileLog, Logf)
