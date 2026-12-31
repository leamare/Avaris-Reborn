// Makes code of the trees of expressions, and finds out about their types on the way.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

/*-----------------------------------------------------------------------------
	The whole expression.
-----------------------------------------------------------------------------*/

INT FClassCompiler::Generate(FScriptNode* Tree, const FScriptType& Wanted, const TCHAR* Where, FScriptValue* Result, FScriptCode& Out)
{
	FScriptValue Value;
	if (Tree)
	{
		FScriptType Begin = Wanted;
		GenerateNode(Tree, Begin, Wanted, Value);
		if (Value.Type.Kind == TYPE_None && Wanted.Kind != TYPE_None && Where)
			appThrowf(TEXT("%s: Expression does not return a value"), Where);
	}
	const INT Fits = Fit(Value, Wanted, Where);
	Out.Add(Value.Code);
	if (Result)
		*Result = Value;
	return Fits;
}

// Changes the value to what is wanted if that is possible without a word about it in the script.
INT FClassCompiler::Fit(FScriptValue& Value, const FScriptType& Wanted, const TCHAR* Where)
{
	if (Value.Type.Kind == TYPE_None)
	{
		if (Wanted.Kind != TYPE_None && !(Wanted.Flags & CPF_OptionalParm) && Where)
			appThrowf(TEXT("Bad or missing expression in %s"), Where);
		return 0;
	}
	if (Wanted.Accepts(Value.Type, 0))
		return 1;

	const TCHAR* Problem = TEXT("Type mismatch in %s");
	if (Wanted.Flags & CPF_OutParm)
		Problem = Value.IsConstant ? TEXT("%s: Expecting a variable, not a constant")
			: Value.Type.Flags & CPF_Const ? TEXT("%s: Const mismatch in Out variable") : TEXT("%s: Type mismatch in Out variable");
	else if (Wanted.Dim != 1 || Value.Type.Dim != 1)
		Problem = TEXT("Array mismatch in %s");
	else
	{
		const DWORD Conversion = FindConversion(Wanted, Value.Type);
		if (Conversion != CONVERT_Impossible && (Conversion & CONVERT_Automatic || Wanted.Flags & CPF_CoerceParm)
			&& !(Wanted.Kind == TYPE_Byte && Wanted.Enum))
		{
			WriteConversion(Value, Conversion);
			Value.Type = FScriptType(Wanted.Kind);
			Value.Type.Struct = Wanted.Struct;
			return 1;
		}
	}
	if (Where)
		appThrowf(Problem, Where);
	return -1;
}

void FClassCompiler::GenerateNode(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value)
{
	switch (Tree->Kind)
	{
	case NODE_Constant:
		NoteLine(Tree);
		if (Begin.Kind == TYPE_Delegate && ((Tree->Value.Type.Kind == TYPE_Object && !Tree->Value.Object)
			|| (Tree->Value.Type.Kind == TYPE_Name && Tree->Value.Name == NAME_None)))
		{
			Value.Code.Op(EX_DelegateProperty);
			Value.Code.Name(NAME_None);
			Value.Type = FScriptType(TYPE_Delegate);
			break;
		}
		SetConstant(Value, Tree->Value, Begin);
		break;

	case NODE_Self:
		NoteLine(Tree);
		if (IsStatic())
			appThrowf(TEXT("'self' is not allowed here"));
		Value.Code.Op(EX_Self);
		Value.Type = FScriptType::Object(Class);
		break;

	case NODE_Brackets:
	{
		FScriptType Inner = Begin;
		GenerateNode(Tree->A, Inner, Begin, Value);
		if (Value.Type.Kind == TYPE_None)
			appThrowf(TEXT("The expression in brackets has no value"));
		break;
	}

	case NODE_ArrayCount:
	{
		// Only the type matters, nothing of it runs.
		FScriptValue Array;
		FScriptType Inner;
		const UBOOL HadEffect = HasEffect;
		GenerateNode(Tree->A, Inner, FScriptType(), Array);
		HasEffect = HadEffect;
		if (Array.Type.Dim <= 1)
			appThrowf(TEXT("ArrayCount argument is not an array"));
		FScriptConstant Count;
		Count.SetInt(Array.Type.Dim);
		SetConstant(Value, Count, Begin);
		break;
	}

	case NODE_Field:	GenerateWord(Tree, Begin, Hint, Value);		break;
	case NODE_Convert:	GenerateConversion(Tree, Value);			break;
	case NODE_New:		GenerateNew(Tree, Value);					break;
	case NODE_Choice:	GenerateChoice(Tree, Begin, Hint, Value);	break;
	case NODE_Prefix:
	case NODE_Postfix:
	case NODE_Binary:	GenerateOperator(Tree, Begin, Hint, Value);	break;

	case NODE_ClassCast:
		if (!GenerateClassCast(Tree, Value))
			appThrowf(TEXT("Bad cast to '%s<%s>'"), *Tree->Name, *Tree->SuperName);
		break;

	case NODE_Element:
		GenerateNode(Tree->A, Begin, Hint, Value);
		GenerateElement(Tree, Value);
		break;

	case NODE_Member:
		if (UEnum* const Enum = FindEnum(Tree->A))
		{
			NoteLine(Tree);
			INT Index = Enum->Names.Num();
			if (Tree->IsCall || Tree->Qualifier != QUAL_None
				|| (appStricmp(*Tree->Name, TEXT("EnumCount")) && !Enum->Names.FindItem(FName(*Tree->Name), Index)))
				appThrowf(TEXT("'%s' is not in the enumeration '%s'"), *Tree->Name, Enum->GetName());
			FScriptConstant Constant;
			Constant.SetByte(Enum, Index);
			SetConstant(Value, Constant, FScriptType());
			break;
		}
		GenerateNode(Tree->A, Begin, Hint, Value);
		GenerateMember(Tree, Begin, Value);
		break;
	}
}

