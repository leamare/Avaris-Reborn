// Emitters of particles and their layers.
#include "ParticleWork.h"

#include <algorithm>
#include <functional>

#include "ScriptTools.h"

// OldEditor.cpp.
EDITOR_API const TCHAR* ImportProperties(UClass* Class, BYTE* Data, ULevel* Level, const TCHAR* Text, UObject* Outer,
	FFeedbackContext* Warn, INT Depth);

std::vector<AEmitter*> FindEmitters()
{
	std::vector<AEmitter*> Emitters;
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (AEmitter* const Emitter = Cast<AEmitter>(Actors(Index)))
			if (!Emitter->bDeleteMe)
				Emitters.push_back(Emitter);
	return Emitters;
}

std::vector<UClass*> FindLayerClasses()
{
	std::vector<UClass*> Classes;
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(UParticleEmitter::StaticClass()) && !(It->ClassFlags & CLASS_Abstract))
			Classes.push_back(*It);
	// The usual one first.
	std::sort(Classes.begin(), Classes.end(), [](UClass* A, UClass* B)
	{
		const UBOOL bFirstA = A == USpriteEmitter::StaticClass(), bFirstB = B == USpriteEmitter::StaticClass();
		return bFirstA != bFirstB ? bFirstA != 0 : appStricmp(A->GetName(), B->GetName()) < 0;
	});
	return Classes;
}

