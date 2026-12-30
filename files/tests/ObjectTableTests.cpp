// All objects: names, replacement, memory, garbage, settings, translations and commands.
#include <errno.h>
#include "CorePrivate.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdio.h>
#include <string>

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static const std::filesystem::path Place = std::filesystem::temp_directory_path() / ("avaris-table-" + std::to_string(getpid()));
static FString PathOf(const char* Name)						{ return FString((Place / Name).c_str()); }
static void Put(const char* Name, const std::string& Text)	{ std::ofstream(Place / Name, std::ios::binary) << Text; }
static std::string Get(const char* Name)
{
	std::ostringstream Text;
	Text << std::ifstream(Place / Name, std::ios::binary).rdbuf();
	return Text.str();
}

IMPLEMENT_PACKAGE(TableTest)

static INT Destroyed = 0;

class UThing : public UObject
{
	DECLARE_CLASS(UThing, UObject, CLASS_Config, TableTest)

	INT Number;
	INT Pair[2];
	FStringNoInit Text;
	TArrayNoInit<FString> List;
	UObject* Friend;

	void StaticConstructor()
	{
		UClass* const Class = GetClass();
		new(Class, TEXT("Number"), RF_Public) UIntProperty(CPP_PROPERTY(Number), TEXT("Test"), CPF_Config);
		(new(Class, TEXT("Pair"), RF_Public) UIntProperty(CPP_PROPERTY(Pair), TEXT("Test"), CPF_Config))->ArrayDim = 2;
		new(Class, TEXT("Text"), RF_Public) UStrProperty(CPP_PROPERTY(Text), TEXT("Test"), CPF_Config);
		UArrayProperty* const Lines = new(Class, TEXT("List"), RF_Public) UArrayProperty(CPP_PROPERTY(List), TEXT("Test"), CPF_Config);
		Lines->Inner = new(Lines, TEXT("StrProperty0"), RF_Public) UStrProperty;
		new(Class, TEXT("Friend"), RF_Public) UObjectProperty(CPP_PROPERTY(Friend), TEXT("Test"), 0, UObject::StaticClass());
	}
	void Destroy()
	{
		++Destroyed;
		Super::Destroy();
	}
};
IMPLEMENT_CLASS(UThing)

class UBigThing : public UThing
{
	DECLARE_CLASS(UBigThing, UThing, CLASS_Config, TableTest)
	INT More;
	void StaticConstructor()
	{
		new(GetClass(), TEXT("More"), RF_Public) UIntProperty(CPP_PROPERTY(More), TEXT("Test"), 0);
	}
};
IMPLEMENT_CLASS(UBigThing)

class UPooledThing : public UObject
{
	DECLARE_CLASS(UPooledThing, UObject, CLASS_Poolable | CLASS_Transient, TableTest)
	INT Number;
	void StaticConstructor() {}
};
IMPLEMENT_CLASS(UPooledThing)

static UThing* Make(UObject* Outer, const TCHAR* Name, DWORD Flags = 0)
{
	return ConstructObject<UThing>(UThing::StaticClass(), Outer, Name ? FName(Name) : FName(NAME_None), Flags);
}

