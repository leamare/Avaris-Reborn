// Values of variables from the settings and the translations.
// Object of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

/*-----------------------------------------------------------------------------
	Settings.
	A class has a section [Package.Class] in the file that it names. Objects of classes with perobjectconfig have one
	each, [Name], and that in a file with the name of what they are inside of.
-----------------------------------------------------------------------------*/

static UBOOL HasOwnSettings(const UObject* Object)
{
	return Object->GetClass()->ClassFlags & CLASS_PerObjectConfig && Object->GetIndex() != (DWORD)INDEX_NONE;
}

static FString SettingsFile(const UObject* Object, const TCHAR* Filename)
{
	if (Filename)
		return Filename;
	if (HasOwnSettings(Object) && Object->GetOuter() != (UObject*)UObject::GetTransientPackage())
		return Object->GetOuter()->GetName();
	return *Object->GetClass()->ClassConfigName;
}

static FString SettingsSection(const UObject* Object, const UProperty* Variable, const UClass* Class)
{
	if (HasOwnSettings(Object))
		return Object->GetName();
	return (Variable->PropertyFlags & CPF_GlobalConfig ? Variable->GetOwnerClass() : Class)->GetPathName();
}

// "Name", or "Name[2]" in arrays that have a fixed size.
static FString SettingsKey(const UProperty* Variable, INT Index)
{
	return Variable->ArrayDim == 1 ? FString(Variable->GetName()) : FString::Printf(TEXT("%s[%i]"), Variable->GetName(), Index);
}

