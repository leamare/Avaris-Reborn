// Packages/Core/Properties of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// The variables of scripts that consist of other variables: dynamic arrays and structures.
#include "CorePrivate.h"

IMPLEMENT_CLASS(UArrayProperty);
IMPLEMENT_CLASS(UStructProperty);

typedef TFieldIterator<UProperty, CLASS_IsAUProperty> FMembers;

/*-----------------------------------------------------------------------------
	Dynamic arrays.
-----------------------------------------------------------------------------*/

void UArrayProperty::Serialize(FArchive& Ar)
{
	guard(UArrayProperty::Serialize);
	Super::Serialize(Ar);
	Ar << Inner;
	unguardobj;
}

// The type of the items is made as a property that lies in this one.
void UArrayProperty::AddCppProperty(UProperty* Property)
{
	check(Property && !Inner);
	Inner = Property;
}

void UArrayProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UArrayProperty::Link);
	Ar.Preload(Inner);
	Inner->Link(Ar, NULL);
	Place(sizeof(FArray), PROPERTY_ALIGNMENT);
	if (!(PropertyFlags & CPF_Native))
		PropertyFlags |= CPF_NeedCtorLink;
	unguardobj;
}

BYTE* UArrayProperty::Item(const void* Array, INT Index) const
{
	return (BYTE*)((const FArray*)Array)->GetData() + Index * Inner->ElementSize;
}

UBOOL UArrayProperty::Identical(const void* A, const void* B) const
{
	const INT Count = ((const FArray*)A)->Num();
	if (Count != (B ? ((const FArray*)B)->Num() : 0))
		return 0;
	for (INT i = 0; i < Count; ++i)
		if (!Inner->Identical(Item(A, i), Item(B, i)))
			return 0;
	return 1;
}

UBOOL UArrayProperty::HasValue(const BYTE* Data) const		{ return ((const FArray*)Data)->Num() != 0; }
void UArrayProperty::ClearValue(BYTE* Data) const			{ DestroyValue(Data); }

void UArrayProperty::DestroyValue(void* Dest) const
{
	// While its class is being compiled the variable has no place yet, and this is no array.
	if (!Offset && GetOuter()->IsA(UClass::StaticClass()))
		return;
	FArray& Array = *(FArray*)Dest;
	if (Inner->PropertyFlags & CPF_NeedCtorLink)
		for (INT i = 0; i < Array.Num(); ++i)
			Inner->DestroyValue(Item(Dest, i));
	Array.Empty(Inner->ElementSize);
}

void UArrayProperty::CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject) const
{
	if (Src == Dest)
		return;
	DestroyValue(Dest);
	const INT Count = ((FArray*)Src)->Num();
	if (!Count)
		return;
	FArray& Array = *(FArray*)Dest;
	if (Inner->PropertyFlags & CPF_NeedCtorLink)
	{
		Array.AddZeroed(Inner->ElementSize, Count);
		for (INT i = 0; i < Count; ++i)
			Inner->CopyCompleteValue(Item(Dest, i), Item(Src, i), SuperObject);
	}
	else
	{
		Array.Empty(Inner->ElementSize, Count);
		Array.Add(Count, Inner->ElementSize);
		appMemcpy(Array.GetData(), ((FArray*)Src)->GetData(), Count * Inner->ElementSize);
	}
}

void UArrayProperty::SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const
{
	INT Count = ((FArray*)Value)->Num();
	Ar << AR_INDEX(Count);
	if (Ar.IsLoading())
	{
		DestroyValue(Value);
		((FArray*)Value)->AddZeroed(Inner->ElementSize, Count);
	}
	for (INT i = 0; i < Count; ++i)
		Inner->SerializeItem(Ar, Item(Value, i), Max(MaxReadBytes, 0) / Count);
}

// Dynamic arrays do not go over the network.
UBOOL UArrayProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const		{ return 1; }

