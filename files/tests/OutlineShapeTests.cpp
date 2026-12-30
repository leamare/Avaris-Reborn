// Shapes of the menus: reads Shapes.ini, draws every shape in several sizes and compares it with the picture of the game.
// OutlineShapeTests Shapes.ini [T_UI_2.utx [directory for pictures of all shapes]]

#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "OutlinePages.h"
#include "SystemFiles.h"
#include "SystemMalloc.h"

static FSystemMalloc Malloc;
static FLogFile Log;
static FConsoleErrors Error;
static FConsoleMessages Warn;
static FSystemFileManager FileManager;
static int Failures;

static void Expect(bool Good, const std::string& What)
{
	if (!Good)
	{
		Failures++;
		printf("FAIL: %s\n", What.c_str());
	}
}

static std::vector<std::string> GetSections(const char* File)
{
	std::vector<std::string> Result;
	if (FILE* In = fopen(File, "r"))
	{
		char Line[4096];
		while (fgets(Line, sizeof(Line), In))
			if (Line[0] == '[')
				Result.push_back(std::string(Line + 1, strcspn(Line, "]") - 1));
		fclose(In);
	}
	return Result;
}

static void Save(const std::string& File, INT Width, INT Height, const TArray<FColor>& Colors, INT Border)
{
	if (FILE* Out = fopen(File.c_str(), "wb"))
	{
		fprintf(Out, "P7\nWIDTH %i\nHEIGHT %i\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", Width, Height);
		for (INT Y = 0; Y < Height; Y++)
			for (INT X = 0; X < Width; X++)
			{
				const FColor& Color = Colors((Y + Border) * (Width + 2 * Border) + X + Border);
				const BYTE Bytes[4] = { Color.R, Color.G, Color.B, Color.A };
				fwrite(Bytes, 1, 4, Out);
			}
		fclose(Out);
	}
}

// Thin lines are as many whole pixels as they are wide, on both sides.
static void TestLines(const char* Config)
{
	GConfig->SetString("Test.Frame", "Size", "16x16", Config);
	GConfig->SetString("Test.Frame", "Layer0", "FF0000FF | 0,0 16,0 16,16 0,16", Config);
	GConfig->SetString("Test.Frame", "Layer1", "00000000 | 1,1 15,1 15,15 1,15", Config);
	GConfig->SetString("Test.Slope", "Size", "8x4", Config);
	GConfig->SetString("Test.Slope", "Layer0", "000000FF@0,0 FFFFFFFF@8,0 | 0,0 8,0 8,4 0,4", Config);
	GConfig->SetString("Test.Turned", "Like", "Test.Slope", Config);
	GConfig->SetString("Test.Turned", "Flip", "H", Config);
	GConfig->SetString("Test.Broken", "Size", "8x4", Config);
	GConfig->SetString("Test.Broken", "Layer0", "000000 | 0,0 8,0", Config);

	for (const char* Number : { "nan", "inf", "-inf", "1e39", "1e6" })
	{
		FShapePicture Odd;
		GConfig->SetString("Test.Odd", "Size", "16x16", Config);
		GConfig->SetString("Test.Odd", "Layer0", *FString::Printf("FF0000FF | %s,0 16,0 16,16 0,16", Number), Config);
		Expect(!Odd.Load("Test.Odd", Config), std::string(Number) + " is not a place");
	}

	FShapePicture Frame, Slope, Turned, Broken, Missing;
	Expect(Frame.Load("Test.Frame", Config) && Slope.Load("Test.Slope", Config) && Turned.Load("Test.Turned", Config), "sections can be read");
	Expect(!Broken.Load("Test.Broken", Config) && !Missing.Load("Test.Missing", Config), "a broken section is not used");
	TArray<FColor> Colors;
	for (INT Size = 16; Size <= 72; Size += 4)
	{
		Frame.Render(Size, Size, Colors);
		INT Left = 0, Right = 0, Blurred = 0;
		for (INT X = 0; X < Size; X++)
		{
			const FColor& Color = Colors((Size / 2 + 1) * (Size + 2) + X + 1);
			Blurred += Color.A != 0 && Color.A != 255;
			if (Color.A == 255)
				(X < Size / 2 ? Left : Right)++;
			if (Color.A)
				Expect(Color.R == 255 && Color.G == 0, "the color stays");
		}
		Expect(!Blurred && Left == Right && Left == appRound(Size / 16.f), "lines in a size of " + std::to_string(Size));
	}
	// Borders keep their size in any box.
	for (INT Width : { 16, 40, 333 })
	{
		Frame.Render(Width, 50, Colors, 2.f);
		INT Left = 0, Right = 0;
		for (INT X = 0; X < Width; X++)
			if (Colors(26 * (Width + 2) + X + 1).A == 255)
				(X < Width / 2 ? Left : Right)++;
		Expect(Left == (Width < 32 ? 1 : 2) && Left == Right, "borders in a box of " + std::to_string(Width));
	}
	Slope.Render(80, 40, Colors);
	Expect(Colors(82 + 1).R < 8 && Colors(82 + 80).R > 247 && Abs(Colors(82 + 41).R - 128) < 4, "a color goes over into another one");
	Turned.Render(80, 40, Colors);
	Expect(Colors(82 + 1).R > 247 && Colors(82 + 80).R < 8, "a shape is mirrored");

	GConfig->SetString("Test.Disc", "Size", "16x16", Config);
	GConfig->SetString("Test.Disc", "Layer0", "FFFFFFFF | circle 8,8 6", Config);
	FShapePicture Disc;
	Expect(Disc.Load("Test.Disc", Config), "a circle can be read");
	Disc.Render(160, 160, Colors);
	DOUBLE Area = 0.0;
	for (INT Y = 1; Y <= 160; Y++)
		for (INT X = 1; X <= 160; X++)
			Area += Colors(Y * 162 + X).A / 255.0;
	Expect(Abs(Area - PI * 60.0 * 60.0) < 40.0, "a circle has its size");
}

