// Lights: how they change with time, what arrives at a place, the light maps of a wall and the lights of a thing.
#include "Engine.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("LightTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Range = 0.01f)
{
	return Abs(A - B) <= Range;
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ULevel* Level;
static ALevelInfo* Info;
static USDLViewport* View;

static void MakeWorld()
{
	new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);	// The input asks for the names of the keys.
	USDLClient* const Client = new USDLClient;
	UGameEngine* const Engine = Make<UGameEngine>();
	Engine->Client = Client;
	Engine->Cylinder = Make<UPrimitive>();
	Client->Engine = Engine;

	Level = Make<ULevel>();
	Level->Engine = Engine;
	Level->Model = new(Level) UModel(NULL, 1);
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Brightness = 1;
	Level->Actors.AddItem(Info);

	APlayerController* const Player = Make<APlayerController>();
	Player->Level = Info;
	Player->XLevel = Level;
	Level->Actors.AddItem(Player);
	GIsEditor = 1;			// Without a profile, which needs the scripts.
	View = new(Client) USDLViewport;
	GIsEditor = 0;
	View->Actor = Player;
	View->SizeX = View->SizeY = 128;
}

static ALight* MakeLight(const FVector& Location, INT Effect = LE_None, INT Type = LT_Steady)
{
	ALight* const Light = Make<ALight>();
	Light->Level = Info;
	Light->XLevel = Level;
	Light->Location = Location;
	Light->LightEffect = Effect;
	Light->LightType = Type;
	Light->LightBrightness = 255;
	Light->LightSaturation = 255;		// white
	Light->LightRadius = 39;			// 1000 units
	Light->LightPeriod = 35;
	return Light;
}

static FLOAT BrightnessAt(AActor* Light, FLOAT Seconds)
{
	Info->TimeSeconds = Seconds;
	Light->RenderRevision++;
	return Light->GetLightRenderData()->Color.X;
}

static void TestTime()
{
	const FLOAT Full = BrightnessAt(MakeLight(FVector(0, 0, 0)), 1);
	Expect(Full == FGetHSV(0, 255, 255).X && Full > 0.8f, "a steady light");
	Expect(BrightnessAt(MakeLight(FVector(0, 0, 0), LE_None, LT_None), 1) == 0, "a light that is off");

	ALight* const Pulse = MakeLight(FVector(0, 0, 0), LE_None, LT_Pulse);
	Expect(Near(BrightnessAt(Pulse, 0.25f), 0.99f * Full) && Near(BrightnessAt(Pulse, 0.5f), 0.6f * Full) && Near(BrightnessAt(Pulse, 0.75f), 0.21f * Full), "a pulse of one second");
	Expect(Near(BrightnessAt(Pulse, 36000.25f), 0.99f * Full), "still goes on after ten hours");
	Pulse->LightPhase = 128;
	Expect(Near(BrightnessAt(Pulse, 0.25f), 0.21f * Full), "with half a turn of delay");

	ALight* const Blink = MakeLight(FVector(0, 0, 0), LE_None, LT_Blink);
	INT Changes = 0;
	FLOAT Last = 0;
	for (INT Frame = 0; Frame < 200; ++Frame)
	{
		const FLOAT Now = BrightnessAt(Blink, 7200.f + Frame / 60.f);
		Changes += Now != Last;
		Last = Now;
	}
	Expect(Changes > 20, "a light still blinks after two hours");

	ALight* const Fading = MakeLight(FVector(0, 0, 0), LE_None, LT_FadeOut);
	UTexture* const Picture = Make<UTexture>();
	Picture->Palette = Make<UPalette>();
	Picture->Palette->Colors.AddZeroed(256);
	ALight* const Coloured = MakeLight(FVector(0, 0, 0), LE_None, LT_TexturePaletteLoop);
	Expect(BrightnessAt(Coloured, 1) == 0, "no picture, no light");
	Coloured->Skins.AddItem(Picture);
	Expect(BrightnessAt(Coloured, 1) == 0, "black stays black");
	for (INT Index = 0; Index < 256; ++Index)
		Picture->Palette->Colors(Index) = FColor(255, 0, 0);
	Coloured->RenderRevision++;
	const FPlane& Red = Coloured->GetLightRenderData()->Color;
	Expect(Red.X > 0.5f && Red.Y == 0 && Red.Z == 0, "the colour comes from the palette");
	Expect(BrightnessAt(Fading, 1) >= 0, "a light that fades out");
}

