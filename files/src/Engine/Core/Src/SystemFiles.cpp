// The files of the computer.
//
// PhysicsFS by Ryan C. Gordon and contributors (https://github.com/icculus/physfs, zlib License) was used as closest
// reference implementation.
#ifndef _WIN32
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#endif
#include "CorePrivate.h"
#include "SystemFiles.h"
#include "zlib.h"

// ---- Names ----

// The length of the directory in front of a name, with the slash.
static INT DirectoryLength(const TCHAR* Path)
{
	INT Length = 0;
	for (INT i = 0; Path[i]; i++)
		if (Path[i] == '/' || Path[i] == '\\')
			Length = i + 1;
	return Length;
}
static FString WithSlash(const FString& Path)
{
	return !Path.Len() || DirectoryLength(*Path) == Path.Len() ? Path : Path + PATH_SEPARATOR;
}
static FString WithoutSlash(const FString& Path)
{
	INT Length = Path.Len();
	while (Length > 1 && ((*Path)[Length - 1] == '/' || (*Path)[Length - 1] == '\\'))
		Length--;
	return Path.Left(Length);
}

// ---- What differs between the systems. Paths are those of the system here. ----

struct FEntry
{
	bool Exists, Directory, Link, ReadOnly;
	SQWORD Size;
};

#ifdef _WIN32
typedef HANDLE FOpenFile;
static const FOpenFile NoFile = INVALID_HANDLE_VALUE;

static FString SystemPath(const TCHAR* Path)						{ return Path; }
static TArray<FString> SystemPaths(const TCHAR* Path)				{ TArray<FString> Result; new(Result) FString(Path); return Result; }