int main(int Count, char** Arguments)
{
	if (Count < 2)
		return 2;
	GMalloc = &Malloc;
	GIsClient = GIsServer = 1;
	appInit("Avaris", "", &Malloc, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 0);
	UObject::SetLanguage("int");
	GIsClient = GIsServer = 1;

	TestLines("OutlineShapeTests.ini");

	const char* Config = Arguments[1];
	if (Count > 2)
	{
		const std::string File = Arguments[2], Root = File.substr(0, File.find_last_of("/\\")) + "/../";
		new(GSys->Paths) FString((Root + "System/*.u").c_str());
		new(GSys->Paths) FString((Root + "Textures/*.utx").c_str());
	}
	UObject* Package = Count > 2 ? UObject::LoadPackage(NULL, Arguments[2], 0) : NULL;
	Expect(Count < 3 || Package, "the package with the pictures can be read");
	const std::vector<std::string> Sections = GetSections(Config);
	Expect(Sections.size() > 10, "there are shapes");
	for (const std::string& Section : Sections)
	{
		FShapePicture Shape;
		Expect(Shape.Load(Section.c_str(), Config), Section + " can be read");
		if (!Shape.GetWidth())
			continue;
		TArray<FColor> Colors;
		for (INT Percent : { 40, 100, 150, 225, 450 })
		{
			const INT Width = ::Max(Shape.GetWidth() * Percent / 100, 1), Height = ::Max(Shape.GetHeight() * Percent / 100, 1);
			Shape.Render(Width, Height, Colors);
			Expect(Colors.Num() == (Width + 2) * (Height + 2), Section + " can be drawn");
			if (Count > 3 && Percent == 450)
				Save(std::string(Arguments[3]) + "/" + Section + ".pam", Width, Height, Colors, 1);
		}
		if (!Package)
			continue;
		UTexture* Texture = NULL;
		for (TObjectIterator<UTexture> It; It; ++It)
			if (It->IsIn(Package) && !appStricmp(It->GetName(), Section.c_str() + Section.find('.') + 1))
				Texture = *It;
		INT Width = 0, Height = 0;
		const UBOOL Read = ReadTexturePicture(Texture, Width, Height, Colors);
		Expect(Read && Width == Shape.GetWidth() && Height == Shape.GetHeight(), Section + " is as large as the picture");
		if (Read && Width == Shape.GetWidth() && Height == Shape.GetHeight())
		{
			const FLOAT Difference = Shape.Compare(Colors);
			printf("%-45s %.4f %08X\n", Section.c_str(), Difference, FShapePicture::GetChecksum(Width, Height, Colors));
			Expect(Shape.IsFor(Width, Height, Colors, 0.065f), Section + " is for the picture");
			Colors(0).R ^= 255;
			Colors(0).A ^= 255;
			Expect(!GConfig->GetStr(Section.c_str(), "Replaces", Config)[0] || !Shape.IsFor(Width, Height, Colors, 1.f), Section + " is not for another picture");
			Colors(0).R ^= 255;
			Colors(0).A ^= 255;
			if (Count > 3)
				Save(std::string(Arguments[3]) + "/" + Section + ".old.pam", Width, Height, Colors, 0);
		}
	}
	printf(Failures ? "%i failures\n" : "Shapes: passed\n", Failures);
	fflush(stdout);
	_exit(Failures != 0);
}