static void TestNames()
{
	UPackage* const Package = UObject::CreatePackage(NULL, TEXT("Shelf"));
	UPackage* const Group = UObject::CreatePackage(Package, TEXT("Drawer"));
	UThing* const Top = Make(Package, TEXT("Cup"));
	UThing* const Inner = Make(Group, TEXT("Spoon"));
	UThing* const Big = ConstructObject<UBigThing>(UBigThing::StaticClass(), Package, TEXT("Pot"));

	Expect(UObject::CreatePackage(NULL, TEXT("SHELF")) == Package && Group->GetOuter() == Package, "a package is made once");
	Expect(FindObject<UThing>(Package, TEXT("cup")) == Top && FindObject<UThing>(NULL, TEXT("Shelf.Cup")) == Top, "an object is found by its name");
	Expect(FindObject<UThing>(NULL, TEXT("Shelf.Drawer.Spoon")) == Inner && FindObject<UThing>(ANY_PACKAGE, TEXT("Spoon")) == Inner, "an object is found in a group");
	Expect(!FindObject<UThing>(Package, TEXT("Spoon")) && UObject::StaticFindObjectFast(NULL, Package, TEXT("Spoon"), 0, 1) == Inner, "groups are searched only on demand");
	Expect(!FindObject<UThing>(ANY_PACKAGE, TEXT("Never seen")) && FName(TEXT("Never seen"), FNAME_Find) == NAME_None, "looking makes no name");
	Expect(!FindObject<UPackage>(ANY_PACKAGE, TEXT("Cup")), "the class has to fit");
	Expect(UObject::StaticFindObject(UThing::StaticClass(), Package, TEXT("Pot")) == Big && !UObject::StaticFindObject(UThing::StaticClass(), Package, TEXT("Pot"), 1)
		&& UObject::StaticFindObject(UBigThing::StaticClass(), Package, TEXT("Pot"), 1) == Big, "an exact class");
	Expect(!appStrcmp(Inner->GetFullName(), TEXT("Thing Shelf.Drawer.Spoon")) && !appStrcmp(Inner->GetPathName(Package), TEXT("Drawer.Spoon")), "names with the way");

	UObject* const First = Make(Package, NULL, RF_Public);
	UObject* const Second = Make(Package, NULL, RF_Public);
	Expect(First->GetFName() != Second->GetFName() && !appStrnicmp(First->GetName(), TEXT("Thing"), 5) && appIsDigit(First->GetName()[5]), "objects get a name of their own");
	UObject* const Short = Make(Package, NULL, RF_Transient);
	Expect(Short->GetFName() == UThing::StaticClass()->GetFName(), "temporary objects have the name of the class");

	Top->Rename(TEXT("Mug"), Group);
	Expect(!FindObject<UThing>(Package, TEXT("Cup")) && FindObject<UThing>(Group, TEXT("Mug")) == Top && !FindObject<UThing>(ANY_PACKAGE, TEXT("Cup")), "a new name");
	Expect(Top->IsIn(Package) && Top->IsIn(Group) && !Big->IsIn(Group), "what is in what");
	Expect(UObject::GetIndexedObject(Top->GetIndex()) == Top && Top->IsValid(), "the table has the object");
	const INT Index = Top->GetIndex();
	delete Top;
	Expect(!UObject::GetIndexedObject(Index) && !FindObject<UThing>(Group, TEXT("Mug")), "a deleted object is gone");
	UThing* const Next = Make(Group, TEXT("Glass"));
	Expect((INT)Next->GetIndex() == Index, "the place is used again");

	INT Count = 0;
	for (TObjectIterator<UThing> It; It; ++It)
		++Count;
	Expect(Count == 6, "all objects of a class");
}

static void TestReplacement()
{
	UPackage* const Package = UObject::CreatePackage(NULL, TEXT("Swap"));
	UThing* const Old = Make(Package, TEXT("One"));
	Old->Number = 7;
	Old->Text = TEXT("old");
	const INT Index = Old->GetIndex(), Before = Destroyed;
	UThing* const New = Make(Package, TEXT("One"), RF_Public);
	Expect(New == Old && (INT)New->GetIndex() == Index && Destroyed == Before + 1, "a new object of the same name takes the place");
	Expect(New->Number == 0 && !New->Text.Len() && New->GetFlags() & RF_Public, "it has none of the old values");
	Expect(UObject::GetIndexedObject(Index) == New && FindObject<UThing>(Package, TEXT("One")) == New, "it is found");

	New->Number = 5;
	New->Text = TEXT("text");
	new(New->List) FString(TEXT("item"));
	UThing* const Copy = (UThing*)UObject::StaticConstructObject(UThing::StaticClass(), Package, TEXT("Two"), 0, New);
	Expect(Copy->Number == 5 && Copy->Text == TEXT("text") && Copy->List.Num() == 1 && *Copy->Text != *New->Text && *Copy->List(0) != *New->List(0), "a copy has its own texts");
	((UBigThing*)UBigThing::StaticClass()->GetDefaultObject())->More = 9;
	UBigThing* const Bigger = (UBigThing*)UObject::StaticConstructObject(UBigThing::StaticClass(), Package, TEXT("Three"), 0, New);
	Expect(Bigger->Number == 5 && Bigger->More == 9 && Bigger->Text == TEXT("text"), "what the template does not have is from the class");


	FStringOutputDevice Reason;
	Expect(!UObject::StaticConstructObject(UProperty::StaticClass(), Package, NAME_None, 0, NULL, &Reason) && Reason.Len(), "no objects of an abstract class");
	Reason.Empty();
	Expect(!UObject::StaticConstructObject(UThing::StaticClass(), NULL, TEXT("Lost"), 0, NULL, &Reason) && Reason.Len(), "every object is in a package");
}