void PrepareLayers(AEmitter* Emitter)
{
	guard(PrepareLayers);
	for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Layer = Emitter->Emitters(Index);
		if (!Layer)
		{
			Emitter->Emitters.Remove(Index--);
			continue;
		}
		Layer->SetFlags(RF_Transactional);
		if (!Layer->PEName.Len())
			Layer->PEName = Layer->GetName();
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Steps.
-----------------------------------------------------------------------------*/

namespace
{

class FParticleStep
{
public:
	FParticleStep(const TCHAR* Name, UObject* Changed)
	{
		GUnrealEd->Trans->Begin(Name);
		Changed->Modify();
	}
	~FParticleStep()
	{
		GUnrealEd->Trans->End();
		GUnrealEd->SetChanged(1);
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
};

UParticleEmitter* MakeLayer(AEmitter* Emitter, UClass* Class)
{
	return CastChecked<UParticleEmitter>(UObject::StaticConstructObject(Class, Emitter->GetOuter(), NAME_None, RF_Public | RF_Transactional));
}

void Insert(AEmitter* Emitter, UParticleEmitter* Layer, INT Place)
{
	Emitter->Emitters.InsertZeroed(Place);
	Emitter->Emitters(Place) = Layer;
	Layer->PEName = Layer->GetName();
	Layer->PostEditChange();
}

FString WriteLayer(UParticleEmitter* Layer)
{
	FStringOutputDevice Text;
	UExporter::ExportToOutputDevice(Layer, ConstructObject<UExporter>(UObjectExporterT3D::StaticClass()), Text, TEXT("copy"), 0);
	return Text;
}

UParticleEmitter* ReadLayer(AEmitter* Emitter, const FString& Text, FString& Problem)
{
	guard(ReadLayer);
	FString ClassName;
	if (!Parse(*Text, TEXT("Object Class="), ClassName))
	{
		Problem = TEXT("There is no layer of an emitter in this file");
		return NULL;
	}
	UClass* const Class = FindObject<UClass>(ANY_PACKAGE, *ClassName);
	if (!Class || !Class->IsChildOf(UParticleEmitter::StaticClass()) || Class->ClassFlags & CLASS_Abstract)
	{
		Problem = ClassName + TEXT(" is not a class of layers");
		return NULL;
	}
	// The variables are between the first line and the last one.
	const INT Head = Text.InStr(TEXT("\n")), Tail = Text.InStr(TEXT("End Object"), 1);
	const FString Variables = Head == INDEX_NONE ? FString(TEXT("")) : Tail > Head ? Text.Mid(Head + 1, Tail - Head - 1) : Text.Mid(Head + 1);
	UParticleEmitter* const Layer = MakeLayer(Emitter, Class);
	ImportProperties(Class, (BYTE*)Layer, GUnrealEd->Level, *Variables, Emitter->GetOuter(), GWarn, 0);
	return Layer;
	unguard;
}

// Layers know others by their numbers.
void ChangeNumbers(AEmitter* Emitter, const std::function<INT(INT)>& NewNumber)
{
	guard(ChangeNumbers);
	for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Layer = Emitter->Emitters(Index);
		UBeamEmitter* const Beam = Cast<UBeamEmitter>(Layer);
		INT* const Numbers[] = { &Layer->SpawnFromOtherEmitter, &Layer->AddLocationFromOtherEmitter, &Layer->AddVelocityFromOtherEmitter, Beam ? &Beam->BranchEmitter : NULL };
		UBOOL bModified = 0;
		for (INT* const Number : Numbers)
		{
			if (!Number || *Number < 0 || NewNumber(*Number) == *Number)
				continue;
			if (!bModified)
				Layer->Modify();
			bModified = 1;
			*Number = NewNumber(*Number);
		}
	}
	unguard;
}

void SetRange(FRangeVector& Range, const FVector& Min, const FVector& Max)
{
	Range.X = FRange(Min.X, Max.X);
	Range.Y = FRange(Min.Y, Max.Y);
	Range.Z = FRange(Min.Z, Max.Z);
}

void SetBoth(FRangeVector& Range, const FVector& Extent)
{
	SetRange(Range, -Extent, Extent);
}

void SetShape(UParticleEmitter* Layer, const FNewLayer& Wanted)
{
	const FLOAT Extent = Wanted.Extent;
	switch (Wanted.Shape)
	{
		case FNewLayer::SHAPE_Box:		SetBoth(Layer->StartLocationRange, FVector(Extent, Extent, Extent));	break;
		case FNewLayer::SHAPE_Floor:	SetBoth(Layer->StartLocationRange, FVector(Extent, Extent, 0.f));		break;
		case FNewLayer::SHAPE_Wall:		SetBoth(Layer->StartLocationRange, FVector(0.f, Extent, Extent));		break;
		case FNewLayer::SHAPE_Sphere:
			Layer->StartLocationShape = PTLS_Sphere;
			Layer->SphereRadiusRange = FRange(0.f, Extent);
			break;
		default:
			break;
	}
}

void SetMovement(UParticleEmitter* Layer, const FNewLayer& Wanted)
{
	// Beams go where they move to, so they need at least a little.
	const FLOAT Speed = Wanted.Speed > 0.f ? Wanted.Speed : Layer->IsA(UBeamEmitter::StaticClass()) ? 1.f : 0.f;
	if (Speed <= 0.f)
		return;
	if (Wanted.Spread == FNewLayer::SPREAD_All)
	{
		SetBoth(Layer->StartVelocityRange, FVector(Speed, Speed, Speed));
		return;
	}
	const FVector Main = Wanted.Direction == FNewLayer::DIRECTION_Ahead ? FVector(Speed, 0.f, 0.f)
		: FVector(0.f, 0.f, Wanted.Direction == FNewLayer::DIRECTION_Up ? Speed : -Speed);
	const FLOAT Half = Wanted.Spread == FNewLayer::SPREAD_Some ? Speed / 2.f : 0.f;
	const FVector Aside = Main.X ? FVector(0.f, Half, Half) : FVector(Half, Half, 0.f);
	SetRange(Layer->StartVelocityRange, Main - Aside, Main + Aside);
}

}

AEmitter* AddEmitter()
{
	guard(AddEmitter);
	const UViewport* const View = GUnrealEd->GetCurrentViewport();
	FVector Place(0, 0, 0);
	if (View && View->Actor)
	{
		Place = View->Actor->Location;
		if (!const_cast<UViewport*>(View)->IsOrtho())
			Place += View->Actor->Rotation.Vector() * 256.f;
	}
	return Cast<AEmitter>(GUnrealEd->AddActor(GUnrealEd->Level, AEmitter::StaticClass(), Place));
	unguard;
}

UParticleEmitter* AddLayer(AEmitter* Emitter, const FNewLayer& Wanted)
{
	guard(AddLayer);
	FParticleStep Step(TEXT("New Particle Layer"), Emitter);
	UParticleEmitter* const Layer = MakeLayer(Emitter, Wanted.Kind ? Wanted.Kind : USpriteEmitter::StaticClass());
	if (Wanted.Texture)
		Layer->Texture = Wanted.Texture;
	Layer->FadeIn = Wanted.bFadeIn;
	Layer->FadeOut = Wanted.bFadeOut;
	Layer->LifetimeRange = FRange(Wanted.Lifetime, Wanted.Lifetime);
	if (Wanted.bFadeIn)
		Layer->FadeInEndTime = Wanted.Lifetime / 2.f;
	if (Wanted.bFadeOut)
		Layer->FadeOutStartTime = Wanted.Lifetime / 2.f;
	SetShape(Layer, Wanted);
	SetMovement(Layer, Wanted);
	Layer->Acceleration.Z = -Wanted.Gravity;
	Layer->UseCollision = Wanted.bCollide;
	Layer->MaxParticles = Max(Wanted.Count, 1);
	Layer->StartSizeRange *= Wanted.Size;
	if (Wanted.bTurned)
		SetRange(Layer->StartSpinRange, FVector(0, 0, 0), FVector(1, 1, 1));
	if (Wanted.Turns.Max > 0.f)
		SetRange(Layer->SpinsPerSecondRange, FVector(1, 1, 1) * Wanted.Turns.Min, FVector(1, 1, 1) * Wanted.Turns.Max);
	Layer->SpinParticles = Wanted.bTurned || Wanted.Turns.Max > 0.f;
	Layer->RespawnDeadParticles = Wanted.bRespawn;
	if (Wanted.bBurst)
	{
		Layer->AutomaticInitialSpawning = 0;
		Layer->InitialParticlesPerSecond = 5000.f;
	}
	if (UMeshEmitter* const Meshes = Cast<UMeshEmitter>(Layer))
		Meshes->StaticMesh = Wanted.Mesh;
	if (USparkEmitter* const Sparks = Cast<USparkEmitter>(Layer))
		Sparks->TimeBetweenSegmentsRange = FRange(0.2f, 0.2f);
	if (UBeamEmitter* const Beams = Cast<UBeamEmitter>(Layer))
	{
		Beams->DetermineEndPointBy = PTEP_Distance;
		Beams->BeamDistanceRange = FRange(Wanted.BeamLength, Wanted.BeamLength);
		if (Wanted.BeamNoise > 0.f)
			SetBoth(Beams->HighFrequencyNoiseRange, FVector(1, 1, 1) * Wanted.BeamNoise);
	}
	Insert(Emitter, Layer, Emitter->Emitters.Num());
	if (Wanted.Name.Len())
		Layer->PEName = Wanted.Name;
	return Layer;
	unguard;
}

UParticleEmitter* CopyLayer(AEmitter* Emitter, UParticleEmitter* Layer)
{
	guard(CopyLayer);
	FParticleStep Step(TEXT("Duplicate Particle Layer"), Emitter);
	FString Problem;
	UParticleEmitter* const Copy = ReadLayer(Emitter, WriteLayer(Layer), Problem);
	// At the end, so that the numbers of the others stay.
	if (Copy)
		Insert(Emitter, Copy, Emitter->Emitters.Num());
	return Copy;
	unguard;
}

void DeleteLayer(AEmitter* Emitter, UParticleEmitter* Layer)
{
	guard(DeleteLayer);
	const INT Place = Emitter->Emitters.FindItemIndex(Layer);
	if (Place == INDEX_NONE)
		return;
	FParticleStep Step(TEXT("Delete Particle Layer"), Emitter);
	Emitter->Emitters.Remove(Place);
	ChangeNumbers(Emitter, [Place](INT Number) { return Number == Place ? INDEX_NONE : Number > Place ? Number - 1 : Number; });
	unguard;
}

void MoveLayer(AEmitter* Emitter, UParticleEmitter* Layer, INT Direction)
{
	guard(MoveLayer);
	const INT From = Emitter->Emitters.FindItemIndex(Layer), To = From + Direction;
	if (From == INDEX_NONE || !Emitter->Emitters.IsValidIndex(To))
		return;
	FParticleStep Step(TEXT("Move Particle Layer"), Emitter);
	Exchange(Emitter->Emitters(From), Emitter->Emitters(To));
	ChangeNumbers(Emitter, [From, To](INT Number) { return Number == From ? To : Number == To ? From : Number; });
	unguard;
}

void RenameLayer(UParticleEmitter* Layer, const TCHAR* Name)
{
	guard(RenameLayer);
	FParticleStep Step(TEXT("Rename Particle Layer"), Layer);
	Layer->PEName = Name;
	unguard;
}

INT CountUsers(const UParticleEmitter* Layer)
{
	INT Count = 0;
	for (const AEmitter* const Emitter : FindEmitters())
		for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
			if (Emitter->Emitters(Index) == Layer)
			{
				++Count;
				break;
			}
	return Count;
}

void SeparateLayers(AEmitter* Emitter)
{
	guard(SeparateLayers);
	FParticleStep Step(TEXT("Own Particle Layers"), Emitter);
	for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Layer = Emitter->Emitters(Index);
		if (CountUsers(Layer) < 2)
			continue;
		FString Problem;
		UParticleEmitter* const Copy = ReadLayer(Emitter, WriteLayer(Layer), Problem);
		if (!Copy)
			continue;
		Copy->bIsInstanced = 0;
		Emitter->Emitters(Index) = Copy;
		Copy->PostEditChange();
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

UBOOL SaveLayer(UParticleEmitter* Layer, const TCHAR* Path)
{
	guard(SaveLayer);
	return appSaveStringToFile(WriteLayer(Layer), Path);
	unguard;
}

UParticleEmitter* LoadLayer(AEmitter* Emitter, const TCHAR* Path, FString& Problem)
{
	guard(LoadLayer);
	FString Text;
	if (!appLoadFileToString(Text, Path))
	{
		Problem = FString(Path) + TEXT(" cannot be read");
		return NULL;
	}
	FParticleStep Step(TEXT("Load Particle Layer"), Emitter);
	UParticleEmitter* const Layer = ReadLayer(Emitter, Text, Problem);
	if (Layer)
		Insert(Emitter, Layer, Emitter->Emitters.Num());
	return Layer;
	unguard;
}

// Only what can be set in the property windows belongs into the defaults, and not where the actor is.
static UBOOL BelongsToClass(const UClass* Class, const FString& Variable)
{
	static const TCHAR* const OfActor[] = { TEXT("Location"), TEXT("Tag"), TEXT("Group") };
	for (const TCHAR* const Name : OfActor)
		if (Class->IsChildOf(AActor::StaticClass()) && !appStricmp(*Variable, Name))
			return 0;
	for (TFieldIterator<UProperty> It(const_cast<UClass*>(Class)); It; ++It)
		if (!appStricmp(It->GetName(), *Variable))
			return (It->PropertyFlags & CPF_Edit) != 0;
	return 1;
}

FString ExportEmitter(AEmitter* Emitter, const TCHAR* Package, const TCHAR* Class, UBOOL bAutoDestroy, FString& Problem)
{
	guard(ExportEmitter);
	FStringOutputDevice Text;
	{
		const UBOOL bOldDestroy = Emitter->AutoDestroy, bOldStays = Emitter->bNoDelete;
		Emitter->AutoDestroy = bAutoDestroy;
		Emitter->bNoDelete = 0;
		UExporter::ExportToOutputDevice(Emitter, ConstructObject<UExporter>(UObjectExporterDefProps::StaticClass()), Text, TEXT("copy"), 0);
		Emitter->AutoDestroy = bOldDestroy;
		Emitter->bNoDelete = bOldStays;
	}

	FString Result = FString::Printf(TEXT("class %s extends UCEmitter;\r\n"), Class);
	const UClass* Object = Emitter->GetClass();
	const FString Whole = Text;
	const UObject* MapPackage = Emitter;
	while (MapPackage->GetOuter())
		MapPackage = MapPackage->GetOuter();
	INT From = 0;
	while (From < Whole.Len())
	{
		INT To = From;
		while (To < Whole.Len() && Whole[To] != '\n')
			++To;
		FString Line = Whole.Mid(From, To - From);
		From = To + 1;
		while (Line.Len() && Line[Line.Len() - 1] == '\r')
			Line = Line.Left(Line.Len() - 1);
		INT Start = 0;
		while (Start < Line.Len() && (Line[Start] == ' ' || Line[Start] == '\t'))
			++Start;
		const FString Inner = Line.Mid(Start);
		if (!appStrnicmp(*Inner, TEXT("Begin Object"), 12))
		{
			FString Kind;
			Parse(*Inner, TEXT("Class="), Kind);
			Object = FindObject<UClass>(ANY_PACKAGE, *Kind);
		}
		else if (!appStrnicmp(*Inner, TEXT("End Object"), 10))
			Object = Emitter->GetClass();
		else if (Object)
		{
			INT End = 0;
			while (End < Inner.Len() && (appIsAlnum(Inner[End]) || Inner[End] == '_'))
				++End;
			if (End && !BelongsToClass(Object, Inner.Left(End)))
				continue;
		}
		// The layers are in the class and not in the map then.
		for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
			if (const UParticleEmitter* const Layer = Emitter->Emitters(Index))
			{
				const FString Full = FString(TEXT("'")) + const_cast<UParticleEmitter*>(Layer)->GetPathName() + TEXT("'");
				const INT Place = Line.InStr(*Full);
				if (Place != INDEX_NONE)
					Line = Line.Left(Place) + TEXT("'") + Layer->GetName() + TEXT("'") + Line.Mid(Place + Full.Len());
			}
		const FString OfMap = FString(TEXT("'")) + MapPackage->GetName() + TEXT(".");
		if (Line.InStr(*OfMap) != INDEX_NONE || Line.InStr(TEXT("'myLevel.")) != INDEX_NONE)
			Problem += FString(Problem.Len() ? TEXT("\n") : TEXT("Only the map has this, so the class will not find it:\n")) + Inner;
		Result += Line + TEXT("\r\n");
	}

	const FString Path = ScriptFileToWrite(Package, Class);
	GFileManager->MakeDirectory(*(FString(TEXT("..")) * Package * TEXT("Classes")), 1);
	if (appSaveStringToFile(Result, *Path))
		return Path;
	Problem = Path + TEXT(" cannot be written");
	return TEXT("");
	unguard;
}
