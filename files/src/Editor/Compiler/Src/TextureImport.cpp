// Makes textures of picture files that scripts name: BMP, PCX, TGA and DDS.
// Lumix Engine by Mikulas Florek and contributors (https://github.com/nem0/LumixEngine, MIT License)
// was used as closest reference implementation.
#include "CompilerPrivate.h"

/*-----------------------------------------------------------------------------
	Reading of files.
-----------------------------------------------------------------------------*/

// Numbers in files have the low byte first. Nothing is read behind the end.
class FPictureFile
{
public:
	explicit FPictureFile(const TArray<BYTE>& InBytes) : Bytes(InBytes) {}

	INT Num() const { return Bytes.Num(); }
	INT Byte(INT Place) const
	{
		if (Place < 0 || Place >= Bytes.Num())
			appThrowf(TEXT("the file ends too early"));
		return const_cast<TArray<BYTE>&>(Bytes)(Place);
	}
	INT Word(INT Place) const	{ return Byte(Place) | Byte(Place + 1) << 8; }
	INT Number(INT Place) const	{ return (INT)((DWORD)Word(Place) | (DWORD)Word(Place + 2) << 16); }
	const BYTE* Block(INT Place, INT Size) const
	{
		if (Place < 0 || Size < 0 || Place > Bytes.Num() - Size)
			appThrowf(TEXT("the file ends too early"));
		return Size ? &const_cast<TArray<BYTE>&>(Bytes)(Place) : NULL;
	}

private:
	const TArray<BYTE>& Bytes;
};

struct FPicture
{
	INT					USize, VSize;
	ETextureFormat		Format;
	BYTE				Alpha;			// Whether the palette has transparent colors.
	std::vector<BYTE>	Pixels;
	std::vector<FColor>	Palette;
	std::vector<std::vector<BYTE> > Smaller;	// The sizes below that one, if the file has them.

	FPicture() : USize(0), VSize(0), Format(TEXF_P8), Alpha(0) {}

	void Resize(INT U, INT V, ETextureFormat InFormat, INT PixelSize)
	{
		if (U <= 0 || V <= 0 || U > 16384 || V > 16384 || (U & (U - 1)) || (V & (V - 1)))
			appThrowf(TEXT("the size %ix%i is not made of powers of two"), U, V);
		USize = U;
		VSize = V;
		Format = InFormat;
		Pixels.assign(U * V * PixelSize, 0);
	}
};

static void SetPixel(BYTE* Dest, BYTE Blue, BYTE Green, BYTE Red, BYTE Alpha)
{
	Dest[0] = Blue;
	Dest[1] = Green;
	Dest[2] = Red;
	Dest[3] = Alpha;
}

// The last line comes first, and each one is as long as a multiple of 4.
static void ReadBmp(const FPictureFile& File, FPicture& Picture)
{
	if (File.Word(0) != 0x4d42)
		appThrowf(TEXT("this is no BMP file"));
	const INT Start = File.Number(10), HeaderSize = File.Number(14);
	const INT USize = File.Number(18), VSize = File.Number(22);
	const INT Bits = File.Word(28), Packing = File.Number(30);
	if (File.Word(26) != 1 || Packing || (Bits != 8 && Bits != 16 && Bits != 24))
		appThrowf(TEXT("BMP with %i bits and packing %i is not supported"), Bits, Packing);
	const INT PixelSize = Bits / 8;
	Picture.Resize(USize, VSize, Bits == 8 ? TEXF_P8 : Bits == 16 ? TEXF_G16 : TEXF_RGBA8, Bits == 24 ? 4 : PixelSize);
	const INT LineSize = Align(USize * PixelSize, 4);
	for (INT V = 0; V < VSize; ++V)
	{
		const BYTE* Source = File.Block(Start + (VSize - 1 - V) * LineSize, USize * PixelSize);
		if (Bits != 24)
			appMemcpy(&Picture.Pixels[V * USize * PixelSize], Source, USize * PixelSize);
		else
			for (INT U = 0; U < USize; ++U, Source += 3)
				SetPixel(&Picture.Pixels[(V * USize + U) * 4], Source[0], Source[1], Source[2], 255);
	}
	if (Bits != 8)
		return;

	INT Count = File.Number(46);
	if (Count <= 0 || Count > NUM_PAL_COLORS)
		Count = NUM_PAL_COLORS;
	const BYTE* Colors = File.Block(14 + HeaderSize, Count * 4);
	for (INT i = 0; i < Count; ++i)
		Picture.Alpha |= Colors[i * 4 + 3] != 0;
	for (INT i = 0; i < NUM_PAL_COLORS; ++i)
	{
		const BYTE* Color = Colors + Min(i, Count - 1) * 4;
		Picture.Palette.push_back(FColor(Color[2], Color[1], Color[0], Picture.Alpha ? Color[3] : 255));
	}
}

