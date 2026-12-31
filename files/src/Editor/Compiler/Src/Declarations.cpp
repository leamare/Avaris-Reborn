// The first pass over a class: makes its variables, functions, states and the rest, without their code.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

// A word in front of a declaration, and the flags that it switches.
struct FSpecifier
{
	const TCHAR*	Word;
	DWORD			Set, Clear;
};

template <INT Count> static const FSpecifier* FindSpecifier(const FSpecifier (&List)[Count], const FScriptToken& Token)
{
	for (INT i = 0; i < Count; ++i)
		if (Token.IsWord(List[i].Word))
			return &List[i];
	return NULL;
}

static const FSpecifier ClassSpecifiers[] =
{
	{ TEXT("abstract"),					CLASS_Abstract },
	{ TEXT("placeable"),				CLASS_Placeable },
	{ TEXT("notplaceable"),				0, CLASS_Placeable },
	{ TEXT("noexport"),					CLASS_NoExport },
	{ TEXT("editinlinenew"),			CLASS_EditInlineNew },
	{ TEXT("noteditinlinenew"),			0, CLASS_EditInlineNew },
	{ TEXT("collapsecategories"),		CLASS_CollapseCategories },
	{ TEXT("dontcollapsecategories"),	0, CLASS_CollapseCategories },
	{ TEXT("nativereplication"),		CLASS_NativeReplication },
	{ TEXT("perobjectconfig"),			CLASS_PerObjectConfig },
	{ TEXT("instanced"),				CLASS_AutoInstancedProps },
	{ TEXT("transient"),				CLASS_Transient },
	{ TEXT("safereplace"),				CLASS_SafeReplace },
	{ TEXT("deprecated"),				CLASS_Deprecated },
	{ TEXT("poolable"),					CLASS_Poolable },
	{ TEXT("precache"),					CLASS_AutoPrecache },
	{ TEXT("nativeskipautoload"),		CLASS_NativeSkipAutoLoad },
	{ TEXT("fulldefaults"),				CLASS_FullDefaults },
	{ TEXT("fulldefaultsbase"),			CLASS_FullDefaultsBase },
};

static const FSpecifier VariableSpecifiers[] =
{
	{ TEXT("const"),			CPF_Const },
	{ TEXT("config"),			CPF_Config },
	{ TEXT("globalconfig"),		CPF_GlobalConfig | CPF_Config },
	{ TEXT("localized"),		CPF_Localized },
	{ TEXT("travel"),			CPF_Travel },
	{ TEXT("input"),			CPF_Input },
	{ TEXT("transient"),		CPF_Transient },
	{ TEXT("native"),			CPF_Native },
	{ TEXT("intrinsic"),		CPF_Native },
	{ TEXT("noexport"),			CPF_NoExport },
	{ TEXT("export"),			CPF_ExportObject },
	{ TEXT("editconst"),		CPF_EditConst },
	{ TEXT("editconstarray"),	CPF_EditConstArray },
	{ TEXT("editinline"),		CPF_EditInline },
	{ TEXT("editinlineuse"),	CPF_EditInline | CPF_EditInlineUse },
	{ TEXT("editinlinenotify"),	CPF_EditInline | CPF_EditInlineNotify },
	{ TEXT("edfindable"),		CPF_EdFindable },
	{ TEXT("automated"),		(DWORD)(CPF_Automated | CPF_Edit | CPF_EditInline | CPF_EditInlineNotify) },
	{ TEXT("deprecated"),		CPF_Deprecated },
	{ TEXT("precache"),			CPF_AutoPrecache },
	{ TEXT("out"),				CPF_OutParm },
	{ TEXT("skip"),				CPF_SkipParm },
	{ TEXT("coerce"),			CPF_CoerceParm },
	{ TEXT("optional"),			CPF_OptionalParm },
};

static const FSpecifier FunctionSpecifiers[] =
{
	{ TEXT("function") },
	{ TEXT("event"),			FUNC_Event },
	{ TEXT("delegate"),			FUNC_Delegate },
	{ TEXT("operator"),			FUNC_Operator },
	{ TEXT("preoperator"),		FUNC_Operator | FUNC_PreOperator },
	{ TEXT("postoperator"),		FUNC_Operator },
	{ TEXT("native"),			FUNC_Native },
	{ TEXT("intrinsic"),		FUNC_Native },
	{ TEXT("final"),			FUNC_Final },
	{ TEXT("static"),			FUNC_Static },
	{ TEXT("simulated"),		FUNC_Simulated },
	{ TEXT("latent"),			FUNC_Latent },
	{ TEXT("iterator"),			FUNC_Iterator },
	{ TEXT("singular"),			FUNC_Singular },
	{ TEXT("exec"),				FUNC_Exec },
	{ TEXT("debugonly"),		FUNC_DebugOnly },
	{ TEXT("public"),			FUNC_Public },
	{ TEXT("protected"),		FUNC_Protected, FUNC_Public },
	{ TEXT("private"),			FUNC_Private, FUNC_Public },
};

/*-----------------------------------------------------------------------------
	Names.
-----------------------------------------------------------------------------*/

static UField* FindOwnField(UStruct* Owner, FName Name)
{
	for (UField* Field = Name != NAME_None ? Owner->Children : NULL; Field; Field = Field->Next)
		if (Field->GetFName() == Name)
			return Field;
	return NULL;
}

// In the structure, what it extends, and then the same for those that it lies in.
UField* FClassCompiler::FindField(UStruct* Scope, const TCHAR* Name, UClass* Kind)
{
	const FName Wanted(Name, FNAME_Find);
	if (Wanted == NAME_None)
		return NULL;
	for (; Scope; Scope = Cast<UStruct>(Scope->GetOuter()))
		for (TFieldIterator<UField> It(Scope); It; ++It)
			if (It->GetFName() == Wanted && (!Kind || It->IsA(Kind)))
				return *It;
	return NULL;
}

UClass* FClassCompiler::FindClass(const TCHAR* Name)
{
	return FindObject<UClass>(ANY_PACKAGE, Name);
}

UClass* FClassCompiler::ReadClassName(const TCHAR* What)
{
	FString Name = RequireWord(What);
	while (Match(TEXT(".")))
		Name = Name + TEXT(".") + RequireWord(What);
	UClass* const Found = FindClass(*Name);
	if (!Found)
		appThrowf(TEXT("There is no class %s"), *Name);
	return Found;
}

void FClassCompiler::CheckNewName(UStruct* Owner, const FString& Name, const TCHAR* What)
{
	if (FindOwnField(Owner, FName(*Name, FNAME_Find)))
		appThrowf(TEXT("%s: '%s' is defined already"), What, *Name);
}

