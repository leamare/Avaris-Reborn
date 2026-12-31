// Materials without a game: moving coordinates, colors that change, sizes and flags, pixels, fonts.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("MaterialTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B)	{ return Abs(A - B) < 0.001f; }

template<class T> static T* Make()
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), UObject::GetTransientPackage());
}

static FColor* Colors(UTexture* Texture, INT Mip = 0)
{
	return (FColor*)&Texture->Mips(Mip).DataArray(0);
}

static UTexture* MakePicture(INT USize, INT VSize, FColor Color = FColor(255, 255, 255, 255))
{
	UTexture* Picture = Make<UTexture>();
	Picture->Format = TEXF_RGBA8;
	Picture->Init(USize, VSize);
	Picture->Clear(Color);
	return Picture;
}

static bool Same(const FColor& A, const FColor& B)	{ return A.R == B.R && A.G == B.G && A.B == B.B && A.A == B.A; }

static void TestMovement()
{
	UTexture* Picture = MakePicture(64, 32);

	UTexPanner* Panner = Make<UTexPanner>();
	Panner->Material = Picture;
	Panner->PanDirection = FRotator(0, 0, 0);
	Panner->PanRate = 0.5f;
	Expect(Near(Panner->GetMatrix(3.f)->M[2][0], 1.5f) && Near(Panner->GetMatrix(3.f)->M[2][1], 0.f), "a panner moves by its rate");

	UTexRotator* Rotator = Make<UTexRotator>();
	Rotator->Material = Picture;
	Rotator->TexRotationType = TR_FixedRotation;
	Rotator->Rotation = FRotator(0, 16384, 0);
	Rotator->UOffset = 32;
	Rotator->VOffset = 16;
	const FMatrix& Turn = *Rotator->GetMatrix(0.f);
	const FLOAT U = 0.5f * Turn.M[0][0] + 0.5f * Turn.M[1][0] + Turn.M[2][0], V = 0.5f * Turn.M[0][1] + 0.5f * Turn.M[1][1] + Turn.M[2][1];
	Expect(Near(Turn.M[0][0], 0.f) && Near(Abs(Turn.M[0][1]), 1.f), "a quarter of a turn");
	Expect(Near(U, 0.5f) && Near(V, 0.5f), "the center of a rotation stays in its place");

	Rotator->Material = NULL;
	Expect(Near(Rotator->GetMatrix(0.f)->M[2][0], 0.f), "a rotation without a picture has no center");

	UTexOscillator* Shaking = Make<UTexOscillator>();
	Shaking->Material = Picture;
	Shaking->UOscillationType = Shaking->VOscillationType = OT_Jitter;
	Shaking->UOscillationRate = 8.f;
	Shaking->VOscillationRate = 1.f;
	Shaking->UOscillationAmplitude = Shaking->VOscillationAmplitude = 1.f;
	INT ChangesU = 0, ChangesV = 0;
	FLOAT LastU = 0.f, LastV = 0.f;
	for (INT Frame = 0; Frame < 400; ++Frame)
	{
		const FMatrix& Shift = *Shaking->GetMatrix(2.f + Frame * 0.05f);
		ChangesU += Shift.M[2][0] != LastU;
		ChangesV += Shift.M[2][1] != LastV;
		LastU = Shift.M[2][0];
		LastV = Shift.M[2][1];
	}
	Expect(ChangesU > 3 * ChangesV && ChangesV > 5, "each direction jumps at its own rate");
}

static void TestColors()
{
	UFadeColor* Fade = Make<UFadeColor>();
	Fade->Color1 = FColor(200, 0, 0, 255);
	Fade->Color2 = FColor(0, 100, 0, 255);
	Fade->FadePeriod = 2.f;
	Fade->ColorFadeType = FC_Linear;
	Expect(Same(Fade->GetColor(0.f), Fade->Color1) && Same(Fade->GetColor(2.f), Fade->Color2) && Same(Fade->GetColor(4.f), Fade->Color1), "there and back in two periods");
	Expect(Abs(Fade->GetColor(1.f).R - 100) < 2 && Abs(Fade->GetColor(1.f).G - 50) < 2, "half of both colors");
	Fade->FadePeriod = 0.f;
	Expect(Same(Fade->GetColor(1.f), Fade->Color1), "no period, no change");

	UTexture *First = MakePicture(8, 8), *Second = MakePicture(16, 16);
	UMaterialSequence* Sequence = Make<UMaterialSequence>();
	FMaterialSequenceItem Item;
	Item.Material = First;
	Item.Time = 1.f;
	Item.Action = MSA_ShowMaterial;
	Sequence->SequenceItems.AddItem(Item);
	Item.Material = Second;
	Sequence->SequenceItems.AddItem(Item);
	Sequence->Loop = 1;
	Sequence->PostEditChange();
	Sequence->PreSetMaterial(10.f);
	Expect(Sequence->Material == First && Sequence->MaterialUSize() == 8, "a sequence starts with its first picture");
	Sequence->PreSetMaterial(11.5f);
	Expect(Sequence->Material == Second, "the second picture after a second");
	Sequence->PreSetMaterial(12.5f);
	Expect(Sequence->Material == First, "the sequence starts again");
}

