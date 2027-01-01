// Files with packages: writing, reading, imports, later versions, old formats and damaged files.
#include <errno.h>
#include "CorePrivate.h"
#include "FConfigCacheIni.h"
#include "MemoryArchives.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "ScriptTrust.h"

#include <filesystem>
#include <stdio.h>
#include <string>

extern "C" { TCHAR GPackage[] = TEXT("PackageTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

// Refers to another object and has data that can stay in the file.
class ULink : public UObject
{
	DECLARE_CLASS(ULink, UObject, 0, PackageTests)

	UObject*			Other;
	TLazyArray<BYTE>	Data;

	void Serialize(FArchive& Ar)
	{
		Super::Serialize(Ar);
		Ar << Other << Data;
	}
};
IMPLEMENT_CLASS(ULink);

static UTextBuffer* MakeText(UObject* Outer, const TCHAR* Name, const TCHAR* Text, DWORD Flags = RF_Public | RF_Standalone)
{
	return new(Outer, Name, Flags) UTextBuffer(Text);
}
static UBOOL Save(const TCHAR* Name, ULinkerLoad* Previous = NULL)
{
	return UObject::SavePackage(UObject::CreatePackage(NULL, Name), NULL, RF_Standalone, *(FString(Name) + TEXT(".u")), GWarn, Previous);
}
// All files are closed and all objects are gone.
static void Forget()
{
	UObject::ResetLoaders(NULL, 0, 0);
	UObject::CollectGarbage(RF_Native);
}
static ULinkerLoad* Open(const TCHAR* Name, DWORD Flags = LOAD_NoWarn)
{
	UObject::BeginLoad();
	ULinkerLoad* const Linker = UObject::GetPackageLinker(UObject::CreatePackage(NULL, Name), NULL, Flags, NULL, NULL);
	UObject::EndLoad();
	return Linker;
}
static bool Says(UObject* Object, const TCHAR* Text)
{
	UTextBuffer* const Buffer = Cast<UTextBuffer>(Object);
	return Buffer && !appStrcmp(*Buffer->Text, Text);
}
template <class T> static T* Find(const TCHAR* Name)	{ return FindObject<T>(NULL, Name); }

/*-----------------------------------------------------------------------------
	Two packages that belong together.
-----------------------------------------------------------------------------*/

static void MakeFirst(UBOOL HiddenIsPublic = 0)
{
	UPackage* const First = UObject::CreatePackage(NULL, TEXT("First"));
	UPackage* const Group = UObject::CreatePackage(First, TEXT("Group"));
	MakeText(Group, TEXT("Alpha"), TEXT("alpha"));
	MakeText(First, TEXT("Beta"), TEXT("beta"));
	MakeText(First, TEXT("Hidden"), TEXT("hidden"), RF_Standalone | (HiddenIsPublic ? RF_Public : 0));
}
static ULink* MakeLink(const TCHAR* Package, UObject* Other)
{
	ULink* const Link = new(UObject::CreatePackage(NULL, Package), TEXT("Link"), RF_Public | RF_Standalone) ULink;
	Link->Other = Other;
	Link->Data.Add(1000);
	for (INT i = 0; i < 1000; ++i)
		Link->Data(i) = (BYTE)(i * 7);
	return Link;
}

static void TestImports()
{
	MakeFirst();
	MakeLink(TEXT("Second"), Find<UTextBuffer>(TEXT("First.Group.Alpha")));
	Expect(Save(TEXT("First")) && Save(TEXT("Second")), "packages are saved");
	Forget();
	Expect(!Find<UPackage>(TEXT("First")) && !Find<ULink>(TEXT("Second.Link")), "objects are gone");

	Expect(UObject::LoadPackage(NULL, TEXT("Second"), 0) == Find<UPackage>(TEXT("Second")), "a package is loaded");
	ULink* const Link = Find<ULink>(TEXT("Second.Link"));
	Expect(Link && Link->Other && !appStrcmp(Link->Other->GetPathName(), TEXT("First.Group.Alpha")) && Says(Link->Other, TEXT("alpha")), "an object of another file comes with it");
	Expect(Link && Link->Data.Num() == 1000 && Link->Data(999) == (BYTE)(999 * 7), "data arrives");
	Expect(!Find<UTextBuffer>(TEXT("First.Beta")), "nobody asked for the others");
	Expect(Link && Link->GetLinker() && Link->GetLinker() == Open(TEXT("Second")), "a file is opened once");
	UTextBuffer* const Beta = LoadObject<UTextBuffer>(NULL, TEXT("First.Beta"), NULL, LOAD_NoWarn, NULL);
	Expect(Says(Beta, TEXT("beta")), "one object is loaded");
	Expect(LoadObject<UTextBuffer>(NULL, TEXT("First.Alpha"), NULL, LOAD_NoWarn, NULL) == Link->Other, "the group can be left out");
	Expect(!LoadObject<UTextBuffer>(NULL, TEXT("First.Gamma"), NULL, LOAD_NoWarn, NULL), "what is not there is not loaded");
	Expect(!LoadObject<ULink>(NULL, TEXT("First.Beta"), NULL, LOAD_NoWarn, NULL), "nor what is of another class");
	Expect(LoadObject<UTextBuffer>(NULL, TEXT("First.Beta"), NULL, LOAD_Verify, NULL) != NULL, "an object can be looked for");
	Expect(!UObject::LoadPackage(NULL, TEXT("Missing"), LOAD_NoWarn) && !UObject::LoadPackage(NULL, TEXT(""), 0) && !UObject::LoadPackage(NULL, NULL, 0), "a missing file gives nothing");
	try
	{
		UObject::LoadPackage(NULL, TEXT("Missing"), LOAD_Throw);
		Expect(0, "the error is thrown");
	}
	catch (const TCHAR* Error)
	{
		Expect(appStrstr(Error, TEXT("Missing")) || appStrstr(Error, TEXT("FileNotFound")), "the error tells the file");
	}

	ULinkerLoad* const Linker = Open(TEXT("First"));
	INT Alpha = 0;
	while (Alpha < Linker->ExportMap.Num() && Linker->ExportMap(Alpha).ObjectName != FName(TEXT("Alpha")))
		++Alpha;
	Expect(Linker->GetExportFullName(Alpha) == TEXT("TextBuffer First.Group.Alpha") && Linker->GetExportFullName(Alpha, TEXT("X")) == TEXT("TextBuffer X.Group.Alpha"), "an entry has a name");
	Expect(Linker->GetExportClassPackage(Alpha) == NAME_Core && !appStrcmp(*Linker->GetExportClassName(Alpha), TEXT("TextBuffer")), "and a class");
	INT Class = 0;
	while (Class < Linker->ImportMap.Num() && Linker->ImportMap(Class).ObjectName != FName(TEXT("TextBuffer")))
		++Class;
	Expect(Linker->GetImportFullName(Class) == TEXT("Class Core.TextBuffer"), "imports have names");
	Forget();

	// An object that left its group is found, one that is gone is not, and one that is private is refused.
	UPackage* const First = UObject::CreatePackage(NULL, TEXT("First"));
	MakeText(First, TEXT("Alpha"), TEXT("moved"));
	Expect(Save(TEXT("First")), "a package is saved again");
	Forget();
	UObject::LoadPackage(NULL, TEXT("Second"), LOAD_NoWarn);
	Expect(Find<ULink>(TEXT("Second.Link")) && Says(Find<ULink>(TEXT("Second.Link"))->Other, TEXT("moved")), "a group may go");
	Forget();
	MakeText(UObject::CreatePackage(NULL, TEXT("First")), TEXT("Beta"), TEXT("beta"));
	Save(TEXT("First"));
	Forget();
	UObject::LoadPackage(NULL, TEXT("Second"), LOAD_NoWarn);
	Expect(Find<ULink>(TEXT("Second.Link")) && !Find<ULink>(TEXT("Second.Link"))->Other, "without the object the rest is loaded");
	Forget();
	MakeText(UObject::CreatePackage(NULL, TEXT("First")), TEXT("Alpha"), TEXT("private"), RF_Standalone);
	Save(TEXT("First"));
	Forget();
	Expect(!UObject::LoadPackage(NULL, TEXT("Second"), LOAD_NoWarn), "a private object is refused");
	Forget();
	UPackage* const Second = Cast<UPackage>(UObject::LoadPackage(NULL, TEXT("Second"), LOAD_Forgiving));
	Expect(Second && Second->PackageFlags & PKG_BrokenLinks && Find<ULink>(TEXT("Second.Link")) && !Find<ULink>(TEXT("Second.Link"))->Other, "unless one can do without it");
	Forget();

	MakeFirst();
	MakeLink(TEXT("Third"), Find<UTextBuffer>(TEXT("First.Hidden")));
	Expect(!Save(TEXT("Third")) && GFileManager->FileSize(TEXT("Third.u")) < 0 && GFileManager->FileSize(TEXT("Save.tmp")) < 0, "nor can it be saved");
	Forget();
}

static void TestLazy()
{
	MakeLink(TEXT("Lazy"), NULL);
	Save(TEXT("Lazy"));
	Forget();
	GLazyLoad = 1;
	UObject::LoadPackage(NULL, TEXT("Lazy"), 0);
	ULink* const Link = Find<ULink>(TEXT("Lazy.Link"));
	Expect(Link && !Link->Data.Num() && Link->GetLinker()->LazyLoaders.Num() == 1, "large data stays in the file");
	Link->Data.Load();
	Expect(Link->Data.Num() == 1000 && Link->Data(3) == 21, "and is read when it is needed");
	Link->Data.Unload();
	UObject::ResetLoaders(Link->GetOuter(), 0, 1);
	Expect(Link->Data.Num() == 1000 && !Link->GetLinker(), "or when the file is closed");
	GLazyLoad = 0;
	Forget();
}

/*-----------------------------------------------------------------------------
	Later versions.
-----------------------------------------------------------------------------*/

static void TestVersions()
{
	MakeFirst();
	Save(TEXT("First"));
	Forget();
	std::filesystem::copy_file("First.u", "Before.u");
	UObject::BeginLoad();
	ULinkerLoad* const Before = UObject::GetPackageLinker(UObject::CreatePackage(NULL, TEXT("First_OLD")), TEXT("Before.u"), LOAD_NoWarn | LOAD_NoVerify, NULL, NULL);
	UObject::EndLoad();
	Expect(Before && Before->LinkerRoot->GetFName() == FName(TEXT("First_OLD")), "a file can be read as another package");

	UPackage* const First = UObject::CreatePackage(NULL, TEXT("First"));
	for (INT i = 0; i < 20; ++i)
		MakeText(First, *FString::Printf(TEXT("New%i"), i), TEXT("new"));
	MakeText(UObject::CreatePackage(First, TEXT("Group")), TEXT("Alpha"), TEXT("alpha 2"));
	MakeText(First, TEXT("Hidden"), TEXT("hidden 2"), RF_Standalone);
	Expect(Save(TEXT("First"), Before), "a later version is saved");
	const INT OldNames = Before->NameMap.Num(), OldExports = Before->ExportMap.Num();

	ULinkerLoad* const Later = Open(TEXT("First"));
	Expect(Later->Summary.Guid == Before->Summary.Guid && Later->Summary.Generations.Num() == 2
		&& Later->Summary.Generations(0).ExportCount == OldExports && Later->Summary.Generations(1).ExportCount == Later->ExportMap.Num()
		&& Later->Summary.Generations(1).NameCount == Later->NameMap.Num(), "it is the same package");
	bool Same = Later->NameMap.Num() > OldNames && Later->ExportMap.Num() == OldExports + 20;
	for (INT i = 0; i < OldNames && Same; ++i)
		Same = Later->NameMap(i) == (Before->NameMap(i) == FName(TEXT("Beta")) ? FName(NAME_None) : Before->NameMap(i));
	Expect(Same, "names keep their numbers");
	for (INT i = 0; i < OldExports; ++i)
	{
		const FName Old = Before->ExportMap(i).ObjectName, New = Later->ExportMap(i).ObjectName;
		Expect(New == (Old == FName(TEXT("Beta")) ? FName(NAME_None) : Old), "objects keep their numbers, those that went leave a gap");
	}
	Forget();
	UObject::LoadPackage(NULL, TEXT("First"), 0);
	Expect(Says(Find<UTextBuffer>(TEXT("First.Group.Alpha")), TEXT("alpha 2")) && Says(Find<UTextBuffer>(TEXT("First.New19")), TEXT("new")), "it can be read");
	Forget();
	GFileManager->Delete(TEXT("Before.u"));
}

// What the corrections of scripts do.
static void TestAdditions()
{
	MakeFirst();
	Save(TEXT("First"));
	Forget();
	ULinkerLoad* const Linker = Open(TEXT("First"));
	const INT Count = Linker->ExportMap.Num(), Names = Linker->NameMap.Num();
	Linker->AppendName(FName(TEXT("Alpha")));
	Linker->AppendName(FName(TEXT("Delta")));
	Expect(Linker->NameMap.Num() == Names + 1 && Linker->Summary.NameCount == Names + 1 && Linker->IndexToName(Names) == FName(TEXT("Delta")), "a name is added once");

	FObjectImport Import;
	Import.ClassPackage = NAME_Core;
	Import.ClassName = NAME_Package;
	Import.ObjectName = FName(TEXT("PackageTests"));
	const INT Imports = Linker->ImportMap.Num();
	UObject::BeginLoad();
	Linker->AppendImport(Import);
	Linker->AppendImport(Import);
	UObject::EndLoad();
	Expect(Linker->ImportMap.Num() == Imports + 1 && Linker->ImportMap(Imports).SourceLinker, "an import is added once");

	// Another object with the data of the first one.
	TArray<FObjectExport> Exports;
	for (INT i = 0; i < Count; ++i)
		if (Linker->ExportMap(i).ObjectName == FName(TEXT("Beta")))
			new(Exports) FObjectExport(Linker->ExportMap(i));
	Exports(0).ObjectName = FName(TEXT("Delta"));
	UObject::BeginLoad();
	TArray<UObject*> Made = Linker->AppendExports(Exports, Count), Again = Linker->AppendExports(Exports, Count);
	UObject::EndLoad();
	Expect(Linker->ExportMap.Num() == Count + 1 && Made.Num() == 1 && Again.Num() == 1 && Made(0) == Again(0) && Says(Made(0), TEXT("beta")), "an object is added once");
	Expect(LoadObject<UTextBuffer>(NULL, TEXT("First.Delta"), NULL, 0, NULL) == Made(0), "and is found");
	Forget();
}

/*-----------------------------------------------------------------------------
	Files that are old or damaged.
-----------------------------------------------------------------------------*/

// Writes a package by hand, with names by their number.
class FOldFile : public FBufferWriter
{
public:
	TArray<FName>& Names;
	FOldFile(TArray<BYTE>& Bytes, TArray<FName>& InNames, INT Version) : FBufferWriter(Bytes), Names(InNames) { SetVer(Version); }
	FArchive& operator<<(FName& Name)
	{
		INT Index = Names.FindItemIndex(Name);
		check(Index >= 0);
		return *this << AR_INDEX(Index);
	}
	using FBufferWriter::operator<<;
};

static void WriteOld(INT Version)
{
	TArray<FName> Names;
	for (const TCHAR* Name : { TEXT("None"), TEXT("Core"), TEXT("Package"), TEXT("Class"), TEXT("TextBuffer"), TEXT("Old") })
		Names.AddItem(FName(Name));
	TArray<BYTE> Bytes;
	FOldFile File(Bytes, Names, Version);
	FPackageFileSummary Summary;
	Summary.Tag = PACKAGE_FILE_TAG;
	Summary.SetFileVersions(Version, 0);
	Summary.Guid = FGuid(1, 2, 3, 4);
	if (Version >= 68)
		new(Summary.Generations) FGenerationInfo(1, Names.Num());
	File << Summary;
	Summary.NameOffset = File.Tell();
	Summary.NameCount = Names.Num();
	for (INT i = 0; i < Names.Num(); ++i)
	{
		FNameEntry Entry = *FName::GetEntry(Names(i).GetIndex());
		Entry.Flags = RF_LoadContextFlags;
		File << Entry;
	}
	FObjectImport Core, Class;
	Core.ClassPackage = Class.ClassPackage = FName(TEXT("Core"));
	Core.ClassName = FName(TEXT("Package"));
	Core.ObjectName = FName(TEXT("Core"));
	Class.ClassName = FName(TEXT("Class"));
	Class.ObjectName = FName(TEXT("TextBuffer"));
	Class.PackageIndex = -1;
	Summary.ImportOffset = File.Tell();
	Summary.ImportCount = 2;
	File << Core << Class;

	FObjectExport Export;
	Export.ClassIndex = -2;
	Export.ObjectName = FName(TEXT("Old"));
	Export.ObjectFlags = RF_Public | RF_LoadContextFlags;
	Export.SerialOffset = File.Tell();
	INT Position = 0, Top = 0;
	FString Text = TEXT("old text");
	if (Version >= 148)		// The end of the variables.
	{
		BYTE ByReference = 1;
		File << ByReference << AR_INDEX(Position);
	}
	else
	{
		FName End = NAME_None;
		File << End;
	}
	File << Position << Top << Text;
	Export.SerialSize = File.Tell() - Export.SerialOffset;
	Summary.ExportOffset = File.Tell();
	Summary.ExportCount = 1;
	File << Export;
	File.Seek(0);
	File << Summary;
	appSaveArrayToFile(Bytes, TEXT("Old.u"));
}

static void TestOld()
{
	for (const INT Version : { 60, 100, 145, 149, 150, PACKAGE_FILE_VERSION })
	{
		WriteOld(Version);
		ULinkerLoad* const Linker = Open(TEXT("Old"));
		Expect(Linker && Linker->Summary.GetFileVersion() == Version && Linker->Summary.Generations.Num() == 1 && Linker->ExportMap.Num() == 1
			&& Linker->ExportMap(0).ClassIndex == -2 && Linker->ImportMap(1).PackageIndex == -1, "old tables are read");
		Expect(Linker && Says(UObject::LoadPackage(NULL, TEXT("Old"), LOAD_NoWarn) ? Find<UTextBuffer>(TEXT("Old.Old")) : NULL, TEXT("old text")), "and an old object");
		Forget();
	}
}

static void TestDamaged()
{
	MakeFirst();
	Save(TEXT("First"));
	Forget();
	TArray<BYTE> Good;
	appLoadFileToArray(Good, TEXT("First.u"));
	const auto Refused = [](TArray<BYTE> Bytes)
	{
		appSaveArrayToFile(Bytes, TEXT("Bad.u"));
		UObject* const Package = UObject::LoadPackage(NULL, TEXT("Bad"), LOAD_NoWarn);
		Forget();
		return !Package;
	};
	Expect(!Refused(Good), "a good file is read");
	TArray<BYTE> Bad = Good;
	Bad(0) ^= 1;
	Expect(Refused(Bad), "another tag is refused");
	// The number of names, objects and imports, and the places of their tables.
	for (INT Place = 12; Place < 36; Place += 4)
		for (const INT Value : { -1, 0x7fffffff, Good.Num() + 1000 })
		{
			Bad = Good;
			appMemcpy(&Bad(Place), &Value, 4);
			Expect(Refused(Bad), "wrong numbers are refused");
		}
	Expect(Open(TEXT("First")) != NULL, "good files can still be opened");
	Forget();
}

// Packages from the folder of downloads are marked, whatever they say themselves.
static void TestDownloaded()
{
	GSys->CacheExt = TEXT(".uxx");
	MakeFirst();
	Find<UPackage>(TEXT("First"))->PackageFlags |= PKG_FromServer;
	Save(TEXT("First"));
	Forget();
	const auto IsMarked = [](const TCHAR* Filename)
	{
		UPackage* const Package = UObject::CreatePackage(NULL, TEXT("Sent"));
		UObject::BeginLoad();
		ULinkerLoad* const Linker = UObject::GetPackageLinker(Package, Filename, LOAD_NoWarn, NULL, NULL);
		UObject::EndLoad();
		Expect(Linker && !(Linker->Summary.PackageFlags & PKG_FromServer), "the mark is not in the file");
		const bool Marked = (Package->PackageFlags & PKG_FromServer) != 0;
		Forget();
		return Marked;
	};
	TArray<BYTE> Bytes;
	appLoadFileToArray(Bytes, TEXT("First.u"));
	appSaveArrayToFile(Bytes, TEXT("0123.uxx"));
	appSaveArrayToFile(Bytes, TEXT("Sent.u"));
	Expect(IsMarked(TEXT("0123.uxx")), "a download is known as one");
	Expect(!IsMarked(TEXT("Sent.u")), "an installed package is none");
}

/*-----------------------------------------------------------------------------
	Names.
-----------------------------------------------------------------------------*/

static void TestNames()
{
	MakeFirst();
	UTextBuffer* const Alpha = Find<UTextBuffer>(TEXT("First.Group.Alpha"));
	Expect(Alpha && FindObject<UTextBuffer>(Alpha->GetOuter(), TEXT("Alpha")) == Alpha && FindObject<UTextBuffer>(ANY_PACKAGE, TEXT("Alpha")) == Alpha
		&& FindObject<UTextBuffer>(Alpha->GetOuter()->GetOuter(), TEXT("Group.Alpha")) == Alpha, "names can start anywhere");
	Expect(!Find<UTextBuffer>(TEXT("First.Other.Alpha")) && !Find<UTextBuffer>(TEXT("Other.Alpha")) && !Find<UPackage>(TEXT("Other")), "nothing is made by looking");
	GConfig->SetString(TEXT("Some.Section"), TEXT("Key"), TEXT("First.Group.Alpha"), TEXT("System"));
	GConfig->SetString(TEXT("Some.Section"), TEXT("Key"), TEXT("First.Beta"), TEXT("User"));
	Expect(Find<UTextBuffer>(TEXT("ini:Some.Section.Key")) == Alpha && Says(Find<UTextBuffer>(TEXT("usr:Some.Section.Key")), TEXT("beta")), "a name can be in the settings");
	Expect(!Find<UTextBuffer>(TEXT("ini:Some.Section.Other")), "or not");
	UPackage* const Deep = UObject::CreatePackage(NULL, TEXT("A.B.C"));
	Expect(Deep && !appStrcmp(Deep->GetPathName(), TEXT("A.B.C")) && UObject::CreatePackage(NULL, TEXT("A.B.C")) == Deep, "a package is made once, with those around it");
	Forget();
}

int main()
{
	const std::filesystem::path Place = std::filesystem::temp_directory_path() / ("avaris-packages-" + std::to_string(getpid()));
	std::filesystem::create_directories(Place);
	std::filesystem::current_path(Place);
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	std::filesystem::current_path(Place);
	GIsClient = GIsServer = 1;
	GSys->Paths.Empty();
	GSys->Paths.AddItem(FString((Place / "*.u").c_str()));

	// The classes of C++ are found in their packages, but those have files as well.
	for (const TCHAR* Name : { TEXT("Core"), TEXT("PackageTests") })
	{
		MakeText(UObject::CreatePackage(NULL, Name), TEXT("Something"), TEXT("something"));
		Expect(Save(Name), "a package is saved");
	}
	Forget();

	TestImports();
	TestLazy();
	TestVersions();
	TestAdditions();
	TestOld();
	TestDamaged();
	TestDownloaded();
	TestNames();
	std::filesystem::current_path("/");
	std::filesystem::remove_all(Place);
	appPreExit();
	return Failures != 0;
}
