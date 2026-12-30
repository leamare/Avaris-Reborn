// Objects: texts, import and export.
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

static const std::filesystem::path Place = std::filesystem::temp_directory_path() / ("avaris-objects-" + std::to_string(getpid()));
static void Put(const char* Name, const std::string& Text)	{ std::ofstream(Place / Name, std::ios::binary) << Text; }
static std::string Get(const char* Name)
{
	std::ostringstream Text;
	Text << std::ifstream(Place / Name, std::ios::binary).rdbuf();
	return Text.str();
}

// Answers no to every question and counts them.
class FAsked : public FConsoleMessages
{
public:
	INT Questions = 0;
	UBOOL VARARGS YesNof(const TCHAR* Format, ...)	{ ++Questions; return 0; }
};

// An exporter without file formats, for parts of the tests.
static UExporter* DefProps()	{ return ConstructObject<UExporter>(UObjectExporterDefProps::StaticClass()); }

static void TestTexts(FAsked& Asked)
{
	Put("Story.txt", "Once upon a time.\r\nThe end.");
	const FString Path((Place / "Story.txt").c_str());
	UTextBuffer* const Text = ImportObject<UTextBuffer>(NULL, UObject::GetTransientPackage(), TEXT("Story"), RF_Public, *Path);
	Expect(Text && !appStrcmp(*Text->Text, TEXT("Once upon a time.\r\nThe end.")) && !appStrcmp(Text->GetName(), TEXT("Story"))
		&& Text->GetFlags() & RF_Public, "a text is imported");
	Text->Log(TEXT("More"));
	Text->Logf(TEXT(" %i"), 5);
	Expect(!appStrcmp(*Text->Text.Right(6), TEXT("More 5")), "a text takes messages");
	Expect(!ImportObject<UTextBuffer>(NULL, UObject::GetTransientPackage(), NAME_None, 0, *(Path + TEXT(".missing"))), "a missing file gives nothing");
	Expect(!ImportObject<UTextBuffer>(NULL, UObject::GetTransientPackage(), NAME_None, 0), "nobody makes a text without a file");

	// The defaults of a class arrive in the objects of it.
	UFactory* const Factory = ConstructObject<UFactory>(UTextBufferFactory::StaticClass());
	Expect(Factory->bText && !Factory->bCreateNew && Factory->Formats.Num() == 1 && !appStrcmp(*Factory->Formats(0), TEXT("txt;Text files"))
		&& Factory->SupportedClass == UTextBuffer::StaticClass(), "a factory knows what it reads");
	Expect(UFactory::StaticImportObject(NULL, UTextBuffer::StaticClass(), UObject::GetTransientPackage(), NAME_None, 0, *Path, NULL, Factory) != NULL, "a factory can be named");
	delete Factory;
}

static void TestExport(FAsked& Asked)
{
	USystem* const System = ConstructObject<USystem>(USystem::StaticClass(), UObject::GetTransientPackage(), TEXT("Sample"));
	System->PurgeCacheDays += 5;
	System->SavePath = TEXT("A \"B\"");
	System->Paths.Empty();
	new(System->Paths) FString(TEXT("One"));
	new(System->Paths) FString(TEXT("Two"));

	Expect(!UExporter::FindExporter(System, TEXT("bmp")), "nobody makes a picture of this");
	UExporter* const Found = UExporter::FindExporter(System, TEXT("t3d"));
	Expect(Found && Found->IsA(UObjectExporterT3D::StaticClass()), "every object can be written as text");
	delete Found;

	FStringOutputDevice Text;
	UExporter::ExportToOutputDevice(System, NULL, Text, TEXT("T3D"), 2);
	const std::string Lines = *Text;
	Expect(Lines.find("  Begin Object Class=System Name=Sample Outer=Package\r\n") == 0, "the object is named first");
	Expect(Lines.find("      PurgeCacheDays=" + std::to_string(System->PurgeCacheDays) + "\r\n") != std::string::npos, "a changed number is written");
	Expect(Lines.find("      Paths(0)=\"One\"\r\n      Paths(1)=\"Two\"\r\n") != std::string::npos, "a list is written");
	Expect(Lines.find("CacheExt") == std::string::npos, "what is like in the class is left out");
	Expect(Lines.size() > 16 && Lines.substr(Lines.size() - 14) == "  End Object\r\n", "the object ends");

	UExporter* const Exporter = DefProps();
	FStringOutputDevice Properties;
	UExporter::ExportToOutputDevice(System, Exporter, Properties, TEXT("copy"), 0);
	Expect(std::string(*Properties).find("\r\ndefaultproperties\r\n{\r\n   ") == 0 && std::string(*Properties).find("5\r\n}\r\n") != std::string::npos, "the form of a script");
	delete Exporter;

	const FString Path((Place / "Object.t3d").c_str());
	Expect(UExporter::ExportToFile(System, NULL, *Path) && Get("Object.t3d").find("Begin Object Class=System") == 0, "a file is written");
	const auto Time = std::filesystem::last_write_time(Place / "Object.t3d") - std::chrono::hours(1);
	std::filesystem::last_write_time(Place / "Object.t3d", Time);
	Expect(UExporter::ExportToFile(System, NULL, *Path, 1) && std::filesystem::last_write_time(Place / "Object.t3d") == Time, "the same is not written twice");
	System->PurgeCacheDays++;
	Asked.Questions = 0;
	Expect(UExporter::ExportToFile(System, NULL, *Path, 1, 1) && Asked.Questions == 1 && std::filesystem::last_write_time(Place / "Object.t3d") == Time, "a file is kept when the user says so");
	std::filesystem::permissions(Place / "Object.t3d", std::filesystem::perms::owner_read);
	Expect(!UExporter::ExportToFile(System, NULL, *Path) && Asked.Questions == 2, "a file that is read-only is kept when the user says so");
	Expect(UExporter::ExportToFile(System, NULL, *Path, 0, 0, 1) && Asked.Questions == 2
		&& Get("Object.t3d").find("PurgeCacheDays=" + std::to_string(System->PurgeCacheDays)) != std::string::npos, "a file is replaced by force");
	Expect(!UExporter::ExportToFile(System, NULL, *(Path + TEXT(".bmp"))) && !std::filesystem::exists(Place / "Object.t3d.bmp"), "without an exporter there is no file");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FAsked Asked;
	std::filesystem::create_directories(Place);
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Asked, &Files, FConfigCacheIni::Factory, 0);
	TestTexts(Asked);
	TestExport(Asked);
	UObject::CollectGarbage(RF_Native | RF_Standalone);
	std::filesystem::remove_all(Place);
	appPreExit();
	return Failures != 0;
}
