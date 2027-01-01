// What Core asks of others: where messages go, where settings come from, who runs commands.
#pragma once

// Takes lines of text. Each line has a kind, and the settings can suppress a kind.
class CORE_API FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* Text, EName Event) = 0;
	virtual void Flush() {}

	void Log(const TCHAR* Text);
	void Log(const FString& Text);
	void Log(EName Event, const TCHAR* Text);
	void Log(EName Event, const FString& Text);
	void VARARGS Logf(const TCHAR* Format, ...);
	void VARARGS Logf(EName Event, const TCHAR* Format, ...);
};

// Takes the message of an error that ends the program.
class CORE_API FOutputDeviceError : public FOutputDevice
{
public:
	virtual void HandleError() = 0;		// Called last, when nothing can be saved any more.
};

// Tells what is being worked on when a message comes: a line of a script, for example.
class FContextSupplier
{
public:
	virtual FString GetContext() = 0;
};

// Talks to the user: warnings, questions and the progress of long tasks.
class CORE_API FFeedbackContext : public FOutputDevice
{
public:
	INT WarningCount;
	INT ErrorCount;

	FFeedbackContext() : WarningCount(0), ErrorCount(0) {}

	virtual UBOOL VARARGS YesNof(const TCHAR* Format, ...) = 0;
	virtual void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow) = 0;
	virtual void EndSlowTask() = 0;
	virtual UBOOL VARARGS StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...) = 0;
	virtual void SetContext(FContextSupplier* Supplier) = 0;

	// The window of the editor with the mistakes in a level.
	virtual void MapCheck_Show() {}
	virtual void MapCheck_ShowConditionally() {}
	virtual void MapCheck_Hide() {}
	virtual void MapCheck_Clear() {}
	virtual void MapCheck_Add(INT Type, void* Actor, const TCHAR* Message) {}
};

// Runs commands of the console. False if it is not one of its own.
class CORE_API FExec
{
public:
	virtual UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar) = 0;
};

// Is told what the windows with properties do.
class CORE_API FNotifyHook
{
public:
	virtual void NotifyDestroy(void* Window) {}
	virtual void NotifyPreChange(void* Window) {}
	virtual void NotifyPostChange(void* Window) {}
	virtual void NotifyExec(void* Window, const TCHAR* Command) {}
};

// The settings: files with sections, and in these values with names. No name of a file means that of the game.
// The functions that return UBOOL leave the value alone if there is none, and say so with False.
class FConfigCache
{
public:
	virtual ~FConfigCache() {}

	virtual void Init(const TCHAR* System, const TCHAR* User, UBOOL RequireConfig) = 0;
	virtual void Flush(UBOOL Read, const TCHAR* Filename = NULL, const TCHAR* OutFilename = NULL) = 0;
	virtual void UnloadFile(const TCHAR* Filename) = 0;
	virtual void UnloadAll() = 0;
	virtual void Detach(const TCHAR* Filename) = 0;
	virtual void Exit() = 0;
	virtual void Dump(FOutputDevice& Ar) = 0;

	virtual UBOOL GetBool(const TCHAR* Section, const TCHAR* Key, UBOOL& Value, const TCHAR* Filename = NULL) = 0;
	virtual UBOOL GetInt(const TCHAR* Section, const TCHAR* Key, INT& Value, const TCHAR* Filename = NULL) = 0;
	virtual UBOOL GetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT& Value, const TCHAR* Filename = NULL) = 0;
	virtual UBOOL GetString(const TCHAR* Section, const TCHAR* Key, TCHAR* Value, INT Size, const TCHAR* Filename = NULL) = 0;
	virtual UBOOL GetString(const TCHAR* Section, const TCHAR* Key, FString& Value, const TCHAR* Filename = NULL) = 0;
	virtual const TCHAR* GetStr(const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename = NULL) = 0;
	virtual INT GetArray(const TCHAR* Section, const TCHAR* Key, TArray<FString>& Values, const TCHAR* Filename = NULL) = 0;

	virtual void SetBool(const TCHAR* Section, const TCHAR* Key, UBOOL Value, const TCHAR* Filename = NULL) = 0;
	virtual void SetInt(const TCHAR* Section, const TCHAR* Key, INT Value, const TCHAR* Filename = NULL) = 0;
	virtual void SetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT Value, const TCHAR* Filename = NULL) = 0;
	virtual void SetString(const TCHAR* Section, const TCHAR* Key, const TCHAR* Value, const TCHAR* Filename = NULL) = 0;
	virtual void SetArray(const TCHAR* Section, const TCHAR* Key, const TArray<FString>& Values, const TCHAR* Filename = NULL) = 0;

	virtual UBOOL GetSection(const TCHAR* Section, TCHAR* Result, INT Size, const TCHAR* Filename = NULL) = 0;
	virtual TMultiMap<FName, FString>* GetSectionPrivate(const TCHAR* Section, UBOOL Force, UBOOL Const, const TCHAR* Filename = NULL) = 0;
	virtual void EmptySection(const TCHAR* Section, const TCHAR* Filename = NULL) = 0;
};

// Remembers objects and arrays as they were, so that the editor can take a change back.
typedef void (*STRUCT_AR)(FArchive& Ar, void* Item);
typedef void (*STRUCT_DTOR)(void* Item);
class CORE_API FTransactionBase
{
public:
	virtual void SaveObject(UObject* Object) = 0;
	virtual void SaveArray(UObject* Object, FArray* Array, INT Index, INT Count, INT Oper, INT ElementSize,
		STRUCT_AR Serializer, STRUCT_DTOR Destructor) = 0;
	virtual void Apply() = 0;
};

// Follows the script. NotifyAssertionFailed and NotifyInfiniteLoop are true if it deals with that itself.
class UDebugger
{
public:
	virtual void Enter(FFrame& Stack) = 0;			// The code of a function or a state starts to run,
	virtual void Statement(FFrame& Stack) = 0;		// one statement of it is next,
	virtual void Leave() = 0;						// and it is over.
	virtual void Tick() = 0;						// Between two frames of the game.
	virtual void DebugInfo(const UObject* Object, const FFrame* Stack, BYTE Code, INT Line, INT Position) = 0;
	virtual void NotifyGC() = 0;
	virtual void NotifyAccessedNone() = 0;
	virtual UBOOL NotifyAssertionFailed(const INT Line) = 0;
	virtual UBOOL NotifyInfiniteLoop() = 0;
};