// For names that hide one of a base class, or a variable of the object in a function.
void FClassCompiler::WarnAboutObscured(UStruct* Owner, const FString& NameText, UBOOL IsVariable)
{
	static const TCHAR* const Allowed[] =
		{ TEXT("VSize"), TEXT("Box"), TEXT("Matrix"), TEXT("Color"), TEXT("Range"), TEXT("Scale"), TEXT("NextScript") };
	const FName Name(*NameText, FNAME_Find);
	UBOOL IsAllowed = 0;
	for (INT i = 0; i < ARRAY_COUNT(Allowed); ++i)
		IsAllowed |= !appStricmp(*NameText, Allowed[i]);

	UStruct* Base = Owner->GetInheritanceSuper();
	UFunction* const OwnerFunction = Cast<UFunction>(Owner);
	if (IsVariable && OwnerFunction && !(OwnerFunction->FunctionFlags & (FUNC_Native | FUNC_Static)))
		Base = Owner->GetOwnerClass();
	for (; Base; Base = Base->GetInheritanceSuper())
		if (UField* const Field = FindOwnField(Base, Name))
			if (Build.Options.Strict || (!IsAllowed && !Field->IsA(UFunction::StaticClass())))
				Warn->Logf(NAME_Warning, TEXT("'%s' obscures %s '%s' defined in base class '%s'."),
					*Name, Field->GetClass()->GetName(), Field->GetName(), Base->GetName());
}

/*-----------------------------------------------------------------------------
	The class.
-----------------------------------------------------------------------------*/

void FClassCompiler::Declare()
{
	const INT NativeSize = Class->GetFlags() & RF_Native ? Class->GetPropertiesSize() : 0;
	UClass* const Super = Class->GetSuperClass();

	ErrorLine = 1;
	TokenizeScript(*Class->ScriptText->Text, Tokens, ErrorLine);
	Pos = 0;
	HasFunctions = 0;
	BodyStarts.clear();
	LocalLines.clear();

	Class->Script.Empty();
	Class->Defaults.Empty();
	Class->Dependencies.Empty();
	Class->PropertiesSize = 0;
	Class->ClassFlags &= ~CLASS_RecompilerClear;
	if (Super)
	{
		Class->ClassFlags |= Super->ClassFlags & CLASS_ScriptInherit;
		Class->ClassConfigName = Super->ClassConfigName;
		Class->HideCategories = Super->HideCategories;
		if (!Class->ClassWithin)
			Class->ClassWithin = Super->ClassWithin;
	}

	while (Peek().Kind == TOK_Directive || Peek().Is(TEXT(";")))
		if (Peek().Kind == TOK_Directive)
			SkipDirective();
		else
			Next();
	if (!MatchWord(TEXT("class")))
		appThrowf(TEXT("The script has to start with the class"));
	DeclareHeader();
	while (DeclareMember(Class)) {}
	if (Next().Kind != TOK_End)
		appThrowf(TEXT("Unexpected '%s'"), *Tokens[Pos - 1].Text);
	FinishClass(NativeSize);
}

void FClassCompiler::DeclareHeader()
{
	const FString Name = RequireWord(TEXT("the name of the class"));
	if (appIsDigit((*Name)[Name.Len() - 1]))
		Warn->Logf(NAME_Warning, TEXT("Class names shouldn't end in a digit"));
	if (appStricmp(*Name, Class->GetName()))
		appThrowf(TEXT("The class has to be called %s, not %s"), Class->GetName(), *Name);

	if (MatchWord(TEXT("extends")))
	{
		UClass* const Base = ReadClassName(TEXT("the class behind 'extends'"));
		if (!Class->GetSuperClass())
			Class->SuperField = Base;
		else if (Class->GetSuperClass() != Base)
			appThrowf(TEXT("%s has to extend %s, not %s"), Class->GetName(), Class->GetSuperClass()->GetPathName(), Base->GetPathName());
	}
	else if (Class->GetSuperClass())
		appThrowf(TEXT("Missing 'extends %s'"), Class->GetSuperClass()->GetName());
	UClass* const Super = Class->GetSuperClass();

	UClass* const SuperWithin = Super ? Super->ClassWithin : UObject::StaticClass();
	if (MatchWord(TEXT("within")))
	{
		UClass* const Within = ReadClassName(TEXT("the class behind 'within'"));
		if (Class->ClassWithin && Class->ClassWithin != UObject::StaticClass() && Class->ClassWithin != Within
			&& Class->ClassWithin != SuperWithin)
			appThrowf(TEXT("%s has to be within %s, not %s"), Class->GetName(), Class->ClassWithin->GetName(), Within->GetName());
		Class->ClassWithin = Within;
	}
	else
		Class->ClassWithin = SuperWithin;
	if (!Class->ClassWithin->IsChildOf(SuperWithin))
		appThrowf(TEXT("%s is within %s, so what extends it can't be within %s"), Super->GetName(), SuperWithin->GetName(), Class->ClassWithin->GetName());

	DeclareModifiers();
	if (Class->ClassFlags & CLASS_NoExport && !(Class->GetFlags() & RF_Native))
		appThrowf(TEXT("'noexport' is only for native classes"));
	Require(TEXT(";"), TEXT("the declaration of the class"));

	Class->Children = NULL;
	Class->Next = NULL;
	Class->ProbeMask = 0;
	Class->IgnoreMask = ~(QWORD)0;
	Class->StateFlags = 0;
	Class->LabelTableOffset = MAXWORD;
	Class->TextPos = Class->Line = INDEX_NONE;
	Class->NetFields.Empty();
	Class->ClearFlags(RF_Transient);

	Class->PackageImports.Empty();
	for (UClass* Base = Class; Base; Base = Base->GetSuperClass())
	{
		Class->PackageImports.AddUniqueItem(Base->GetOuter()->GetFName());
		for (INT i = 0; i < Base->PackageImports.Num(); ++i)
		{
			const FName Import = Base->PackageImports(i);
			Class->PackageImports.AddUniqueItem(Import);
		}
	}
	Class->AddDependency(Class, 1);
	if (Super)
	{
		Class->AddDependency(Super, 1);
		Class->SetPropertiesSize(Super->GetPropertiesSize());
		Class->Defaults = Super->Defaults;
	}
}

