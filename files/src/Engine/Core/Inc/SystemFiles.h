// The files of the computer.
#pragma once

// On Linux, unless the game was started with -nohomedir, it writes to ~/.uc2-avaris/System and reads what is there
// first.
class CORE_API FSystemFileManager : public FFileManager
{
public:
	FSystemFileManager();
	~FSystemFileManager();
	FSystemFileManager(const FSystemFileManager&) = delete;
	FSystemFileManager& operator=(const FSystemFileManager&) = delete;

	void Init(UBOOL Startup);
	FArchive* CreateFileReader(const TCHAR* Filename, DWORD Flags = 0, FOutputDevice* Error = GNull);
	FArchive* CreateFileWriter(const TCHAR* Filename, DWORD Flags = 0, FOutputDevice* Error = GNull);
	INT FileSize(const TCHAR* Filename);
	UBOOL Exists(const TCHAR* Filename);
	UBOOL IsReadOnly(const TCHAR* Filename);
	FString ResolvePath(const TCHAR* Filename);
	UBOOL Delete(const TCHAR* Filename, UBOOL RequireExists = 0, UBOOL EvenReadOnly = 0);
	DWORD Copy(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace = 1, UBOOL EvenIfReadOnly = 0, UBOOL Attributes = 0, DWORD Compress = FILECOPY_Normal, FCopyProgress* Progress = NULL);
	UBOOL Move(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace = 1, UBOOL EvenIfReadOnly = 0, UBOOL Attributes = 0);
	UBOOL MakeDirectory(const TCHAR* Path, UBOOL Tree = 0);
	UBOOL DeleteDirectory(const TCHAR* Path, UBOOL RequireExists = 0, UBOOL Tree = 0);
	TArray<FString> FindFiles(const TCHAR* Pattern, UBOOL Files, UBOOL Directories);
	UBOOL SetDefaultDirectory(const TCHAR* Path);
	FString GetDefaultDirectory();
	FString GetUserDirectory();

private:
	FString* Home;		// Where to write, with a slash at the end. NULL: next to the game.

	FString PathToWrite(const TCHAR* Filename) const;
};
