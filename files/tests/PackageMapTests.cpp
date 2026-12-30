// What the network writes bit by bit, and the numbers it uses for the objects and names of packages.
#ifndef _WIN32
#include <errno.h>
#endif
#include "CorePrivate.h"
#include "UnLinker.h"
#include "SystemMalloc.h"
#include "FConfigCacheIni.h"
#include "FFeedbackContextAnsi.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <string>
#include <vector>
#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#endif

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

// The same numbers in every run and on every system.
static DWORD RandomState = 1;
static DWORD Random()
{
	RandomState = RandomState * 1664525 + 1013904223;
	return RandomState >> 8;
}

static DWORD Hash(const BYTE* Data, INT Count)
{
	DWORD Value = 2166136261u;
	for (INT i = 0; i < Count; ++i)
		Value = (Value ^ Data[i]) * 16777619u;
	return Value;
}

/*-----------------------------------------------------------------------------
	Bits.
-----------------------------------------------------------------------------*/

struct FStep
{
	INT		Kind;
	DWORD	Value, Max;
	BYTE	Data[40];
	INT		Length;
};

static void TestStream(DWORD Expected)
{
	FBitWriter Writer(20000);
	std::vector<FStep> Steps;
	while (Writer.GetNumBits() < 150000)
	{
		FStep Step;
		Step.Kind = Random() % 4;
		Step.Max = 1 + (Random() | (Random() << 24)) % (1u << (Random() % 32));
		Step.Value = (Random() | (Random() << 24)) % Step.Max;
		for (BYTE& Byte : Step.Data)
			Byte = (BYTE)Random();
		Step.Length = Random() % (Step.Kind == 2 ? 300 : 38);
		if (Step.Kind == 0)
			Writer.WriteBit(Step.Value & 1);
		else if (Step.Kind == 1)
			Writer.WriteInt(Step.Value, Step.Max);
		else if (Step.Kind == 2)
			Writer.SerializeBits(Step.Data, Step.Length);
		else
		{
			// What is taken back must not leave anything behind.
			FBitWriterMark Mark(Writer);
			Writer.Serialize(Step.Data, 40);
			Mark.Pop(Writer);
			Writer.Serialize(Step.Data, Step.Length);
		}
		Steps.push_back(Step);
	}
	Expect(!Writer.IsError(), "a stream with room has no error");
	const DWORD Got = Hash(Writer.GetData(), Writer.GetNumBytes());
	if (Got != Expected)
		fprintf(stderr, "stream 0x%08x\n", Got);
	Expect(Got == Expected, "the bits are the ones that every version of the game writes");

	FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
	bool bSame = true;
	for (const FStep& Step : Steps)
	{
		if (Step.Kind == 0)
			bSame &= Reader.ReadBit() == (Step.Value & 1);
		else if (Step.Kind == 1)
			bSame &= Reader.ReadInt(Step.Max) == Step.Value;
		else
		{
			BYTE Data[40], Wanted[40] = {};
			const INT Bits = Step.Kind == 2 ? Step.Length : Step.Length * 8;
			appMemcpy(Wanted, Step.Data, (Bits + 7) / 8);
			if (Bits & 7)
				Wanted[Bits / 8] &= (1 << (Bits & 7)) - 1;
			Reader.SerializeBits(Data, Bits);
			bSame &= !appMemcmp(Data, Wanted, (Bits + 7) / 8);
		}
	}
	Expect(bSame, "what was written is read");
	Expect(Reader.AtEnd() && !Reader.IsError(), "nothing is left");
}

static void TestLimits()
{
	BYTE Data[4] = { 0xff, 0xff, 0xff, 0xff };
	FBitWriter Writer(2);
	Writer.SerializeBits(Data, 10);
	Writer.Serialize(Data, 1);
	Expect(Writer.IsError() && Writer.GetNumBits() == 10, "what does not fit is not written");
	Writer.WriteBit(1);
	Expect(Writer.GetNumBits() == 11, "smaller data still fits");
	Writer.Reset();
	Expect(!Writer.IsError() && !Writer.GetNumBits() && !Writer.GetData()[0] && Writer.IsSaving() && Writer.IsNet(), "an emptied stream is new");

	FBitReader Reader(Data, 10);
	Reader.Serialize(Data + 2, 2);
	Expect(Reader.IsError() && !Data[2] && !Data[3] && !Reader.GetPosBits(), "reading past the end gives zeros");
	FBitReader Source(Data, 10), Part;
	Source.ReadBit();
	Part.SetData(Source, 5);
	Expect(Part.GetNumBits() == 5 && Part.ReadInt(32) == 31 && Part.AtEnd() && Source.GetPosBits() == 6, "a part of a stream is a stream");
#ifndef OLD
	Expect(Source.ReadBit() && (Source.SerializeBits(Data, -8), Source.IsError()) && Source.GetPosBits() == 7, "a negative length is an error");
#endif
}