UBOOL UArrayProperty::CleanupDestroyed(BYTE* Data, UObject* Destroyed) const
{
	guard(UArrayProperty::CleanupDestroyed);
	UBOOL bFound = 0;
	for (INT i = 0; i < ArrayDim; ++i)
	{
		const FArray* const Array = (const FArray*)Data + i;
		for (INT k = 0; k < Array->Num(); ++k)
			bFound |= Inner->CleanupDestroyed(Item(Array, k), Destroyed);
	}
	return bFound;
	unguardobj;
}

UBOOL UArrayProperty::IsLocalized() const		{ return Inner->IsLocalized() || Super::IsLocalized(); }

void UArrayProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const
{
	Out.Log(IsEvent ? TEXT("TArray<") : TEXT("TArrayNoInit<"));
	Inner->ExportCppItem(Out);
	Out.Log(TEXT(">"));
}

// (First,Second,Third). An empty array gives no text at all.
void UArrayProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	guard(UArrayProperty::ExportTextItem);
	const INT Count = ((FArray*)PropertyValue)->Num();
	const INT Defaults = DefaultValue ? ((FArray*)DefaultValue)->Num() : 0;
	for (INT i = 0; i < Count; ++i)
	{
		*ValueStr++ = i ? ',' : '(';
		*ValueStr = 0;
		Inner->ExportTextItem(ValueStr, Item(PropertyValue, i), i < Defaults ? Item(DefaultValue, i) : NULL, PortFlags | PPF_Delimited);
		ValueStr += appStrlen(ValueStr);
	}
	if (Count)
		*ValueStr++ = ')';
	*ValueStr = 0;
	unguardobj;
}

void UArrayProperty::Trim(FArray& Array, INT Count) const
{
	if (Count >= Array.Num())
		return;
	if (Inner->PropertyFlags & CPF_NeedCtorLink)
		for (INT i = Count; i < Array.Num(); ++i)
			Inner->DestroyValue(Item(&Array, i));
	Array.Remove(Count, Array.Num() - Count, Inner->ElementSize);
}

// Nothing between two commas keeps the item as it is, or as zeros when it is new.
const TCHAR* UArrayProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UArrayProperty::ImportText);
	if (*Buffer != '(')
		return NULL;
	FArray& Array = *(FArray*)Data;
	if (!(PortFlags & PPF_LocalizedOnly))
		DestroyValue(Data);

	INT Count = 0;
	++Buffer;
	while (*Buffer != ')')
	{
		if (Count >= Array.Num())
			Array.AddZeroed(Inner->ElementSize);
		if (*Buffer != ',')
			Buffer = Inner->ImportText(Buffer, Item(Data, Count), PortFlags | PPF_Delimited);
		++Count;
		if (!Buffer || *Buffer != ',' && *Buffer != ')')
			return NULL;
		if (*Buffer == ',')
			++Buffer;
	}
	Trim(Array, Count);
	return Buffer + 1;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Structures.
-----------------------------------------------------------------------------*/

void UStructProperty::Serialize(FArchive& Ar)
{
	guard(UStructProperty::Serialize);
	Super::Serialize(Ar);
	Ar << Struct;
	unguardobj;
}

void UStructProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UStructProperty::Link);
	Ar.Preload(Struct);
	const INT Size = Struct->PropertiesSize;
	Place(Size, Size >= 4 ? 4 : Size == 2 ? 2 : 1);
	if (Struct->ConstructorLink && !(PropertyFlags & CPF_Native))
		PropertyFlags |= CPF_NeedCtorLink;
	unguardobj;
}

UBOOL UStructProperty::Identical(const void* A, const void* B) const		{ return Struct->StructCompare(A, B); }

UBOOL UStructProperty::HasValue(const BYTE* Data) const
{
	for (FMembers It(Struct); It; ++It)
		if (It->HasValue(Data + It->Offset))
			return 1;
	return 0;
}

