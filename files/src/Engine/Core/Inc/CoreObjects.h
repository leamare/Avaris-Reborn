// Small kinds of objects: packages, texts, languages, parts of the engine and commands of UCC.
#pragma once

// A file with objects in it, or a group inside of one. It may belong to a module with the C++ side of its classes.
class CORE_API UPackage : public UObject
{
	DECLARE_CLASS(UPackage, UObject, 0, Core)

	void* DllHandle;
	UBOOL AttemptedBind;		// The module was looked for.
	DWORD PackageFlags;
	UBOOL bDirty;				// Changed in the editor and not saved yet.

	UPackage();
	void Destroy();

	// Something the module exports. When it is not there the program ends if it is checked, or the result is NULL.
	void* GetDllExport(const TCHAR* ExportName, UBOOL Checked);
};

// A part of the engine that settings can exchange, such as a renderer.
class CORE_API USubsystem : public UObject, public FExec
{
	DECLARE_ABSTRACT_CLASS(USubsystem, UObject, CLASS_Transient, Core)
	NO_DEFAULT_CONSTRUCTOR(USubsystem)

	virtual void Tick(FLOAT DeltaTime) {}
};

// The services of the system: paths, the cache of downloads, console commands about files and memory.
class CORE_API USystem : public USubsystem
{
	DECLARE_CLASS(USystem, USubsystem, CLASS_Config, Core)

	INT LicenseeMode;
	INT PurgeCacheDays;
	FString SavePath, CachePath, CacheExt;
	TArray<FString> Paths, LocPaths;
	TArray<FName> Suppress;		// Kinds of lines that the log leaves out.

	void StaticConstructor();
	USystem();
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);
};

// A command of UCC, in C++ or in script. The script knows this form: the order of the variables is fixed.
struct UCommandlet_eventMain_Parms
{
	FString InParms;
	INT ReturnValue;
};
class CORE_API UCommandlet : public UObject
{
	DECLARE_CLASS(UCommandlet, UObject, CLASS_Transient | CLASS_Abstract | CLASS_Localized, Core)

	FString HelpCmd, HelpOneLiner, HelpUsage, HelpWebLink;
	FStringNoInit HelpParm[16], HelpDesc[16];
	BITFIELD LogToStdout : 1;
	BITFIELD IsServer : 1;
	BITFIELD IsClient : 1;
	BITFIELD IsEditor : 1;
	BITFIELD LazyLoad : 1;
	BITFIELD ShowErrorCount : 1;
	BITFIELD ShowBanner : 1;

	UCommandlet();
	virtual INT Main(const TCHAR* Parms);		// Calls that of the script.
	INT eventMain(const FString& InParms)
	{
		UCommandlet_eventMain_Parms Parms;
		Parms.InParms = InParms;
		Parms.ReturnValue = 0;
		ProcessEvent(FindFunctionChecked(NAME_Main), &Parms);
		return Parms.ReturnValue;
	}
	DECLARE_FUNCTION(execMain)
};

// Only stands for a language in lists of classes.
class CORE_API ULanguage : public UObject
{
	DECLARE_ABSTRACT_CLASS(ULanguage, UObject, CLASS_Transient, Core)
	NO_DEFAULT_CONSTRUCTOR(ULanguage)

	ULanguage* SuperLanguage;
};

// A text that can be saved, such as the source of a class. It also takes messages.
class CORE_API UTextBuffer : public UObject, public FOutputDevice
{
	DECLARE_CLASS(UTextBuffer, UObject, 0, Core)

	INT Pos, Top;				// Where the cursor and the window of the editor were.
	FString Text;

	UTextBuffer(const TCHAR* InText = TEXT(""));
	void Serialize(FArchive& Ar);
	void Serialize(const TCHAR* Data, EName Event);
};