/*-----------------------------------------------------------------------------
	Packages.
-----------------------------------------------------------------------------*/

static ULinkerLoad* MakePackage(const TCHAR* Name, INT Objects)
{
	const FString File = FString::Printf(TEXT("PackageMapTests-%s.u"), Name);
	UPackage* Package = UObject::CreatePackage(NULL, Name);
	for (INT i = 0; i < Objects; ++i)
		new(Package, FName(*FString::Printf(TEXT("%sObject%i"), Name, i)), RF_Public | RF_Standalone) UTextBuffer(TEXT("text"));
	Expect(UObject::SavePackage(Package, NULL, RF_Standalone, *File) != 0, "a package is saved");
	UObject::BeginLoad();
	ULinkerLoad* Linker = UObject::GetPackageLinker(Package, *File, LOAD_NoWarn, NULL, NULL);
	UObject::EndLoad();

	// Core.u is not there to find the class in.
	for (INT i = 0; Linker && i < Linker->ImportMap.Num(); ++i)
		if (Linker->ImportMap(i).ObjectName == UTextBuffer::StaticClass()->GetFName())
			Linker->ImportMap(i).XObject = UTextBuffer::StaticClass();
	return Linker;
}

#ifndef _WIN32
// The disk gets full at different places of the file. The package that was there before must stay as it was.
static void TestFullDisk()
{
	const TCHAR* const File = TEXT("PackageMapTests-FullDisk.u");
	UPackage* Package = UObject::CreatePackage(NULL, TEXT("FullDisk"));
	new(Package, TEXT("FullDiskText"), RF_Public | RF_Standalone) UTextBuffer(std::string(100000, 'x').c_str());
	Expect(UObject::SavePackage(Package, NULL, RF_Standalone, File) != 0, "a package is saved");
	const INT Size = GFileManager->FileSize(File);
	TArray<BYTE> Before, After;
	appLoadFileToArray(Before, File);

	signal(SIGXFSZ, SIG_IGN);
	rlimit Old;
	getrlimit(RLIMIT_FSIZE, &Old);
	for (const INT Limit : { 0, 10, 8192, 50000, Size - 200, Size - 1 })
	{
		rlimit Full = Old;
		Full.rlim_cur = Limit;
		setrlimit(RLIMIT_FSIZE, &Full);
		const UBOOL Saved = UObject::SavePackage(Package, NULL, RF_Standalone, File);
		setrlimit(RLIMIT_FSIZE, &Old);
		appLoadFileToArray(After, File);
		Expect(!Saved && After.Num() == Size && !appMemcmp(&After(0), &Before(0), Size) && GFileManager->FileSize(TEXT("Save.tmp")) < 0, "a full disk is told and leaves the old package alone");
	}
	Expect(UObject::SavePackage(Package, NULL, RF_Standalone, File) != 0 && GFileManager->FileSize(File) == Size, "a package is saved when there is room again");
	GFileManager->Delete(File);
}
#endif

static FName NameOf(UPackageMap* Map, FName Name)
{
	FBitWriter Writer(16);
	Map->SerializeName(Writer, Name);
	FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
	FName Result(TEXT("Nothing"));
	Map->SerializeName(Reader, Result);
	return Result;
}

