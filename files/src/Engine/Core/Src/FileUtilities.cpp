// Whole files at once, pictures, and the search for packages.
#include "CorePrivate.h"

#ifdef _WIN32
#include <sys/utime.h>
#else
#include <utime.h>
#endif

// ---- Whole files ----

UBOOL appLoadFileToArray(TArray<BYTE>& Result, const TCHAR* Filename, FFileManager* FileManager)
{
	guard(appLoadFileToArray);
	FArchive* const File = FileManager->CreateFileReader(Filename);
	if (!File)
		return 0;
	const INT Size = File->TotalSize();
	Result.Empty(Size);
	Result.Add(Size);
	if (Size)
		File->Serialize(&Result(0), Size);
	const UBOOL Success = File->Close();
	delete File;
	return Success;
	unguard;
}

// The file may have letters of one byte or, with a mark at its start, UTF-8 or two bytes in either order.
UBOOL appLoadFileToString(FString& Result, const TCHAR* Filename, FFileManager* FileManager)
{
	guard(appLoadFileToString);
	TArray<BYTE> File;
	if (!appLoadFileToArray(File, Filename, FileManager))
		return 0;
	const INT Size = File.Num();
	const UBOOL LowFirst = Size >= 2 && !(Size & 1) && File(0) == 0xff && File(1) == 0xfe;
	const UBOOL HighFirst = Size >= 2 && !(Size & 1) && File(0) == 0xfe && File(1) == 0xff;
	if (Size >= 3 && File(0) == 0xef && File(1) == 0xbb && File(2) == 0xbf)
	{
		TArray<TCHAR>& Letters = Result.GetCharArray();
		Letters.Empty(Size);
		for (const BYTE *Position = &File(0) + 3, *End = &File(0) + Size; Position < End; )
		{
			const TCHAR Letter = appLetterFromUnicode(appDecodeUtf8(Position, End));
			Letters.AddItem(Letter ? Letter : TCHAR('?'));
		}
		if (Letters.Num())
			Letters.AddItem(0);
		return 1;
	}
	const INT Length = LowFirst || HighFirst ? Size / 2 - 1 : Size;

	TArray<TCHAR>& Text = Result.GetCharArray();
	Text.Empty(Length + 1);
	Text.Add(Length + 1);
	if (LowFirst || HighFirst)
		for (INT i = 0; i < Length; ++i)
		{
			const BYTE* const Letter = &File(i * 2 + 2);
			Text(i) = FromUnicode(LowFirst ? Letter[0] | Letter[1] << 8 : Letter[1] | Letter[0] << 8);
		}
	else if (Length)
		appMemcpy(&Text(0), &File(0), Length);
	Text(Length) = 0;
	return 1;
	unguard;
}

static UBOOL SaveFile(const void* Data, INT Size, const TCHAR* Filename, FFileManager* FileManager)
{
	FArchive* const File = FileManager->CreateFileWriter(Filename);
	if (!File)
		return 0;
	if (Size)
		File->Serialize(const_cast<void*>(Data), Size);
	const UBOOL Success = File->Close() && !File->IsError();
	delete File;
	return Success;
}
UBOOL appSaveArrayToFile(const TArray<BYTE>& Array, const TCHAR* Filename, FFileManager* FileManager)
{
	return SaveFile(Array.Num() ? &Array(0) : NULL, Array.Num(), Filename, FileManager);
}
// There is no file for an empty text.
UBOOL appSaveStringToFile(const FString& Text, const TCHAR* Filename, FFileManager* FileManager)
{
	return Text.Len() && SaveFile(*Text, Text.Len(), Filename, FileManager);
}

// ---- Pictures ----