void FClassCompiler::DeclareModifiers()
{
	while (Peek().Kind == TOK_Word)
	{
		if (const FSpecifier* const Specifier = FindSpecifier(ClassSpecifiers, Peek()))
		{
			Next();
			Class->ClassFlags = (Class->ClassFlags | Specifier->Set) & ~Specifier->Clear;
		}
		else if (MatchWord(TEXT("native")) || MatchWord(TEXT("intrinsic")))
		{
			if (Class->GetSuperClass() && !(Class->GetSuperClass()->GetFlags() & RF_Native))
				appThrowf(TEXT("A native class can't extend one that is not native"));
			Class->SetFlags(RF_Native);
		}
		else if (MatchWord(TEXT("config")))
		{
			if (Match(TEXT("(")))
			{
				Class->ClassConfigName = FName(*RequireWord(TEXT("the name of the settings")));
				Require(TEXT(")"), TEXT("'config'"));
			}
		}
		else if (MatchWord(TEXT("dependson")))
		{
			// What to do about it was found out when the class was made.
			Require(TEXT("("), TEXT("'dependson'"));
			RequireWord(TEXT("the name of a class"));
			Require(TEXT(")"), TEXT("'dependson'"));
		}
		else if (Peek().IsWord(TEXT("hidecategories")) || Peek().IsWord(TEXT("showcategories")))
		{
			const UBOOL Hides = Next().IsWord(TEXT("hidecategories"));
			Require(TEXT("("), TEXT("the list of categories"));
			do
			{
				const FName Category(*RequireWord(TEXT("the name of a category")));
				if (Hides)
					Class->HideCategories.AddItem(Category);
				else
					Class->HideCategories.RemoveItem(Category);
			}
			while (Match(TEXT(",")));
			Require(TEXT(")"), TEXT("the list of categories"));
		}
		else
			appThrowf(TEXT("Unknown word '%s' in the declaration of the class"), *Next().Text);
	}
}

// Returns whether there was one. In a state everything else is code.
UBOOL FClassCompiler::DeclareMember(UState* Owner)
{
	const UBOOL InClass = Owner == Class;
	const FScriptToken& First = Peek();
	if (First.Kind == TOK_Directive)
	{
		SkipDirective();
		return 1;
	}
	if (Match(TEXT(";")))
		return 1;
	if (First.Kind != TOK_Word || Peek(1).Is(TEXT(".")) || Peek(1).Is(TEXT(":")))
		return 0;

	// Several words can stand in front of "state", and one of them also in front of functions.
	INT Words = 0;
	while (Peek(Words).IsWord(TEXT("auto")) || Peek(Words).IsWord(TEXT("simulated")))
		++Words;
	const UBOOL IsState = Peek(Words).IsWord(TEXT("state"));
	const UBOOL IsVariable = First.IsWord(TEXT("var"));
	if (InClass && IsState)
	{
		DeclareState();
		HasFunctions = 1;
	}
	else if (FindSpecifier(FunctionSpecifiers, First))
	{
		DeclareFunction(Owner);
		HasFunctions |= InClass;
	}
	else if (MatchWord(TEXT("ignores")))
	{
		DeclareIgnores(Owner);
		Require(TEXT(";"), TEXT("'ignores'"));
	}
	else if (MatchWord(TEXT("const")))
	{
		DeclareConst(Class);
		Require(TEXT(";"), TEXT("'const'"));
	}
	else if (!InClass)
		return 0;
	else if (IsVariable || First.IsWord(TEXT("enum")) || First.IsWord(TEXT("struct")) || First.IsWord(TEXT("import")))
	{
		Next();
		if (HasFunctions)
			appThrowf(TEXT("'%s' has to stand in front of all functions and states"), *First.Text);
		if (IsVariable)
			DeclareVariables(Class, 0);
		else if (First.IsWord(TEXT("enum")))
			DeclareEnum(Class);
		else if (First.IsWord(TEXT("struct")))
			DeclareStruct(Class);
		else if (MatchWord(TEXT("package")))
			Class->PackageImports.AddUniqueItem(FName(*RequireWord(TEXT("the name of a package"))));
		else if (MatchWord(TEXT("enum")))
		{
			const FString Name = RequireWord(TEXT("the name of an enumeration"));
			if (!MatchWord(TEXT("from")))
				appThrowf(TEXT("Missing 'from' behind 'import enum %s'"), *Name);
			const FString Package = RequireWord(TEXT("the name of a package"));
			UPackage* const From = FindObject<UPackage>(NULL, *Package);
			if (!From)
				appThrowf(TEXT("There is no package %s"), *Package);
			new(From, *Name) UEnum(NULL);
		}
		else
			appThrowf(TEXT("Missing 'enum' or 'package' behind 'import'"));
		Require(TEXT(";"), TEXT("a declaration"));
	}
	else if (MatchWord(TEXT("replication")))
		DeclareReplication();
	else if (First.IsWord(TEXT("local")))
		appThrowf(TEXT("'local' is only allowed in functions"));
	else
		return 0;
	return 1;
}

// Only finds the place. The conditions need all variables and functions.
void FClassCompiler::DeclareReplication()
{
	Require(TEXT("{"), TEXT("'replication'"));
	Class->TextPos = Tokens[Pos - 1].End;
	Class->Line = Tokens[Pos - 1].Line;
	BodyStarts[Class] = Pos;
	SkipBlock(TEXT("'replication'"));
}

void FClassCompiler::FinishStruct(UStruct* Struct, INT TextPos, INT Line)
{
	Struct->TextPos = TextPos;
	Struct->Line = Line;
	FArchive Archive;
	Struct->Link(Archive, 1);
}

// The events that have a number: a state only gets those that it has code for.
static void FindProbes(UState* State)
{
	for (TFieldIterator<UFunction, CLASS_IsAUFunction> It(State); It; ++It)
	{
		const INT Index = It->GetFName().GetIndex();
		if (Index >= NAME_PROBEMIN && Index < NAME_PROBEMAX && It->FunctionFlags & FUNC_Defined)
			State->ProbeMask |= (QWORD)1 << (Index - NAME_PROBEMIN);
	}
}

static void FindParameterSizes(UStruct* Owner)
{
	for (UField* Field = Owner->Children; Field; Field = Field->Next)
		if (UFunction* const Function = Cast<UFunction>(Field))
		{
			Function->ParmsSize = 0;
			for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Function); It; ++It)
			{
				if (It->PropertyFlags & CPF_Parm)
					Function->ParmsSize = It->Offset + It->GetSize();
				if (It->PropertyFlags & CPF_ReturnParm)
					Function->ReturnValueOffset = It->Offset;
			}
		}
		else if (UState* const State = Cast<UState>(Field))
		{
			FindProbes(State);
			FindParameterSizes(State);
		}
}