static void TestPackages()
{
	ULinkerLoad* First = MakePackage(TEXT("MapTestFirst"), 5);
	ULinkerLoad* Second = MakePackage(TEXT("MapTestSecond"), 7);
	if (!First || !Second)
	{
		Expect(false, "the packages are loaded");
		return;
	}
	const INT FirstCount = First->ExportMap.Num(), SecondCount = Second->ExportMap.Num();

	// The second package was saved twice, the first time with fewer objects.
	Second->Summary.Generations.Empty();
	new(Second->Summary.Generations) FGenerationInfo(3, Second->NameMap.Num());
	new(Second->Summary.Generations) FGenerationInfo(SecondCount, Second->NameMap.Num());

	UPackageMap* Server = new UPackageMap;
	Expect(Server->AddLinker(First) == 0 && Server->AddLinker(Second) == 1 && Server->AddLinker(First) == 0, "a package is added once");
	Server->Compute();
	Expect(Server->GetMaxObjectIndex() == FirstCount + SecondCount, "all objects have a number");

	UObject* Object = NULL;
	for (INT i = 0; i < FirstCount + SecondCount; ++i)
	{
		Object = Server->IndexToObject(i, 1);
		Expect(Object && Server->ObjectToIndex(Object) == i, "number and object belong together");
	}
	Expect(!Server->IndexToObject(-1, 1) && !Server->IndexToObject(FirstCount + SecondCount, 1), "there are no other numbers");
	Expect(Server->ObjectToIndex(UObject::StaticClass()) == INDEX_NONE, "an object of another package has no number");
	Expect(Server->SupportsPackage(Second->LinkerRoot) && !Server->SupportsPackage(UObject::GetTransientPackage()), "the packages are known");

	const FName Last = Object->GetFName();
	Expect(NameOf(Server, Last) == Last, "a name arrives");
	Expect(NameOf(Server, NAME_None) == NAME_None, "None arrives");
#ifndef OLD
	Expect(NameOf(Server, FName(TEXT("NobodyKnowsThisName"))) == NAME_None, "an unknown name arrives as None");

	// Two clients: one has an older version of the second package, the other nothing special.
	UPackageMap *Old = new UPackageMap, *Other = new UPackageMap;
	Old->Copy(Server);
	Other->Copy(Server);
	Expect(Old->List == Server->List, "the lists are shared");
	Old->SetRemoteGeneration(Second->Summary.Guid, 1);
	Expect(Old->GetMaxObjectIndex() == FirstCount + 3, "an older package knows fewer objects");
	Expect(Old->ObjectToIndex(Object) == INDEX_NONE && Old->IndexToObject(FirstCount + 2, 1), "the new ones are not sent");
	Expect(Other->GetMaxObjectIndex() == FirstCount + SecondCount && Other->ObjectToIndex(Object) == FirstCount + SecondCount - 1
		&& (*Other->List)(1).RemoteGeneration != 1, "another client is not concerned");
	Old->SetRemoteGeneration(Second->Summary.Guid, -5);
	Old->SetRemoteGeneration(Second->Summary.Guid, 1000);
	Expect(Old->GetMaxObjectIndex() == FirstCount + SecondCount, "a newer package counts as ours");

	Old->RemovePackage(First->Summary.Guid);
	Expect(Old->List->Num() == 1 && Old->ObjectToIndex(Object) == SecondCount - 1, "a package can be left out");
	Expect(Server->List->Num() == 2 && Other->List->Num() == 2, "but only for one client");
	delete Server;
	Expect(Other->ObjectToIndex(Object) == FirstCount + SecondCount - 1, "shared lists live as long as one uses them");
	delete Old;
	delete Other;
#endif
	UObject::ResetLoaders(NULL, 0, 1);
	GFileManager->Delete(TEXT("PackageMapTests-MapTestFirst.u"));
	GFileManager->Delete(TEXT("PackageMapTests-MapTestSecond.u"));
}

int main()
{
	static FSystemMalloc Malloc;
	static FFeedbackContextAnsi Warn;
	static FSystemFileManager FileManager;
	GMalloc = &Malloc;
	GFileManager = &FileManager;
	GWarn = &Warn;
	GLog = GNull;
	GIsClient = GIsServer = GIsEditor = 1;	// Objects for either are loaded.
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	GMem.Init(65536);
	UObject::StaticInit();
	GSys = new USystem;

	TestStream(0x8d51af65);
	TestLimits();
	TestPackages();
#ifndef _WIN32
	TestFullDisk();
#endif
	if (!Failures)
		puts("Package maps: passed");
	fflush(NULL);
	_Exit(Failures != 0);
}