void FClassCompiler::SetConstant(FScriptValue& Value, const FScriptConstant& Constant, const FScriptType& Wanted)
{
	Value = FScriptValue();
	Value.IsConstant = 1;
	Value.Constant = Constant;
	Value.Constant.ConvertTo(Wanted);
	Value.Type = Value.Constant.Type;
	Value.Code.Constant(Value.Constant);
}

UBOOL FClassCompiler::IsStatic() const
{
	return Function && Function->FunctionFlags & FUNC_Static;
}

/*-----------------------------------------------------------------------------
	Conversions and new objects.
-----------------------------------------------------------------------------*/

void FClassCompiler::WriteConversion(FScriptValue& Value, DWORD Conversion)
{
	FScriptCode Code;
	Code.Op(EX_PrimitiveCast);
	Code.Op(Conversion & CONVERT_CodeMask);
	Code.Add(Value.Code);
	Value.Code = Code;
	Value.IsConstant = 0;
	Value.Variable = NULL;
}

void FClassCompiler::GenerateConversion(FScriptNode* Tree, FScriptValue& Value)
{
	static const struct { const TCHAR* Name; EScriptType Kind; } Types[] =
	{
		{ TEXT("byte"),		TYPE_Byte },
		{ TEXT("int"),		TYPE_Int },
		{ TEXT("bool"),		TYPE_Bool },
		{ TEXT("float"),	TYPE_Float },
		{ TEXT("name"),		TYPE_Name },
		{ TEXT("string"),	TYPE_Text },
		{ TEXT("button"),	TYPE_Text },
	};
	FScriptType To;
	for (INT i = 0; i < ARRAY_COUNT(Types); ++i)
		if (!appStricmp(*Tree->Name, Types[i].Name))
			To = FScriptType(Types[i].Kind);
	if (To.Kind == TYPE_None)
		To = FScriptType::Structure(FindObjectChecked<UStruct>(ANY_PACKAGE, *Tree->Name));

	FScriptType Inner(TYPE_None, USE_Read);
	GenerateNode(Tree->A, Inner, FScriptType(), Value);
	if (Value.Type.Kind == TYPE_None)
		appThrowf(TEXT("'%s' conversion: Bad or missing expression"), *Tree->Name);
	const DWORD Conversion = FindConversion(To, Value.Type);
	if (Conversion == CONVERT_Impossible || Value.Type.Dim != 1)
	{
		if (To.GetSpecial() == Value.Type.GetSpecial())
			appThrowf(TEXT("No need to cast '%s' to itself"), To.GetName());
		appThrowf(TEXT("Can't convert '%s' to '%s'"), Value.Type.GetName(), To.GetName());
	}
	WriteConversion(Value, Conversion);
	Value.Type = To;
}

// Class(Object), class<Class>(Class) and Enumeration(Number). Returns 0 if it is none of these.
UBOOL FClassCompiler::GenerateClassCast(FScriptNode* Tree, FScriptValue& Value)
{
	FScriptNode* const Object = Tree->Kind == NODE_ClassCast ? Tree->A : Tree->Parms[0];
	UClass* const To = FindClass(*Tree->Name);
	UEnum* const Enum = To ? NULL : FindObject<UEnum>(ANY_PACKAGE, *Tree->Name);
	if (!Object || (!To && !Enum))
		return 0;
	UClass* MetaClass = UObject::StaticClass();
	if (Tree->SuperName.Len())
	{
		MetaClass = FindClass(*Tree->SuperName);
		if (!MetaClass)
			appThrowf(TEXT("There is no class %s"), *Tree->SuperName);
	}

	FScriptValue Inner;
	const UBOOL HadEffect = HasEffect;
	const FScriptType Wanted = Enum ? FScriptType(TYPE_Byte, USE_Look) : FScriptType::Object(UObject::StaticClass(), NULL, USE_Read);
	FScriptCode Code;
	if (Generate(Object, Wanted, NULL, &Inner, Code) != 1)
	{
		HasEffect = HadEffect;
		return 0;
	}
	NoteLine(Tree);
	if (Enum)
	{
		Value.Code = Code;
		Value.Type = FScriptType::Enumeration(Enum);
		return 1;
	}

	UClass* const From = Inner.Type.Class;
	const UBOOL ToClass = To == UClass::StaticClass();
	if ((!From || From->IsChildOf(To))
		&& (!ToClass || From != UClass::StaticClass() || Inner.Type.MetaClass->IsChildOf(MetaClass)))
		appThrowf(TEXT("Cast from '%s' to '%s' is unnecessary"), Inner.Type.GetName(), To->GetName());
	if (!To->IsChildOf(From) || (ToClass && Inner.Type.MetaClass && !MetaClass->IsChildOf(Inner.Type.MetaClass)))
		appThrowf(TEXT("Cast from '%s' to '%s' will always fail"), From->GetName(), To->GetName());
	Value.Code.Op(ToClass ? EX_MetaCast : EX_DynamicCast);
	Value.Code.Object(ToClass ? MetaClass : To);
	Value.Code.Add(Code);
	Value.Type = FScriptType::Object(To, ToClass ? MetaClass : NULL);
	return 1;
}

