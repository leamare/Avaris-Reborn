// Reads and changes the variables of objects for the property windows.
#include "PropertyEdit.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>

/*-----------------------------------------------------------------------------
	Formulas.
-----------------------------------------------------------------------------*/

namespace
{
	// From the weakest operators to the strongest: & and |, + and -, * / and %, ^.
	class FFormula
	{
	public:
		explicit FFormula(const TCHAR* InText) : Text(InText) {}

		UBOOL Read(DOUBLE& Result)
		{
			Result = ReadLevel(0);
			SkipSpaces();
			return !bBad && !*Text;
		}

	private:
		const TCHAR*	Text;
		UBOOL			bBad = 0;
		INT				Depth = 0;

		void SkipSpaces()
		{
			while (*Text == ' ' || *Text == '\t')
				++Text;
		}
		DOUBLE Fail()
		{
			bBad = 1;
			return 0.0;
		}

		DOUBLE ReadLevel(INT Level)
		{
			static const TCHAR* const Operators[] = { TEXT("&|"), TEXT("+-"), TEXT("*/%"), TEXT("^") };
			if (Level == ARRAY_COUNT(Operators))
				return ReadValue();
			DOUBLE Left = ReadLevel(Level + 1);
			for (;;)
			{
				SkipSpaces();
				const TCHAR Operator = *Text;
				if (bBad || !Operator || !appStrchr(Operators[Level], Operator))
					return Left;
				++Text;
				// A power of a power is calculated from the right.
				const DOUBLE Right = ReadLevel(Operator == '^' ? Level : Level + 1);
				switch (Operator)
				{
					case '&': Left = (DOUBLE)((SQWORD)Left & (SQWORD)Right); break;
					case '|': Left = (DOUBLE)((SQWORD)Left | (SQWORD)Right); break;
					case '+': Left += Right; break;
					case '-': Left -= Right; break;
					case '*': Left *= Right; break;
					case '^': Left = pow(Left, Right); break;
					default:
						if (Right == 0.0)
							return Fail();
						Left = Operator == '/' ? Left / Right : fmod(Left, Right);
				}
			}
		}

		DOUBLE ReadValue()
		{
			SkipSpaces();
			if (Depth > 32)
				return Fail();
			if (*Text == '-' || *Text == '+')
			{
				const DOUBLE Sign = *Text++ == '-' ? -1.0 : 1.0;
				++Depth;
				// -2^2 is -4.
				const DOUBLE Value = ReadLevel(3);
				--Depth;
				return Sign * Value;
			}
			if (*Text == '(')
			{
				++Text;
				++Depth;
				const DOUBLE Value = ReadLevel(0);
				--Depth;
				SkipSpaces();
				if (*Text != ')')
					return Fail();
				++Text;
				return Value;
			}
			const UBOOL bHex = *Text == '$' || (*Text == '0' && (Text[1] == 'x' || Text[1] == 'X'));
			char* End = NULL;
			if (bHex)
			{
				const TCHAR* const Digits = Text + (*Text == '$' ? 1 : 2);
				if (!isxdigit((BYTE)*Digits))
					return Fail();
				const DOUBLE Value = (DOUBLE)strtoull(Digits, &End, 16);
				Text = End;
				return Value;
			}
			// Without words like "inf" and "nan".
			if (!isdigit((BYTE)*Text) && *Text != '.')
				return Fail();
			const DOUBLE Value = strtod(Text, &End);
			if (End == Text)
				return Fail();
			Text = End;
			return Value;
		}
	};
}

UBOOL Calculate(const TCHAR* Text, DOUBLE& Result)
{
	DOUBLE Value = 0.0;
	if (!FFormula(Text).Read(Value) || !(fabs(Value) < 1e30))
		return 0;
	Result = Value;
	return 1;
}

/*-----------------------------------------------------------------------------
	Places.
-----------------------------------------------------------------------------*/

BYTE* FPropertyPlace::ValueIn(UObject* Object) const
{
	BYTE* Base = Owner ? Owner->ValueIn(Object) : (BYTE*)Object;
	if (!Base)
		return NULL;
	if (!IsItem())
		return Base + Property->Offset + Max(Index, 0) * Property->ElementSize;
	const FArray* const List = (FArray*)Base;
	return Index >= 0 && Index < List->Num() ? (BYTE*)List->GetData() + Index * Property->ElementSize : NULL;
}

FString FPropertyPlace::Text(UObject* Object) const
{
	guard(FPropertyPlace::Text);
	BYTE* const Value = ValueIn(Object);
	if (!Value)
		return TEXT("");
	static TCHAR Buffer[65536];
	Buffer[0] = 0;
	Property->ExportTextItem(Buffer, Value, NULL, 0);
	return Buffer;
	unguard;
}