void FClassCompiler::FinishClass(INT NativeSize)
{
	FArchive Archive;
	Class->Link(Archive, 1);
	if (Class->GetPropertiesSize() > Class->Defaults.Num())
		Class->Defaults.AddZeroed(Class->GetPropertiesSize() - Class->Defaults.Num());
	FindProbes(Class);
	FindParameterSizes(Class);

	if (NativeSize && NativeSize != Align(Class->GetPropertiesSize(), 4))
		Warn->Logf(NAME_Warning, TEXT("Native class %s size mismatch (script %i, C++ %i)"), Class->GetName(), Class->GetPropertiesSize(), NativeSize);
	for (UField* Field = Class->Children; Field; Field = Field->Next)
		if (UProperty* const Property = Cast<UProperty>(Field))
		{
			if (Property->IsLocalized())
				Class->ClassFlags |= CLASS_Localized;
			if (Property->PropertyFlags & CPF_Config)
				Class->ClassFlags |= CLASS_Config;
		}

	// Objects without an automatic state start in the class itself.
	UBOOL HasAutoState = 0;
	for (TFieldIterator<UState, CLASS_IsAUState> It(Class); It; ++It)
		HasAutoState |= (It->StateFlags & STATE_Auto) != 0;
	if (!HasAutoState)
		Class->StateFlags |= STATE_Auto;

	Class->Dependencies.Shrink();
	Class->PackageImports.Shrink();
	Class->Defaults.Shrink();
	Class->GetDefaultObject()->InitClassDefaultObject(Class, 1);
}

/*-----------------------------------------------------------------------------
	Variables.
-----------------------------------------------------------------------------*/

DWORD FClassCompiler::ReadTypeFlags(DWORD& ObjectFlags)
{
	DWORD Flags = 0;
	ObjectFlags = RF_Public;
	for (;;)
		if (const FSpecifier* const Specifier = FindSpecifier(VariableSpecifiers, Peek()))
		{
			Next();
			Flags |= Specifier->Set;
		}
		else if (MatchWord(TEXT("private")))
			ObjectFlags = (ObjectFlags & ~(RF_Public | RF_Protected)) | RF_Final;
		else if (MatchWord(TEXT("protected")))
			ObjectFlags |= RF_Protected;		// Public as well, other packages have classes that extend this one.
		else if (MatchWord(TEXT("public")))
			ObjectFlags |= RF_Public;
		else
			return Flags;
}

FScriptType FClassCompiler::ReadType(UStruct* Scope, DWORD& ObjectFlags, DWORD Forbidden, const TCHAR* What)
{
	static const struct { const TCHAR* Word; EScriptType Kind; } Simple[] =
	{
		{ TEXT("byte"), TYPE_Byte }, { TEXT("int"), TYPE_Int }, { TEXT("bool"), TYPE_Bool }, { TEXT("float"), TYPE_Float },
		{ TEXT("name"), TYPE_Name }, { TEXT("string"), TYPE_Text }, { TEXT("button"), TYPE_Text },
	};
	const DWORD Flags = ReadTypeFlags(ObjectFlags);
	FScriptType Type;
	const FString Name = RequireWord(*FString::Printf(TEXT("the type of %s"), What));
	for (INT i = 0; i < ARRAY_COUNT(Simple); ++i)
		if (!appStricmp(*Name, Simple[i].Word))
			Type = FScriptType(Simple[i].Kind);

	UField* Field = NULL;
	if (Type.Kind == TYPE_Text)
	{
		if (!appStricmp(*Name, TEXT("button")))
			Type.Flags |= CPF_Button;
		if (Match(TEXT("[")))
		{
			RequireInt(TEXT("length of the string"));
			Require(TEXT("]"), TEXT("the length of a string"));
			Warn->Logf(NAME_Warning, TEXT("String sizes are now obsolete; all strings are dynamically sized"));
		}
	}
	else if (Type.Kind != TYPE_None)
		;
	else if (!appStricmp(*Name, TEXT("enum")))
		Field = DeclareEnum(Scope);
	else if (!appStricmp(*Name, TEXT("struct")))
		Field = DeclareStruct(Scope);
	else if (!appStricmp(*Name, TEXT("array")))
	{
		DWORD InnerFlags;
		Require(TEXT("<"), TEXT("'array'"));
		Type = ReadType(Scope, InnerFlags, Forbidden, TEXT("the items of an array"));
		if (Type.Dim == 0)
			appThrowf(TEXT("An array can't hold arrays"));
		Type.Dim = 0;
		Require(TEXT(">"), TEXT("'array'"));
		if (Type.Kind == TYPE_Struct && Flags & CPF_Localized)
			Warn->Logf(NAME_Warning, TEXT("'localized': Has no effect on arrays of type 'struct'"));
	}
	else if (UClass* const Found = FindClass(*Name))
	{
		Type = FScriptType::Object(Found);
		if (Found == UClass::StaticClass())
		{
			Type.MetaClass = UObject::StaticClass();
			if (Match(TEXT("<")))
			{
				const FString Limit = RequireWord(TEXT("the name of a class"));
				Type.MetaClass = FindClass(*Limit);
				if (!Type.MetaClass)
					appThrowf(TEXT("There is no class %s"), *Limit);
				Require(TEXT(">"), TEXT("'class'"));
			}
		}
		if (Match(TEXT(".")))
		{
			// Something that another class declares.
			const FString Member = RequireWord(TEXT("the name of a type"));
			Build.Need(Found);
			Field = FindField(Found, *Member);
			if (!Field || (Field->GetClass() != UEnum::StaticClass() && Field->GetClass() != UStruct::StaticClass()))
				appThrowf(TEXT("%s has no type '%s'"), Found->GetName(), *Member);
		}
	}
	else
		Field = FindField(Scope, *Name);

	if (Field)
	{
		if (Field->GetClass() == UEnum::StaticClass())
			Type = FScriptType::Enumeration((UEnum*)Field);
		else if (Field->GetClass() == UStruct::StaticClass())
		{
			for (const UObject* Outer = Scope; Outer; Outer = Outer->GetOuter())
				if (Outer == Field)
					appThrowf(TEXT("The structure %s can't contain itself"), Field->GetName());
			Type = FScriptType::Structure((UStruct*)Field);
			if (Flags & CPF_Localized)
				Warn->Logf(NAME_Warning, TEXT("'localized': Has no effect on variables of type 'struct'"));
		}
	}
	if (Type.Kind == TYPE_None)
		appThrowf(TEXT("Unknown type '%s' of %s"), *Name, What);
	Type.Flags |= Flags;
	if (Type.Flags & Forbidden)
		appThrowf(TEXT("A word in front of the type is not allowed for %s"), What);
	return Type;
}

