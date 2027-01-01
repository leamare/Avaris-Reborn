// Takes a .uc file apart: the script itself, the text for C++ and the default properties.
#include "CompilerPrivate.h"

static void AddLine(std::string& Text, const TCHAR* Line)
{
	Text += Line;
	Text += TEXT("\r\n");
}

struct FClassText
{
	std::string	Script, Cpp, Defaults;
};

// Lines that are not part of the script leave empty ones behind, so that the numbers stay right.
static void SplitClassText(const TCHAR* Text, FClassText& Parts)
{
	FString Line;
	while (ParseLine(&Text, Line, 1))
	{
		const TCHAR* Start = *Line;
		if (ParseCommand(&Start, TEXT("cpptext")))
		{
			AddLine(Parts.Script, TEXT("// (cpptext)"));
			AddLine(Parts.Script, TEXT("// (cpptext)"));
			ParseLine(&Text, Line, 1);
			if (**Line != '{')
				appThrowf(TEXT("Missing '{' after cpptext"));
			while (ParseLine(&Text, Line, 1))
			{
				AddLine(Parts.Script, TEXT("// (cpptext)"));
				if (**Line == '}')
					break;
				AddLine(Parts.Cpp, *Line);
			}
		}
		else if (ParseCommand(&Start, TEXT("defaultproperties")))
			while (ParseLine(&Text, Line, 1))
			{
				Start = *Line;
				ParseNext(&Start);
				if (*Start == '}')
					break;
				AddLine(Parts.Defaults, *Line);
			}
		else
			AddLine(Parts.Script, *Line);
	}
}

struct FClassHeader
{
	FString			Name, Base;
	TArray<FName>	DependentOn;
};

static void ReadClassHeader(const TCHAR* Script, FClassHeader& Header, INT& Line)
{
	FTokenList Tokens;
	TokenizeScript(Script, Tokens, Line, 1);
	size_t i = 0;
	while (i < Tokens.size() && !Tokens[i].IsWord(TEXT("class")))
		++i;
	for (; i + 1 < Tokens.size(); ++i)
	{
		const FScriptToken& Token = Tokens[i];
		const FScriptToken& Behind = Tokens[i + 1];
		if (Token.IsWord(TEXT("class")) && Behind.Kind == TOK_Word && !Header.Name.Len())
			Header.Name = Behind.Text;
		else if (Token.IsWord(TEXT("extends")) && !Header.Base.Len())
		{
			Header.Base = Behind.Text;
			for (size_t Part = i + 2; Part + 1 < Tokens.size() && Tokens[Part].Is(TEXT(".")); Part += 2)
				Header.Base = Tokens[Part + 1].Text;
		}
		else if (Token.IsWord(TEXT("dependson")) && Behind.Is(TEXT("(")) && i + 2 < Tokens.size())
			Header.DependentOn.AddUniqueItem(FName(*Tokens[i + 2].Text));
	}
}

// For a look at what the macros have made.
static void SavePreprocessed(const FString& Text, const TCHAR* Package, const TCHAR* Name)
{
	const FString Folder = FString(TEXT("PreProcessedFiles")) * Package;
	GFileManager->MakeDirectory(*Folder, 1);
	appSaveStringToFile(Text, *(Folder * Name + TEXT(".PUC")));
}

UClass* ImportScriptClass(UPackage* Package, const TCHAR* Name, const FString& FileText, DWORD Flags, FFeedbackContext* Warn)
{
	guard(ImportScriptClass);
	const FString File = FString(Name) + TEXT(".uc");
	FClassText Parts;
	FClassHeader Header;
	INT Line = 0;
	try
	{
		FString Text = FileText;
		if (!ParseParam(appCmdLine(), TEXT("nopreprocess")))
		{
			Text = PreprocessScript(FileText, Package->GetName(), File, Warn);
			if (ParseParam(appCmdLine(), TEXT("intermediate")))
				SavePreprocessed(Text, Package->GetName(), Name);
		}
		SplitClassText(*Text, Parts);
		ReadClassHeader(Parts.Script.c_str(), Header, Line);
	}
	catch (const TCHAR* Message)
	{
		Warn->Logf(NAME_Error, TEXT("%s(%i): %s"), *File, Line, Message);
		return NULL;
	}
	if (!Header.Name.Len() || (!Header.Base.Len() && Header.Name != FString(TEXT("Object"))))
	{
		Warn->Logf(NAME_Error, TEXT("Bad class definition '%s'/'%s' in %s"), *Header.Name, *Header.Base, *File);
		return NULL;
	}
	if (Header.Name != FString(Name))
		Warn->Logf(NAME_Error, TEXT("Script vs. class name mismatch (%s/%s)"), Name, *Header.Name);

	UClass* Class = FindObject<UClass>(Package, *Header.Name);
	if (Class && Class->GetFlags() & RF_Native)
		Class->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
	else
	{
		Class = new(Package, *Header.Name, Flags) UClass(NULL);
		UClass* Base = FindObject<UClass>(Package, *Header.Base);
		if (!Base)
			Base = FindObject<UClass>(ANY_PACKAGE, *Header.Base);
		if (!Base)
			Base = new(Package, *Header.Base) UClass(Class);		// Its own file comes later.
		Class->SuperField = Base;
	}
	debugf(TEXT("Imported: %s extends %s"), Class->GetFullName(), *Header.Base);

	Class->ScriptText = new(Class, TEXT("ScriptText"), RF_NotForClient | RF_NotForServer) UTextBuffer(Parts.Script.c_str());
	if (!Parts.Cpp.empty())
		Class->CppText = new(Class, TEXT("CppText"), RF_NotForClient | RF_NotForServer) UTextBuffer(Parts.Cpp.c_str());
	Class->DefaultPropText = Parts.Defaults.c_str();
	Class->DependentOn = Header.DependentOn;
	return Class;
	unguardf((TEXT("(%s)"), Name));
}

// For a class that is there already and has objects: only its texts change.
UBOOL SetClassScript(UClass* Class, const FString& FileText, FFeedbackContext* Warn)
{
	guard(SetClassScript);
	FClassText Parts;
	FClassHeader Header;
	INT Line = 0;
	try
	{
		const FString Text = PreprocessScript(FileText, Class->GetOuter()->GetName(), FString(Class->GetName()) + TEXT(".uc"), Warn);
		SplitClassText(*Text, Parts);
		ReadClassHeader(Parts.Script.c_str(), Header, Line);
		if (Header.Name != FString(Class->GetName()))
			appThrowf(TEXT("The script has to start with 'class %s'"), Class->GetName());
	}
	catch (const TCHAR* Message)
	{
		Warn->Logf(NAME_Error, TEXT("%s(%i): %s"), Class->GetName(), Line, Message);
		return 0;
	}
	if (!Class->ScriptText)
		Class->ScriptText = new(Class, TEXT("ScriptText"), RF_NotForClient | RF_NotForServer) UTextBuffer;
	Class->ScriptText->Text = Parts.Script.c_str();
	if (!Parts.Cpp.empty())
		Class->CppText = new(Class, TEXT("CppText"), RF_NotForClient | RF_NotForServer) UTextBuffer(Parts.Cpp.c_str());
	// An empty one would stand for the values that the class has now.
	Class->DefaultPropText = Parts.Defaults.empty() ? TEXT("\r\n") : Parts.Defaults.c_str();
	Class->DependentOn = Header.DependentOn;
	// What the compiler compares is only the code, and here the default properties may have changed.
	Class->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
	return 1;
	unguardf((TEXT("(%s)"), Class->GetName()));
}