/*-----------------------------------------------------------------------------
	Objects.
-----------------------------------------------------------------------------*/

void FEditedObjects::Empty()
{
	Objects.Empty();
	Class = DefaultsOf = NULL;
	bSettings = bImmediate = 0;
	Owner = NULL;
}

void FEditedObjects::Add(UObject* Object)
{
	guard(FEditedObjects::Add);
	check(Object);
	Objects.AddItem(Object);
	if (!Class)
		Class = Object->GetClass();
	while (!Object->IsA(Class))
		Class = Class->GetSuperClass();
	unguard;
}

void FEditedObjects::SetDefaults(UClass* InClass, UBOOL bInSettings)
{
	guard(FEditedObjects::SetDefaults);
	Empty();
	Objects.AddItem(InClass->GetDefaultObject());
	Class = DefaultsOf = InClass;
	bSettings = bInSettings;
	unguard;
}

BYTE* FEditedObjects::Value(const FPropertyPlace& Place, UBOOL& bDiffers) const
{
	guard(FEditedObjects::Value);
	bDiffers = 0;
	if (!Objects.Num())
		return NULL;
	BYTE* const First = Place.ValueIn(Objects(0));
	const UArrayProperty* const List = Cast<UArrayProperty>(Place.Property);
	for (INT Index = 1; Index < Objects.Num() && First; ++Index)
	{
		BYTE* const Other = Place.ValueIn(Objects(Index));
		if (!Other)
			return NULL;
		// Lists of the same size are shown, and their items tell for themselves.
		if (List ? ((FArray*)First)->Num() != ((FArray*)Other)->Num() : !Place.Property->Identical(First, Other))
			bDiffers = 1;
	}
	return First;
	unguard;
}

// While the mouse changes something all the time, each object is saved for the undo only at the first change.
static INT GOpenSteps = 0;
static TArray<UObject*> GSaved;

void FEditedObjects::BeginStep()
{
	if (!GOpenSteps++)
		GSaved.Empty();
	GUnrealEd->Trans->Begin(TEXT("Edit Properties"));
}

void FEditedObjects::EndStep()
{
	GUnrealEd->Trans->End();
	--GOpenSteps;
}

// The octree and the zones know where an actor is, and need to hear of a new place.
static void TakeOut(UObject* Object)
{
	AActor* const Actor = Cast<AActor>(Object);
	if (Actor && Actor->bCollideActors && Actor->GetLevel() && Actor->GetLevel()->Hash)
		Actor->GetLevel()->Hash->RemoveActor(Actor);
}

static void PutBack(UObject* Object, const UProperty* Changed)
{
	AActor* const Actor = Cast<AActor>(Object);
	if (!Actor || !Actor->GetLevel())
		return;
	if (Actor->bCollideActors && Actor->GetLevel()->Hash)
		Actor->GetLevel()->Hash->AddActor(Actor);
	if (!appStricmp(Changed->GetName(), TEXT("Location")) || !appStricmp(Changed->GetName(), TEXT("Rotation")))
	{
		Actor->SetZone(0, 1);
		Actor->PostEditMove();
	}
}

void FEditedObjects::Edit(const FPropertyPlace& Place, const std::function<void(BYTE* Value, UObject* Object)>& Change) const
{
	guard(FEditedObjects::Edit);
	if (!DefaultsOf)
		BeginStep();
	for (INT Index = 0; Index < Objects.Num(); ++Index)
	{
		UObject* const Object = Objects(Index);
		BYTE* const Value = Place.ValueIn(Object);
		if (!Value)
			continue;
		if (DefaultsOf)
		{
			// The defaults are no object of their own: they have no steps and get no messages.
			Change(Value, Object);
			if (bSettings)
			{
				Object->SaveConfig();
				if (bImmediate)
					TakeOver(Place.Root().Property);
			}
			else
			{
				DefaultsOf->SetFlags(RF_SourceModified);
				if (UPackage* const Package = Cast<UPackage>(DefaultsOf->GetOuter()))
					Package->bDirty = 1;
			}
			continue;
		}
		if (GSaved.FindItemIndex(Object) == INDEX_NONE)
		{
			GSaved.AddItem(Object);
			Object->Modify();
		}
		TakeOut(Object);
		Change(Value, Object);
		PutBack(Object, Place.Root().Property);
		Object->PostEditChange();
	}
	TellOwner();
	if (!DefaultsOf)
	{
		EndStep();
		GUnrealEd->RedrawLevel(GUnrealEd->Level);
	}
	unguard;
}