void FClassCompiler::GenerateNew(FScriptNode* Tree, FScriptValue& Value)
{
	static const TCHAR* const Names[] = { TEXT("'new' parent object"), TEXT("'new' name"), TEXT("'new' flags") };
	const FScriptType Wanted[] =
	{
		FScriptType::Object(UObject::StaticClass(), NULL, USE_Read),
		FScriptType(TYPE_Text, USE_Read),
		FScriptType(TYPE_Int, USE_Read),
	};
	NoteLine(Tree);
	Value.Code.Op(EX_New);
	UClass* Parent = Class;
	for (INT i = 0; i < 3; ++i)
	{
		if (i >= (INT)Tree->Parms.size())
		{
			Value.Code.Op(EX_Nothing);
			continue;
		}
		FScriptValue Parm;
		Generate(Tree->Parms[i], Wanted[i], Names[i], &Parm, Value.Code);
		if (i == 0)
			Parent = Parm.Type.Class ? Parm.Type.Class : UObject::StaticClass();
	}

	// "new Variable()" looks like a call.
	FScriptNode* const Last = Tree->A;
	Last->MayBeVariable = Last->IsCall && Last->Parms.empty();
	FScriptValue NewClass;
	Generate(Last, FScriptType::Object(UClass::StaticClass(), UObject::StaticClass(), USE_Read), TEXT("'new'"), &NewClass, Value.Code);
	UClass* const Type = NewClass.Type.MetaClass;
	if (!Type)
		appThrowf(TEXT("'new': Invalid class"));
	if (!Parent->IsChildOf(Type->ClassWithin))
		appThrowf(TEXT("'new': %s objects must reside in %s objects, not %s objects"), Type->GetName(), Type->ClassWithin->GetName(), Parent->GetName());
	Value.Type = FScriptType::Object(Type);
}

/*-----------------------------------------------------------------------------
	Names.
-----------------------------------------------------------------------------*/

// A field of the class, or of the one around it.
UField* FClassCompiler::FindFieldOrOuter(UStruct* Scope, const TCHAR* Name, UClass* Kind, UBOOL& IsOuter)
{
	UField* Field = FindField(Scope, Name, Kind);
	UClass* const Outer = Scope->GetOwnerClass()->ClassWithin;
	IsOuter = !Field && Outer && Outer != UObject::StaticClass();
	if (IsOuter)
		Field = FindField(Outer, Name, Kind);
	return Field;
}

// The enumeration in "Enumeration.Tag". It can be that of any class.
UEnum* FClassCompiler::FindEnum(const FScriptNode* Tree)
{
	if (Tree->Kind != NODE_Field || Tree->Qualifier != QUAL_None || Tree->IsCall)
		return NULL;
	UBOOL IsOuter;
	UField* const Field = FindFieldOrOuter(Node, *Tree->Name, NULL, IsOuter);
	return Field ? Cast<UEnum>(Field) : FindObject<UEnum>(ANY_PACKAGE, *Tree->Name);
}

// A name that does not stand behind an object.
void FClassCompiler::GenerateWord(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value)
{
	NoteLine(Tree);
	if (Tree->Qualifier == QUAL_None && !Tree->IsCall && Hint.Kind == TYPE_Byte && Hint.Enum)
	{
		const FName Tag(*Tree->Name, FNAME_Find);
		const INT Index = Tag != NAME_None ? Hint.Enum->Names.FindItemIndex(Tag) : INDEX_NONE;
		if (Index != INDEX_NONE)
		{
			FScriptConstant Constant;
			Constant.SetByte(Hint.Enum, Index);
			SetConstant(Value, Constant, Begin);
			return;
		}
	}
	if (Tree->Qualifier == QUAL_None && Tree->IsCall && Tree->Parms.size() == 1 && GenerateClassCast(Tree, Value))
		return;
	if (!GenerateField(Tree, Node, Begin, Value, 1, !IsStatic()))
		appThrowf(Tree->IsCall ? TEXT("There is no function '%s'") : TEXT("There is no variable '%s'"), *Tree->Name);
}

// Where "super" and "global" start to look.
UStruct* FClassCompiler::FindSuperScope(const FScriptNode* Tree, UStruct* Scope)
{
	if (Tree->Qualifier == QUAL_Global)
		return Scope->GetOwnerClass();
	while (Scope && !Scope->GetInheritanceSuper())
		Scope = Cast<UStruct>(Scope->GetOuter());
	if (!Tree->SuperName.Len())
	{
		if (!Scope)
			appThrowf(TEXT("Can't use 'super': no superclass"));
		return Scope->GetInheritanceSuper();
	}
	const FName Name(*Tree->SuperName, FNAME_Find);
	for (; Scope; Scope = Scope->GetInheritanceSuper() ? Scope->GetInheritanceSuper() : Scope->IsA(UClass::StaticClass()) ? NULL : Class)
		if (Name != NAME_None && Scope->GetFName() == Name)
			return Scope;
	if (FindObject<UStruct>(ANY_PACKAGE, *Tree->SuperName))
		appThrowf(TEXT("'Super(name)': '%s' does not extend '%s'"), Node->GetOuter()->GetName(), *Tree->SuperName);
	appThrowf(TEXT("Bad class or state name '%s'"), *Tree->SuperName);
	return NULL;
}