// Each line holds one plane after the other. A byte above 0xc0 says how often the next one comes.
static void ReadPcx(const FPictureFile& File, FPicture& Picture)
{
	if (File.Byte(0) != 10)
		appThrowf(TEXT("this is no PCX file"));
	const INT USize = File.Word(8) + 1 - File.Word(4), VSize = File.Word(10) + 1 - File.Word(6);
	const INT Planes = File.Byte(65), LineSize = File.Word(66);
	if (File.Byte(3) != 8 || (Planes != 1 && Planes != 3) || LineSize < 1)
		appThrowf(TEXT("PCX with %i planes of %i bits is not supported"), Planes, File.Byte(3));
	Picture.Resize(USize, VSize, Planes == 1 ? TEXF_P8 : TEXF_RGBA8, Planes == 1 ? 1 : 4);
	INT Place = 128, Repeat = 0;
	BYTE Value = 0;
	for (INT V = 0; V < VSize; ++V)
		for (INT Plane = 0; Plane < Planes; ++Plane)
			for (INT U = 0; U < LineSize; ++U)
			{
				while (!Repeat)
				{
					Value = File.Byte(Place++);
					Repeat = 1;
					if ((Value & 0xc0) == 0xc0)
					{
						Repeat = Value & 0x3f;
						Value = File.Byte(Place++);
					}
				}
				--Repeat;
				if (U >= USize)
					continue;
				if (Planes == 1)
					Picture.Pixels[V * USize + U] = Value;
				else
					Picture.Pixels[(V * USize + U) * 4 + 2 - Plane] = Value;
			}
	if (Planes == 3)
		return;
	const BYTE* Colors = File.Block(File.Num() - NUM_PAL_COLORS * 3, NUM_PAL_COLORS * 3);
	for (INT i = 0; i < NUM_PAL_COLORS; ++i)
		Picture.Palette.push_back(FColor(Colors[i * 3], Colors[i * 3 + 1], Colors[i * 3 + 2], 255));
}

static void ReadTga(const FPictureFile& File, FPicture& Picture)
{
	const INT Type = File.Byte(2), Bits = File.Byte(16);
	const UBOOL Packed = Type == 10;
	if ((Type != 2 && !Packed) || (Bits != 16 && Bits != 24 && Bits != 32))
		appThrowf(TEXT("TGA of type %i with %i bits is not supported"), Type, Bits);
	const INT PixelSize = Bits / 8;
	Picture.Resize(File.Word(12), File.Word(14), Bits == 16 ? TEXF_G16 : TEXF_RGBA8, Bits == 16 ? 2 : 4);
	const UBOOL TopFirst = (File.Byte(17) & 0x20) != 0;

	INT Place = 18 + File.Byte(0) + File.Word(5) * ((File.Byte(7) + 7) / 8);
	INT Count = 0;			// Pixels left of a packet.
	UBOOL Same = 0;			// They are all like the one before.
	const BYTE* Pixel = NULL;
	for (INT Line = 0; Line < Picture.VSize; ++Line)
	{
		const INT V = TopFirst ? Line : Picture.VSize - 1 - Line;
		for (INT U = 0; U < Picture.USize; ++U)
		{
			UBOOL Next = !Same;
			if (Packed && !Count)
			{
				const INT Head = File.Byte(Place++);
				Count = (Head & 0x7f) + 1;
				Same = Head & 0x80;
				Next = 1;
			}
			--Count;
			if (Next)
			{
				Pixel = File.Block(Place, PixelSize);
				Place += PixelSize;
			}
			const INT Index = V * Picture.USize + U;
			if (Bits == 16)
				appMemcpy(&Picture.Pixels[Index * 2], Pixel, 2);
			else
				SetPixel(&Picture.Pixels[Index * 4], Pixel[0], Pixel[1], Pixel[2], Bits == 32 ? Pixel[3] : 255);
		}
	}
}

