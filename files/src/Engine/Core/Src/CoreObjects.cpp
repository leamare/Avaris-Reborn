// Small kinds of objects: packages, texts and commands of UCC.
#include "CorePrivate.h"

IMPLEMENT_CLASS(USubsystem);
IMPLEMENT_CLASS(ULanguage);

/*-----------------------------------------------------------------------------
	Packages.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UPackage);

UPackage::UPackage()
{
	bDirty = 0;
	BindPackage(this);
}

// The module stays in memory: its classes may be destroyed after the package.
void UPackage::Destroy()
{
	guard(UPackage::Destroy);
	if (DllHandle)
		debugf(NAME_Log, TEXT("Unbound to %s%s"), GetName(), DLLEXT);
	Super::Destroy();
	unguard;
}

void* UPackage::GetDllExport(const TCHAR* ExportName, UBOOL Checked)
{
	guard(UPackage::GetDllExport);
	void* const Result = DllHandle ? appGetDllExport(DllHandle, ExportName) : NULL;
	if (Result)
		debugf(NAME_DevBind, TEXT("Found %s in %s%s"), ExportName, GetName(), DLLEXT);
	else if (Checked && !ParseParam(appCmdLine(), TEXT("nobind")))
	{
		if (DllHandle)
			appErrorf(LocalizeError(TEXT("NotInDll"), TEXT("Core")), ExportName, GetName());
		else if (GIsUCC && GIsEditor)		// The compiler of the scripts looks at functions and calls none.
			debugf(NAME_DevBind, TEXT("%s is not there, %s stays empty"), GetName(), ExportName);
		else
			appErrorf(LocalizeError(TEXT("NotDll"), TEXT("Core")), GetName(), ExportName);
	}
	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	Commands.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UCommandlet);
IMPLEMENT_FUNCTION(UCommandlet, INDEX_NONE, execMain);

UCommandlet::UCommandlet()
:	HelpCmd(E_NoInit), HelpOneLiner(E_NoInit), HelpUsage(E_NoInit), HelpWebLink(E_NoInit)
{}

INT UCommandlet::Main(const TCHAR* Parms)
{
	return eventMain(Parms);
}

void UCommandlet::execMain(FFrame& Stack, RESULT_DECL)
{
	P_GET_STR(Parms);
	P_FINISH;
	*(INT*)Result = Main(*Parms);
}

/*-----------------------------------------------------------------------------
	Texts.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UTextBuffer);

UTextBuffer::UTextBuffer(const TCHAR* InText) : Text(InText) {}

void UTextBuffer::Serialize(FArchive& Ar)
{
	guard(UTextBuffer::Serialize);
	Super::Serialize(Ar);
	Ar << Pos << Top << Text;
	unguardobj;
}

void UTextBuffer::Serialize(const TCHAR* Data, EName Event)
{
	Text += Data;
}
