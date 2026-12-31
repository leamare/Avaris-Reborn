// The types of script, how values change from one to another, and the values that are known while a script is compiled.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

/*-----------------------------------------------------------------------------
	Types.
-----------------------------------------------------------------------------*/

FScriptType::FScriptType(UProperty* Property, EUse InUse)
	: Kind(TYPE_None), Dim(Property->ArrayDim), Flags(Property->PropertyFlags), Use(InUse)
	, Enum(NULL), Class(NULL), MetaClass(NULL), Struct(NULL), Function(NULL)
{
	if (UArrayProperty* const Array = Cast<UArrayProperty>(Property))
	{
		Property = Array->Inner;
		Flags = Property->PropertyFlags;
		Dim = 0;
	}
	if (UByteProperty* const Byte = Cast<UByteProperty>(Property))
	{
		Kind = TYPE_Byte;
		Enum = Byte->Enum;
	}
	else if (UObjectProperty* const Object = Cast<UObjectProperty>(Property))
	{
		Kind = TYPE_Object;
		Class = Object->PropertyClass;
		if (UClassProperty* const ClassReference = Cast<UClassProperty>(Property))
			MetaClass = ClassReference->MetaClass;
	}
	else if (UStructProperty* const Structure = Cast<UStructProperty>(Property))
	{
		Kind = TYPE_Struct;
		Struct = Structure->Struct;
	}
	else if (UDelegateProperty* const Delegate = Cast<UDelegateProperty>(Property))
	{
		Kind = TYPE_Delegate;
		Function = Delegate->Function;
	}
	else if (Property->IsA(UIntProperty::StaticClass()))
		Kind = TYPE_Int;
	else if (Property->IsA(UBoolProperty::StaticClass()))
		Kind = TYPE_Bool;
	else if (Property->IsA(UFloatProperty::StaticClass()))
		Kind = TYPE_Float;
	else if (Property->IsA(UNameProperty::StaticClass()))
		Kind = TYPE_Name;
	else if (Property->IsA(UStrProperty::StaticClass()))
		Kind = TYPE_Text;
	else
		appErrorf(TEXT("The compiler does not know the type of %s"), Property->GetFullName());
}

FScriptType FScriptType::Object(UClass* Class, UClass* MetaClass, EUse Use)
{
	FScriptType Type(TYPE_Object, Use);
	Type.Class = Class;
	Type.MetaClass = MetaClass;
	return Type;
}

FScriptType FScriptType::Structure(UStruct* Struct)
{
	FScriptType Type(TYPE_Struct);
	Type.Struct = Struct;
	return Type;
}

FScriptType FScriptType::Enumeration(UEnum* Enum)
{
	FScriptType Type(TYPE_Byte);
	Type.Enum = Enum;
	return Type;
}

EScriptType FScriptType::GetSpecial() const
{
	if (Kind == TYPE_Struct)
	{
		const TCHAR* const Name = Struct->GetName();
		if (!appStricmp(Name, TEXT("Vector")))
			return TYPE_Vector;
		if (!appStricmp(Name, TEXT("Rotator")))
			return TYPE_Rotator;
		if (!appStricmp(Name, TEXT("Range")))
			return TYPE_Range;
	}
	return Kind;
}

const TCHAR* FScriptType::GetName() const
{
	switch (Kind)
	{
	case TYPE_Byte:		return TEXT("Byte");
	case TYPE_Int:		return TEXT("Int");
	case TYPE_Bool:		return TEXT("Bool");
	case TYPE_Float:	return TEXT("Float");
	case TYPE_Object:	return Class ? Class->GetName() : TEXT("None");
	case TYPE_Name:		return TEXT("Name");
	case TYPE_Delegate:	return TEXT("Delegate");
	case TYPE_Text:		return TEXT("Str");
	case TYPE_Struct:	return Struct->GetName();
	default:			return TEXT("None");
	}
}

// Memory holds pointers of 8 bytes in some builds, but all of them run the same packages.
static INT CountPointers(UStruct* Struct)
{
	INT Count = 0;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Struct); It; ++It)
	{
		const FScriptType Type(*It);
		if (Type.Dim == 0)
			++Count;
		else if (Type.Kind == TYPE_Struct)
			Count += CountPointers(Type.Struct) * Type.Dim;
		else if (Type.Kind == TYPE_Object || Type.Kind == TYPE_Text || Type.Kind == TYPE_Delegate)
			Count += Type.Dim;
	}
	return Count;
}