// Returns 0 if there is nothing of this name. IsConcrete says that there is an object, not only its class.
UBOOL FClassCompiler::GenerateField(FScriptNode* Tree, UStruct* Scope, FScriptType& Begin, FScriptValue& Value, UBOOL IsSelf, UBOOL IsConcrete)
{
	const EQualifier Qualifier = Tree->Qualifier;
	UClass* Kind = NULL;
	if (Qualifier == QUAL_Default)
		Kind = UProperty::StaticClass();
	else if (Qualifier == QUAL_Const)
		Kind = UConst::StaticClass();
	else if (Qualifier != QUAL_None)
		Kind = UFunction::StaticClass();
	if (Qualifier == QUAL_Global || Qualifier == QUAL_Super)
	{
		if (!IsSelf)
			appThrowf(TEXT("Can only use '%s' with self"), Qualifier == QUAL_Global ? TEXT("global") : TEXT("super"));
		if (Qualifier == QUAL_Global && !IsConcrete)
			appThrowf(TEXT("Can only use 'global' with concrete objects"));
		Scope = FindSuperScope(Tree, Scope);
	}

	UBOOL IsOuter;
	UField* Field = FindFieldOrOuter(Scope, *Tree->Name, Kind, IsOuter);
	UFunction* Called = Cast<UFunction>(Field);
	if (Called && Called->FunctionFlags & FUNC_Delegate && !Tree->IsCall)
	{
		Field = FindField(CastChecked<UStruct>(Called->GetOuter()), *GetDelegateVariable(Called->GetName()));
		Called = NULL;
	}
	if (Tree->MayBeVariable && !Called)
		Tree->IsCall = 0;

	UProperty* const Property = Cast<UProperty>(Field);
	if (Property)
	{
		if (Tree->IsCall)
			appThrowf(TEXT("'%s' is a variable, not a function"), *Tree->Name);
		GenerateVariable(Tree, Property, Scope, Begin, Value, Qualifier == QUAL_Default, IsConcrete);
	}
	else if (Begin.Kind == TYPE_Delegate && !Tree->IsCall)
		GenerateDelegate(Tree, Field, Begin, Value);
	else if (Called && Tree->IsCall)
		GenerateCall(Tree, Called, Begin, Value, Qualifier == QUAL_Static, IsConcrete, Qualifier == QUAL_Super, Qualifier == QUAL_Global);
	else if (UConst* const Const = Cast<UConst>(Field))
	{
		FScriptConstant Constant;
		if (!ReadConstantText(Const->Value, Begin, Constant))
			appThrowf(TEXT("Error in the constant '%s'"), Const->GetName());
		SetConstant(Value, Constant, Begin);
		return 1;
	}
	else if (Kind)
		appThrowf(TEXT("Unknown %s '%s' in '%s'"), Kind->GetName(), *Tree->Name, Scope->GetFullName());
	else
		return 0;
	if (IsOuter)
		WriteOuter(Value);
	return 1;
}

void FClassCompiler::WriteSize(INT Size, const TCHAR* What, FScriptCode& Out)
{
	if (Size > 255)
		appThrowf(TEXT("%s: Variable is too large (%i bytes, 255 max)"), What, Size);
	Out.Op(Size);
}

// Object, how far it is to the end if there is none, the size of the result and the member of the object.
void FClassCompiler::WriteContext(INT Op, const FScriptCode& Object, FScriptValue& Member)
{
	FScriptCode Code;
	Code.Op(Op);
	Code.Add(Object);
	Code.Word(Member.Code.Num());
	WriteSize(Member.Type.GetPackageSize(), TEXT("Context expression"), Code);
	Code.Add(Member.Code);
	Member.Code = Code;
}

void FClassCompiler::WriteOuter(FScriptValue& Value)
{
	if (Value.Code.IsEmpty())
		return;
	FScriptCode Outer;
	Outer.Op(EX_InstanceVariable);
	Outer.Object(::FindField<UObjectProperty>(UObject::StaticClass(), TEXT("Outer")));
	WriteContext(EX_Context, Outer, Value);
}

/*-----------------------------------------------------------------------------
	Variables.
-----------------------------------------------------------------------------*/

void FClassCompiler::CheckAccess(UProperty* Property)
{
	UClass* const Owner = Property->GetOwnerClass();
	if (!(Property->GetFlags() & RF_Public) && Owner != Class)
		appThrowf(TEXT("Can't access private variable '%s' in '%s'"), Property->GetName(), Owner->GetName());
	if (!(Property->GetFlags() & RF_Protected))
		return;

	// Classes within another one may use what that one protects.
	for (UClass* Around = Class; Around && Around != UObject::StaticClass(); Around = Around->ClassWithin)
		if (Around->IsChildOf(Owner))
			return;
	appThrowf(TEXT("Can't access protected variable '%s' in '%s'"), Property->GetName(), Owner->GetName());
}

void FClassCompiler::GenerateVariable(FScriptNode* Tree, UProperty* Property, UStruct* Scope, FScriptType& Begin, FScriptValue& Value, UBOOL IsDefault, UBOOL IsConcrete)
{
	UClass* const OfClass = Cast<UClass>(Property->GetOuter());
	const UBOOL IsLocal = Property->GetOuter()->IsA(UFunction::StaticClass());
	CheckAccess(Property);
	if (IsDefault)
	{
		if (!OfClass)
			appThrowf(TEXT("You can't access the default value of static and local variables"));
		if (!(OfClass->ClassFlags & CLASS_FullDefaults))
		{
			OfClass->ClassFlags |= CLASS_FullDefaults;
			if (!Build.Options.Silent)
				Warn->Logf(TEXT("Accessing default obj (Line=%d). Full defaults required for'%s'"), ErrorLine, OfClass->GetName());
		}
	}
	else if (!IsConcrete && !IsLocal)
		appThrowf(TEXT("You can only access default values of variables here"));
	if (Property->PropertyFlags & CPF_Deprecated)
		Warn->Logf(NAME_ExecWarning, TEXT("Reference to deprecated property '%s'"), Property->GetName());

	if (Property->IsA(UBoolProperty::StaticClass()))
		Value.Code.Op(EX_BoolVariable);
	Value.Code.Op(IsDefault ? EX_DefaultVariable : !IsLocal ? EX_InstanceVariable
		: Property->PropertyFlags & CPF_OutParm ? EX_LocalOutVariable : EX_LocalVariable);
	Value.Code.Object(Property);
	Value.Type = FScriptType(Property);
	Value.Type.Flags |= CPF_OutParm;
	Value.Variable = Property;

	// These two are known better than their declaration says.
	if (OfClass == UObject::StaticClass())
	{
		if (!appStricmp(Property->GetName(), TEXT("Class")))
			Value.Type.MetaClass = Scope->GetOwnerClass();
		else if (!appStricmp(Property->GetName(), TEXT("Outer")))
			Value.Type.Class = Scope->GetOwnerClass()->ClassWithin;
	}
	NoteUse(Property, Tree, Begin, Value.Type);
}