// Writes a .bmp with 24 bits for a color. Alpha is left out.
UBOOL appSaveBitmap(const TCHAR* Filename, INT Width, INT Height, DWORD* Data, FFileManager* FileManager)
{
	guard(appSaveBitmap);
	if (!Filename || !Data || Width <= 0 || Height <= 0)
		return 0;
	const INT HeaderSize = 14 + 40, RowSize = Align(Width * 3, 4);
	TArray<BYTE> File;
	File.AddZeroed(HeaderSize + RowSize * Height);
	const auto Put = [&File](INT Place, INT Size, DWORD Value)
	{
		for (; Size > 0; --Size, Value >>= 8)
			File(Place++) = (BYTE)Value;
	};
	Put(0, 2, 'B' | 'M' << 8);
	Put(2, 4, File.Num());
	Put(10, 4, HeaderSize);
	Put(14, 4, 40);					// Size of the second part of the header.
	Put(18, 4, Width);
	Put(22, 4, Height);
	Put(26, 2, 1);					// Planes.
	Put(28, 2, 24);					// Bits of a color.
	Put(34, 4, RowSize * Height);

	// The lowest row is the first one.
	for (INT Y = 0; Y < Height; ++Y)
	{
		BYTE* To = &File(HeaderSize + RowSize * (Height - 1 - Y));
		for (INT X = 0; X < Width; ++X, To += 3)
		{
			const DWORD Color = Data[Y * Width + X];
			To[0] = (BYTE)Color;
			To[1] = (BYTE)(Color >> 8);
			To[2] = (BYTE)(Color >> 16);
		}
	}
	return appSaveArrayToFile(File, Filename, FileManager);
	unguard;
}

// Saves a picture under the first free number.
UBOOL appCreateBitmap(const TCHAR* Pattern, INT Width, INT Height, DWORD* Data, FFileManager* FileManager)
{
	static INT Number = 0;
	for (; Number < 65536; ++Number)
	{
		const FString Filename = FString::Printf(TEXT("%s%05i.bmp"), Pattern, Number);
		if (FileManager->FileSize(*Filename) < 0)
			return appSaveBitmap(*Filename, Width, Height, Data, FileManager);
	}
	return 0;
}

// ---- Packages ----

static UBOOL FileExists(const FString& Filename)
{
	return GFileManager->FileSize(*Filename) >= 0;
}

// Finds the file of a package, which is given with or without its extension. The paths of the settings have it
// ("../Maps/*.unr"). With an id, it may be one that was downloaded. Out needs 256 letters.
UBOOL appFindPackageFile(const TCHAR* In, const FGuid* Guid, TCHAR* Out)
{
	guard(appFindPackageFile);
	const FString Name = In;
	const auto Found = [Out](const FString& Path)
	{
		if (Path.Len() >= 256 || !FileExists(Path))
			return false;
		appStrcpy(Out, *Path);
		return true;
	};
	appStrncpy(Out, In, 256);
	const INT LibraryLength = appStrlen(DLLEXT);
	if (Name.Len() > LibraryLength && !appStricmp(*Name.Right(LibraryLength), DLLEXT))
		return 0;
	if (Found(Name))
		return 1;

	const UBOOL OtherLanguage = appStricmp(UObject::GetLanguage(), TEXT("int")) != 0;
	for (INT i = 0; i < GSys->Paths.Num(); ++i)
	{
		const FString& Path = GSys->Paths(i);
		const INT Star = Path.InStr(TEXT("*"));
		const FString Start = (Star >= 0 ? Path.Left(Star) : Path) + Name;
		if (Found(Start))
			return 1;
		if (Star < 0 || Star + 1 >= Path.Len())
			continue;
		const FString Extension = Path.Mid(Star + 2);
		if (OtherLanguage && Found(FString::Printf(TEXT("%s.%s_%s"), *Start, UObject::GetLanguage(), *Extension)))
			return 1;
		if (Found(Start + TEXT(".") + Extension))
			return 1;
	}

	if (!Guid || !Found(FString::Printf(TEXT("%s%s%s%s"), *GSys->CachePath, PATH_SEPARATOR, Guid->String(), *GSys->CacheExt)))
		return 0;
	// Those that nobody uses any more are deleted some day.
#ifdef _WIN32
	_utime(*GFileManager->ResolvePath(Out), NULL);
#else
	utime(*GFileManager->ResolvePath(Out), NULL);
#endif
	return 1;
	unguard;
}

// A name of no file yet. Result needs 256 letters.
void appCreateTempFilename(const TCHAR* Path, TCHAR* Result)
{
	static INT Number = 0;
	do
		appSnprintf(Result, 256, TEXT("%s%04X.tmp"), Path, Number++);
	while (GFileManager->FileSize(Result) >= 0);
}