INT FScriptType::GetPackageSize() const
{
	switch (Kind)
	{
	case TYPE_Byte:
		return Dim;
	case TYPE_Int:
	case TYPE_Bool:
	case TYPE_Float:
	case TYPE_Object:
	case TYPE_Name:
		return 4 * Dim;
	case TYPE_Delegate:
		return 8 * Dim;
	case TYPE_Struct:
		return (Struct->GetPropertiesSize() - ((INT)sizeof(void*) - 4) * CountPointers(Struct)) * Dim;
	default:
		return 0;		// Nobody asks for the size of texts.
	}
}

UBOOL FScriptType::Accepts(const FScriptType& Other, UBOOL Exactly) const
{
	// A variable that is changed has to be one, and of the very type.
	if (Flags & CPF_OutParm)
	{
		if (!(Other.Flags & CPF_OutParm) || (Other.Flags & CPF_Const && !(Flags & CPF_Const)))
			return 0;
		Exactly |= Kind != TYPE_Struct;
	}
	if (Kind == TYPE_None)
		return Other.Kind == TYPE_None || !Exactly;
	if (Kind != Other.Kind || Dim != Other.Dim)
		return 0;
	switch (Kind)
	{
	case TYPE_Byte:
		return Enum == Other.Enum || (!Enum && !Exactly);
	case TYPE_Object:
		if (Exactly)
			return Class == Other.Class && MetaClass == Other.MetaClass;
		return !Other.Class || (Other.Class->IsChildOf(Class)
			&& (Class != UClass::StaticClass() || (Other.MetaClass && Other.MetaClass->IsChildOf(MetaClass))));
	case TYPE_Struct:
		return Exactly ? Struct == Other.Struct : Other.Struct->IsChildOf(Struct);
	default:
		return 1;
	}
}

/*-----------------------------------------------------------------------------
	Conversions.
-----------------------------------------------------------------------------*/

DWORD FindConversion(const FScriptType& To, const FScriptType& From)
{
	enum { Auto = CONVERT_Automatic, Loses = CONVERT_Automatic | CONVERT_Loses };
	static const struct { EScriptType To, From; DWORD Code; } Conversions[] =
	{
		{ TYPE_Byte,	TYPE_Int,		CST_IntToByte | Loses },
		{ TYPE_Byte,	TYPE_Bool,		CST_BoolToByte },
		{ TYPE_Byte,	TYPE_Float,		CST_FloatToByte | Loses },
		{ TYPE_Byte,	TYPE_Text,		CST_StringToByte },
		{ TYPE_Int,		TYPE_Byte,		CST_ByteToInt | Auto },
		{ TYPE_Int,		TYPE_Bool,		CST_BoolToInt },
		{ TYPE_Int,		TYPE_Float,		CST_FloatToInt | Loses },
		{ TYPE_Int,		TYPE_Text,		CST_StringToInt },
		{ TYPE_Bool,	TYPE_Byte,		CST_ByteToBool },
		{ TYPE_Bool,	TYPE_Int,		CST_IntToBool },
		{ TYPE_Bool,	TYPE_Float,		CST_FloatToBool },
		{ TYPE_Bool,	TYPE_Object,	CST_ObjectToBool },
		{ TYPE_Bool,	TYPE_Name,		CST_NameToBool },
		{ TYPE_Bool,	TYPE_Vector,	CST_VectorToBool },
		{ TYPE_Bool,	TYPE_Rotator,	CST_RotatorToBool },
		{ TYPE_Bool,	TYPE_Text,		CST_StringToBool },
		{ TYPE_Float,	TYPE_Byte,		CST_ByteToFloat | Auto },
		{ TYPE_Float,	TYPE_Int,		CST_IntToFloat | Auto },
		{ TYPE_Float,	TYPE_Bool,		CST_BoolToFloat },
		{ TYPE_Float,	TYPE_Text,		CST_StringToFloat },
		{ TYPE_Name,	TYPE_Text,		CST_StringToName },
		{ TYPE_Vector,	TYPE_Rotator,	CST_RotatorToVector },
		{ TYPE_Vector,	TYPE_Text,		CST_StringToVector },
		{ TYPE_Rotator,	TYPE_Vector,	CST_VectorToRotator },
		{ TYPE_Rotator,	TYPE_Text,		CST_StringToRotator },
		{ TYPE_Text,	TYPE_Byte,		CST_ByteToString },
		{ TYPE_Text,	TYPE_Int,		CST_IntToString },
		{ TYPE_Text,	TYPE_Bool,		CST_BoolToString },
		{ TYPE_Text,	TYPE_Float,		CST_FloatToString },
		{ TYPE_Text,	TYPE_Object,	CST_ObjectToString },
		{ TYPE_Text,	TYPE_Name,		CST_NameToString },
		{ TYPE_Text,	TYPE_Range,		CST_RangeToString },
		{ TYPE_Text,	TYPE_Vector,	CST_VectorToString },
		{ TYPE_Text,	TYPE_Rotator,	CST_RotatorToString },
	};
	const EScriptType ToKind = To.GetSpecial(), FromKind = From.GetSpecial();
	for (INT i = 0; i < ARRAY_COUNT(Conversions); ++i)
		if (Conversions[i].To == ToKind && Conversions[i].From == FromKind)
			return Conversions[i].Code;
	return CONVERT_Impossible;
}