static void TestPool()
{
	UObject* Things[6];
	for (INT i = 0; i < 6; ++i)
		Things[i] = ConstructObject<UPooledThing>(UPooledThing::StaticClass());
	UObject* const Last = Things[3];
	((UPooledThing*)Last)->Number = 3;
	for (INT i = 0; i < 4; ++i)
		delete Things[i];
	UPooledThing* const Again = ConstructObject<UPooledThing>(UPooledThing::StaticClass());
	Expect(Again == Last && !Again->Number && Again->GetFlags() & RF_Transient, "memory is used again, and is clean");
	delete Again;
	delete Things[4];
	delete Things[5];
	UObject::FlushObjectPool();
}

static void TestGarbage()
{
	UPackage* const Package = UObject::CreatePackage(NULL, TEXT("Heap"));
	UThing* const Root = Make(Package, TEXT("Root"));
	UThing* const Kept = Make(Package, TEXT("Kept"));
	UThing* const Loop = Make(Package, TEXT("Loop"));
	UThing* const Loop2 = Make(Package, TEXT("Loop2"));
	UThing* const Marked = Make(Package, TEXT("Marked"), RF_Standalone);
	Root->AddToRoot();
	Root->Friend = Kept;
	Loop->Friend = Loop2;
	Loop2->Friend = Loop;

	UObject* Pointer = Kept;
	Expect(UObject::IsReferenced(Pointer, RF_Native, 1) && Pointer == Kept, "somebody uses it");
	Root->Friend = NULL;
	Expect(!UObject::IsReferenced(Pointer, RF_Native, 1), "nobody uses it");
	Root->Friend = Kept;
	FName(TEXT("OnlyForAMoment"));

	Destroyed = 0;
	UObject::CollectGarbage(RF_Native | RF_Standalone);
	Expect(FindObject<UThing>(Package, TEXT("Root")) == Root && FindObject<UThing>(Package, TEXT("Kept")) == Kept
		&& FindObject<UThing>(Package, TEXT("Marked")) == Marked, "what is in use stays");
	Expect(!FindObject<UThing>(ANY_PACKAGE, TEXT("Loop")) && !FindObject<UThing>(ANY_PACKAGE, TEXT("Loop2")), "two that only use each other go");
	Expect(FName(TEXT("OnlyForAMoment"), FNAME_Find) == NAME_None && FName(TEXT("Kept"), FNAME_Find) != NAME_None, "names go as well");
	Expect(Destroyed >= 2, "they were told");

	Kept->SetFlags(RF_EliminateObject);
	UObject::CollectGarbage(RF_Native | RF_Standalone);
	Expect(!Root->Friend && !FindObject<UThing>(Package, TEXT("Kept")), "an object goes although it is in use");

	FStringOutputDevice Text;
	Root->Friend = Marked;
	UObject::StaticExec(TEXT("OBJ REFS CLASS=Thing NAME=Marked"), Text);
	Expect(strstr(*Text, "Thing Heap.Marked is used by:") && strstr(*Text, "Thing Heap.Root (1 times)") && strstr(*Text, "Thing Heap.Root (root)"), "who uses it");
	Root->RemoveFromRoot();
	UObject::CollectGarbage(RF_Native);
	Expect(!FindObject<UThing>(ANY_PACKAGE, TEXT("Root")) && !FindObject<UThing>(ANY_PACKAGE, TEXT("Marked")), "without the root they go");
}

