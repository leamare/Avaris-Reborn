// Scripts of classes that are made from things in the map.
#include "ClassExport.h"
#include "ScriptTools.h"

// Only what can be set in the property windows belongs into the defaults, and not where the actor is.
static UBOOL BelongsToClass(const UClass* Class, const FString& Variable, const TArray<FString>& Further)
{
	static const TCHAR* const OfActor[] = { TEXT("Location"), TEXT("Tag"), TEXT("Group") };
	for (const TCHAR* const Name : OfActor)
		if (Class->IsChildOf(AActor::StaticClass()) && !appStricmp(*Variable, Name))
			return 0;
	for (INT Index = 0; Index < Further.Num(); ++Index)
		if (!appStricmp(*Variable, *Further(Index)))
			return 1;
	for (TFieldIterator<UProperty> It(const_cast<UClass*>(Class)); It; ++It)
		if (!appStricmp(It->GetName(), *Variable))
			return (It->PropertyFlags & CPF_Edit) != 0;
	return 1;
}

static TArray<FString> SplitLines(const FString& Text)
{
	TArray<FString> Lines;
	for (INT From = 0, To; From < Text.Len(); From = To + 1)
	{
		for (To = From; To < Text.Len() && Text[To] != '\n'; )
			++To;
		INT End = To;
		while (End > From && Text[End - 1] == '\r')
			--End;
		Lines.AddItem(Text.Mid(From, End - From));
	}
	return Lines;
}

// Parts that are written along are in the class and not in the map then, so their names stand alone.
static FString ShortenNames(const FString& Line, const TCHAR* Map, const TArray<FString>& Parts)
{
	FString Result;
	for (INT From = 0; From < Line.Len(); )
	{
		INT End = From + 1;
		if (Line[From] == '\'')
		{
			while (End < Line.Len() && Line[End] != '\'')
				++End;
			if (End < Line.Len())
			{
				const FString Path = Line.Mid(From + 1, End - From - 1);
				const INT Dot = Path.InStr(TEXT("."), 1);
				const UBOOL bOfMap = Path.InStr(*(FString(Map) + TEXT("."))) == 0 || Path.InStr(TEXT("myLevel.")) == 0;
				const FString Name = Path.Mid(Dot + 1);
				Result += FString(TEXT("'")) + (bOfMap && Parts.FindItemIndex(Name) != INDEX_NONE ? Name : Path) + TEXT("'");
				From = End + 1;
				continue;
			}
		}
		Result += Line.Mid(From, End - From);
		From = End;
	}
	return Result;
}

FString WriteAsClass(AActor* Actor, const TCHAR* Parent, const TCHAR* Package, const TCHAR* Class, const TArray<FString>& Further, FString& Problem)
{
	guard(WriteAsClass);
	FStringOutputDevice Text;
	UExporter::ExportToOutputDevice(Actor, ConstructObject<UExporter>(UObjectExporterDefProps::StaticClass()), Text, TEXT("copy"), 0);
	const TArray<FString> Lines = SplitLines(Text);
	const UObject* Map = Actor;
	while (Map->GetOuter())
		Map = Map->GetOuter();
	TArray<FString> Parts;
	FString Part;
	for (INT Index = 0; Index < Lines.Num(); ++Index)
		if (Lines(Index).InStr(TEXT("Begin Object")) != INDEX_NONE && Parse(*Lines(Index), TEXT("Name="), Part))
			Parts.AddItem(Part);

	FString Result = FString::Printf(TEXT("class %s extends %s;\r\n"), Class, Parent);
	const UClass* Object = Actor->GetClass();
	for (INT Index = 0; Index < Lines.Num(); ++Index)
	{
		const FString Line = ShortenNames(Lines(Index), Map->GetName(), Parts);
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
			Object = Actor->GetClass();
		else if (Object)
		{
			INT End = 0;
			while (End < Inner.Len() && (appIsAlnum(Inner[End]) || Inner[End] == '_'))
				++End;
			if (End && !BelongsToClass(Object, Inner.Left(End), Further))
				continue;
		}
		const FString OfMap = FString(TEXT("'")) + Map->GetName() + TEXT(".");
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