// The pixels stay packed in blocks of 4x4.
static void ReadDds(const FPictureFile& File, FPicture& Picture)
{
	if (File.Number(0) != 0x20534444)
		appThrowf(TEXT("this is no DDS file"));
	ETextureFormat Format = TEXF_NODATA;
	if (File.Byte(84) == 'D' && File.Byte(85) == 'X' && File.Byte(86) == 'T')
		Format = File.Byte(87) == '1' ? TEXF_DXT1 : File.Byte(87) == '3' ? TEXF_DXT3 : File.Byte(87) == '5' ? TEXF_DXT5 : TEXF_NODATA;
	if (Format == TEXF_NODATA)
		appThrowf(TEXT("only DDS files with DXT1, DXT3 and DXT5 are supported"));
	Picture.Resize(File.Number(16), File.Number(12), Format, 0);
	const INT Count = Clamp(File.Number(28), 1, Max<INT>(appCeilLogTwo(Picture.USize), appCeilLogTwo(Picture.VSize)) + 1);
	INT Place = 128;
	for (INT i = 0; i < Count; ++i)
	{
		const INT Blocks = Max(Picture.USize >> i, 4) * Max(Picture.VSize >> i, 4);
		const INT Size = Format == TEXF_DXT1 ? Blocks / 2 : Blocks;
		const BYTE* Source = File.Block(Place, Size);
		std::vector<BYTE> Pixels(Source, Source + Size);
		if (i)
			Picture.Smaller.push_back(Pixels);
		else
			Picture.Pixels = Pixels;
		Place += Size;
	}
}

/*-----------------------------------------------------------------------------
	Textures.
-----------------------------------------------------------------------------*/

static UTexture* MakeTexture(const FPicture& Picture, UPackage* Package, const TCHAR* Name)
{
	UTexture* const Texture = CastChecked<UTexture>(UObject::StaticConstructObject(UTexture::StaticClass(), Package, Name, RF_Public | RF_Standalone));
	Texture->Format = Picture.Format;
	Texture->Init(Picture.USize, Picture.VSize);
	if (Picture.Palette.size())
	{
		UPalette* const Palette = new(Package, NAME_None, RF_Public) UPalette;
		for (size_t i = 0; i < Picture.Palette.size(); ++i)
			Palette->Colors.AddItem(Picture.Palette[i]);
		Texture->Palette = Palette->ReplaceWithExisting();
	}
	Texture->PostLoad();
	Texture->Mips.Empty();
	for (size_t i = 0; i <= Picture.Smaller.size(); ++i)
	{
		const std::vector<BYTE>& Pixels = i ? Picture.Smaller[i - 1] : Picture.Pixels;
		FMipmap* const Mip = new(Texture->Mips) FMipmap(Max<INT>(Texture->UBits - i, 0), Max<INT>(Texture->VBits - i, 0), Pixels.size());
		appMemcpy(&Mip->DataArray(0), &Pixels[0], Pixels.size());
	}
	return Texture;
}

// Textures with names like "Fire_A00", "Fire_A01" take turns.
static void LinkAnimation(UTexture* Texture)
{
	const FString Name = Texture->GetName();
	const INT Digits = Name.Len() - 2;
	if (Digits < 2 || appStrnicmp(*Name + Digits - 2, TEXT("_A"), 2) || !appIsDigit((*Name)[Digits]) || !appIsDigit((*Name)[Digits + 1]))
		return;
	const INT Frame = appAtoi(*Name + Digits);
	const FString Base = Name.Left(Digits);
	if (UTexture* Before = Frame > 0 ? FindObject<UTexture>(Texture->GetOuter(), *FString::Printf(TEXT("%s%02i"), *Base, Frame - 1)) : NULL)
		Before->AnimNext = Texture;
	if (UTexture* Behind = Frame < 99 ? FindObject<UTexture>(Texture->GetOuter(), *FString::Printf(TEXT("%s%02i"), *Base, Frame + 1)) : NULL)
		Texture->AnimNext = Behind;
}