// How far the types are from each other. The function with the lowest cost is the one that is meant.
INT GetConversionCost(const FScriptType& To, const FScriptType& From)
{
	enum { COST_General = 1, COST_Longer = 101, COST_ToFloat = 103, COST_Loses = 104 };
	if (To.Kind == TYPE_None ? From.Kind == TYPE_None : To.Accepts(From, 1))
		return 0;
	if (To.Flags & CPF_OutParm)
		return COST_Impossible;
	if (To.Accepts(From, 0))
	{
		INT Cost = COST_General;
		if (From.Kind == TYPE_Object)
			for (UClass* Class = From.Class; Class && Class != To.Class; Class = Class->GetSuperClass())
				++Cost;
		return Cost;
	}
	if (To.Dim != 1 || From.Dim != 1 || (To.Kind == TYPE_Byte && To.Enum) || (To.Kind == TYPE_Object && To.Class))
		return COST_Impossible;
	const DWORD Conversion = FindConversion(To, From);
	if (Conversion == CONVERT_Impossible || !(Conversion & CONVERT_Automatic || To.Flags & CPF_CoerceParm))
		return COST_Impossible;
	if (Conversion & CONVERT_Loses)
		return COST_Loses;
	return To.Kind == TYPE_Float && (From.Kind == TYPE_Int || From.Kind == TYPE_Byte) ? COST_ToFloat : COST_Longer;
}

/*-----------------------------------------------------------------------------
	Variables.
-----------------------------------------------------------------------------*/

UProperty* NewProperty(UObject* Outer, FName Name, DWORD ObjectFlags, const FScriptType& Type, FName Category)
{
	UProperty* Property = NULL;
	if (Type.Dim == 0)
	{
		UArrayProperty* const Array = new(Outer, Name, ObjectFlags) UArrayProperty;
		FScriptType Inner = Type;
		Inner.Dim = 1;
		Inner.Flags &= CPF_PropagateToArrayInner;
		Array->Inner = NewProperty(Array, Name, RF_Public, Inner, NAME_None);
		Property = Array;
	}
	else switch (Type.Kind)
	{
	case TYPE_Byte:
		Property = new(Outer, Name, ObjectFlags) UByteProperty;
		((UByteProperty*)Property)->Enum = Type.Enum;
		break;
	case TYPE_Int:
		Property = new(Outer, Name, ObjectFlags) UIntProperty;
		break;
	case TYPE_Bool:
		Property = new(Outer, Name, ObjectFlags) UBoolProperty;
		break;
	case TYPE_Float:
		Property = new(Outer, Name, ObjectFlags) UFloatProperty;
		break;
	case TYPE_Name:
		Property = new(Outer, Name, ObjectFlags) UNameProperty;
		break;
	case TYPE_Text:
		Property = new(Outer, Name, ObjectFlags) UStrProperty;
		break;
	case TYPE_Object:
		if (Type.Class == UClass::StaticClass())
		{
			Property = new(Outer, Name, ObjectFlags) UClassProperty;
			((UClassProperty*)Property)->MetaClass = Type.MetaClass;
		}
		else
			Property = new(Outer, Name, ObjectFlags) UObjectProperty;
		((UObjectProperty*)Property)->PropertyClass = Type.Class;
		break;
	case TYPE_Struct:
		Property = new(Outer, Name, ObjectFlags) UStructProperty;
		((UStructProperty*)Property)->Struct = Type.Struct;
		break;
	case TYPE_Delegate:
		Property = new(Outer, Name, ObjectFlags) UDelegateProperty;
		((UDelegateProperty*)Property)->Function = Type.Function;
		break;
	default:
		appErrorf(TEXT("%s has no type"), *Name);
	}
	Property->ArrayDim = Max(Type.Dim, 1);
	Property->PropertyFlags = Type.Flags;
	Property->Category = Category;
	return Property;
}