static void TestPlaces()
{
	const FVector Up(0, 0, 1);
	ALight* const Point = MakeLight(FVector(0, 0, 500));
	const FDynamicLight& Light = *Point->GetLightRenderData();
	Expect(Near(Light.Radius, 1000, 1), "the radius");
	Expect(Near(Light.SampleIntensity(FVector(0, 0, 0), Up), 0.5f), "half of the way, half of the light");
	Expect(Light.SampleIntensity(FVector(0, 0, 0), -Up) == 0 && Light.SampleIntensity(FVector(0, 0, -501), Up) == 0, "nothing behind and too far away");
	Expect(Light.SampleIntensity(FVector(300, 0, 0), Up) < Light.SampleIntensity(FVector(0, 0, 0), Up), "less at the side");
	Expect(Near(Light.SampleLightAtten(FSphere(FVector(0, 0, 500), 1)), 1) && Light.SampleLightAtten(FSphere(FVector(0, 0, -600), 1)) == 0, "by the distance only");

	ALight* const Sun = MakeLight(FVector(0, 0, 500), LE_Sunlight);
	Sun->Rotation = FRotator(-16384, 0, 0);
	Expect(Near(Sun->GetLightRenderData()->SampleIntensity(FVector(90000, 0, 0), Up), 0.875f), "the sun is everywhere");
	Expect(Sun->GetLightRenderData()->SampleIntensity(FVector(0, 0, 0), -Up) == 0, "but not from below");

	ALight* const Spot = MakeLight(FVector(0, 0, 500), LE_Spotlight);
	Spot->Rotation = FRotator(-16384, 0, 0);
	Spot->LightCone = 64;
	const FDynamicLight& Cone = *Spot->GetLightRenderData();
	Expect(Near(Cone.SampleIntensity(FVector(0, 0, 0), Up), 0.5f), "the middle of a cone");
	Expect(Cone.SampleIntensity(FVector(200, 0, 0), Up) > 0 && Cone.SampleIntensity(FVector(450, 0, 0), Up) == 0, "and beside it");
}

// A wall of 16 x 8 texels with one light over its left half.
static void TestLightMap()
{
	UModel* const Model = Level->Model;
	FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
	Surf.Plane = FPlane(0, 0, 1, 0);
	new(Model->LightMaps) FLightMap(Level, 0, 0);
	FLightMap& Map = Model->LightMaps(0);
	Map.SizeX = 16;
	Map.SizeY = 8;
	Map.LightMapX = FVector(32, 0, 0);
	Map.LightMapY = FVector(0, 32, 0);
	Map.LightMapBase = FVector(0, 0, 0);

	ALight* const Light = MakeLight(FVector(256, 128, 300));
	new(Map.Bitmaps) FLightBitmap(Light, 0, 0, 15, 7);
	FLightBitmap& Bitmap = Map.Bitmaps(0);
	for (INT Y = 0; Y < 8; ++Y)
		Bitmap.Bits(Y * Bitmap.Stride) = 0xff;

	Info->AmbientBrightness = 32;
	Info->AmbientSaturation = 255;
	FColor Texels[8][20];
	appMemset(Texels, 0x77, sizeof(Texels));
	Map.GetTextureData(0, Texels, sizeof(Texels[0]), TEXF_RGBA8, 0);
	const INT Dark = Texels[4][15].R;
	Expect(Near(Dark, FGetHSV(0, 255, 32).X * 127.5f, 1), "only the light of the zone in the shadow");
	Expect(Texels[4][3].R > Dark + 40 && Texels[4][6].R > Texels[4][0].R, "the lit half");
	Expect(Texels[4][8].R > Dark && Texels[4][8].R < Texels[4][7].R && Texels[4][7].R < Texels[4][6].R, "a soft edge");
	Expect(Texels[4][16].R == 0x77, "nothing beyond the wall");

	const INT Before = Texels[4][3].R;
	Info->AmbientBrightness = 200;
	Map.GetTextureData(0, Texels, sizeof(Texels[0]), TEXF_RGBA8, 0);
	Expect(Texels[4][3].R == Before, "the light that does not change is kept");

	// The editor leaves out lights that were changed, and shows those without shadows.
	GIsEditor = 1;
	Light->bLightChanged = 1;
	Light->RenderRevision++;
	Map.DynamicLights.AddItem(Light);
	Map.WorldToLightMap = FMatrix(FPlane(1 / 32.f, 0, 0, 0), FPlane(0, 1 / 32.f, 0, 0), FPlane(0, 0, 1, 0), FPlane(0, 0, 0, 1));
	Map.GetTextureData(0, Texels, sizeof(Texels[0]), TEXF_RGBA8, 0);
	const INT Bright = Texels[4][15].R;
	Expect(Texels[4][12].R > Bright + 5, "a changed light shines through everything");
	Light->bLightChanged = 0;
	Light->RenderRevision++;
	GIsEditor = 0;
	Map.DynamicLights.Empty();
	Map.GetTextureData(0, Texels, sizeof(Texels[0]), TEXF_RGBA8, 0);
	Expect(Texels[4][12].R == Texels[0][15].R && Near(Texels[4][12].R, FGetHSV(0, 255, 200).X * 127.5f, 1), "and has its shadows again afterwards");
}

