// The way of the engine to files and directories.
//
// Names may have slashes of both kinds and are relative to the directory of the game.
// PhysicsFS by Ryan C. Gordon and contributors (https://github.com/icculus/physfs, zlib License) was used as closest
// reference implementation.
#pragma once

enum EFileRead
{
	FILEREAD_NoFail = 1,				// The game ends if the file is not there.
};
enum EFileWrite
{
	FILEWRITE_NoFail = 1,
	FILEWRITE_NoReplaceExisting = 2,
	FILEWRITE_EvenIfReadOnly = 4,
	FILEWRITE_Unbuffered = 8,			// Nothing special: Flush always hands everything to the system.
	FILEWRITE_Append = 16,
	FILEWRITE_AllowRead = 32,			// Others may read it while it is written.
};
enum ECopyCompress { FILECOPY_Normal, FILECOPY_Compress, FILECOPY_Decompress };
enum ECopyResult { COPY_OK, COPY_MiscFail, COPY_ReadFail, COPY_WriteFail, COPY_CompFail, COPY_DecompFail, COPY_Canceled };

// The packed one of two files has this behind its name.
#define COMPRESSED_EXTENSION TEXT(".uz2")

// Is told how far a copy is, from 0 to 1. It ends when Poll returns 0.
struct FCopyProgress
{
	virtual UBOOL Poll(FLOAT Fraction) = 0;
};

class CORE_API FFileManager
{
public:
	virtual void Init(UBOOL Startup)															{}

	// NULL if it cannot be opened. Whoever gets the archive deletes it.
	virtual FArchive* CreateFileReader(const TCHAR* Filename, DWORD Flags = 0, FOutputDevice* Error = GNull) = 0;
	virtual FArchive* CreateFileWriter(const TCHAR* Filename, DWORD Flags = 0, FOutputDevice* Error = GNull) = 0;

	// -1 if there is no such file.
	virtual INT FileSize(const TCHAR* Filename) = 0;
	// Of files and directories.
	virtual UBOOL Exists(const TCHAR* Filename)													{ return FileSize(Filename) >= 0; }
	virtual UBOOL IsReadOnly(const TCHAR* Filename) = 0;
	// What the system calls a file that is to be read.
	virtual FString ResolvePath(const TCHAR* Filename);

	virtual UBOOL Delete(const TCHAR* Filename, UBOOL RequireExists = 0, UBOOL EvenReadOnly = 0) = 0;
	virtual DWORD Copy(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace = 1, UBOOL EvenIfReadOnly = 0, UBOOL Attributes = 0, DWORD Compress = FILECOPY_Normal, FCopyProgress* Progress = NULL) = 0;
	virtual UBOOL Move(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace = 1, UBOOL EvenIfReadOnly = 0, UBOOL Attributes = 0) = 0;

	// Tree: with all above it, or with all in it.
	virtual UBOOL MakeDirectory(const TCHAR* Path, UBOOL Tree = 0) = 0;
	virtual UBOOL DeleteDirectory(const TCHAR* Path, UBOOL RequireExists = 0, UBOOL Tree = 0) = 0;
	// The names, without the directory, of what fits a pattern such as "../Maps/*.unr".
	virtual TArray<FString> FindFiles(const TCHAR* Pattern, UBOOL Files, UBOOL Directories) = 0;

	virtual UBOOL SetDefaultDirectory(const TCHAR* Path) = 0;
	virtual FString GetDefaultDirectory() = 0;
	// Where the files of the player are, without a slash at the end. The same directory if they are beside the game.
	virtual FString GetUserDirectory();
};