// Gives the objects of the class the new setting.
void FEditedObjects::TakeOver(UProperty* Setting) const
{
	guard(FEditedObjects::TakeOver);
	BYTE* const Value = (BYTE*)DefaultsOf->GetDefaultObject() + Setting->Offset;
	for (FObjectIterator It; It; ++It)
		if (It->IsA(DefaultsOf))
		{
			Setting->CopyCompleteValue((BYTE*)*It + Setting->Offset, Value, *It);
			It->PostEditChange();
		}
	unguard;
}

void FEditedObjects::TellOwner() const
{
	if (!Owner)
		return;
	for (INT Index = 0; Index < Owner->Objects.Num(); ++Index)
		if (!Owner->DefaultsOf)
			Owner->Objects(Index)->PostEditChange();
	Owner->TellOwner();
}

void FEditedObjects::SetText(const FPropertyPlace& Place, const TCHAR* Text) const
{
	Edit(Place, [&](BYTE* Value, UObject* Object) { Place.Property->ImportText(Text, Value, 0); });
}

static DOUBLE ReadNumber(const UProperty* Property, const BYTE* Value)
{
	if (Property->IsA(UFloatProperty::StaticClass()))
		return *(const FLOAT*)Value;
	if (Property->IsA(UIntProperty::StaticClass()))
		return *(const INT*)Value;
	return *Value;
}

static void WriteNumber(const UProperty* Property, BYTE* Value, DOUBLE Number)
{
	if (Property->IsA(UFloatProperty::StaticClass()))
		*(FLOAT*)Value = (FLOAT)Number;
	else if (Property->IsA(UIntProperty::StaticClass()))
		*(INT*)Value = (INT)Clamp<DOUBLE>(floor(Number + 0.5), -2147483648.0, 2147483647.0);
	else
		*Value = (BYTE)Clamp<DOUBLE>(floor(Number + 0.5), 0.0, 255.0);
}

UBOOL FEditedObjects::SetNumber(const FPropertyPlace& Place, const TCHAR* Text) const
{
	guard(FEditedObjects::SetNumber);
	while (*Text == ' ')
		++Text;
	const TCHAR Operator = *Text && appStrchr(TEXT("+-*/"), *Text) && Text[1] == '=' ? *Text : 0;
	DOUBLE Number = 0.0;
	if (!Calculate(Text + (Operator ? 2 : 0), Number) || (Operator == '/' && Number == 0.0))
		return 0;
	Edit(Place, [&](BYTE* Value, UObject* Object)
	{
		const DOUBLE Old = ReadNumber(Place.Property, Value);
		WriteNumber(Place.Property, Value, Operator == '+' ? Old + Number : Operator == '-' ? Old - Number
			: Operator == '*' ? Old * Number : Operator == '/' ? Old / Number : Number);
	});
	return 1;
	unguard;
}

void FEditedObjects::AddToNumber(const FPropertyPlace& Place, DOUBLE Delta) const
{
	Edit(Place, [&](BYTE* Value, UObject* Object)
	{
		WriteNumber(Place.Property, Value, ReadNumber(Place.Property, Value) + Delta);
	});
}

void FEditedObjects::SetBool(const FPropertyPlace& Place, UBOOL bValue) const
{
	const BITFIELD Mask = CastChecked<UBoolProperty>(Place.Property)->BitMask;
	Edit(Place, [&](BYTE* Value, UObject* Object)
	{
		BITFIELD& Bits = *(BITFIELD*)Value;
		Bits = bValue ? Bits | Mask : Bits & ~Mask;
	});
}

void FEditedObjects::SetByte(const FPropertyPlace& Place, BYTE NewValue) const
{
	Edit(Place, [&](BYTE* Value, UObject* Object) { *Value = NewValue; });
}

void FEditedObjects::SetObject(const FPropertyPlace& Place, UObject* NewObject) const
{
	Edit(Place, [&](BYTE* Value, UObject* Object) { *(UObject**)Value = NewObject; });
}

void FEditedObjects::NewObject(const FPropertyPlace& Place, UClass* NewClass) const
{
	guard(FEditedObjects::NewObject);
	Edit(Place, [&](BYTE* Value, UObject* Object)
	{
		UObject* Made = NULL;
		if (NewClass->IsChildOf(AActor::StaticClass()))
		{
			if (AActor* const Actor = Cast<AActor>(Object))
				Made = Actor->XLevel->SpawnActor(NewClass);
		}
		else
			Made = UObject::StaticConstructObject(NewClass, Object->GetOuter(), NAME_None, RF_Public | RF_Transactional
				| (NewClass->ClassFlags & CLASS_Localized ? RF_PerObjectLocalized : 0));
		if (Made)
			*(UObject**)Value = Made;
	});
	unguard;
}