// For the warnings about variables of functions. The token behind the name tells what happens to it.
void FClassCompiler::NoteUse(UProperty* Property, FScriptNode* Tree, FScriptType& Begin, const FScriptType& Type)
{
	const std::map<UProperty*, FLocal>::iterator Found = Locals.find(Property);
	if (Found == Locals.end())
		return;
	FLocal& Local = Found->second;
	const FScriptToken& Behind = Tokens[Tree->Next];
	const UBOOL HasMember = Behind.Is(TEXT("."));
	const UBOOL Counts = Behind.Is(TEXT("++")) || Behind.Is(TEXT("--"));
	const UBOOL IsOut = (Begin.Flags & CPF_OutParm) != 0;
	const INT Line = ErrorLine;
	UBOOL IsRead = 0, IsWritten = 0;

	Local.IsUsed = 1;
	if (Begin.Use == USE_Write || Begin.Use == USE_Change || IsOut)
	{
		// What changes in "Object.Member = Value" is not the variable.
		if (Type.Kind == TYPE_Object && HasMember && Type.Dim != 0)
			Begin.Use = USE_Read;
		else
		{
			IsWritten = 1;
			IsRead = IsOut;
		}
	}
	const UBOOL NeedsValue = Begin.Use == USE_Read || Begin.Use == USE_Change;
	if (NeedsValue && !Local.IsWritten && !IsWritten && !(Type.Dim == 0 && HasMember))
	{
		// Counting starts at zero without a word about it.
		if (Counts)
			IsWritten = 1;
		else
			Local.IsReadUnset = 1;
	}
	IsWritten |= Begin.Use == USE_Look && Counts;
	IsRead |= NeedsValue || Begin.Use == USE_Look;

	if (IsWritten && !Local.IsWritten)
		Local.FirstWrite = Line;
	if (IsRead && !Local.IsRead)
		Local.FirstRead = Line;
	Local.IsWritten |= IsWritten;
	Local.IsRead |= IsRead;
}

/*-----------------------------------------------------------------------------
	Functions.
-----------------------------------------------------------------------------*/

// The name of a function where a delegate is wanted.
void FClassCompiler::GenerateDelegate(FScriptNode* Tree, UField* Field, const FScriptType& Begin, FScriptValue& Value)
{
	UFunction* const Wanted = Begin.Function;
	UFunction* const Given = Cast<UFunction>(Field);
	if (!Given)
		appThrowf(TEXT("Delegate assignment failed (%s): Invalid function '%s'"), *Wanted->FriendlyName, *Tree->Name);
	UBOOL Fits = Wanted->NumParms == Given->NumParms && !Wanted->GetReturnProperty() == !Given->GetReturnProperty();
	TFieldIterator<UProperty, CLASS_IsAUProperty> A(Wanted), B(Given);
	for (INT i = 0; Fits && i < Given->NumParms; ++i, ++A, ++B)
		Fits = FScriptType(*A).Accepts(FScriptType(*B), 1);
	if (!Fits)
		appThrowf(TEXT("'%s' mismatches delegate '%s'"), *Given->FriendlyName, *Wanted->FriendlyName);
	if ((Given->FunctionFlags & (FUNC_Native | FUNC_Final)) == (FUNC_Native | FUNC_Final))
		appThrowf(TEXT("Native final function '%s' cannot be assigned to a delegate"), *Given->FriendlyName);
	Value.Code.Op(EX_DelegateProperty);
	Value.Code.Name(Given->FriendlyName);
	Value.Type = FScriptType(TYPE_Delegate);
}

void FClassCompiler::CheckAccess(UFunction* Called)
{
	UClass* const Owner = Called->GetOwnerClass();
	if (Called->FunctionFlags & FUNC_Private && Owner != Class)
		appThrowf(TEXT("Can't access private function '%s' in '%s'"), Called->GetName(), Owner->GetName());
	if (!(Called->FunctionFlags & FUNC_Protected) || Class->IsChildOf(Owner))
		return;

	// A base class may call what it has itself.
	UFunction* const Own = Owner->IsChildOf(Class) ? Cast<UFunction>(FindField(Class, Called->GetName(), UFunction::StaticClass())) : NULL;
	if (!Own || (Own->FunctionFlags & FUNC_Private && Own->GetOwnerClass() != Class))
		appThrowf(TEXT("Can't access protected function '%s' in '%s'"), Called->GetName(), Owner->GetName());
}

void FClassCompiler::WriteCall(UFunction* Called, UBOOL IsForced, UBOOL IsGlobal, FScriptCode& Out)
{
	const UBOOL IsFinal = IsForced || Called->FunctionFlags & FUNC_Final;
	WriteLine(Out);
	if (IsFinal && Called->iNative)
	{
		if (Called->iNative >= 256)
			Out.Op(EX_ExtendedNative + Called->iNative / 256);
		Out.Op(Called->iNative % 256);
	}
	else if (Called->FunctionFlags & FUNC_Delegate)
	{
		Out.Op(IsForced ? EX_FinalDelegate : EX_DelegateFunction);
		Out.Object(FindField(CastChecked<UStruct>(Called->GetOuter()), *GetDelegateVariable(Called->GetName()), UProperty::StaticClass()));
		Out.Name(Called->GetFName());
		if (IsForced)
			Out.Object(Called);
	}
	else if (IsFinal)
	{
		Out.Op(EX_FinalFunction);
		Out.Object(Called);
	}
	else
	{
		Out.Op(IsGlobal ? EX_GlobalFunction : EX_VirtualFunction);
		Out.Name(Called->GetFName());
	}
}

