// The pictures of the eight fighters that only bots could be: nobody has painted them, so the game does that itself.

#include "Engine.h"
#include "PortraitPainter.h"
#include "ScriptFixes.h"

#define SKINS "T_CharacterSkins."

static const FPortraitLook Looks[] =
{
	{ "Corrosion", "K_Skaarj.Raptor_Body", "K_Skaarj.Syzygy_Head", "K_Skaarj.Skaarj_Common", "Idle_Ready_Race", 0,
		SKINS "Corrosion.Corrosion_Body_Diffuse", SKINS "Corrosion.Corrosion_Head_Diffuse", SKINS "Corrosion.Corrosion_Head_EMask",
		25, -4, 1.25f, 1.3f, -0.05f, 1.5f, 1.6f,
		{ 1, 0.92f, 0.8f }, { 0.2f, 0.55f, 1 }, { 0.03f, 0.25f, 0.7f }, { 0.15f, 0.5f, 1 } },
	{ "Darius", "K_Male.Apophis_body", "K_Male.Darius_Head", "K_Male.Male_Common", "Idle_Ready_Melee", 0,
		SKINS "Apophis.Apophis_Body_Diffuse", SKINS "Apophis.Apophis_Darius", NULL,
		-20, -4, 1.6f, 0, 0.12f, 1, 1,
		{ 1, 0.93f, 0.85f }, { 1, 0.4f, 0.1f }, { 0.6f, 0.2f, 0.03f }, { 0.3f, 0.15f, 0.1f } },
	{ "Hyena", "K_Male.Hyena_Body", "K_Male.Hyena_Head", "K_Male.Male_Common", "Idle_Ready_Melee", 0,
		SKINS "NK_Merc.NK_Merc_Hyena_Body", SKINS "NK_Merc.NK_Merc_Hyena_Head", NULL,
		18, -4, 1.6f, 0, 0.14f, 1.1f, 1.2f,
		{ 1, 0.9f, 0.75f }, { 0.15f, 0.35f, 1 }, { 0.03f, 0.1f, 0.7f }, { 0.1f, 0.2f, 0.4f } },
	{ "Korig", "K_Skaarj.Torg_Body", "K_Skaarj.Korig_Head", "K_Skaarj.Skaarj_Common", "Idle_Ready_Race", 0,
		SKINS "Skarrj.Korig_Body", SKINS "Skarrj.Korig_Head", NULL,
		20, -4, 1.5f, 0, 0.12f, 1.1f, 1,
		{ 1, 0.95f, 0.85f }, { 0.6f, 1, 0.1f }, { 0.3f, 0.45f, 0.03f }, { 0.2f, 0.3f, 0.1f } },
	{ "Memphis", "K_Female.Nephtys_Body", "K_Female.Memphis_Head", "K_Female.Female_Common", "Idle_Ready_Melee", 0,
		SKINS "Memphis.memphis_body_diffuse_small", SKINS "Memphis.memphis_head_diffuse", NULL,
		25, -3, 1.6f, 0, 0.1f, 1.3f, 1.5f,
		{ 1, 0.9f, 0.75f }, { 0.6f, 0.2f, 1 }, { 0.35f, 0.04f, 0.6f }, { 0.2f, 0.1f, 0.3f } },
	{ "Mirage", "K_Male.Hyena_Body", "K_Male.Mirage_Head", "K_Male.Male_Common", "Idle_Ready_Melee", 0,
		SKINS "NK_Merc.NK_Merc_Mirage_Body", SKINS "NK_Merc.NK_Merc_Mirage_Head", NULL,
		28, -4, 1.6f, 0, 0.14f, 1, 1.2f,
		{ 0.95f, 0.97f, 1 }, { 0.1f, 0.9f, 1 }, { 0.02f, 0.4f, 0.45f }, { 0.1f, 0.3f, 0.35f } },
	{ "Nepthys", "K_Female.Nephtys_Body", "K_Female.Nephtys_Head", "K_Female.Female_Common", "Idle_Ready_Melee", 0,
		SKINS "Nepthys.Nepthys_Body_Diffuse", SKINS "Nepthys.Nepthys_Head_Diffuse", NULL,
		-6, -3, 1.5f, 0.1f, 0.15f, 1.1f, 1.3f,
		{ 1, 0.92f, 0.8f }, { 0.6f, 0.07f, 0.04f }, { 0.5f, 0.03f, 0.03f }, { 0.3f, 0.1f, 0.1f } },
	{ "Ra", "K_Male.Apophis_body", "K_Male.Ra_Head", "K_Male.Male_Common", "Idle_Ready_Melee", 0,
		SKINS "Apophis.RaBody_diffuse", SKINS "Apophis.RaHead_diffuse", NULL,
		-25, -4, 1.6f, 0, 0.12f, 1.1f, 1.1f,
		{ 1, 0.95f, 0.85f }, { 1, 0.7f, 0.1f }, { 0.55f, 0.32f, 0.02f }, { 0.3f, 0.2f, 0.1f } },
};