void UStructProperty::ClearValue(BYTE* Data) const
{
	for (FMembers It(Struct); It; ++It)
		It->ClearValue(Data + It->Offset);
}

void UStructProperty::DestroyValue(void* Dest) const
{
	for (INT i = 0; i < ArrayDim; ++i)
		for (UProperty* Member = Struct->ConstructorLink; Member; Member = Member->ConstructorLinkNext)
			Member->DestroyValue((BYTE*)Dest + i * ElementSize + Member->Offset);
}

void UStructProperty::CopySingleValue(void* Dest, void* Src, UObject* SuperObject) const
{
	if (PropertyFlags & CPF_NeedCtorLink)
		for (FMembers It(Struct); It; ++It)
			It->CopyCompleteValue((BYTE*)Dest + It->Offset, (BYTE*)Src + It->Offset, SuperObject);
	else
		appMemcpy(Dest, Src, ElementSize);
}

void UStructProperty::CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject) const
{
	if (PropertyFlags & CPF_NeedCtorLink)
		Super::CopyCompleteValue(Dest, Src, SuperObject);
	else
		appMemcpy(Dest, Src, GetSize());
}

UBOOL UStructProperty::CleanupDestroyed(BYTE* Data, UObject* Destroyed) const
{
	guard(UStructProperty::CleanupDestroyed);
	UBOOL bFound = 0;
	for (INT i = 0; i < ArrayDim; ++i)
	{
		BYTE* const Value = Data + i * ElementSize;
		if (Destroyed)
			bFound |= Struct->CleanupDestroyed(Value, Destroyed);
		else
			Struct->CleanupDestroyed(Value);
	}
	return bFound;
	unguardobj;
}

UBOOL UStructProperty::IsLocalized() const
{
	for (FMembers It(Struct); It; ++It)
		if (It->IsLocalized())
			return 1;
	return Super::IsLocalized();
}

// Packages hold a structure as a list of its members with names and types, so that members can be added later. The
// small ones that are everywhere stand there without that.
void UStructProperty::SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const
{
	const FName Name = Struct->GetFName();
	const bool bPackage = (Ar.IsLoading() || Ar.IsSaving()) && Ar.Ver() >= 118 && !Ar.IsRawUData();
	if (bPackage && Name != NAME_Vector && Name != NAME_Rotator && Name != NAME_Color)
		Struct->SerializeTaggedProperties(Ar, (BYTE*)Value, NULL);
	else
	{
		Ar.Preload(Struct);
		Struct->SerializeBin(Ar, (BYTE*)Value, MaxReadBytes);
	}
}

/*-----------------------------------------------------------------------------
	Structures in packets.
-----------------------------------------------------------------------------*/

// Whole numbers, all three with as many bits as the largest one needs. That number goes ahead.
static void SendVector(FArchive& Ar, FVector& Vector)
{
	const INT Parts[3] = { appRound(Vector.X), appRound(Vector.Y), appRound(Vector.Z) };
	const DWORD Largest = Max(Max(Abs(Parts[0]), Abs(Parts[1])), Abs(Parts[2]));
	DWORD Bits = Clamp<DWORD>(appCeilLogTwo(1 + Largest), 1, 20) - 1;
	Ar.SerializeInt(Bits, 20);
	const INT Bias = 1 << (Bits + 1);
	DWORD Sent[3];
	for (INT i = 0; i < 3; ++i)
	{
		Sent[i] = Parts[i] + Bias;
		Ar.SerializeInt(Sent[i], Bias * 2);
	}
	if (Ar.IsLoading())
		Vector = FVector((INT)Sent[0] - Bias, (INT)Sent[1] - Bias, (INT)Sent[2] - Bias);
}