FString FClassCompiler::ReadName(UStruct* Scope, FScriptType& Type, const TCHAR* What)
{
	const FString Name = RequireWord(*FString::Printf(TEXT("the name of %s"), What));
	if (Match(TEXT("[")))
	{
		if (Type.Kind == TYPE_Bool)
			appThrowf(TEXT("There are no arrays of bools"));
		if (!Peek().Is(TEXT("]")))
		{
			FScriptConstant Size;
			if (Peek().Kind == TOK_Word)
			{
				const FString ConstName = Next().Text;
				UConst* const Const = (UConst*)FindField(Scope, *ConstName, UConst::StaticClass());
				if (!Const || !ReadConstantText(Const->Value, FScriptType(TYPE_Int), Size))
					appThrowf(TEXT("'%s' is no constant for the size of %s"), *ConstName, *Name);
			}
			else
				ReadNumber(Size);
			if (!Size.GetInt(Type.Dim))
				appThrowf(TEXT("Missing size of the array %s"), *Name);
			if (Type.Dim <= 1 || Type.Dim > MAX_ARRAY_SIZE)
				appThrowf(TEXT("The array %s can't have a size of %i"), *Name, Type.Dim);
		}
		Require(TEXT("]"), TEXT("the size of an array"));
	}
	else if (Peek().Is(TEXT("(")))
		appThrowf(TEXT("The size of an array has to be in [ and ]"));
	while (Peek().Kind == TOK_Text)		// A remark for the editor.
		Next();
	return Name;
}

UProperty* FClassCompiler::AddVariable(UStruct* Owner, const FString& Name, const FScriptType& Type, DWORD ObjectFlags, const TCHAR* What, FName Category)
{
	CheckNewName(Owner, Name, What);
	WarnAboutObscured(Owner, Name, 1);
	UProperty* const Property = NewProperty(Owner, FName(*Name), ObjectFlags, Type, Category);
	AppendProperty(Owner, Property);
	return Property;
}

// What follows "var" or "local". Owner is the class, a structure or a function.
void FClassCompiler::DeclareVariables(UStruct* Owner, UBOOL IsLocal)
{
	const TCHAR* const What = IsLocal ? TEXT("a local variable") : TEXT("a variable");
	FName Category = NAME_None;
	DWORD EditFlags = 0;
	if (!IsLocal && Match(TEXT("(")))
	{
		EditFlags = CPF_Edit;
		Category = Peek().Kind == TOK_Word ? FName(*Next().Text) : Owner->GetFName();
		Require(TEXT(")"), TEXT("the category"));
	}
	DWORD ObjectFlags;
	FScriptType Type = ReadType(Owner, ObjectFlags, IsLocal ? ~0u : (DWORD)CPF_ParmFlags, What);
	Type.Flags |= EditFlags;
	if (Type.Flags & CPF_Edit && Category == NAME_None && Owner == Class)
		Category = Class->GetFName();
	do
	{
		FScriptType OwnType = Type;
		const FString Name = ReadName(Owner, OwnType, What);
		UProperty* const Property = AddVariable(Owner, Name, OwnType, ObjectFlags, What, Category);
		if (IsLocal)
			LocalLines[Property] = ErrorLine;
	}
	while (Match(TEXT(",")));
}

/*-----------------------------------------------------------------------------
	Enumerations, structures and constants.
-----------------------------------------------------------------------------*/

static void PrependField(UStruct* Owner, UField* Field)
{
	Field->Next = Owner->Children;
	Owner->Children = Field;
}

UEnum* FClassCompiler::DeclareEnum(UStruct* Owner)
{
	if (Owner->IsA(UFunction::StaticClass()))
		appThrowf(TEXT("A function can't declare an enumeration"));
	const FString Name = RequireWord(TEXT("the name of the enumeration"));
	CheckNewName(Owner, Name, TEXT("enum"));
	WarnAboutObscured(Owner, Name);
	Require(TEXT("{"), TEXT("'enum'"));
	UEnum* const Enum = new(Owner, *Name, RF_Public) UEnum(NULL);
	PrependField(Owner, Enum);
	while (Peek().Kind == TOK_Word)
	{
		const FName Tag(*Next().Text);
		if (Enum->Names.FindItemIndex(Tag) != INDEX_NONE)
			appThrowf(TEXT("%s has '%s' twice"), *Name, *Tag);
		if (Enum->Names.AddItem(Tag) >= 255)
			appThrowf(TEXT("%s has more than 255 values"), *Name);
		if (!Match(TEXT(",")))
			break;
	}
	if (!Enum->Names.Num())
		appThrowf(TEXT("%s has no values"), *Name);
	Require(TEXT("}"), TEXT("'enum'"));
	return Enum;
}

UStruct* FClassCompiler::DeclareStruct(UStruct* Owner)
{
	static const FSpecifier Specifiers[] =
		{ { TEXT("native"), STRUCT_Native }, { TEXT("export"), STRUCT_Export }, { TEXT("transient"), STRUCT_Transient } };
	if (Owner->IsA(UFunction::StaticClass()))
		appThrowf(TEXT("A function can't declare a structure"));
	DWORD Flags = 0;
	while (const FSpecifier* const Specifier = FindSpecifier(Specifiers, Peek()))
	{
		Next();
		Flags |= Specifier->Set;
	}
	const FString Name = RequireWord(TEXT("the name of the structure"));
	CheckNewName(Owner, Name, TEXT("struct"));
	WarnAboutObscured(Owner, Name);

	UStruct* Base = NULL;
	if (MatchWord(TEXT("extends")))
	{
		FString BaseName = RequireWord(TEXT("the structure behind 'extends'"));
		UStruct* Scope = Owner;
		if (Match(TEXT(".")))
		{
			UClass* const Other = FindClass(*BaseName);
			if (!Other)
				appThrowf(TEXT("There is no class %s"), *BaseName);
			Build.Need(Other);
			Scope = Other;
			BaseName = RequireWord(TEXT("the structure behind 'extends'"));
		}
		Base = (UStruct*)FindField(Scope, *BaseName, UStruct::StaticClass());
		if (!Base || Base->GetClass() != UStruct::StaticClass())
			appThrowf(TEXT("There is no structure '%s'"), *BaseName);
	}

	UStruct* const Struct = new(Owner, *Name, RF_Public) UStruct(Base);
	PrependField(Owner, Struct);
	Struct->StructFlags |= Flags;
	Require(TEXT("{"), TEXT("'struct'"));
	while (!Match(TEXT("}")))
	{
		if (MatchWord(TEXT("var")))
			DeclareVariables(Struct, 0);
		else if (MatchWord(TEXT("struct")))
			DeclareStruct(Struct);
		else if (MatchWord(TEXT("const")))
			DeclareConst(Struct);
		else
			appThrowf(TEXT("Missing 'var' in the structure before '%s'"), *Next().Text);
		Require(TEXT(";"), TEXT("'struct'"));
	}
	FArchive Archive;
	Struct->Link(Archive, 1);
	return Struct;
}

