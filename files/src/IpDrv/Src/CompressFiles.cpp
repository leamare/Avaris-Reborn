// The commandlets that pack files for a web server and unpack them.
#include "UnIpDrv.h"

class UCompressCommandlet : public UCommandlet
{
	DECLARE_CLASS(UCompressCommandlet, UCommandlet, CLASS_Transient, IpDrv)
	INT Main(const TCHAR* Parms);
};

class UDecompressCommandlet : public UCommandlet
{
	DECLARE_CLASS(UDecompressCommandlet, UCommandlet, CLASS_Transient, IpDrv)
	INT Main(const TCHAR* Parms);
};

IMPLEMENT_CLASS(UCompressCommandlet);
IMPLEMENT_CLASS(UDecompressCommandlet);

// The file manager adds the extension of the packed file by itself.
static void CopyFile(const FString& Name, ECopyCompress Direction)
{
	guard(CopyFile);
	switch (GFileManager->Copy(*Name, *Name, 1, 1, 0, Direction, NULL))
	{
	case COPY_OK:
		break;
	case COPY_ReadFail:
		appErrorf(TEXT("%s cannot be read"), *Name);
		break;
	case COPY_WriteFail:
		appErrorf(TEXT("%s cannot be written"), *Name);
		break;
	default:
		appErrorf(TEXT("%s cannot be converted"), *Name);
		break;
	}
	unguard;
}

INT UCompressCommandlet::Main(const TCHAR* Parms)
{
	guard(UCompressCommandlet::Main);
	INT Packed = 0;
	for (FString Pattern; ParseToken(Parms, Pattern, 0);)
	{
		if (Pattern.Left(1) == TEXT("-"))
			continue;
		const TArray<FString> Files = GFileManager->FindFiles(*Pattern, 1, 0);
		if (!Files.Num())
			appErrorf(TEXT("%s was not found"), *Pattern);
		const FString Directory = Pattern.Left(Pattern.InStr(PATH_SEPARATOR, 1) + 1);
		for (INT Index = 0; Index < Files.Num(); ++Index, ++Packed)
		{
			const FString Name = Directory + Files(Index);
			CopyFile(Name, FILECOPY_Compress);
			const DOUBLE Before = Max(GFileManager->FileSize(*Name), 1), After = GFileManager->FileSize(*(Name + COMPRESSED_EXTENSION));
			warnf(TEXT("Compressed %s to %s%s (%i%%)"), *Name, *Name, COMPRESSED_EXTENSION, (INT)(100 * After / Before));
		}
	}
	if (!Packed)
		appErrorf(TEXT("No files to compress were named"));
	return 0;
	unguard;
}

INT UDecompressCommandlet::Main(const TCHAR* Parms)
{
	guard(UDecompressCommandlet::Main);
	const INT ExtensionLength = appStrlen(COMPRESSED_EXTENSION);
	FString Name;
	if (!ParseToken(Parms, Name, 0))
		appErrorf(TEXT("No file to decompress was named"));
	if (Name.Right(ExtensionLength) != COMPRESSED_EXTENSION)
		appErrorf(TEXT("Compressed files end with %s"), COMPRESSED_EXTENSION);
	const FString Unpacked = Name.Left(Name.Len() - ExtensionLength);
	CopyFile(Unpacked, FILECOPY_Decompress);
	warnf(TEXT("Decompressed %s to %s"), *Name, *Unpacked);
	return 0;
	unguard;
}