/*-----------------------------------------------------------------------------
	Lists.
-----------------------------------------------------------------------------*/

void FEditedObjects::Insert(const FPropertyPlace& List, INT Index) const
{
	const INT Size = CastChecked<UArrayProperty>(List.Property)->Inner->ElementSize;
	Edit(List, [&](BYTE* Value, UObject* Object)
	{
		FArray& Array = *(FArray*)Value;
		Array.InsertZeroed(Clamp(Index, 0, Array.Num()), 1, Size);
	});
}

void FEditedObjects::Remove(const FPropertyPlace& List, INT Index) const
{
	const UProperty* const Inner = CastChecked<UArrayProperty>(List.Property)->Inner;
	Edit(List, [&](BYTE* Value, UObject* Object)
	{
		FArray& Array = *(FArray*)Value;
		if (Index < 0 || Index >= Array.Num())
			return;
		Inner->DestroyValue((BYTE*)Array.GetData() + Index * Inner->ElementSize);
		Array.Remove(Index, 1, Inner->ElementSize);
	});
}

void FEditedObjects::Clear(const FPropertyPlace& List) const
{
	Edit(List, [&](BYTE* Value, UObject* Object)
	{
		// Frees the items and leaves an empty list.
		List.Property->DestroyValue(Value);
		appMemzero(Value, List.Property->ElementSize);
	});
}

void FEditedObjects::Swap(const FPropertyPlace& List, INT Index, INT Other) const
{
	const INT Size = CastChecked<UArrayProperty>(List.Property)->Inner->ElementSize;
	Edit(List, [&](BYTE* Value, UObject* Object)
	{
		FArray& Array = *(FArray*)Value;
		if (Min(Index, Other) >= 0 && Max(Index, Other) < Array.Num())
			appMemswap((BYTE*)Array.GetData() + Index * Size, (BYTE*)Array.GetData() + Other * Size, Size);
	});
}

/*-----------------------------------------------------------------------------
	Defaults.
-----------------------------------------------------------------------------*/

// The object that Object is compared with, NULL if there is none.
static UObject* DefaultsFor(const FEditedObjects& Edited, UObject* Object)
{
	UClass* const Class = Edited.DefaultsOf ? Edited.DefaultsOf->GetSuperClass() : Object->GetClass();
	return Class && Class->Defaults.Num() ? Class->GetDefaultObject() : NULL;
}

// A class has more variables than the one above it.
static UBOOL HasPlace(UObject* Defaults, const FEditedObjects& Edited, const FPropertyPlace& Place)
{
	return Defaults && (!Edited.DefaultsOf || Edited.DefaultsOf->GetSuperClass()->IsChildOf(Place.Root().Property->GetOwnerClass()));
}

UBOOL FEditedObjects::IsChanged(const FPropertyPlace& Place) const
{
	guard(FEditedObjects::IsChanged);
	for (INT Index = 0; Index < Objects.Num(); ++Index)
	{
		UObject* const Defaults = DefaultsFor(*this, Objects(Index));
		const BYTE* const Value = Place.ValueIn(Objects(Index));
		const BYTE* const Default = HasPlace(Defaults, *this, Place) ? Place.ValueIn(Defaults) : NULL;
		if (!Value || !Default)
			continue;
		const INT Count = Place.IsFixedArray() ? Place.Property->ArrayDim : 1;
		for (INT Item = 0; Item < Count; ++Item)
			if (!Place.Property->Identical(Value + Item * Place.Property->ElementSize, Default + Item * Place.Property->ElementSize))
				return 1;
	}
	return 0;
	unguard;
}

void FEditedObjects::Reset(const FPropertyPlace& Place) const
{
	guard(FEditedObjects::Reset);
	Edit(Place, [&](BYTE* Value, UObject* Object)
	{
		UObject* const Defaults = DefaultsFor(*this, Object);
		BYTE* const Default = HasPlace(Defaults, *this, Place) ? Place.ValueIn(Defaults) : NULL;
		if (!Default)
			return;
		if (Place.IsFixedArray())
			Place.Property->CopyCompleteValue(Value, Default, DefaultsOf ? NULL : Object);
		else
			Place.Property->CopySingleValue(Value, Default, DefaultsOf ? NULL : Object);
	});
	unguard;
}