static UTexture* MakePicture(UObject* Package, const TCHAR* Name, INT Width, INT Height, const TArray<FColor>& Colors)
{
	UTexture* const Picture = ConstructObject<UTexture>(UTexture::StaticClass(), Package, Name, RF_Public | RF_Standalone | RF_Transient);
	Picture->Format = TEXF_RGBA8;
	Picture->Init(Width, Height);
	Picture->PostLoad();
	Picture->LODSet = LODSET_None;
	Picture->UClampMode = Picture->VClampMode = TC_Clamp;
	Picture->bAlphaTexture = 1;
	check(Picture->Mips(0).DataArray.Num() == Colors.Num() * (INT)sizeof(FColor));
	appMemcpy(&Picture->Mips(0).DataArray(0), &Colors(0), Picture->Mips(0).DataArray.Num());
	return Picture;
}

// Those of the game that nobody has chosen are green.
static UBOOL MakeGray(const TCHAR* Fighter, INT& Width, INT& Height, TArray<FColor>& Colors)
{
	UTexture* const Icon = Cast<UTexture>(UObject::StaticLoadObject(UTexture::StaticClass(), NULL, *FString::Printf(TEXT("T_Portrait.Portrait_Icon_%s"), Fighter),
		NULL, LOAD_NoWarn | LOAD_Quiet, NULL));
	if (!Icon || !ReadTexturePicture(Icon, Width, Height, Colors))
		return 0;
	for (INT i = 0; i < Colors.Num(); ++i)
	{
		FColor& C = Colors(i);
		const FLOAT Sum = C.R + C.G + C.B;
		C = FColor((BYTE)Min(Sum * 0.243f, 255.f), (BYTE)Min(Sum * 0.403f, 255.f), (BYTE)Min(Sum * 0.361f, 255.f), C.A);
	}
	return 1;
}

UBOOL PaintAddedPortrait(const TCHAR* Name)
{
	guard(PaintAddedPortrait);
	UObject* const Package = UObject::CreatePackage(NULL, TEXT("AddedPortraits"));
	Package->SetFlags(RF_Transient);		// Nobody should look for its file.
	if (FindObject<UTexture>(Package, Name))
		return 1;
	FString Kind, Fighter;
	if (!FString(Name).Split(TEXT("_"), &Kind, &Fighter))
		return 0;

	INT Width = 0, Height = 0;
	TArray<FColor> Colors;
	UBOOL bPainted = 0;
	if (Kind == TEXT("Gray"))
		bPainted = MakeGray(*Fighter, Width, Height, Colors);
	else
		for (const FPortraitLook& Look : Looks)
			if (Fighter == Look.Name)
				bPainted = FPortraitPainter::Paint(Look, Kind == TEXT("Tall") ? PORTRAIT_Tall : PORTRAIT_Large, 2, Width, Height, Colors);
	// The large one is fitted into its place, the tall one is shown pixel by pixel and has to be as large as those of the game.
	if (bPainted && Kind == TEXT("Tall"))
		FPortraitPainter::FitTall(Width, Height, Colors);
	if (!bPainted)
		debugf(NAME_Warning, TEXT("There is no picture %s"), Name);
	return bPainted && MakePicture(Package, Name, Width, Height, Colors);
	unguardf((TEXT("(%s)"), Name));
}

// The tall pictures of the game are squeezed in the same way.
UObject* FitTallPortrait(UObject* Picture)
{
	guard(FitTallPortrait);
	UTexture* const Texture = Cast<UTexture>(Picture);
	if (!Texture || FString(Texture->GetName()).InStr(TEXT("Char_Sec")) == INDEX_NONE)
		return Picture;
	UObject* const Package = UObject::CreatePackage(NULL, TEXT("AddedPortraits"));
	Package->SetFlags(RF_Transient);
	if (UTexture* const Known = FindObject<UTexture>(Package, Texture->GetName()))
		return Known;
	INT Width = 0, Height = 0;
	TArray<FColor> Colors;
	if (!ReadTexturePicture(Texture, Width, Height, Colors))
		return Picture;
	FPortraitPainter::FitTall(Width, Height, Colors);
	return MakePicture(Package, Texture->GetName(), Width, Height, Colors);
	unguard;
}