static UBOOL ReadSwitch(const TCHAR* Line, const TCHAR* Name, UBOOL Default)
{
	UBOOL Value = Default;
	ParseUBOOL(Line, Name, Value);
	return Value;
}

static void ReadClampMode(const TCHAR* Line, const TCHAR* Name, BYTE& Mode)
{
	FString Text;
	if (!Parse(Line, Name, Text))
		return;
	if (Text == TEXT("CLAMP"))
		Mode = TC_Clamp;
	else if (Text == TEXT("WRAP"))
		Mode = TC_Wrap;
}

static void ApplyOptions(UTexture* Texture, const TCHAR* Line)
{
	Parse(Line, TEXT("LODSET="), Texture->LODSet);
	Texture->bMasked = ReadSwitch(Line, TEXT("MASKED="), 0);
	Texture->bAlphaTexture = ReadSwitch(Line, TEXT("ALPHATEXTURE="), 0);
	ParseObject<UTexture>(Line, TEXT("NEXT="), Texture->AnimNext, ANY_PACKAGE);
	Texture->CreateMips(ReadSwitch(Line, TEXT("MIPS="), 1), 1);
	Texture->CreateColorRange();
	if (Texture->Palette && ReadSwitch(Line, TEXT("ALPHATRICK="), 0))
		for (INT i = 0; i < Texture->Palette->Colors.Num(); ++i)
			Texture->Palette->Colors(i).A = Texture->Palette->Colors(i).B;
	ReadClampMode(Line, TEXT("UCLAMPMODE="), Texture->UClampMode);
	ReadClampMode(Line, TEXT("VCLAMPMODE="), Texture->VClampMode);
	BYTE Format;
	if (Parse(Line, TEXT("COMPRESSION="), Format) && Format != TEXF_RGBA8)
		Texture->ConvertFormat(Format);
}

UBOOL ImportScriptTexture(const TCHAR* Line, UPackage* Package, FFeedbackContext* Warn)
{
	guard(ImportScriptTexture);
	FString Filename, Name, Group, PackageName;
	if (!Parse(Line, TEXT("FILE="), Filename))
	{
		Warn->Logf(NAME_Error, TEXT("#exec: there is no FILE= for a texture"));
		return 0;
	}
	if (Parse(Line, TEXT("PACKAGE="), PackageName))
		Package = UObject::CreatePackage(NULL, *PackageName);
	if (!Parse(Line, TEXT("NAME="), Name))
		Name = GetFileTitle(Filename);
	if (Parse(Line, TEXT("GROUP="), Group) && Group != TEXT("None"))
		Package = UObject::CreatePackage(Package, *Group);

	TArray<BYTE> Bytes;
	if (!appLoadFileToArray(Bytes, *Filename))
	{
		Warn->Logf(NAME_Error, TEXT("#exec: can't read the texture %s"), *Filename);
		return 0;
	}
	FPicture Picture;
	const FPictureFile File(Bytes);
	const FString Type = Filename.Right(4);
	try
	{
		if (Type == TEXT(".bmp"))
			ReadBmp(File, Picture);
		else if (Type == TEXT(".pcx"))
			ReadPcx(File, Picture);
		else if (Type == TEXT(".tga"))
			ReadTga(File, Picture);
		else if (Type == TEXT(".dds"))
			ReadDds(File, Picture);
		else
			appThrowf(TEXT("textures are BMP, PCX, TGA or DDS files"));
	}
	catch (const TCHAR* Message)
	{
		Warn->Logf(NAME_Error, TEXT("#exec: can't import %s: %s"), *Filename, Message);
		return 0;
	}
	UTexture* const Texture = MakeTexture(Picture, Package, *Name);
	LinkAnimation(Texture);
	ApplyOptions(Texture, Line);
	debugf(TEXT("Imported %s"), Texture->GetFullName());
	return 1;
	unguardf((TEXT("(%s)"), Line));
}