void FClassCompiler::GenerateCall(FScriptNode* Tree, UFunction* Called, FScriptType& Begin, FScriptValue& Value, UBOOL IsStaticCall, UBOOL IsConcrete, UBOOL IsForced, UBOOL IsGlobal)
{
	const DWORD Flags = Called->FunctionFlags;
	const TCHAR* const Name = *Tree->Name;
	HasEffect = 1;
	CheckAccess(Called);
	if (Flags & FUNC_Latent && !IsStateCode())
		appThrowf(TEXT("'%s' is only allowed in the code of states"), Name);
	if (!(Flags & FUNC_Static))
	{
		if (!IsConcrete)
			appThrowf(TEXT("Can't call instance functions from within static functions"));
		if (IsStaticCall)
			appThrowf(TEXT("Function '%s' is not static"), Name);
	}
	if (Flags & FUNC_Iterator)
	{
		if (!WantsIterator)
			appThrowf(TEXT("'%s' is only allowed in 'foreach'"), Name);
		WantsIterator = 0;
	}

	std::vector<UProperty*> Parms;
	UProperty* Return = NULL;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Called); It && It->PropertyFlags & CPF_Parm; ++It)
		if (It->PropertyFlags & CPF_ReturnParm)
			Return = *It;
		else
			Parms.push_back(*It);
	INT Given = (INT)Tree->Parms.size();
	if (Given > (INT)Parms.size())
		appThrowf(TEXT("Call to '%s': Function only takes %i parameter(s)"), Name, (INT)Parms.size());
	while (Given > 0 && !Tree->Parms[Given - 1])
		--Given;

	// The objects of iterators are of the class that they look for.
	UObjectProperty* const Wanted = Parms.size() >= 2 ? Cast<UObjectProperty>(Parms[0]) : NULL;
	const UBOOL FindsClass = Flags & FUNC_Iterator && Wanted && Wanted->PropertyClass == UClass::StaticClass()
		&& Parms[1]->IsA(UObjectProperty::StaticClass());

	WriteCall(Called, IsForced, IsGlobal, Value.Code);
	FScriptValue First;
	for (INT i = 0; i < (INT)Parms.size(); ++i)
	{
		FScriptType Type(Parms[i], Parms[i]->PropertyFlags & CPF_OutParm ? USE_Change : USE_Read);
		if (i >= Given || !Tree->Parms[i])
		{
			if (!(Type.Flags & CPF_OptionalParm))
				appThrowf(TEXT("Call to '%s': missing or bad parameter %i"), Name, i + 1);
			if (i < Given)
				Value.Code.Op(EX_Nothing);
			continue;
		}
		if (i == 1 && FindsClass && First.IsConstant && First.Constant.Object)
			Type.Class = CastChecked<UClass>(First.Constant.Object);
		FScriptValue Parm;
		Generate(Tree->Parms[i], Type, *FString::Printf(TEXT("Call to '%s', parameter %i"), Name, i + 1), &Parm, Value.Code);
		if (i == 0)
			First = Parm;
	}
	Value.Code.Op(EX_EndFunctionParms);
	if (Flags & FUNC_Latent)
	{
		// The nothing in between is where the code goes on when the function is done.
		WriteMark(DI_PrevStackLatent, Value.Code);
		if (Build.Options.DebugInfo)
			Value.Code.Op(EX_Nothing);
		WriteMark(DI_NewStackLatent, Value.Code);
	}
	else
		WriteMark(DI_EFP, Value.Code);

	Value.Type = Return ? FScriptType(Return) : FScriptType();
	Value.Type.Flags &= ~CPF_OutParm;
	if (Return && !appStricmp(Name, TEXT("Spawn")) && First.Type.MetaClass)
		Value.Type.Class = First.Type.MetaClass;
	EffectResult = Return;
	if (Flags & FUNC_DebugOnly && !Build.Options.DebugInfo)
		Value.Code = FScriptCode();
}

/*-----------------------------------------------------------------------------
	Members and elements.
-----------------------------------------------------------------------------*/

void FClassCompiler::GenerateMember(FScriptNode* Tree, FScriptType& Begin, FScriptValue& Value)
{
	if (Value.Type.Dim == 0)
	{
		GenerateArrayCall(Tree, Value);
		return;
	}
	NoteLine(Tree);
	if (Value.Type.Dim != 1)
		appThrowf(TEXT("'%s' behind an array without an index"), *Tree->Name);
	if (Value.Type.Kind == TYPE_Struct)
	{
		UStruct* const Struct = Value.Type.Struct;
		UProperty* Member = NULL;
		const FName Name(*Tree->Name, FNAME_Find);
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Struct); It && !Member && Name != NAME_None; ++It)
			if (It->GetFName() == Name)
				Member = *It;
		if (!Member || Tree->IsCall || Tree->Qualifier != QUAL_None)
			appThrowf(TEXT("Unknown member '%s' in struct '%s'"), *Tree->Name, Struct->GetName());
		FScriptCode Code;
		if (Member->IsA(UBoolProperty::StaticClass()))
			Code.Op(EX_BoolVariable);
		Code.Op(EX_StructMember);
		Code.Object(Member);
		Code.Add(Value.Code);
		const DWORD Flags = Value.Type.Flags;
		Value.Code = Code;
		Value.Type = FScriptType(Member);
		Value.Type.Flags = Flags | (Value.Type.Flags & CPF_PropagateFromStruct);
		Value.Variable = Member;
		Value.IsConstant = 0;
		return;
	}
	if (Value.Type.Kind != TYPE_Object || !Value.Type.Class)
		appThrowf(TEXT("Unexpected '.%s' behind a value of type '%s'"), *Tree->Name, Value.Type.GetName());

	UClass* Scope = Value.Type.Class;
	Class->AddDependency(Scope, 0);
	UBOOL OnlyClass = 0;
	if (Scope == UClass::StaticClass())
	{
		UClass* const MetaClass = Value.Type.MetaClass;
		Class->AddDependency(MetaClass, 0);
		OnlyClass = Tree->Qualifier == QUAL_Default || Tree->Qualifier == QUAL_Static || Tree->Qualifier == QUAL_Const;
		if (OnlyClass)
			Scope = MetaClass;
	}
	FScriptValue Member;
	if (!GenerateField(Tree, Scope, Begin, Member, 0, !OnlyClass))
		appThrowf(TEXT("Unrecognized member '%s' in class '%s'"), *Tree->Name, Scope->GetName());
	if (!Member.Code.IsEmpty())
		WriteContext(OnlyClass ? EX_ClassContext : EX_Context, Value.Code, Member);
	Member.IsConstant = 0;
	Value = Member;
}