// The upper byte of an angle, behind a bit that says whether it is there. The rest is lost.
static void SendAngle(FArchive& Ar, INT& Angle)
{
	BYTE Upper = Angle >> 8;
	BYTE bThere = Upper != 0;
	Ar.SerializeBits(&bThere, 1);
	if (bThere)
		Ar << Upper;
	if (Ar.IsLoading())
		Angle = bThere ? Upper << 8 : 0;
}

static void SendPosition(FArchive& Ar, FCompressedPosition& Position)
{
	SendVector(Ar, Position.Location);
	BYTE Pitch = Position.Rotation.Pitch >> 8, Yaw = Position.Rotation.Yaw >> 8;
	Ar << Pitch << Yaw;
	if (Ar.IsLoading())
		Position.Rotation = FRotator(Pitch << 8, Yaw << 8, 0);
	SendVector(Ar, Position.Velocity);
}

UBOOL UStructProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	const FName Name = Struct->GetFName();
	if (Name == NAME_Vector)
		SendVector(Ar, *(FVector*)Data);
	else if (Name == NAME_Rotator)
	{
		FRotator& Rotation = *(FRotator*)Data;
		SendAngle(Ar, Rotation.Pitch);
		SendAngle(Ar, Rotation.Yaw);
		SendAngle(Ar, Rotation.Roll);
	}
	else if (Name == NAME_Plane)
	{
		FPlane& Plane = *(FPlane*)Data;
		SWORD X = appRound(Plane.X), Y = appRound(Plane.Y), Z = appRound(Plane.Z), W = appRound(Plane.W);
		Ar << X << Y << Z << W;
		if (Ar.IsLoading())
			Plane = FPlane(X, Y, Z, W);
	}
	else if (Name == NAME_CompressedPosition)
		SendPosition(Ar, *(FCompressedPosition*)Data);
	else
		for (FMembers It(Struct); It; ++It)
			if (Map->ObjectToIndex(*It) != INDEX_NONE)
				for (INT i = 0; i < It->ArrayDim; ++i)
					It->NetSerializeItem(Ar, Map, (BYTE*)Data + It->Offset + i * It->ElementSize);
	return 1;
}

/*-----------------------------------------------------------------------------
	Structures as text.
-----------------------------------------------------------------------------*/

void UStructProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(Struct->GetNameCPP()); }

// (X=1.000000,Names[2]="Two"), only what differs from the defaults. Nothing when all is the same.
void UStructProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	guard(UStructProperty::ExportTextItem);
	TCHAR* End = ValueStr;
	for (FMembers It(Struct); It; ++It)
	{
		if (!It->Port())
			continue;
		for (INT i = 0; i < It->ArrayDim; ++i)
		{
			// Written at once to where it belongs, and dropped when it turns out to be the default.
			TCHAR* Value = End;
			*Value++ = End == ValueStr ? '(' : ',';
			Value += appSprintf(Value, It->ArrayDim == 1 ? TEXT("%s=") : TEXT("%s[%i]="), It->GetName(), i);
			if (It->ExportText(i, Value, PropertyValue, DefaultValue, PortFlags | PPF_Delimited))
				End = Value + appStrlen(Value);
		}
	}
	if (End != ValueStr)
		*End++ = ')';
	*End = 0;
	unguardobj;
}

// The number of an item in brackets, or the constant of the class for it. Buffer is behind the opening bracket.
const TCHAR* UStructProperty::ImportIndex(const TCHAR* Buffer, const TCHAR* Member, INT& Index) const
{
	FString Text;
	while (*Buffer && *Buffer != ']' && *Buffer != ')' && *Buffer != ',')
		Text += *Buffer++;
	if (*Buffer != ']')
	{
		warnf(NAME_Error, TEXT("%s: the index of %s has no closing bracket"), GetName(), Member);
		return NULL;
	}
	if (appIsDigit(**Text))
		Index = appAtoi(*Text);
	else if (const UConst* const Const = FindField<UConst>(GetOwnerClass(), *Text))
		Index = Max(appAtoi(*Const->Value), 0);
	else
	{
		warnf(NAME_ExecWarning, TEXT("%s: the index %s of %s is unknown"), GetName(), *Text, Member);
		Index = MAXINT;
	}
	return Buffer + 1;
}