// With Propagate the settings of the base classes come first. Default objects have to be able to do this, too.
void UObject::LoadConfig(UBOOL Propagate, UClass* InClass, const TCHAR* InFilename)
{
	guard(UObject::LoadConfig);
	UClass* const From = InClass ? InClass : Class;
	if (!(From->ClassFlags & CLASS_Config))
		return;
	if (Propagate && From->GetSuperClass())
		LoadConfig(Propagate, From->GetSuperClass(), InFilename);
	if (From->ClassFlags & CLASS_ConfigLoaded && !HasOwnSettings(this))
		return;

	const FString Filename = SettingsFile(this, InFilename);
	for (UProperty* Variable = From->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
	{
		if (!(Variable->PropertyFlags & CPF_Config))
			continue;
		const FString Section = SettingsSection(this, Variable, From);
		BYTE* const Data = (BYTE*)this + Variable->Offset;
		if (const UArrayProperty* const List = Cast<UArrayProperty>(Variable))
		{
			// One line for each item. Without a line the array stays as it is.
			TArray<FString> Lines;
			if (!GConfig->GetArray(*Section, Variable->GetName(), Lines, *Filename))
				continue;
			const INT Size = List->Inner->ElementSize;
			FArray& Items = *(FArray*)Data;
			List->DestroyValue(Data);
			Items.AddZeroed(Size, Lines.Num());
			for (INT i = 0; i < Lines.Num(); ++i)
				List->Inner->ImportText(*Lines(i), (BYTE*)Items.GetData() + i * Size, 0);
			continue;
		}
		for (INT i = 0; i < Variable->ArrayDim; ++i)
		{
			FString Value;
			if (GConfig->GetString(*Section, *SettingsKey(Variable, i), Value, *Filename))
				Variable->ImportText(*Value, Data + i * Variable->ElementSize, 0);
		}
	}
	unguardobj;
}

// Writes the variables that have all of the flags.
void UObject::SaveConfig(DWORD Flags, const TCHAR* InFilename)
{
	guard(UObject::SaveConfig);
	const FString Filename = SettingsFile(this, InFilename);
	TArray<TCHAR> Text(65536);
	TCHAR* const Value = &Text(0);
	for (UProperty* Variable = Class->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
	{
		if ((Variable->PropertyFlags & Flags) != Flags)
			continue;
		const FString Section = SettingsSection(this, Variable, Class);
		if (const UArrayProperty* const List = Cast<UArrayProperty>(Variable))
		{
			const FArray& Items = *(FArray*)((BYTE*)this + Variable->Offset);
			TArray<FString> Lines;
			for (INT i = 0; i < Items.Num(); ++i)
			{
				BYTE* const Item = (BYTE*)Items.GetData() + i * List->Inner->ElementSize;
				*Value = 0;
				List->Inner->ExportTextItem(Value, Item, Item, 0);
				new(Lines) FString(Value);
			}
			GConfig->SetArray(*Section, Variable->GetName(), Lines, *Filename);
			continue;
		}
		for (INT i = 0; i < Variable->ArrayDim; ++i)
		{
			Variable->ExportText(i, Value, (BYTE*)this, (BYTE*)this, 0);
			GConfig->SetString(*Section, *SettingsKey(Variable, i), Value, *Filename);
		}
	}
	GConfig->Flush(0);
	unguardobj;
}

// The settings as the game brings them, for the class, all that extend it and their objects.
void UObject::ResetConfig(UClass* InClass)
{
	guard(UObject::ResetConfig);
	const FName File = InClass->ClassConfigName;
	if (File == NAME_None)
		return;
	const FString Filename = File == NAME_System ? TEXT("Default.ini") : File == NAME_User ? TEXT("DefUser.ini") : *File;
	GConfig->UnloadFile(*Filename);
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(InClass))
			It->GetDefaultObject()->LoadConfig(1, *It, *Filename);
	for (FObjectIterator It; It; ++It)
		if (It->IsA(InClass))
		{
			It->LoadConfig(1, InClass, *Filename);
			It->PostEditChange();
		}
	unguard;
}

/*-----------------------------------------------------------------------------
	Translations.
	Package.int has a section for each class, with a line Variable=Text. Structures and arrays have Variable.Member=Text
	and Variable[2]=Text.
-----------------------------------------------------------------------------*/

struct FTranslation
{
	const TCHAR* File;
	const TCHAR* Section;
};

static void TranslateArray(const FTranslation& From, const UArrayProperty* List, const FString& Key, FArray& Items)
{
	const auto Find = [&](const TCHAR* Folder, const TCHAR* Language)
	{
		return GConfig->GetSectionPrivate(From.Section, 0, 1, *FString::Printf(TEXT("%s%s.%s"), Folder, From.File, Language));
	};
	TMultiMap<FName, FString>* Lines = Find(UObject::GetLocalizationFolder(), UObject::GetLanguage());
	if (!Lines)
		Lines = Find(UObject::GetDefaultLocalizationFolder(), TEXT("int"));
	if (!Lines)
		return;

	// Items that have no line stay as they are.
	const INT Size = List->Inner->ElementSize;
	const auto Set = [&](INT Index, const FString& Text)
	{
		if (Index >= Items.Num())
			Items.AddZeroed(Size, Index + 1 - Items.Num());
		List->Inner->ImportText(*Text, (BYTE*)Items.GetData() + Index * Size, PPF_LocalizedOnly);
	};
	TArray<FString> NewestFirst;
	Lines->MultiFind(FName(*Key), NewestFirst);
	for (INT i = 0; i < NewestFirst.Num(); ++i)
		Set(i, NewestFirst(NewestFirst.Num() - 1 - i));
	if (NewestFirst.Num())
		return;
	const INT OldCount = Items.Num();
	for (INT i = 0; ; ++i)
	{
		const FName Name(*FString::Printf(TEXT("%s[%i]"), *Key, i), FNAME_Find);
		const FString* const Text = Name != NAME_None ? Lines->Find(Name) : NULL;
		if (Text)
			Set(i, *Text);
		else if (i >= OldCount)
			break;
	}
}

static void TranslateMembers(const FTranslation& From, const UStruct* Struct, const FString& Prefix, BYTE* Data)
{
	guard(TranslateMembers);
	for (UProperty* Variable = Struct->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
	{
		if (!Variable->IsLocalized())
			continue;
		for (INT i = 0; i < Variable->ArrayDim; ++i)
		{
			const FString Key = Prefix + SettingsKey(Variable, i);
			BYTE* const Value = Data + Variable->Offset + i * Variable->ElementSize;
			TCHAR Text[4096];
			if (const UStructProperty* const Inner = Cast<UStructProperty>(Variable))
				TranslateMembers(From, Inner->Struct, Key + TEXT("."), Value);
			else if (const UArrayProperty* const List = Cast<UArrayProperty>(Variable))
				TranslateArray(From, List, Key, *(FArray*)Value);
			else if (LocalizePropertyValue(From.Section, *Key, From.File, Text, ARRAY_COUNT(Text), UObject::GetLanguage(), 1))
				Variable->ImportText(Text, Value, PPF_LocalizedOnly);
		}
	}
	unguard;
}

// Default objects have to be able to do this, too.
void UObject::LoadLocalized()
{
	guard(UObject::LoadLocalized);
	if (!(Class->ClassFlags & CLASS_Localized) || GIsEditor)
		return;
	const UBOOL IsDefault = Index == INDEX_NONE;

	// Part of an object: Package.int, [Object], Part.Variable. The prefix is only the name of the part.
	if (!IsDefault && ObjectFlags & RF_PerObjectLocalized && Outer->Outer)
	{
		const FTranslation From = { Outer->Outer->GetName(), Outer->GetName() };
		TranslateMembers(From, Class, FString(GetName()) + TEXT("."), (BYTE*)this);
		return;
	}
	const UBOOL PerObject = Class->ClassFlags & CLASS_PerObjectConfig;
	if (Class->ClassFlags & CLASS_LocalizedLoaded && !PerObject)
		return;
	// Objects that are not from a map are in the translation of their class.
	const UBOOL ByClass = IsDefault
		|| (PerObject && (Outer == (UObject*)GetTransientPackage() || Outer->IsA(UClass::StaticClass())));
	const FTranslation From = { (ByClass ? Class->GetOuter() : Outer)->GetName(), IsDefault ? Class->GetName() : GetName() };
	TranslateMembers(From, Class, TEXT(""), (BYTE*)this);
	unguardobj;
}