// What arrays that grow can do.
void FClassCompiler::GenerateArrayCall(FScriptNode* Tree, FScriptValue& Value)
{
	static const struct { const TCHAR* Name; INT Code; INT Numbers; } Calls[] =
	{
		{ TEXT("Insert"),		EX_DynArrayInsert,		2 },
		{ TEXT("Remove"),		EX_DynArrayRemove,		2 },
		{ TEXT("Shuffle"),		EX_DynArrayShuffle,		0 },
		{ TEXT("AppendArray"),	EX_DynArrayAppendArray,	0 },
	};
	NoteLine(Tree);
	const FScriptType ArrayType = Value.Type;
	const FScriptCode Array = Value.Code;
	const UBOOL IsPlain = Tree->Qualifier == QUAL_None;
	if (IsPlain && !Tree->IsCall && !appStricmp(*Tree->Name, TEXT("Length")))
	{
		// To ask for the length of a new array is no mistake, also if it is part of a structure.
		const FScriptNode* Root = Tree->A;
		while (Root->Kind == NODE_Member || Root->Kind == NODE_Element)
			Root = Root->A;
		for (std::map<UProperty*, FLocal>::iterator It = Locals.begin(); It != Locals.end(); ++It)
			if (Root->Kind == NODE_Field && !appStricmp(*Root->Name, It->first->GetName()))
				It->second.IsReadUnset = 0;
		Value = FScriptValue();
		Value.Code.Op(EX_DynArrayLength);
		Value.Code.Add(Array);
		Value.Type = FScriptType(TYPE_Int);
		Value.Type.Flags = CPF_OutParm;
		return;
	}
	for (INT i = 0; i < ARRAY_COUNT(Calls); ++i)
	{
		if (!IsPlain || !Tree->IsCall || appStricmp(*Tree->Name, Calls[i].Name))
			continue;
		const UBOOL TakesArray = Calls[i].Code == EX_DynArrayAppendArray;
		const FString Where = FString::Printf(TEXT("'%s(...)'"), Calls[i].Name);
		if ((INT)Tree->Parms.size() != Calls[i].Numbers + TakesArray)
			appThrowf(TEXT("%s takes %i parameter(s)"), *Where, Calls[i].Numbers + TakesArray);
		Value = FScriptValue();
		Value.Code.Op(Calls[i].Code);
		Value.Code.Add(Array);
		for (INT Parm = 0; Parm < (INT)Tree->Parms.size(); ++Parm)
			Generate(Tree->Parms[Parm], TakesArray ? ArrayType : FScriptType(TYPE_Int, USE_Look), *Where, NULL, Value.Code);
		WriteMark(DI_EFPOper, Value.Code);
		HasEffect = 1;
		EffectResult = NULL;
		return;
	}
	appThrowf(TEXT("Invalid property or function call on a dynamic array"));
}

void FClassCompiler::GenerateElement(FScriptNode* Tree, FScriptValue& Value)
{
	NoteLine(Tree);
	if (Value.Type.Kind == TYPE_None || Value.Type.Dim == 1)
		appThrowf(TEXT("There is an index behind something that is not an array"));
	FScriptCode Code;
	Code.Op(Value.Type.Dim ? EX_ArrayElement : EX_DynArrayElement);
	Generate(Tree->B, FScriptType(TYPE_Int, USE_Look), TEXT("array index"), NULL, Code);
	Code.Add(Value.Code);
	Value.Code = Code;
	Value.Type.Dim = 1;
}

/*-----------------------------------------------------------------------------
	Operators.
-----------------------------------------------------------------------------*/

static UBOOL HasOperandBehind(const FScriptNode* Tree)
{
	return Tree->Kind == NODE_Prefix || Tree->Kind == NODE_Binary;
}