static FEntry LookAt(const FString& Path)
{
	WIN32_FILE_ATTRIBUTE_DATA Data;
	FEntry Entry = {};
	if (GetFileAttributesExA(*Path, GetFileExInfoStandard, &Data))
	{
		Entry.Exists = true;
		Entry.Directory = (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		Entry.ReadOnly = (Data.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
		Entry.Size = (SQWORD)Data.nFileSizeHigh << 32 | Data.nFileSizeLow;
	}
	// The attributes are those of the link. Files that are kept in a cloud have this mark too, but are no links.
	WIN32_FIND_DATAA Found;
	HANDLE Handle;
	if (Entry.Exists && (Data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (Handle = FindFirstFileA(*WithoutSlash(Path), &Found)) != INVALID_HANDLE_VALUE)
	{
		FindClose(Handle);
		Entry.Link = Found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || Found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT;
	}
	if (Entry.Link)
	{
		BY_HANDLE_FILE_INFORMATION Target;
		Handle = CreateFileA(*Path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
		Entry.Exists = Handle != INVALID_HANDLE_VALUE && GetFileInformationByHandle(Handle, &Target);
		if (Handle != INVALID_HANDLE_VALUE)
			CloseHandle(Handle);
		if (Entry.Exists)
		{
			Entry.ReadOnly = (Target.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
			Entry.Size = (SQWORD)Target.nFileSizeHigh << 32 | Target.nFileSizeLow;
		}
	}
	return Entry;
}
static FOpenFile OpenToRead(const FString& Path)
{
	return CreateFileA(*Path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}
static FOpenFile OpenToWrite(const FString& Path, DWORD Flags)
{
	const DWORD Way = Flags & FILEWRITE_Append ? OPEN_ALWAYS : Flags & FILEWRITE_NoReplaceExisting ? CREATE_NEW : CREATE_ALWAYS;
	return CreateFileA(*Path, GENERIC_WRITE, Flags & FILEWRITE_AllowRead ? FILE_SHARE_READ : 0, NULL, Way, FILE_ATTRIBUTE_NORMAL, NULL);
}
static SQWORD SizeOf(FOpenFile File)
{
	LARGE_INTEGER Size;
	return GetFileSizeEx(File, &Size) ? Size.QuadPart : -1;
}
static bool ReadAt(FOpenFile File, SQWORD Pos, void* Data, INT Length)
{
	OVERLAPPED Place = {};
	Place.Offset = (DWORD)Pos;
	Place.OffsetHigh = (DWORD)(Pos >> 32);
	DWORD Count = 0;
	return ReadFile(File, Data, Length, &Count, &Place) && Count == (DWORD)Length;
}
static bool WriteAt(FOpenFile File, SQWORD Pos, const void* Data, INT Length)
{
	OVERLAPPED Place = {};
	Place.Offset = (DWORD)Pos;
	Place.OffsetHigh = (DWORD)(Pos >> 32);
	DWORD Count = 0;
	return WriteFile(File, Data, Length, &Count, &Place) && Count == (DWORD)Length;
}
static DWORD LastError()											{ return GetLastError(); }
static bool CloseFile(FOpenFile File)								{ return CloseHandle(File) != 0; }
static void MakeWritable(const FString& Path)						{ if (LookAt(Path).ReadOnly) SetFileAttributesA(*Path, FILE_ATTRIBUTE_NORMAL); }
static bool RemoveFile(const FString& Path)							{ return DeleteFileA(*Path) != 0; }
static bool RemoveEmptyDirectory(const FString& Path)				{ return RemoveDirectoryA(*Path) != 0; }
static bool RemoveLink(const FString& Path)							{ return LookAt(Path).Directory ? RemoveEmptyDirectory(Path) : RemoveFile(Path); }
static bool MakeOneDirectory(const FString& Path)					{ return CreateDirectoryA(*Path, NULL) != 0; }
static bool Rename(const FString& Dest, const FString& Src)			{ return MoveFileExA(*Src, *Dest, MOVEFILE_REPLACE_EXISTING) != 0; }

// Calls Function(name, is a directory) for all that is in a directory.
template <class T> static void ForAllIn(const FString& Directory, T Function)
{
	WIN32_FIND_DATAA Data;
	const HANDLE Search = FindFirstFileA(*(Directory + TEXT("*")), &Data);
	if (Search == INVALID_HANDLE_VALUE)
		return;
	do
		if (appStrcmp(Data.cFileName, TEXT(".")) && appStrcmp(Data.cFileName, TEXT("..")))
			Function(Data.cFileName, (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
	while (FindNextFileA(Search, &Data));
	FindClose(Search);
}
#else
typedef int FOpenFile;
static const FOpenFile NoFile = -1;


// The content was made on Windows, where the case of letters does not matter. A part of a path that does not exist as
// written is looked for among its neighbours, and all of them are tried: a mod can bring "textures" next to "Textures".
//
// Many files are looked for in several places, and most of these do not have them. So the names in a directory are kept
// until it changes. One that has changed in the last seconds is read again each time: the clock of a file system may
// not tell two changes apart that follow quickly.
//
class FDirectoryNames
{
public:
	static std::vector<std::string> GetOthers(const TCHAR* Directory, const TCHAR* Name)
	{
		// Never deleted: files are still looked for when the program ends.
		static FDirectoryNames& All = *new FDirectoryNames;
		std::lock_guard<std::mutex> Lock(All.Guard);
		std::vector<std::string> Result;
		struct stat Info;
		if (stat(Directory, &Info) != 0)
			return Result;
		if (All.Known.size() >= 256)
			All.Known.clear();
		FNames& Names = All.Known[Directory];
		if (!Names.Settled || Names.Device != Info.st_dev || Names.Node != Info.st_ino ||
			Names.Changed.tv_sec != Info.st_mtim.tv_sec || Names.Changed.tv_nsec != Info.st_mtim.tv_nsec)
		{
			Names.ByLowerCase.clear();
			Names.Settled = false;
			if (DIR* const Search = opendir(Directory))
			{
				while (const dirent* const Entry = readdir(Search))
					Names.ByLowerCase.emplace(Lower(Entry->d_name), Entry->d_name);
				closedir(Search);
				Names.Settled = Info.st_mtim.tv_sec + 3 < time(NULL);
			}
			Names.Device = Info.st_dev;
			Names.Node = Info.st_ino;
			Names.Changed = Info.st_mtim;
		}
		const auto Range = Names.ByLowerCase.equal_range(Lower(Name));
		for (auto Entry = Range.first; Entry != Range.second; ++Entry)
			if (Entry->second != Name)
				Result.push_back(Entry->second);
		std::sort(Result.begin(), Result.end());
		return Result;
	}

private:
	struct FNames
	{
		dev_t		Device = 0;
		ino_t		Node = 0;
		timespec	Changed = {};
		bool		Settled = false;
		std::multimap<std::string, std::string> ByLowerCase;
	};
	std::mutex						Guard;
	std::map<std::string, FNames>	Known;

	static std::string Lower(std::string Text)
	{
		for (char& Char : Text)
			if (Char >= 'A' && Char <= 'Z')
				Char += 'a' - 'A';
		return Text;
	}
};

struct FPathSearch
{
	bool			All;		// Not only the first one.
	TArray<FString>	Found;
	FString			Nearest;	// As much of the path as there is, and the rest as it is written.
	INT				Depth;

	void Look(const FString& Done, const TCHAR* Rest)
	{
		if (Done.Len() > Depth)
		{
			Depth = Done.Len();
			Nearest = Done + Rest;
		}
		const INT Slashes = strspn(Rest, "/"), Length = strcspn(Rest + Slashes, "/");
		const FString Start = Done + FString(Rest).Left(Slashes), Part = FString(Rest + Slashes).Left(Length);
		if (!Length)
		{
			new(Found) FString(Start);
			return;
		}
		Rest += Slashes + Length;
		if (access(*(Start + Part), F_OK) == 0)
			Look(Start + Part, Rest);
		if (Found.Num() && !All)
			return;

		for (const std::string& Other : FDirectoryNames::GetOthers(Start.Len() ? *Start : ".", *Part))
			if (All || !Found.Num())
				Look(Start + Other.c_str(), Rest);
	}
};

static FString WithSystemSlashes(const TCHAR* Path)
{
	FString Result = Path;
	for (INT i = 0; i < Result.Len(); i++)
		if (Result[i] == '\\')
			Result[i] = '/';
	return Result;
}

static FString SystemPath(const TCHAR* Path)
{
	const FString Result = WithSystemSlashes(Path);
	if (!*Path || access(*Result, F_OK) == 0)
		return Result;
	FPathSearch Search = {false, TArray<FString>(), Result, 0};
	Search.Look(FString(), *Result);
	return Search.Found.Num() ? Search.Found(0) : Search.Nearest;
}

static TArray<FString> SystemPaths(const TCHAR* Path)
{
	FPathSearch Search = {true, TArray<FString>(), FString(), 0};
	Search.Look(FString(), *WithSystemSlashes(Path));
	return Search.Found;
}

static FEntry LookAt(const FString& Path)
{
	struct stat Info;
	FEntry Entry = {};
	if (lstat(*Path, &Info) != 0)
		return Entry;
	Entry.Link = S_ISLNK(Info.st_mode);
	if (Entry.Link && stat(*Path, &Info) != 0)
		return Entry;		// It leads nowhere.
	Entry.Exists = true;
	Entry.Directory = S_ISDIR(Info.st_mode);
	Entry.ReadOnly = access(*Path, W_OK) != 0;
	Entry.Size = Info.st_size;
	return Entry;
}
static FOpenFile OpenToRead(const FString& Path)
{
	const FOpenFile File = open(*Path, O_RDONLY | O_CLOEXEC);
	struct stat Info;
	if (File == NoFile || (fstat(File, &Info) == 0 && !S_ISDIR(Info.st_mode)))
		return File;
	close(File);
	return NoFile;
}
static FOpenFile OpenToWrite(const FString& Path, DWORD Flags)
{
	const INT Way = Flags & FILEWRITE_NoReplaceExisting ? O_EXCL : Flags & FILEWRITE_Append ? O_APPEND : O_TRUNC;
	return open(*Path, O_WRONLY | O_CREAT | O_CLOEXEC | Way, 0666);
}
static SQWORD SizeOf(FOpenFile File)
{
	struct stat Info;
	return fstat(File, &Info) == 0 ? (SQWORD)Info.st_size : -1;
}
static bool ReadAt(FOpenFile File, SQWORD Pos, void* Data, INT Length)
{
	while (Length > 0)
	{
		const ssize_t Count = pread(File, Data, Length, Pos);
		if (Count > 0)
		{
			Data = (BYTE*)Data + Count;
			Pos += Count;
			Length -= Count;
		}
		else if (Count == 0 || errno != EINTR)
			return false;
	}
	return true;
}
static bool WriteAt(FOpenFile File, SQWORD Pos, const void* Data, INT Length)
{
	while (Length > 0)
	{
		const ssize_t Count = pwrite(File, Data, Length, Pos);
		if (Count > 0)
		{
			Data = (const BYTE*)Data + Count;
			Pos += Count;
			Length -= Count;
		}
		else if (Count == 0 || errno != EINTR)
			return false;
	}
	return true;
}
static DWORD LastError()											{ return errno; }
static bool CloseFile(FOpenFile File)								{ return close(File) == 0; }
static void MakeWritable(const FString& Path)
{
	struct stat Info;
	if (stat(*Path, &Info) == 0 && !(Info.st_mode & S_IWUSR))
		chmod(*Path, (Info.st_mode & 07777) | S_IWUSR);
}
static bool RemoveFile(const FString& Path)							{ return unlink(*Path) == 0; }
static bool RemoveEmptyDirectory(const FString& Path)				{ return rmdir(*Path) == 0; }
static bool RemoveLink(const FString& Path)							{ return RemoveFile(Path); }
static bool MakeOneDirectory(const FString& Path)					{ return mkdir(*Path, 0700) == 0; }
static bool Rename(const FString& Dest, const FString& Src)			{ return rename(*Src, *Dest) == 0; }

template <class T> static void ForAllIn(const FString& Directory, T Function)
{
	DIR* const Search = opendir(Directory.Len() ? *Directory : ".");
	if (!Search)
		return;
	while (const dirent* const Entry = readdir(Search))
	{
		struct stat Info;
		if (strcmp(Entry->d_name, ".") && strcmp(Entry->d_name, ".."))
			Function(Entry->d_name, fstatat(dirfd(Search), Entry->d_name, &Info, 0) == 0 && S_ISDIR(Info.st_mode));
	}
	closedir(Search);
}
#endif

// ---- Archives ----

class FFileReader : public FArchive
{
public:
	FFileReader(FOpenFile InFile, INT InSize, FOutputDevice* InError) : File(InFile), Size(InSize), Pos(0), Start(0), Count(0), Error(InError)
	{
		ArIsLoading = ArIsPersistent = 1;
	}
	~FFileReader()													{ Close(); }

	INT Tell()														{ return Pos; }
	INT TotalSize()													{ return Size; }
	void Seek(INT NewPos)
	{
		check(NewPos >= 0 && NewPos <= Size);
		Pos = NewPos;
	}
	UBOOL Close()
	{
		if (File != NoFile)
			CloseFile(File);
		File = NoFile;
		return !ArIsError;
	}
	void Serialize(void* Data, INT Length)
	{
		BYTE* To = (BYTE*)Data;
		const INT Missing = Length - (Size - Pos);
		if (Missing > 0)
			Length -= Missing;
		while (Length > 0)
		{
			const INT Offset = Pos - Start;
			if (Offset >= 0 && Offset < Count)
			{
				const INT Part = Min(Length, Count - Offset);
				appMemcpy(To, Buffer + Offset, Part);
				To += Part;
				Pos += Part;
				Length -= Part;
				continue;
			}

			// Large ones go straight to where they belong.
			const bool Direct = Length >= (INT)sizeof(Buffer);
			const INT Part = Direct ? Length : Min((INT)sizeof(Buffer), Size - Pos);
			if (File == NoFile || !ReadAt(File, Pos, Direct ? To : Buffer, Part))
			{
				Count = 0;
				Fail(To, Length + Max(Missing, 0));
				return;
			}
			if (Direct)
			{
				To += Length;
				Pos += Length;
				break;
			}
			Start = Pos;
			Count = Part;
		}
		if (Missing > 0)
			Fail(To, Missing);
	}

private:
	FOpenFile File;
	INT Size, Pos;
	INT Start, Count;		// Which part of the file is in the buffer.
	FOutputDevice* Error;
	BYTE Buffer[8192];

	// What could not be read is zero. Error may throw, so it comes last.
	void Fail(BYTE* To, INT Length)
	{
		const INT At = Pos;
		appMemzero(To, Length);
		Pos = Size;
		ArIsError = 1;
		Error->Logf(TEXT("Reading failed: %i bytes at %i of %i"), Length, At, Size);
	}
};

class FFileWriter : public FArchive
{
public:
	FFileWriter(FOpenFile InFile, INT InPos, FOutputDevice* InError) : File(InFile), Pos(InPos), Count(0), Error(InError)
	{
		ArIsSaving = ArIsPersistent = 1;
	}
	~FFileWriter()
	{
		// Error may throw, which a destructor must not do. Whoever has to know closes the archive first.
		Error = GLog;
		Close();
	}

	INT Tell()														{ return Pos; }
	void Seek(INT NewPos)
	{
		Flush();
		Pos = NewPos;
	}
	void Flush()
	{
		const INT Bytes = Count;
		Count = 0;
		if (Bytes)
			Write(Pos - Bytes, Buffer, Bytes);
	}
	UBOOL Close()
	{
		if (File != NoFile)
		{
			Flush();
			const FOpenFile Closed = File;
			File = NoFile;
			if (!CloseFile(Closed))
				Fail();
		}
		return !ArIsError;
	}
	void Serialize(void* Data, INT Length)
	{
		if (Length <= 0)
			return;
		if (Length > (INT)sizeof(Buffer) - Count)
			Flush();
		if (Length >= (INT)sizeof(Buffer))
			Write(Pos, Data, Length);
		else
		{
			appMemcpy(Buffer + Count, Data, Length);
			Count += Length;
		}
		Pos += Length;
	}

private:
	FOpenFile File;
	INT Pos;
	INT Count;				// Bytes in the buffer, they belong right before Pos.
	FOutputDevice* Error;
	BYTE Buffer[8192];

	void Write(INT At, const void* Data, INT Length)
	{
		if (!ArIsError && (File == NoFile || !WriteAt(File, At, Data, Length)))
			Fail();
	}
	void Fail()
	{
		if (ArIsError)
			return;
		ArIsError = 1;
		Error->Logf(LocalizeError("WriteFailed", TEXT("Core")));
	}
};

// ---- Patterns and trees ----

// "*" stands for any letters, "?" for one. "*.*" fits everything, as on Windows.
static bool Fits(const TCHAR* Name, const TCHAR* Pattern)
{
	const TCHAR *AfterStar = NULL, *Retry = NULL;
	while (*Name)
	{
		if (*Pattern == '*')
		{
			AfterStar = ++Pattern;
			Retry = Name;
		}
		else if (*Pattern == '?' || (*Pattern && appToUpper(*Name) == appToUpper(*Pattern)))
		{
			++Name;
			++Pattern;
		}
		else if (AfterStar)
		{
			Name = ++Retry;
			Pattern = AfterStar;
		}
		else
			return false;
	}
	while (*Pattern == '*')
		++Pattern;
	return !*Pattern;
}

static bool MakeDirectories(const FString& Path)
{
	if (LookAt(Path).Directory)
		return true;
	const INT Above = DirectoryLength(*WithoutSlash(Path));
	if (Above && Above < Path.Len() && !MakeDirectories(WithoutSlash(Path.Left(Above))))
		return false;
	return MakeOneDirectory(WithoutSlash(Path)) || LookAt(Path).Directory;
}

// Links in it are removed. What they lead to stays.
static bool RemoveDirectoryWithContent(const FString& Path)
{
	TArray<FString> Names;
	ForAllIn(WithSlash(Path), [&](const TCHAR* Name, bool) { new(Names) FString(Name); });
	bool Success = true;
	for (INT i = 0; i < Names.Num(); i++)
	{
		const FString Inner = WithSlash(Path) + Names(i);
		const FEntry Entry = LookAt(Inner);
		if (Entry.Link)
			Success &= RemoveLink(Inner);
		else if (Entry.Directory)
			Success &= RemoveDirectoryWithContent(Inner);
		else
		{
			MakeWritable(Inner);
			Success &= RemoveFile(Inner);
		}
	}
	return Success && RemoveEmptyDirectory(Path);
}

// ---- The file manager ----

FString FFileManager::ResolvePath(const TCHAR* Filename)
{
	return Filename;
}
FString FFileManager::GetUserDirectory()
{
	return GetDefaultDirectory();
}

// Until the program has chosen one.
class FNoFiles : public FFileManager
{
	FArchive* CreateFileReader(const TCHAR*, DWORD, FOutputDevice*)				{ return NULL; }
	FArchive* CreateFileWriter(const TCHAR*, DWORD, FOutputDevice*)				{ return NULL; }
	INT FileSize(const TCHAR*)													{ return -1; }
	UBOOL IsReadOnly(const TCHAR*)												{ return 0; }
	UBOOL Delete(const TCHAR*, UBOOL, UBOOL)									{ return 0; }
	DWORD Copy(const TCHAR*, const TCHAR*, UBOOL, UBOOL, UBOOL, DWORD, FCopyProgress*)	{ return COPY_MiscFail; }
	UBOOL Move(const TCHAR*, const TCHAR*, UBOOL, UBOOL, UBOOL)					{ return 0; }
	UBOOL MakeDirectory(const TCHAR*, UBOOL)									{ return 0; }
	UBOOL DeleteDirectory(const TCHAR*, UBOOL, UBOOL)							{ return 0; }
	TArray<FString> FindFiles(const TCHAR*, UBOOL, UBOOL)						{ return TArray<FString>(); }
	UBOOL SetDefaultDirectory(const TCHAR*)										{ return 0; }
	FString GetDefaultDirectory()												{ return FString(); }
};
static FNoFiles NoFiles;
CORE_API FFileManager* GFileManager = &NoFiles;

static FString CurrentDirectory()
{
	TCHAR Path[4096] = TEXT("");
#ifdef _WIN32
	GetCurrentDirectoryA(ARRAY_COUNT(Path), Path);
#else
	if (!getcwd(Path, ARRAY_COUNT(Path)))
		*Path = 0;
#endif
	return Path;
}

FSystemFileManager::FSystemFileManager() : Home(NULL)
{
}
FSystemFileManager::~FSystemFileManager()
{
	delete Home;
}

void FSystemFileManager::Init(UBOOL)
{
#ifndef _WIN32
	delete Home;
	Home = NULL;
	if (ParseParam(appCmdLine(), TEXT("nohomedir")))
		return;
	const char* User = getenv("HOME");
	if (!User || !*User)
	{
		const passwd* const Entry = getpwuid(getuid());
		User = Entry ? Entry->pw_dir : NULL;
	}
	if (!User)
		return;
	const FString Path = WithSlash(User) + TEXT(".uc2-avaris/System/");
	if (MakeDirectories(Path))
		Home = new FString(Path);
#endif
}

// Files of the game are written below the home directory instead, also those with a full name. Other full names stay.
FString FSystemFileManager::PathToWrite(const TCHAR* Filename) const
{
	if (!Home)
		return SystemPath(Filename);
	if (*Filename != '/' && *Filename != '\\')
		return SystemPath(*(*Home + Filename));
	const FString Path = SystemPath(Filename), Game = WithSlash(CurrentDirectory());
	return appStrncmp(*Path, *Game, Game.Len()) ? Path : SystemPath(*(*Home + (*Path + Game.Len())));
}
FString FSystemFileManager::ResolvePath(const TCHAR* Filename)
{
	if (Home)
	{
		const FString Own = PathToWrite(Filename);
		if (LookAt(Own).Exists)
			return Own;
	}
	return SystemPath(Filename);
}

FArchive* FSystemFileManager::CreateFileReader(const TCHAR* Filename, DWORD Flags, FOutputDevice* Error)
{
	const FOpenFile File = Filename && *Filename ? OpenToRead(ResolvePath(Filename)) : NoFile;
	if (File != NoFile)
	{
		// The engine counts in 32 bits.
		const SQWORD Size = SizeOf(File);
		if (Size >= 0 && Size <= MAXINT)
			return new FFileReader(File, (INT)Size, Error);
		CloseFile(File);
	}
	if (Flags & FILEREAD_NoFail)
		appErrorf(TEXT("Failed to read file: %s"), Filename);
	return NULL;
}

FArchive* FSystemFileManager::CreateFileWriter(const TCHAR* Filename, DWORD Flags, FOutputDevice* Error)
{
	FOpenFile File = NoFile;
	if (Filename && *Filename)
	{
		const FString Path = PathToWrite(Filename);
		if (Home)
			MakeDirectories(Path.Left(DirectoryLength(*Path)));
		if (Flags & FILEWRITE_EvenIfReadOnly)
			MakeWritable(Path);
		File = OpenToWrite(Path, Flags);
	}
	if (File == NoFile)
	{
		if (Flags & FILEWRITE_NoFail)
			appErrorf(TEXT("Failed to write file: %s"), Filename);
		return NULL;
	}
	return new FFileWriter(File, Flags & FILEWRITE_Append ? (INT)SizeOf(File) : 0, Error);
}

INT FSystemFileManager::FileSize(const TCHAR* Filename)
{
	if (!Filename || !*Filename)
		return -1;
	const FEntry Entry = LookAt(ResolvePath(Filename));
	return Entry.Exists && !Entry.Directory && Entry.Size <= MAXINT ? (INT)Entry.Size : -1;
}
UBOOL FSystemFileManager::Exists(const TCHAR* Filename)
{
	return Filename && *Filename && LookAt(ResolvePath(Filename)).Exists;
}
UBOOL FSystemFileManager::IsReadOnly(const TCHAR* Filename)
{
	const FEntry Entry = LookAt(ResolvePath(Filename));
	return Entry.Exists && !Entry.Directory && Entry.ReadOnly;
}

UBOOL FSystemFileManager::Delete(const TCHAR* Filename, UBOOL RequireExists, UBOOL EvenReadOnly)
{
	if (!Filename || !*Filename)
		return 0;
	const FString Path = PathToWrite(Filename);
	const FEntry Entry = LookAt(Path);
	if (!Entry.Exists && !Entry.Link)
		return !RequireExists;
	if (EvenReadOnly && !Entry.Link)
		MakeWritable(Path);
	if (RemoveFile(Path))
		return 1;
	debugf(NAME_Warning, TEXT("Cannot delete '%s', error %i"), *Path, LastError());
	return 0;
}

UBOOL FSystemFileManager::Move(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace, UBOOL EvenIfReadOnly, UBOOL Attributes)
{
	const FString To = PathToWrite(Dest), From = ResolvePath(Src);
	const FEntry Old = LookAt(To);
	if (!LookAt(From).Exists || ((Old.Exists || Old.Link) && !Replace))
		return 0;
	if (EvenIfReadOnly && !Old.Link)
		MakeWritable(To);

	// A link at the new place is replaced and not followed: directories of the game may link to files that others need.
	if (!LookAt(From).Link && !appStrcmp(*From, *PathToWrite(Src)) && Rename(To, From))
		return 1;
	// The old file stays until the new one is complete.
	const DWORD Reason = LastError();
	const FString Part = FString(Dest) + TEXT(".part");
	if (Copy(*Part, Src, 1, 1, Attributes) == COPY_OK && Rename(To, PathToWrite(*Part)))
	{
		Delete(Src, 0, 1);
		return 1;
	}
	Delete(*Part);
	debugf(NAME_Warning, TEXT("Cannot move '%s' to '%s', error %i"), *From, *To, Reason);
	return 0;
}

// Packed files consist of blocks: the size of the packed bytes, that of the bytes themselves, and the packed bytes.
DWORD FSystemFileManager::Copy(const TCHAR* Dest, const TCHAR* Src, UBOOL Replace, UBOOL EvenIfReadOnly, UBOOL, DWORD Compress, FCopyProgress* Progress)
{
	const INT BlockSize = 32768;
	if (Progress && !Progress->Poll(0))
		return COPY_Canceled;
	const FString From = FString(Src) + (Compress == FILECOPY_Decompress ? COMPRESSED_EXTENSION : TEXT(""));
	const FString To = FString(Dest) + (Compress == FILECOPY_Compress ? COMPRESSED_EXTENSION : TEXT(""));

	FArchive* const Reader = CreateFileReader(*From);
	if (!Reader)
		return COPY_ReadFail;
	FArchive* const Writer = CreateFileWriter(*To, (Replace ? 0 : FILEWRITE_NoReplaceExisting) | (EvenIfReadOnly ? FILEWRITE_EvenIfReadOnly : 0));
	if (!Writer)
	{
		delete Reader;
		return COPY_WriteFail;
	}

	TArray<BYTE> Plain(BlockSize), Packed(compressBound(BlockSize));
	DWORD Result = COPY_OK;
	INT LastPercent = 0;
	while (Result == COPY_OK && Reader->Tell() < Reader->TotalSize())
	{
		DWORD PlainSize = Min(BlockSize, Reader->TotalSize() - Reader->Tell()), PackedSize = 0;
		if (Compress == FILECOPY_Decompress)
		{
			*Reader << PackedSize << PlainSize;
			if (Reader->IsError() || PackedSize > (DWORD)Packed.Num() || PlainSize > (DWORD)BlockSize)
			{
				Result = Reader->IsError() ? COPY_ReadFail : COPY_DecompFail;
				break;
			}
			Reader->Serialize(&Packed(0), PackedSize);
			uLongf Size = PlainSize;
			if (Reader->IsError())
				Result = COPY_ReadFail;
			else if (uncompress(&Plain(0), &Size, &Packed(0), PackedSize) != Z_OK || Size != PlainSize)
				Result = COPY_DecompFail;
		}
		else
		{
			Reader->Serialize(&Plain(0), PlainSize);
			if (Reader->IsError())
				Result = COPY_ReadFail;
		}
		if (Result != COPY_OK)
			break;

		if (Compress == FILECOPY_Compress)
		{
			uLongf Size = Packed.Num();
			if (compress(&Packed(0), &Size, &Plain(0), PlainSize) != Z_OK)
			{
				Result = COPY_CompFail;
				break;
			}
			PackedSize = Size;
			*Writer << PackedSize << PlainSize;
			Writer->Serialize(&Packed(0), PackedSize);
		}
		else
			Writer->Serialize(&Plain(0), PlainSize);

		const INT Percent = (INT)((SQWORD)Reader->Tell() * 100 / Reader->TotalSize());
		if (Writer->IsError())
			Result = COPY_WriteFail;
		else if (Progress && Percent != LastPercent && !Progress->Poll(Percent / 100.f))
			Result = COPY_Canceled;
		LastPercent = Percent;
	}
	delete Reader;
	if (!Writer->Close() && Result == COPY_OK)
		Result = COPY_WriteFail;
	delete Writer;
	if (Result != COPY_OK)
		Delete(*To);
	else if (Progress && !Progress->Poll(1))
		Result = COPY_Canceled;
	return Result;
}

UBOOL FSystemFileManager::MakeDirectory(const TCHAR* Path, UBOOL Tree)
{
	if (!Path || !*Path)
		return 0;
	const FString Full = PathToWrite(Path);
	return Tree || Home ? MakeDirectories(Full) : MakeOneDirectory(WithoutSlash(Full)) || LookAt(Full).Directory;
}
UBOOL FSystemFileManager::DeleteDirectory(const TCHAR* Path, UBOOL RequireExists, UBOOL Tree)
{
	if (!Path || !*Path)
		return 0;
	const FString Full = WithoutSlash(PathToWrite(Path));
	const FEntry Entry = LookAt(Full);
	if (!Entry.Exists && !Entry.Link)
		return !RequireExists;
	if (Entry.Link || !Entry.Directory)
		return 0;
	return Tree ? RemoveDirectoryWithContent(Full) : RemoveEmptyDirectory(Full);
}

static INT Compare(const FString& A, const FString& B)
{
	const INT Order = appStricmp(*A, *B);
	return Order ? Order : appStrcmp(*A, *B);
}
TArray<FString> FSystemFileManager::FindFiles(const TCHAR* Pattern, UBOOL Files, UBOOL Directories)
{
	TArray<FString> Result;
	const INT Length = DirectoryLength(Pattern);
	const TCHAR* Name = Pattern + Length;
	if (!appStrcmp(Name, TEXT("*.*")))
		Name = TEXT("*");
	const FString Directory = FString(Pattern).Left(Length);
	const auto Add = [&](const TCHAR* Found, bool IsDirectory)
	{
		if ((IsDirectory ? Directories : Files) && Fits(Found, Name))
			new(Result) FString(Found);
	};
	if (Home)
		ForAllIn(PathToWrite(*Directory), Add);
	const INT Own = Result.Num();
	const TArray<FString> Places = SystemPaths(*Directory);
	for (INT i = 0; i < Places.Num(); i++)
	{
		// What another directory hides is not there for the game.
		const INT Hidden = i ? Result.Num() : 0;
		ForAllIn(Places(i), [&](const TCHAR* Found, bool IsDirectory)
		{
			for (INT j = Own; j < Hidden; j++)
				if (!appStricmp(*Result(j), Found))
					return;
			Add(Found, IsDirectory);
		});
	}

	// By name, and what is in both places only once.
	if (Result.Num())
		Sort(&Result(0), Result.Num());
	for (INT i = Own ? Result.Num() - 1 : 0; i > 0; i--)
		if (Result(i) == Result(i - 1))
			Result.Remove(i);
	return Result;
}

UBOOL FSystemFileManager::SetDefaultDirectory(const TCHAR* Path)
{
#ifdef _WIN32
	return SetCurrentDirectoryA(Path) != 0;
#else
	return chdir(*SystemPath(Path)) == 0;
#endif
}
FString FSystemFileManager::GetDefaultDirectory()
{
	return CurrentDirectory();
}
FString FSystemFileManager::GetUserDirectory()
{
	return Home ? WithoutSlash(*Home) : CurrentDirectory();
}