void FClassCompiler::DeclareConst(UStruct* Owner)
{
	const FString Name = RequireWord(TEXT("the name of the constant"));
	CheckNewName(Owner, Name, TEXT("const"));
	WarnAboutObscured(Owner, Name);
	Require(TEXT("="), TEXT("'const'"));

	FString Value;
	if (MatchWord(TEXT("sizeof")))
	{
		Require(TEXT("("), TEXT("'sizeof'"));
		const FString ClassName = RequireWord(TEXT("the name of a class"));
		UClass* const Of = FindClass(*ClassName);
		if (!Of)
			appThrowf(TEXT("There is no class %s"), *ClassName);
		Require(TEXT(")"), TEXT("'sizeof'"));
		Value = FString::Printf(TEXT("%i"), Of->GetPropertiesSize());
	}
	else
	{
		const INT Start = Peek().Start;
		FScriptConstant Constant;
		if (!ReadConstant(Constant))
			appThrowf(TEXT("The value of %s is no constant"), *Name);
		Value = Class->ScriptText->Text.Mid(Start, Tokens[Pos - 1].End - Start);
	}
	PrependField(Owner, new(Owner, *Name) UConst(NULL, *Value));
}

/*-----------------------------------------------------------------------------
	Functions.
-----------------------------------------------------------------------------*/

// Operators with the same sign need different names: that of the sign and those of all parameters.
static FString GetOperatorName(const FString& Sign, const std::vector<FScriptType>& Types, UBOOL IsPrefix)
{
	static const struct { TCHAR Char; const TCHAR* Name; } Names[] =
	{
		{ '!', TEXT("Not") }, { '"', TEXT("DoubleQuote") }, { '#', TEXT("Pound") }, { '$', TEXT("Concat") }, { '%', TEXT("Percent") },
		{ '&', TEXT("And") }, { '\'', TEXT("SingleQuote") }, { '(', TEXT("OpenParen") }, { ')', TEXT("CloseParen") },
		{ '*', TEXT("Multiply") }, { '+', TEXT("Add") }, { ',', TEXT("Comma") }, { '-', TEXT("Subtract") }, { '.', TEXT("Dot") },
		{ '/', TEXT("Divide") }, { ':', TEXT("Colon") }, { ';', TEXT("Semicolon") }, { '<', TEXT("Less") }, { '=', TEXT("Equal") },
		{ '>', TEXT("Greater") }, { '?', TEXT("Question") }, { '@', TEXT("At") }, { '[', TEXT("OpenBracket") }, { '\\', TEXT("Backslash") },
		{ ']', TEXT("CloseBracket") }, { '^', TEXT("Xor") }, { '`', TEXT("Not") }, { '{', TEXT("OpenBrace") }, { '|', TEXT("Or") },
		{ '}', TEXT("CloseBrace") }, { '~', TEXT("Complement") },
	};
	FString Result;
	for (const TCHAR* Char = *Sign; *Char; ++Char)
	{
		const TCHAR Letter[2] = { *Char, 0 };
		const TCHAR* Name = Letter;
		for (INT i = 0; i < ARRAY_COUNT(Names); ++i)
			if (Names[i].Char == *Char)
				Name = Names[i].Name;
		Result += Name;
	}
	if (!Types.empty())
	{
		Result += IsPrefix ? TEXT("_Pre") : TEXT("_");
		for (size_t i = 0; i < Types.size(); ++i)
			Result += Types[i].GetName();
	}
	return Result.Left(NAME_SIZE - 1);
}

std::vector<FClassCompiler::FParameter> FClassCompiler::ReadDeclaredParameters(UState* Owner)
{
	std::vector<FParameter> Parms;
	UBOOL HasOptional = 0;
	Require(TEXT("("), TEXT("the declaration of a function"));
	if (Match(TEXT(")")))
		return Parms;
	do
	{
		FParameter Parm;
		Parm.Type = ReadType(Owner, Parm.ObjectFlags, ~(CPF_ParmFlags | CPF_Const), TEXT("a parameter"));
		Parm.Name = ReadName(Owner, Parm.Type, TEXT("a parameter"));
		Parm.Type.Flags |= CPF_Parm;
		if (Parm.Type.Kind == TYPE_Bool && Parm.Type.Flags & CPF_OutParm)
			appThrowf(TEXT("A bool can't be an 'out' parameter"));
		if (Match(TEXT("=")))
			Parm.Type.Flags |= CPF_OptionalParm;
		if (HasOptional && !(Parm.Type.Flags & CPF_OptionalParm))
			appThrowf(TEXT("All parameters behind an optional one have to be optional"));
		HasOptional = (Parm.Type.Flags & CPF_OptionalParm) != 0;
		Parms.push_back(Parm);
	}
	while (Match(TEXT(",")));
	Require(TEXT(")"), TEXT("the parameters of a function"));
	return Parms;
}

void FClassCompiler::DeclareParameters(UFunction* NewFunction, const std::vector<FParameter>& Parms, UBOOL IsOperator)
{
	for (size_t i = 0; i < Parms.size(); ++i)
	{
		const FScriptType& Type = Parms[i].Type;
		if (IsOperator && Type.Flags & CPF_Const)
			appThrowf(TEXT("The parameters of operators can't be 'const'"));
		if (Type.Flags & CPF_SkipParm && !(IsOperator && i == 1 && NewFunction->FunctionFlags & FUNC_Native))
			appThrowf(TEXT("Only the second parameter of a native operator can be 'skip'"));
		if (Type.Flags & CPF_OutParm && !(Type.Flags & CPF_ReturnParm))
			NewFunction->FunctionFlags |= FUNC_HasOutParms;
		AddVariable(NewFunction, Parms[i].Name, Type, Parms[i].ObjectFlags, TEXT("a parameter"), NAME_None);
		++NewFunction->NumParms;
	}
}

static UFunction* AddFunction(UState* Owner, FName Name, DWORD Flags)
{
	for (UField* Field = Owner->Children; Field; Field = Field->Next)
		if (Field->GetFName() == Name && (Field->IsA(UFunction::StaticClass()) || Field->IsA(UState::StaticClass())))
			appThrowf(TEXT("'%s' conflicts with '%s'"), *Name, Field->GetFullName());
	UFunction* const Function = new(Owner, Name, RF_Public) UFunction(NULL);
	Function->FunctionFlags |= Flags;
	Function->RepOffset = MAXWORD;
	Function->ReturnValueOffset = MAXWORD;
	Function->FriendlyName = Name;
	PrependField(Owner, Function);
	return Function;
}