// Choice is one whose condition ends with this expression, if it still looks for the condition.
void FClassCompiler::GenerateOperator(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value, FScriptNode** Choice)
{
	const UBOOL IsPrefix = Tree->Kind == NODE_Prefix;
	const TCHAR* const Name = *Tree->Name;
	const FOperator& Operator = *FindOperator(Tokens[Tree->First], IsPrefix);
	INT Count = 0;
	FScriptValue Operands[2];
	if (!IsPrefix)
		GenerateNode(Tree->A, Begin, Hint, Operands[Count++]);
	if (Tree->Kind != NODE_Postfix)
	{
		FScriptType Inner(TYPE_None, Operator.ChangesLeft ? USE_Change : Begin.Use);
		FScriptNode* const Right = IsPrefix ? Tree->A : Tree->B;
		const FScriptType RightHint = IsPrefix ? FScriptType() : Operands[0].Type;
		if (Choice && HasOperandBehind(Right))
			GenerateOperator(Right, Inner, RightHint, Operands[Count], Choice);
		else
			GenerateNode(Right, Inner, RightHint, Operands[Count]);
		if (Choice && *Choice && Operands[Count].Type.IsBool())
		{
			FinishChoice(*Choice, Inner, Operands[Count]);
			*Choice = NULL;
		}
		if (Operands[Count++].Type.Kind == TYPE_None)
			appThrowf(TEXT("Following '%s': Expression does not return a value"), Name);
	}
	if (Operands[0].Type.Kind == TYPE_None)
		appThrowf(TEXT("Bad or missing expression in front of '%s'"), Name);

	// The function whose parameters are nearest to these types.
	UFunction* Best = NULL;
	INT BestCost = COST_Impossible, Matches = 0;
	UBOOL IsPossible[2] = { 0, 0 };
	for (INT i = 0; i < (INT)Operator.Functions.size(); ++i)
	{
		UFunction* const Candidate = Operator.Functions[i];
		if (Candidate->NumParms - 1 != Count)
			continue;
		INT Cost = 0;
		TFieldIterator<UProperty, CLASS_IsAUProperty> Parm(Candidate);
		for (INT j = 0; j < Count; ++j, ++Parm)
		{
			const INT ParmCost = GetConversionCost(FScriptType(*Parm), Operands[j].Type);
			IsPossible[j] |= ParmCost != COST_Impossible;
			Cost = ::Max(Cost, ParmCost);
		}
		if (!Best || Cost < BestCost)
		{
			Best = Candidate;
			BestCost = Cost;
			Matches = 1;
		}
		else if (Cost == BestCost)
			++Matches;
	}

	FScriptCode Code;
	if (BestCost == COST_Impossible)
	{
		const UBOOL IsEqual = !appStrcmp(Name, TEXT("==")), IsUnequal = !appStrcmp(Name, TEXT("!="));
		if (Count == 2 && (IsEqual || IsUnequal) && Operands[0].Type.Kind == TYPE_Struct && Operands[1].Type.Kind == TYPE_Struct
			&& Operands[0].Type.Struct == Operands[1].Type.Struct)
		{
			Code.Op(IsEqual ? EX_StructCmpEq : EX_StructCmpNe);
			Code.Object(Operands[0].Type.Struct);
			Code.Add(Operands[0].Code);
			Code.Add(Operands[1].Code);
			Value.Code = Code;
			Value.Type = FScriptType(TYPE_Bool);
			return;
		}
		NoteLine(Tree);
		const TCHAR* const Side = Count == 1 || IsPossible[0] == IsPossible[1] ? TEXT("Types are") : IsPossible[0] ? TEXT("Right type is") : TEXT("Left type is");
		appThrowf(TEXT("%s incompatible with '%s'"), Side, Name);
	}
	if (Matches > 1)
		appThrowf(TEXT("Operator '%s': Can't resolve overload (%i matches of quality %i)"), Name, Matches, BestCost);

	WriteCall(Best, 1, 0, Code);
	UBOOL MaySkip = 0;
	TFieldIterator<UProperty, CLASS_IsAUProperty> Parm(Best);
	for (INT i = 0; i < Count; ++i, ++Parm)
	{
		const FScriptType Type(*Parm);
		if (Type.Flags & CPF_OutParm)
			HasEffect = 1;
		if (Type.Kind != Operands[i].Type.Kind)
			WriteConversion(Operands[i], FindConversion(Type, Operands[i].Type));

		// The right side only runs if the left one has not decided yet.
		MaySkip = Type.Flags & CPF_SkipParm;
		if (MaySkip)
		{
			Code.Op(EX_Skip);
			Code.Word(1 + Operands[i].Code.Num());
		}
		Code.Add(Operands[i].Code);
	}
	Code.Op(EX_EndFunctionParms);
	if (!MaySkip)
		WriteMark(DI_EFPOper, Code);
	EffectResult = Best->GetReturnProperty();
	Value.Code = Code;
	Value.Type = FScriptType(EffectResult);
	Value.Type.Flags &= ~CPF_OutParm;
}

// The condition is the nearest bool in front of '?', not all that stands there: "X < (A) ? B : C" compares X with B or C.
void FClassCompiler::GenerateChoice(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value)
{
	FScriptNode* Open = Tree;
	if (HasOperandBehind(Tree->A))
		GenerateOperator(Tree->A, Begin, Hint, Value, &Open);
	else
		GenerateNode(Tree->A, Begin, Hint, Value);
	if (Open)
		FinishChoice(Open, Begin, Value);
}

// Value is the condition before, and the choice after.
void FClassCompiler::FinishChoice(FScriptNode* Tree, const FScriptType& Hint, FScriptValue& Value)
{
	if (!Value.Type.IsBool())
		appThrowf(TEXT("The condition in front of '?' has to be a bool"));
	FScriptCode Code;
	Code.Op(EX_Conditional);
	Code.Add(Value.Code);
	FScriptValue Results[2];
	for (INT i = 0; i < 2; ++i)
	{
		FScriptType Inner(TYPE_None, USE_Look);
		GenerateNode(i ? Tree->C : Tree->B, Inner, Hint, Results[i]);
		if (Results[i].Type.Kind == TYPE_None)
			appThrowf(TEXT("conditional operator: Expression does not return a value"));
		Code.Word(Results[i].Code.Num());
		Code.Add(Results[i].Code);
	}
	if (Results[0].Type.Kind != Results[1].Type.Kind)
		appThrowf(TEXT("True/false result types in conditional operator must match. Apply an explicit conversion if necessary."));
	const UBOOL IsVariable = (Results[0].Type.Flags & Results[1].Type.Flags & CPF_OutParm) != 0;
	Value = FScriptValue();
	Value.Code = Code;
	Value.Type = Results[0].Type.Kind == TYPE_Object && !Results[0].Type.Class ? Results[1].Type : Results[0].Type;
	if (!IsVariable)
		Value.Type.Flags &= ~CPF_OutParm;
}