static void TestSettings()
{
	const FString File = PathOf("Things.ini");
	UThing* const Thing = Make(UObject::GetTransientPackage(), TEXT("Settings"));
	const std::string Long(3000, 'x');
	Thing->Number = 12;
	Thing->Pair[0] = 1;
	Thing->Pair[1] = 2;
	Thing->Text = Long.c_str();
	new(Thing->List) FString(TEXT("a=b"));
	new(Thing->List) FString(Long.c_str());
	Thing->SaveConfig(CPF_Config, *File);
	const std::string Lines = Get("Things.ini");
	Expect(Lines.find("[TableTest.Thing]") != std::string::npos && Lines.find("Number=12") != std::string::npos
		&& Lines.find("Pair[1]=2") != std::string::npos && Lines.find("List=a=b") != std::string::npos, "settings are written");

	GConfig->UnloadFile(*File);
	UThing* const Other = Make(UObject::GetTransientPackage(), TEXT("Settings2"));
	Other->LoadConfig(0, NULL, *File);
	if (UThing::StaticClass()->ClassFlags & CLASS_ConfigLoaded)
	{
		// The class says that its settings are in its default object already.
		UThing::StaticClass()->ClassFlags &= ~CLASS_ConfigLoaded;
		Other->LoadConfig(0, NULL, *File);
		UThing::StaticClass()->ClassFlags |= CLASS_ConfigLoaded;
	}
	Expect(Other->Number == 12 && Other->Pair[0] == 1 && Other->Pair[1] == 2, "numbers are read");
	Expect(Other->Text == Thing->Text && Other->List.Num() == 2 && Other->List(0) == TEXT("a=b") && Other->List(1) == Thing->List(1), "long texts are read whole");
}

static void TestCommands()
{
	UThing* const Thing = Make(UObject::CreatePackage(NULL, TEXT("Desk")), TEXT("Lamp"));
	const auto Say = [](const TCHAR* Command)
	{
		FStringOutputDevice Text;
		return UObject::StaticExec(Command, Text) ? std::string(*Text) : std::string("unknown");
	};
	Expect(Say(TEXT("SET Thing Number 41")) == "" && Thing->Number == 41, "SET changes all objects");
	Expect(Say(TEXT("GET thing number")).find("41") == 0 && Make(UObject::GetTransientPackage(), TEXT("Later"))->Number == 41, "and the class");
	Thing->Pair[1] = 3;
	Expect(Say(TEXT("GETALL Thing Pair")).find("Thing Desk.Lamp.Pair = (0,3)") != std::string::npos, "GETALL shows arrays");
	Expect(Say(TEXT("GET Nothing Number")).find("Unrecognized class Nothing") == 0 && Say(TEXT("GET Thing Nothing")).find("Unrecognized property Nothing") == 0, "wrong names");
	Expect(Say(TEXT("OBJ DUMP NAME=Lamp CLASS=Thing")).find("- Number: 41") != std::string::npos, "OBJ DUMP");
	Expect(Say(TEXT("OBJ FIND NAME=Lamp")).find("Thing Desk.Lamp") == 0, "OBJ FIND");
	const std::string Classes = Say(TEXT("OBJ CLASSES"));
	Expect(Classes.find("Object") == 0 && Classes.find("  Thing") != std::string::npos && Classes.find("    BigThing") != std::string::npos, "OBJ CLASSES");
	Say(TEXT("OBJ MARK"));
	Make(UObject::GetTransientPackage(), TEXT("AfterMark"));
	const std::string New = Say(TEXT("OBJ MARKCHECK"));
	Expect(New.find("AfterMark") != std::string::npos && New.find("Lamp") == std::string::npos, "OBJ MARKCHECK");
	Expect(Say(TEXT("OBJ LINKERS")) != "unknown" && Say(TEXT("OBJ HASH")) != "unknown" && Say(TEXT("GETALLSTATE Thing")).find("Desk.Lamp is in state None") != std::string::npos
		&& Say(TEXT("OBJ DEPENDENCIES PACKAGE=Desk")).find("Dependencies of Desk") == 0, "other commands");
	Expect(Say(TEXT("OBJ WHATEVER")) == "unknown" && Say(TEXT("GETTING Thing")) == "unknown" && Say(TEXT("SETTER")) == "unknown", "others are left to somebody else");
	Say(TEXT("SUPPRESS EVENT=DevNet"));
	Expect(FName(NAME_DevNet).GetFlags() & RF_Suppress, "SUPPRESS");
	Say(TEXT("UNSUPPRESS EVENT=DevNet"));
	Expect(!(FName(NAME_DevNet).GetFlags() & RF_Suppress), "UNSUPPRESS");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	std::filesystem::create_directories(Place);
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	Expect(!appStrcmp(UThing::StaticClass()->GetFullName(), TEXT("Class TableTest.Thing")), "a class of C++ is registered");
	TestNames();
	TestReplacement();
	TestPool();
	TestGarbage();
	TestSettings();
	TestCommands();
	appPreExit();
	std::filesystem::remove_all(Place);
	return Failures != 0;
}