void FClassCompiler::DeclareFunction(UState* Owner)
{
	const TCHAR* Kind = NULL;
	DWORD Flags = FUNC_Public;
	INT Precedence = 0, NativeNumber = 0, Operands = 0;
	while (const FSpecifier* const Specifier = FindSpecifier(FunctionSpecifiers, Peek()))
	{
		Next();
		Flags = (Flags & ~Specifier->Clear) | Specifier->Set;
		if (Specifier->Set & (FUNC_Event | FUNC_Delegate | FUNC_Operator) || !Specifier->Set)
			Kind = Specifier->Word;
		if (Specifier->Set & FUNC_Operator)
		{
			Operands = !appStricmp(Kind, TEXT("operator")) ? 2 : 1;
			if (Operands == 2)
			{
				Require(TEXT("("), TEXT("'operator'"));
				Precedence = RequireInt(TEXT("precedence of the operator"));
				if (Precedence < 0 || Precedence > 255)
					appThrowf(TEXT("The precedence of an operator has to be from 0 to 255"));
				Require(TEXT(")"), TEXT("the precedence of an operator"));
			}
		}
		else if (Specifier->Set & FUNC_Native && Match(TEXT("(")))
		{
			NativeNumber = RequireInt(TEXT("number of the native function"));
			Require(TEXT(")"), TEXT("the number of a native function"));
		}
	}
	if (!Kind)
		appThrowf(TEXT("Missing 'function' before '%s'"), *Next().Text);
	if (Flags & FUNC_Static && Owner != Class)
		appThrowf(TEXT("A state can't have static functions"));
	if (Flags & FUNC_Native)
	{
		if (NativeNumber && !(Flags & FUNC_Final))
			appThrowf(TEXT("A native function with a number has to be 'final'"));
	}
	else if (Flags & (FUNC_Latent | FUNC_Iterator))
		appThrowf(TEXT("Only native functions can be 'latent' or 'iterator'"));

	// There is a type if the first word is not the name.
	FParameter Result;
	const UBOOL HasResult = Peek().Kind == TOK_Word && !Peek(1).Is(TEXT("("));
	if (HasResult)
	{
		Result.Name = TEXT("ReturnValue");
		Result.Type = ReadType(Owner, Result.ObjectFlags, ~0u, TEXT("the result"));
		Result.Type.Flags |= CPF_Parm | CPF_OutParm | CPF_ReturnParm;
	}
	const INT NameToken = Pos;
	const FString Name = Peek().Kind == TOK_Symbol && Flags & FUNC_Operator ? Next().Text
		: RequireWord(*FString::Printf(TEXT("the name of the %s"), Kind));
	std::vector<FParameter> Parms = ReadDeclaredParameters(Owner);
	std::vector<FScriptType> Types;
	for (size_t i = 0; i < Parms.size(); ++i)
		Types.push_back(Parms[i].Type);

	const FString FullName = Flags & FUNC_Operator ? GetOperatorName(Name, Types, Flags & FUNC_PreOperator) : Name;
	UFunction* const NewFunction = AddFunction(Owner, FName(*FullName), Flags);
	NewFunction->OperPrecedence = Precedence;
	NewFunction->iNative = NativeNumber;
	NewFunction->FriendlyName = FName(*Name);
	if (HasResult)
		Parms.push_back(Result);
	DeclareParameters(NewFunction, Parms, Flags & FUNC_Operator);
	if (Flags & FUNC_Operator)
	{
		if (!HasResult)
			appThrowf(TEXT("An operator needs a result"));
		if (NewFunction->NumParms != Operands + 1)
			appThrowf(TEXT("%s has to have %i parameters"), Kind, Operands);
		if (!(Flags & FUNC_Final))
			appThrowf(TEXT("An operator has to be 'final'"));
	}
	if (Flags & FUNC_Delegate)
	{
		FScriptType Type(TYPE_Delegate);
		Type.Function = NewFunction;
		AppendProperty(Owner, NewProperty(Owner, GetDelegateVariable(*NewFunction->FriendlyName), RF_Public, Type, NAME_None));
	}

	// Empty braces are like none.
	const UBOOL HasBody = !Peek().Is(TEXT(";"));
	if (HasBody)
	{
		Require(TEXT("{"), *FString::Printf(TEXT("the %s %s"), Kind, *Name));
		if (!Peek().Is(TEXT("}")))
		{
			NewFunction->FunctionFlags |= FUNC_Defined;
			if (Flags & FUNC_Native)
				appThrowf(TEXT("A native function can't have code"));
		}
	}
	FindOverridden(NewFunction, Owner, NameToken, Kind);
	NewFunction->Bind();
	if (NewFunction->FunctionFlags & FUNC_Defined)
	{
		for (;;)
			if (MatchWord(TEXT("local")))
			{
				DeclareVariables(NewFunction, 1);
				Require(TEXT(";"), TEXT("'local'"));
			}
			else if (Peek().IsWord(TEXT("const")) && !Peek(1).Is(TEXT(".")))
			{
				Next();
				DeclareConst(Class);
				Require(TEXT(";"), TEXT("'const'"));
			}
			else if (Peek().Kind == TOK_Directive)
				SkipDirective();
			else if (!Match(TEXT(";")))
				break;
		FinishStruct(NewFunction, Peek().Start, Peek().Line);
		BodyStarts[NewFunction] = Pos;
		SkipBlock(*FString::Printf(TEXT("the %s %s"), Kind, *Name));
	}
	else if (HasBody)
	{
		Next();
		FinishStruct(NewFunction, Tokens[Pos - 1].End, Tokens[Pos - 1].Line);
	}
	else
	{
		FinishStruct(NewFunction, Peek().Start, Peek().Line);
		Next();
	}
}

static UBOOL HasSameTypes(UFunction* A, UFunction* B, UBOOL& DiffersInResult)
{
	TFieldIterator<UProperty, CLASS_IsAUProperty> ItA(A), ItB(B);
	for (INT i = 0; i < A->NumParms; ++i, ++ItA, ++ItB)
		if (!FScriptType(*ItA).Accepts(FScriptType(*ItB), 1))
		{
			DiffersInResult = (ItA->PropertyFlags & CPF_ReturnParm) != 0;
			return 0;
		}
	return 1;
}