// Goes to the end of a value that nobody wants. NULL when it has none.
static const TCHAR* SkipValue(const TCHAR* Text)
{
	INT Depth = 0;
	for (; *Text && *Text != '\r' && *Text != '\n'; ++Text)
	{
		if (!Depth && (*Text == ',' || *Text == ')'))
			return Text;
		if (*Text == '(')
			++Depth;
		else if (*Text == ')')
			--Depth;
		else if (*Text == '"')
		{
			for (++Text; *Text != '"'; ++Text)
			{
				if (*Text == '\\')
					++Text;
				if (!*Text || *Text == '\r' || *Text == '\n')
					return NULL;
			}
		}
	}
	return Depth ? NULL : Text;
}

// A member that the structure does not have is reported and skipped. A member without a value, (Name=,Age=5), stays as
// it is; for an empty text there have to be quotes.
const TCHAR* UStructProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UStructProperty::ImportText);
	const TCHAR* const Whole = Buffer;
	const auto Complain = [&](const TCHAR* What) -> const TCHAR*
	{
		warnf(NAME_Error, TEXT("%s: %s in %s"), GetName(), What, Whole);
		return NULL;
	};
	if (*Buffer != '(')
	{
		if (*Buffer)
			debugf(NAME_Warning, TEXT("%s: a structure has to begin with a bracket: %s"), GetName(), Whole);
		return NULL;
	}

	++Buffer;
	while (*Buffer != ')')
	{
		TCHAR Name[NAME_SIZE];
		INT Length = 0;
		while (Length < NAME_SIZE - 1 && *Buffer && *Buffer != '=' && *Buffer != '[')
			Name[Length++] = *Buffer++;
		Name[Length] = 0;

		INT Index = INDEX_NONE;
		if (*Buffer == '[' && !(Buffer = ImportIndex(Buffer + 1, Name, Index)))
			return NULL;
		if (*Buffer++ != '=')
			return Complain(TEXT("a member without a value"));

		const FName Known(Name, FNAME_Find);
		UProperty* Member = NULL;
		if (Known != NAME_None && Index != MAXINT)
			for (FMembers It(Struct); It && !Member; ++It)
				if (It->GetFName() == Known && It->Port())
					Member = *It;

		if (!Member)
		{
			if (Index != MAXINT)
				warnf(NAME_Error, TEXT("%s: there is no member %s"), GetName(), Name);
			Buffer = SkipValue(Buffer);
		}
		else if (*Buffer != ',' && *Buffer != ')')
		{
			UArrayProperty* const List = Cast<UArrayProperty>(Member);
			BYTE* Value = Data + Member->Offset;
			if (List && Index != INDEX_NONE)
			{
				// One item of a dynamic array.
				FArray& Array = *(FArray*)Value;
				if (Index >= Array.Num())
					Array.AddZeroed(List->Inner->ElementSize, Index + 1 - Array.Num());
				Value = (BYTE*)Array.GetData() + Index * List->Inner->ElementSize;
				Buffer = List->Inner->ImportText(Buffer, Value, PPF_Delimited | PPF_CheckReferences);
			}
			else if (Index >= Member->ArrayDim)
				return Complain(TEXT("an index beyond the end of the array"));
			else
				Buffer = Member->ImportText(Buffer, Value + Max(Index, 0) * Member->ElementSize, PortFlags | PPF_Delimited);
		}
		if (!Buffer)
			return Complain(TEXT("a broken value"));

		if (*Buffer == ',')
			++Buffer;
		else if (*Buffer != ')')
			return Complain(TEXT("a comma or bracket is missing"));
	}
	return Buffer + 1;
	unguardobj;
}