void AppendProperty(UStruct* Struct, UProperty* Property)
{
	UField** Link = &Struct->Children;
	for (UField* Field = Struct->Children; Field; Field = Field->Next)
		if (Field->IsA(UProperty::StaticClass()))
			Link = &Field->Next;
	Property->Next = *Link;
	*Link = Property;
}

FName GetDelegateVariable(const TCHAR* Function)
{
	return FName(*FString::Printf(TEXT("__%s__Delegate"), Function));
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

void FScriptConstant::SetObject(UObject* Value)
{
	Object = Value;
	Type = FScriptType::Object(Value ? Value->GetClass() : NULL);
	if (Type.Class == UClass::StaticClass())
		Type.MetaClass = CastChecked<UClass>(Value);
}

UBOOL FScriptConstant::GetInt(INT& Value) const
{
	if (Type.Kind == TYPE_Int || Type.Kind == TYPE_Byte)
		Value = Int;
	else if (Type.Kind == TYPE_Float && Float == (FLOAT)(INT)Float)
		Value = (INT)Float;
	else
		return 0;
	return 1;
}

UBOOL FScriptConstant::GetFloat(FLOAT& Value) const
{
	if (Type.Kind == TYPE_Float)
		Value = Float;
	else if (Type.Kind == TYPE_Int || Type.Kind == TYPE_Byte)
		Value = (FLOAT)Int;
	else
		return 0;
	return 1;
}

void FScriptConstant::ConvertTo(const FScriptType& Wanted)
{
	INT NewInt;
	FLOAT NewFloat;
	if (Wanted.Kind == TYPE_Int && GetInt(NewInt))
		SetInt(NewInt);
	else if (Wanted.Kind == TYPE_Float && GetFloat(NewFloat))
		SetFloat(NewFloat);
	else if (Wanted.Kind == TYPE_Byte && !Wanted.Enum && GetInt(NewInt) && (Type.Kind == TYPE_Byte || (NewInt >= 0 && NewInt < 255)))
		SetByte(NULL, NewInt);
}

void FScriptCode::Constant(const FScriptConstant& Value)
{
	switch (Value.Type.GetSpecial())
	{
	case TYPE_Byte:
		Op(EX_ByteConst);
		Op(Value.Int);
		break;
	case TYPE_Int:
		if (Value.Int == 0 || Value.Int == 1)
			Op(Value.Int ? EX_IntOne : EX_IntZero);
		else if (Value.Int > 0 && Value.Int <= 255)
		{
			Op(EX_IntConstByte);
			Op(Value.Int);
		}
		else
		{
			Op(EX_IntConst);
			Int(Value.Int);
		}
		break;
	case TYPE_Bool:
		Op(Value.Int ? EX_True : EX_False);
		break;
	case TYPE_Float:
		Op(EX_FloatConst);
		Float(Value.Float);
		break;
	case TYPE_Name:
		Op(EX_NameConst);
		Name(Value.Name);
		break;
	case TYPE_Text:
	{
		const UBOOL IsAnsi = appIsPureAnsi(*Value.Text);
		Op(IsAnsi ? EX_StringConst : EX_UnicodeStringConst);
		const TCHAR* Letter = *Value.Text;
		do
			if (IsAnsi)
				Op(ToAnsi(*Letter));
			else
				Word(ToUnicode(*Letter));
		while (*Letter++);
		break;
	}
	case TYPE_Object:
		if (Value.Object && Value.Object->IsA(AActor::StaticClass()))
			appThrowf(TEXT("An actor can't be a constant"));
		Op(Value.Object ? EX_ObjectConst : EX_NoObject);
		if (Value.Object)
			Object(Value.Object);
		break;
	case TYPE_Vector:
		Op(EX_VectorConst);
		Float(Value.Vector.X);
		Float(Value.Vector.Y);
		Float(Value.Vector.Z);
		break;
	case TYPE_Rotator:
		Op(EX_RotationConst);
		Int(Value.Rotator.Pitch);
		Int(Value.Rotator.Yaw);
		Int(Value.Rotator.Roll);
		break;
	case TYPE_Range:
		Op(EX_RangeConst);
		Float(Value.Range.Min);
		Float(Value.Range.Max);
		break;
	default:
		appThrowf(TEXT("There are no constants of this type"));
	}
}
