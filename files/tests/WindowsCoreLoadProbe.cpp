#include "Core.h"
#include "SystemFiles.h"
#include <cstdio>
#include <cstdlib>

class FTestMalloc : public FMalloc
{
public:
	void* Malloc(DWORD Size, const ANSICHAR* = __FILE__, INT = __LINE__) { return malloc(Size); }
	void* Realloc(void* Ptr, DWORD Size, const ANSICHAR* = __FILE__, INT = __LINE__) { return realloc(Ptr, Size); }
	void Free(void* Ptr) { free(Ptr); }
	void DumpAllocs() {}
	void HeapCheck() {}
	void Init() {}
	void Exit() {}
};

static FTestMalloc Malloc;

static int Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (!Condition)
	{
		printf("FAIL: %s\n", What);
		Failures++;
	}
}
static bool Put(FFileManager& Files, const TCHAR* Name, const char* Text, DWORD Flags = 0)
{
	FArchive* const Writer = Files.CreateFileWriter(Name, Flags);
	if (!Writer)
		return false;
	Writer->Serialize((void*)Text, (INT)strlen(Text));
	const bool Written = Writer->Close() != 0;
	delete Writer;
	return Written;
}
static bool Has(FFileManager& Files, const TCHAR* Name, const char* Text)
{
	char Data[64] = "";
	FArchive* const Reader = Files.CreateFileReader(Name);
	if (!Reader)
		return false;
	const bool Fits = Reader->TotalSize() == (INT)strlen(Text);
	if (Fits)
		Reader->Serialize(Data, Reader->TotalSize());
	delete Reader;
	return Fits && !strcmp(Data, Text);
}

static void TestFiles()
{
	FSystemFileManager Files;
	Files.DeleteDirectory("FileProbe", 0, 1);
	Expect(Files.MakeDirectory("FileProbe\\Tree/Inner/", 1) && Files.Exists("fileprobe/tree\\INNER") && Files.Exists("FileProbe/"), "directories are made and found");
	Expect(Files.FileSize("FileProbe") == -1 && !Files.CreateFileReader("FileProbe"), "a directory is no file");
	Expect(Put(Files, "FileProbe/b.unr", "old") && Has(Files, "fileprobe\\B.UNR", "old"), "a file is written and read");
	Expect(Put(Files, "FileProbe/b.unr", "+more", FILEWRITE_Append) && Has(Files, "FileProbe/b.unr", "old+more"), "a file is continued");
	Expect(!Files.CreateFileWriter("FileProbe/b.unr", FILEWRITE_NoReplaceExisting), "a file that has to stay is not replaced");
	Expect(Put(Files, "FileProbe/A.unr", "new") && Put(Files, "FileProbe/c.u", "u"), "more files");

	const TArray<FString> Maps = Files.FindFiles("FileProbe/*.UNR", 1, 0), Trees = Files.FindFiles("FileProbe\\*", 0, 1);
	Expect(Maps.Num() == 2 && !strcmp(*Maps(0), "A.unr") && !strcmp(*Maps(1), "b.unr"), "files are listed in order");
	Expect(Trees.Num() == 1 && !strcmp(*Trees(0), "Tree"), "directories are listed");

	// A package is saved while the old one is still in use: the old one stays, and nothing is lost.
	FArchive* Reader = Files.CreateFileReader("FileProbe/b.unr");
	Expect(!Files.Move("FileProbe/b.unr", "FileProbe/A.unr") && Has(Files, "FileProbe/A.unr", "new") && Has(Files, "FileProbe/b.unr", "old+more"), "a file in use is not replaced");
	Expect(!Files.CreateFileWriter("FileProbe/b.unr") && !Files.Delete("FileProbe/b.unr"), "a file in use is not written or deleted");
	delete Reader;
	Expect(Files.Move("FileProbe/b.unr", "FileProbe/A.unr") && Has(Files, "FileProbe/b.unr", "new") && !Files.Exists("FileProbe/A.unr"), "a file is moved over another");
	Expect(!Files.Move("FileProbe/b.unr", "FileProbe/none") && Has(Files, "FileProbe/b.unr", "new"), "a missing file replaces nothing");
	Expect(Files.FindFiles("FileProbe/*.part", 1, 0).Num() == 0, "no parts of files are left");

	// Logs are read while they are written, other files are not.
	FArchive* Writer = Files.CreateFileWriter("FileProbe/log", FILEWRITE_AllowRead);
	Writer->Serialize((void*)"line", 4);
	Writer->Flush();
	HANDLE Handle = CreateFileA("FileProbe/log", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	Expect(Handle != INVALID_HANDLE_VALUE && GetFileSize(Handle, NULL) == 4, "a log can be read while it is written");
	CloseHandle(Handle);
	delete Writer;

	SetFileAttributesA("FileProbe/c.u", FILE_ATTRIBUTE_READONLY);
	Expect(Files.IsReadOnly("FileProbe/c.u") && !Files.CreateFileWriter("FileProbe/c.u") && !Files.Delete("FileProbe/c.u"), "a read-only file stays");
	Expect(Put(Files, "FileProbe/c.u", "changed", FILEWRITE_EvenIfReadOnly) && Has(Files, "FileProbe/c.u", "changed"), "a read-only file is written when asked for");
	SetFileAttributesA("FileProbe/c.u", FILE_ATTRIBUTE_READONLY);
	Expect(Files.Copy("FileProbe/packed", "FileProbe/c.u", 1, 0, 0, FILECOPY_Compress) == COPY_OK
		&& Files.Copy("FileProbe/Tree/plain", "FileProbe/packed", 1, 0, 0, FILECOPY_Decompress) == COPY_OK && Has(Files, "FileProbe/Tree/plain", "changed"), "a file is packed and unpacked");
	Expect(!Files.DeleteDirectory("FileProbe") && Files.DeleteDirectory("FileProbe", 1, 1) && !Files.Exists("FileProbe"), "a tree is deleted with its read-only files");
}

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
	FCriticalSection Critical;
	Critical.Lock();
	Critical.Lock();
	Critical.Unlock();
	Critical.Unlock();
	HMODULE Core = GetModuleHandleA("Core.dll");
	if (!Core)
		return 4;
	FARPROC RegisterClass = GetProcAddress(Core, "autoclassUObject");
	if (!RegisterClass)
		return 5;
	GLog = GNull;
	TestFiles();
	return Failures ? 6 : 0;
}