static void TestParts()
{
	UTexture *Large = MakePicture(64, 32), *Small = MakePicture(16, 16);
	UShader* Shader = Make<UShader>();
	Shader->Diffuse = Large;
	Expect(Shader->MaterialUSize() == 64 && Shader->MaterialVSize() == 32 && !Shader->RequiresSorting(), "a shader has the size of its picture");
	Shader->Opacity = Small;
	Expect(Shader->RequiresSorting() && Shader->IsTransparent(), "a shader with opacity is drawn in order");

	UCombiner* Combiner = Make<UCombiner>();
	Combiner->Material1 = Small;
	Combiner->Material2 = Shader;
	Expect(Combiner->MaterialUSize() == 64, "a combiner has the larger size");

	TArray<UMaterial*> History;
	Expect(Combiner->CheckCircularReferences(History), "the same picture twice is no circle");
	UFinalBlend* Blend = Make<UFinalBlend>();
	Blend->Material = Combiner;
	Shader->Specular = Blend;
	History.Empty();
	Expect(!Combiner->CheckCircularReferences(History), "a material inside of itself is found");
	Shader->Specular = NULL;

	Large->SetFlags(RF_Public);
	UMaterial* Masked = UMaterial::ConvertPolyFlagsToMaterial(Large, PF_Masked | PF_TwoSided);
	UShader* Result = Cast<UShader>(Masked);
	Expect(Result && Result->Diffuse == Large && Result->Opacity == Large && Result->OutputBlending == OB_Masked && Result->TwoSided, "flags of old packages become a shader");
	Expect(UMaterial::ConvertPolyFlagsToMaterial(Large, PF_Masked | PF_TwoSided) == Masked, "the second surface uses the same shader");
	Expect(UMaterial::ConvertPolyFlagsToMaterial(Large, 0) == Large, "no flags, no shader");
}

static void TestPixels()
{
	UTexture* Picture = MakePicture(4, 2);
	for (INT i = 0; i < 8; ++i)
		Colors(Picture)[i] = i & 1 ? FColor(200, 100, 0, 255) : FColor(0, 100, 40, 55);
	Picture->CreateMips(1, 1);
	Expect(Picture->Mips.Num() == 3 && Picture->Mips(1).USize == 2 && Picture->Mips(1).VSize == 1 && Picture->Mips(2).USize == 1, "sizes down to one pixel");
	Expect(Abs(Colors(Picture, 2)[0].R - 100) < 2 && Colors(Picture, 2)[0].G == 100 && Abs(Colors(Picture, 1)[1].A - 155) < 2, "a smaller size is the average");
	Expect(Abs(Picture->MipZero.R - 100) < 2 && Picture->MipZero.G == 100, "the average color of all");

	UTexture* Holes = Make<UTexture>();
	Holes->Format = TEXF_P8;
	Holes->bMasked = 1;
	Holes->Init(4, 4);
	Holes->Palette = Make<UPalette>();
	Holes->Palette->Colors.Empty();
	for (INT i = 0; i < 256; ++i)
		Holes->Palette->Colors.AddItem(FColor(i, i, i, 255));
	for (INT V = 0; V < 4; ++V)
		for (INT U = 2; U < 4; ++U)
			Holes->Mips(0).DataArray(V * 4 + U) = 90;
	Holes->CreateMips(1, 1);
	Expect(Holes->Mips(1).DataArray(0) == 0 && Holes->Mips(1).DataArray(1) == 90, "holes stay holes, and do not darken their surroundings");

	UTexture *Alpha = MakePicture(2, 2, FColor(9, 9, 9, 51)), *Layer = MakePicture(4, 4, FColor(100, 200, 50, 255));
	Layer->ArithOp(Alpha, TAO_MultiplyOneMinusAlpha);
	Expect(Colors(Layer)[15].R == 80 && Colors(Layer)[15].G == 160 && Colors(Layer)[15].B == 40, "a layer below another one");
	Layer->ArithOp(Alpha, TAO_AssignAlpha);
	Expect(Colors(Layer)[0].R == 51 && Colors(Layer)[0].B == 51, "the opacity as a picture");

	FTexture* Resource = (FTexture*)Picture->GetRenderInterface();
	Expect(Resource && Resource->GetWidth() == 4 && Resource->GetHeight() == 2 && Resource->GetNumMips() == 3 && Resource->GetUTexture() == Picture, "the renderer sees the texture");
	FColor Pixels[8];
	Resource->GetTextureData(0, Pixels, 4 * sizeof(FColor), TEXF_RGBA8);
	Expect(!appMemcmp(Pixels, Colors(Picture), sizeof(Pixels)), "the renderer gets the pixels");
}

static void TestFont()
{
	UFont* Font = Make<UFont>();
	Font->Textures.AddItem(MakePicture(64, 64));
	Font->Characters.AddZeroed(256);
	for (INT i = 32; i < 128; ++i)
	{
		Font->Characters(i).USize = i == 'W' ? 12 : 8;
		Font->Characters(i).VSize = 10;
	}
	Font->Kerning = 1;

	FLOAT Width, Height;
	Font->GetCharSize('W', Width, Height);
	Expect(Width == 12 && Height == 10, "the size of a character");
	Font->GetCharSize((TCHAR)200, Width, Height);
	Expect(Width == 8, "the empty square for a missing character");
	Font->StrLen(TEXT(""), Width, Height);
	Expect(Width == 0 && Height == 0, "no text, no size");
	Font->StrLen(TEXT("aWa"), Width, Height);
	Expect(Width == 29, "the space of the middle character is counted");
	Font->StrLen(TEXT("aWa"), Width, Height, 2.f, 3.f, 1);
	Expect(Width == 60 && Height == 30, "a stretched text");

	UFont* Empty = Make<UFont>();
	Empty->GetCharSize('a', Width, Height);
	Expect(Width == 0, "a font without characters");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());

	TestMovement();
	TestColors();
	TestParts();
	TestPixels();
	TestFont();

	if (!Failures)
		printf("Materials: all checks passed\n");
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