// Finds the function that this one replaces, in the state and then in the class, and checks whether it may do that.
void FClassCompiler::FindOverridden(UFunction* NewFunction, UState* Owner, INT NameToken, const TCHAR* Kind)
{
	const TCHAR* const Name = *NewFunction->FriendlyName;
	const DWORD OperatorFlags = FUNC_Operator | FUNC_PreOperator;
	for (UState* Scope = Owner; Scope; Scope = Scope == Class ? NULL : Class)
		for (TFieldIterator<UFunction, CLASS_IsAUFunction> It(Scope); It; ++It)
		{
			UFunction* const Old = *It;
			if (Old == NewFunction || Old->GetFName() != NewFunction->GetFName())
				continue;
			if (Old->FunctionFlags & FUNC_Private)
				return;
			if ((Old->FunctionFlags ^ NewFunction->FunctionFlags) & OperatorFlags)
				continue;

			if (Old->NumParms != NewFunction->NumParms || !Old->GetReturnProperty() != !NewFunction->GetReturnProperty())
				appThrowf(TEXT("The %s %s has other parameters in %s"), Kind, Name, Old->GetOuter()->GetName());
			if (Old->OperPrecedence != NewFunction->OperPrecedence)
				appThrowf(TEXT("The operator %s has another precedence in %s"), Name, Old->GetOuter()->GetName());
			UBOOL DiffersInResult = 0;
			if (!HasSameTypes(NewFunction, Old, DiffersInResult))
			{
				if (DiffersInResult)
					appThrowf(TEXT("The %s %s has another result in %s"), Kind, Name, Old->GetOuter()->GetName());
				if (!(NewFunction->FunctionFlags & FUNC_Operator))
					appThrowf(TEXT("The %s %s has other parameters in %s"), Kind, Name, Old->GetOuter()->GetName());
				continue;
			}
			if (Old->FunctionFlags & FUNC_Final)
			{
				ErrorLine = Tokens[NameToken].Line;
				appThrowf(TEXT("%s is 'final' in %s and can't be replaced"), Name, Old->GetOuter()->GetName());
			}
			const DWORD NewFlags = NewFunction->FunctionFlags | (Old->FunctionFlags & FUNC_FuncInherit);
			if ((Old->FunctionFlags ^ NewFlags) & FUNC_FuncOverrideMatch)
				appThrowf(TEXT("%s has other words in front of 'function' in %s"), Name, Old->GetOuter()->GetName());

			NewFunction->SuperField = Old;
			if (NewFunction->FunctionFlags & FUNC_Defined && !(NewFunction->FunctionFlags & FUNC_Static))
				WarnUnlessSimulated(NewFunction, TEXT("Function"), NewFunction->FunctionFlags & FUNC_Simulated, Old);
			return;
		}
}

// Clients do not run what is not simulated, and that is easily forgotten. Controllers are never simulated.
void FClassCompiler::WarnUnlessSimulated(UStruct* Struct, const TCHAR* Kind, UBOOL IsSimulated, UStruct* Super)
{
	if (IsSimulated || !Class->IsChildOf(AActor::StaticClass()) || Class->IsChildOf(AController::StaticClass()))
		return;
	for (; Super; Super = Super->GetSuperStruct())
	{
		UFunction* const SuperFunction = Cast<UFunction>(Super);
		if (SuperFunction ? (SuperFunction->FunctionFlags & (FUNC_Simulated | FUNC_Defined)) == (FUNC_Simulated | FUNC_Defined)
			: (((UState*)Super)->StateFlags & STATE_Simulated) != 0)
		{
			FString KindInside(Kind);
			KindInside = KindInside.Locs();
			Warn->Logf(NAME_Warning, TEXT("%s %s is not simulated but super %s %s is"), Kind, Struct->GetName(), *KindInside, Super->GetPathName());
			return;
		}
	}
}

/*-----------------------------------------------------------------------------
	States.
-----------------------------------------------------------------------------*/

void FClassCompiler::DeclareState()
{
	DWORD Flags = 0;
	for (;;)
		if (MatchWord(TEXT("auto")))
			Flags |= STATE_Auto;
		else if (MatchWord(TEXT("simulated")))
			Flags |= STATE_Simulated;
		else if (!MatchWord(TEXT("state")))
			break;
		else if (Match(TEXT("(")))
		{
			Require(TEXT(")"), TEXT("'state'"));
			Flags |= STATE_Editable;
		}

	const FString Name = RequireWord(TEXT("the name of the state"));
	UState* Super = (UState*)FindField(Class, *Name, UState::StaticClass());
	if (Super && Super->GetOwnerClass() == Class)
		appThrowf(TEXT("There are two states '%s'"), *Name);
	if (MatchWord(TEXT("extends")))
	{
		if (Super)
			appThrowf(TEXT("The state %s extends that of the base class already"), *Name);
		const FString SuperName = RequireWord(TEXT("the state behind 'extends'"));
		Super = (UState*)FindField(Class, *SuperName, UState::StaticClass());
		if (!Super)
			appThrowf(TEXT("There is no state '%s'"), *SuperName);
	}
	if (UField* const Other = FindOwnField(Class, FName(*Name, FNAME_Find)))
		if (Other->IsA(UFunction::StaticClass()))
			appThrowf(TEXT("'%s' conflicts with '%s'"), *Name, Other->GetFullName());

	UState* const NewState = new(Class, *Name, RF_Public) UState(NULL);
	NewState->SuperField = Super;
	NewState->StateFlags |= Flags;
	NewState->ProbeMask = 0;
	NewState->IgnoreMask = ~(QWORD)0;
	NewState->LabelTableOffset = MAXWORD;
	PrependField(Class, NewState);
	WarnUnlessSimulated(NewState, TEXT("State"), Flags & STATE_Simulated, Super);

	Require(TEXT("{"), TEXT("'state'"));
	while (DeclareMember(NewState)) {}
	FinishStruct(NewState, Peek().Start, Peek().Line);
	BodyStarts[NewState] = Pos;
	SkipBlock(*FString::Printf(TEXT("the state %s"), *Name));
}

void FClassCompiler::DeclareIgnores(UState* Owner)
{
	do
	{
		const FString Text = RequireWord(TEXT("the name of a function"));
		const FName Name(*Text, FNAME_Find);
		if (Name != NAME_None && Name.GetIndex() >= NAME_PROBEMIN && Name.GetIndex() < NAME_PROBEMAX)
			Owner->IgnoreMask &= ~((QWORD)1 << (Name.GetIndex() - NAME_PROBEMIN));
		else if (Owner == Class || Name == NAME_None || !IgnoreFunction(Owner, Name))
			appThrowf(TEXT("There is no function '%s' to ignore"), *Text);
	}
	while (Match(TEXT(",")));
}

// The state gets an empty function with the same parameters.
UBOOL FClassCompiler::IgnoreFunction(UState* Owner, FName Name)
{
	for (TFieldIterator<UFunction, CLASS_IsAUFunction> It(Class); It; ++It)
	{
		UFunction* const Old = *It;
		if (Old->GetFName() != Name)
			continue;
		if (Old->FunctionFlags & FUNC_Final)
			appThrowf(TEXT("%s is 'final' and can't be ignored"), *Name);
		UFunction* const Empty = AddFunction(Owner, Name, Old->FunctionFlags & FUNC_FuncOverrideMatch);
		Empty->NumParms = Old->NumParms;
		Empty->SuperField = Old;
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> Parm(Old); Parm && Parm->PropertyFlags & CPF_Parm; ++Parm)
		{
			UProperty* const Copy = NewProperty(Empty, Parm->GetFName(), RF_Public, FScriptType(*Parm), NAME_None);
			Copy->PropertyFlags = Parm->PropertyFlags;
			AppendProperty(Empty, Copy);
		}
		FinishStruct(Empty, Tokens[Pos - 1].End, Tokens[Pos - 1].Line);
		return 1;
	}
	return 0;
}