class FScreen : public FRenderTarget
{
public:
	virtual INT GetWidth()							{ return 128; }
	virtual INT GetHeight()							{ return 128; }
	virtual ETextureFormat GetFormat()				{ return TEXF_RGBA8; }
	virtual INT GetRevision()						{ return 1; }
	virtual QWORD GetCacheId()						{ return 0; }
};

static INT Count(FLightList* List)
{
	INT Number = 0;
	for (; List; List = List->Next)
		++Number;
	return Number;
}

// As strong as it is for this thing.
static FLOAT AlphaFor(const FDynamicActor* Owner, const FDynamicLight* Light)
{
	const FActorLighting::FInUse Use(Owner->Lighting, Owner->ActorLights);
	return Light->Alpha;
}

static void TestThings()
{
	static FScreen Screen;
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 0), FRotator(0, 0, 0), 90);
	AActor* const Thing = MakeLight(FVector(0, 0, 0), LE_None, LT_None);
	Thing->bLightingVisibility = 0;
	FDynamicActor* const Owner = Thing->GetActorRenderData();
	const FSphere Bounds(FVector(0, 0, 0), 50);

	ALight* Actors[10];
	FDynamicLight* Lights[10];
	for (INT Index = 0; Index < 10; ++Index)
	{
		Actors[Index] = MakeLight(FVector(0, 0, 900 - 80 * Index));
		Lights[Index] = Actors[Index]->GetLightRenderData();
	}

	View->CurrentTime = 100;
	Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 10);
	Expect(Count(Owner->ActorLights) == 5, "five lights at a time");
	Expect(Owner->ActorLights->Element == Lights[9] && Owner->ActorLights->Next->Element == Lights[8], "the nearest first");
	Expect(AlphaFor(Owner, Lights[9]) == 1, "at once when it was not seen before");

	// A light that ends takes itself out of the lists.
	delete Lights[9];
	Actors[9]->LightRenderData = 0;
	Expect(Count(Owner->ActorLights) == 4 && Owner->ActorLights->Element == Lights[8], "a light that is gone");
	Owner->EmptyLights();

	// One that comes near fades in, however long the frames are.
	Lights[9] = Actors[9]->GetLightRenderData();
	Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 9);
	Owner->EmptyLights();
	for (INT Frame = 1; Frame <= 24; ++Frame)
	{
		View->CurrentTime = 100 + Frame / 120.;
		Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 10);
		if (Frame < 24)
			Owner->EmptyLights();
	}
	Expect(Owner->ActorLights->Element == Lights[9] && Near(AlphaFor(Owner, Lights[9]), 0.42f, 0.03f), "a new light fades in");
	Expect(Lights[9]->Alpha == 1, "but only for this thing");
	Owner->EmptyLights();
	View->CurrentTime = 100.8;
	Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 10);
	Expect(AlphaFor(Owner, Lights[9]) == 1, "until it is all there");
	Owner->EmptyLights();

	// The sixth light waits in the dark and fades in as well when its turn comes.
	Thing->bLightingVisibility = 1;
	for (INT Frame = 1; Frame <= 30; ++Frame)
	{
		View->CurrentTime = 100.8 + Frame / 30.;
		Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 10);
		Owner->EmptyLights();
	}
	View->CurrentTime += 1 / 30.;
	Owner->ActorLights = GetRelevantLights(&Node, Owner, Bounds, Lights, 9);
	Expect(Count(Owner->ActorLights) == 5 && AlphaFor(Owner, Lights[5]) == 1 && Near(AlphaFor(Owner, Lights[4]), 0.07f), "the next light does not jump in");
	Owner->EmptyLights();

	FDynamicLight::StartGathering();
	Expect(Lights[0]->MeetFirst() && Lights[1]->MeetFirst() && !Lights[0]->MeetFirst(), "a light from two lists is taken once");
	FDynamicLight::StartGathering();
	Expect(Lights[0]->MeetFirst(), "and again the next time");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GIsClient = 1;
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	ConstructObject<UFont>(UFont::StaticClass(), UObject::CreatePackage(NULL, TEXT("WarfareFonts")), TEXT("DefaultFont"), RF_Public | RF_Standalone);
	GMem.Init(65536);
	GEngineMem.Init(65536);
	ALevelInfo::StaticClass()->ClassFlags &= ~CLASS_Abstract;

	MakeWorld();
	TestTime();
	TestPlaces();
	TestLightMap();
	TestThings();
	printf(Failures ? "FAILED\n" : "PASS\n");
	fflush(NULL);
	_exit(Failures != 0);
}
