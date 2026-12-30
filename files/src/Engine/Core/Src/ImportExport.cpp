// Objects from files of other programs, and back.
#include "CorePrivate.h"

static void AddFormats(UObject* Class, const TCHAR* Name, ECppProperty, INT Offset)
{
	UArrayProperty* const Property = new(Class, Name, RF_Public) UArrayProperty(EC_CppProperty, Offset, TEXT(""), 0);
	Property->Inner = new(Property, TEXT("StrProperty0"), RF_Public) UStrProperty;
}

/*-----------------------------------------------------------------------------
	Import.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UFactory);

UFactory::UFactory()
:	Description(E_NoInit), InContextCommand(E_NoInit), OutOfContextCommand(E_NoInit), Formats(E_NoInit)
{}

void UFactory::StaticConstructor()
{
	guard(UFactory::StaticConstructor);
	UClass* const Class = GetClass();
	new(Class, TEXT("Description"), RF_Public) UStrProperty(CPP_PROPERTY(Description), TEXT(""), 0);
	new(Class, TEXT("InContextCommand"), RF_Public) UStrProperty(CPP_PROPERTY(InContextCommand), TEXT(""), 0);
	new(Class, TEXT("OutOfContextCommand"), RF_Public) UStrProperty(CPP_PROPERTY(OutOfContextCommand), TEXT(""), 0);
	AddFormats(Class, TEXT("Formats"), CPP_PROPERTY(Formats));
	unguard;
}

void UFactory::Serialize(FArchive& Ar)
{
	guard(UFactory::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsLoading() && !Ar.IsSaving())
		Ar << SupportedClass << ContextClass;
	unguard;
}

// Lets one factory try.
static UObject* Import(UFactory* Factory, ULevel* Level, UClass* Class, UObject* Outer, FName Name, DWORD Flags,
	const TCHAR* Filename, const TCHAR* Parms, FFeedbackContext* Warn)
{
	const UBOOL HasFile = *Filename != 0;
	if (HasFile == (UBOOL)Factory->bCreateNew)
		return NULL;
	debugf(NAME_Log, TEXT("Import: %s with %s (%s)"), Class->GetName(), Factory->GetClass()->GetName(), HasFile ? Filename : TEXT("new"));
	if (!HasFile)
	{
		Factory->ParseParms(Parms);
		return Factory->FactoryCreateNew(Class, Outer, Name, Flags, NULL, Warn);
	}
	if (Factory->bText)
	{
		FString Data;
		if (!appLoadFileToString(Data, Filename))
			return NULL;
		const TCHAR* Text = *Data;
		Factory->ParseParms(Parms);
		return Factory->FactoryCreateText(Level, Class, Outer, Name, Flags, NULL, appFExt(Filename), Text, Text + Data.Len(), Warn);
	}
	TArray<BYTE> Data;
	if (!appLoadFileToArray(Data, Filename))
		return NULL;
	Data.AddItem(0);
	const BYTE* Bytes = &Data(0);
	Factory->ParseParms(Parms);
	return Factory->FactoryCreateBinary(Class, Outer, Name, Flags, NULL, appFExt(Filename), Bytes, Bytes + Data.Num() - 1, Warn);
}

static INT Compare(UFactory* A, UFactory* B)
{
	return A->AutoPriority - B->AutoPriority;
}

UObject* UFactory::StaticImportObject(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags,
	const TCHAR* Filename, UObject* Context, UFactory* InFactory, const TCHAR* Parms, FFeedbackContext* Warn)
{
	guard(UFactory::StaticImportObject);
	check(Class);
	UObject* Result = NULL;
	if (InFactory)
	{
		check(InFactory->SupportedClass->IsChildOf(Class));
		Result = Import(InFactory, InLevel, Class, InOuter, Name, Flags, Filename, Parms, Warn);
	}
	else
	{
		TArray<UFactory*> Factories;
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsChildOf(UFactory::StaticClass()))
			{
				const UFactory* const Default = (UFactory*)It->GetDefaultObject();
				if (Class->IsChildOf(Default->SupportedClass) && Default->AutoPriority >= 0)
					Factories.AddItem(ConstructObject<UFactory>(*It));
			}
		if (Factories.Num())
			Sort(&Factories(0), Factories.Num());
		for (INT i = 0; i < Factories.Num() && !Result; ++i)
			Result = Import(Factories(i), InLevel, Class, InOuter, Name, Flags, Filename, Parms, Warn);
		for (INT i = 0; i < Factories.Num(); ++i)
			delete Factories(i);
	}
	if (!Result)
		Warn->Logf(LocalizeError(TEXT("NoFindImport"), TEXT("Core")), Filename);
	check(!Result || Result->IsA(Class));
	return Result;
	unguard;
}

IMPLEMENT_CLASS(UTextBufferFactory);

void UTextBufferFactory::StaticConstructor()
{
	guard(UTextBufferFactory::StaticConstructor);
	SupportedClass = UTextBuffer::StaticClass();
	bText = 1;
	new(Formats) FString(TEXT("txt;Text files"));
	unguard;
}

UObject* UTextBufferFactory::FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InParent, FName Name, DWORD Flags,
	UObject* Context, const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn)
{
	return new(InParent, Name, Flags) UTextBuffer(Buffer);
}

/*-----------------------------------------------------------------------------
	Export.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UExporter);

UExporter::UExporter() : Formats(E_NoInit) {}

void UExporter::StaticConstructor()
{
	guard(UExporter::StaticConstructor);
	AddFormats(GetClass(), TEXT("Formats"), CPP_PROPERTY(Formats));
	unguard;
}

void UExporter::Serialize(FArchive& Ar)
{
	guard(UExporter::Serialize);
	Super::Serialize(Ar);
	Ar << SupportedClass << Formats;
	unguard;
}

UExporter* UExporter::FindExporter(UObject* Object, const TCHAR* FileType)
{
	guard(UExporter::FindExporter);
	check(Object);
	UClass* Nearest = NULL;
	UClass* NearestSupported = NULL;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (!It->IsChildOf(UExporter::StaticClass()))
			continue;
		const UExporter* const Default = (UExporter*)It->GetDefaultObject();
		if (!Default->SupportedClass || !Object->IsA(Default->SupportedClass))
			continue;
		// All of these are classes of the object, so they are in one line. Of several for the same one the last is taken.
		if (NearestSupported && !Default->SupportedClass->IsChildOf(NearestSupported))
			continue;
		for (INT i = 0; i < Default->Formats.Num(); ++i)
			if (!appStricmp(*Default->Formats(i), FileType) || !appStricmp(*Default->Formats(i), TEXT("*")))
			{
				Nearest = *It;
				NearestSupported = Default->SupportedClass;
				break;
			}
	}
	return Nearest ? ConstructObject<UExporter>(Nearest) : NULL;
	unguard;
}

// The exporter that was given, or one that is found and only lives as long as this.
class FChosenExporter
{
public:
	FChosenExporter(UObject* Object, UExporter* Given, const TCHAR* FileType)
	:	Exporter(Given ? Given : UExporter::FindExporter(Object, FileType)), IsOurs(!Given)
	{
		if (!Exporter)
			warnf(TEXT("No %s exporter found for %s"), FileType, Object->GetFullName());
		else
			check(Object->IsA(Exporter->SupportedClass));
	}
	~FChosenExporter()
	{
		if (IsOurs)
			delete Exporter;
	}
	UExporter* operator->() const	{ return Exporter; }
	operator UExporter*() const		{ return Exporter; }

private:
	UExporter* const Exporter;
	const UBOOL IsOurs;
};

void UExporter::ExportToArchive(UObject* Object, UExporter* InExporter, FArchive& Ar, const TCHAR* FileType)
{
	guard(UExporter::ExportToArchive);
	check(Object);
	const FChosenExporter Exporter(Object, InExporter, FileType);
	if (Exporter)
		Exporter->ExportBinary(Object, FileType, Ar, GWarn);
	unguard;
}

void UExporter::ExportToOutputDevice(UObject* Object, UExporter* InExporter, FOutputDevice& Out, const TCHAR* FileType, INT Indent)
{
	guard(UExporter::ExportToOutputDevice);
	check(Object);
	const FChosenExporter Exporter(Object, InExporter, FileType);
	if (!Exporter)
		return;
	// An exporter may call this again for something inside of the object.
	const INT OldIndent = Exporter->TextIndent;
	Exporter->TextIndent = Indent;
	Exporter->ExportText(Object, FileType, Out, GWarn);
	Exporter->TextIndent = OldIndent;
	unguard;
}

// True also if the file is left as it is because it has the same in it, or because the user wants to keep it.
UBOOL UExporter::ExportToFile(UObject* Object, UExporter* InExporter, const TCHAR* Filename, UBOOL NoReplaceIdentical, UBOOL Prompt, UBOOL bForce)
{
	guard(UExporter::ExportToFile);
	check(Object);
	const TCHAR* const FileType = appFExt(Filename);
	const FChosenExporter Exporter(Object, InExporter, FileType);
	if (!Exporter)
		return 0;

	FBufferArchive Bytes;
	FStringOutputDevice Text;
	if (Exporter->bText)
		ExportToOutputDevice(Object, Exporter, Text, FileType, 0);
	else
		ExportToArchive(Object, Exporter, Bytes, FileType);

	if (NoReplaceIdentical)
	{
		UBOOL Same;
		if (Exporter->bText)
		{
			FString Old;
			appLoadFileToString(Old, Filename);
			Same = !appStrcmp(*Old, *Text);
		}
		else
		{
			TArray<BYTE> Old;
			Same = appLoadFileToArray(Old, Filename) && Old.Num() == Bytes.Num() && (!Old.Num() || !appMemcmp(&Old(0), &Bytes(0), Old.Num()));
		}
		if (Same)
		{
			debugf(TEXT("Not replacing %s because identical"), Filename);
			return 1;
		}
		if (Prompt && !bForce && !GWarn->YesNof(LocalizeQuery(TEXT("Overwrite"), TEXT("Core")), Filename))
			return 1;
	}

	const auto Save = [&]() -> UBOOL
	{
		return Exporter->bText ? appSaveStringToFile(Text, Filename) : appSaveArrayToFile(Bytes, Filename);
	};
	if (Save())
		return 1;
	if (Exporter->bText && (bForce || GWarn->YesNof(LocalizeQuery(TEXT("OverwriteReadOnly"), TEXT("Core")), Filename)))
	{
		GFileManager->Delete(Filename, 0, 1);
		if (Save())
			return 1;
	}
	warnf(LocalizeError(TEXT("ExportOpen"), TEXT("Core")), Object->GetFullName(), Filename);
	return 0;
	unguard;
}

IMPLEMENT_CLASS(UObjectExporterT3D);

void UObjectExporterT3D::StaticConstructor()
{
	guard(UObjectExporterT3D::StaticConstructor);
	SupportedClass = UObject::StaticClass();
	bText = 1;
	new(Formats) FString(TEXT("T3D"));
	unguard;
}

UBOOL UObjectExporterT3D::ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Ar, FFeedbackContext* Warn)
{
	guard(UObjectExporterT3D::ExportText);
	UClass* const Class = Object->GetClass();
	Ar.Logf(TEXT("%sBegin Object Class=%s Name=%s Outer=%s\r\n"), appSpc(TextIndent), Class->GetName(), Object->GetName(), Object->GetOuter()->GetPathName());
	ExportProperties(Ar, Class, (BYTE*)Object, TextIndent + 3, Class, Class->GetDefaultsSafe());
	Ar.Logf(TEXT("%sEnd Object\r\n"), appSpc(TextIndent));
	return 1;
	unguard;
}

IMPLEMENT_CLASS(UObjectExporterDefProps);

UBOOL UObjectExporterDefProps::ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Ar, FFeedbackContext* Warn)
{
	guard(UObjectExporterDefProps::ExportText);
	for (FObjectIterator It; It; ++It)
		It->ClearFlags(RF_TagImp);			// Marks the objects that are written already.
	UClass* const Class = Object->GetClass();
	Ar.Log(TEXT("\r\ndefaultproperties\r\n{\r\n"));
	ExportOwned(Object, Ar);
	ExportProperties(Ar, Class, (BYTE*)Object, TextIndent + 3, Class, Class->GetDefaultsSafe());
	Ar.Log(TEXT("}\r\n"));
	return 1;
	unguard;
}

// All objects that this one owns, each after those that it owns itself.
void UObjectExporterDefProps::ExportOwned(UObject* Object, FOutputDevice& Ar)
{
	guard(UObjectExporterDefProps::ExportOwned);
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Object->GetClass()); It; ++It)
	{
		if (!(It->PropertyFlags & CPF_ExportObject) || !It->Port())
			continue;
		const UArrayProperty* const List = Cast<UArrayProperty>(*It);
		if (!(List ? List->Inner : *It)->IsA(UObjectProperty::StaticClass()))
			continue;
		for (INT i = 0; i < It->ArrayDim; ++i)
		{
			BYTE* const Place = (BYTE*)Object + It->Offset + i * It->ElementSize;
			UObject** const Owned = List ? (UObject**)((FArray*)Place)->GetData() : (UObject**)Place;
			const INT Num = List ? ((FArray*)Place)->Num() : 1;
			for (INT j = 0; j < Num; ++j)
			{
				UObject* const Item = Owned[j];
				if (!Item || Item->GetFlags() & RF_TagImp)
					continue;
				Item->SetFlags(RF_TagImp);
				ExportOwned(Item, Ar);
				UClass* const Class = Item->GetClass();
				Ar.Logf(TEXT("%sBegin Object Class=%s Name=%s\r\n"), appSpc(2), Class->GetName(), Item->GetName());
				ExportProperties(Ar, Class, (BYTE*)Item, TextIndent + 3, Class, Class->GetDefaultsSafe());
				Ar.Logf(TEXT("%sEnd Object\r\n"), appSpc(2));
			}
		}
	}
	unguard;
}
