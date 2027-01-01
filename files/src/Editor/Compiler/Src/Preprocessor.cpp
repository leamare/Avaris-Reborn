// The macros of script: `define, `if, `include and what a script defines itself. Runs before a class is made of the text.
#include "CompilerPrivate.h"

#include <algorithm>

TArray<FString> GScriptFolders;

namespace
{
	typedef std::string FText;
	typedef std::vector<FText> FTexts;

	struct FLessName
	{
		bool operator()(const FText& A, const FText& B) const	{ return appStricmp(A.c_str(), B.c_str()) < 0; }
	};
	typedef std::map<FText, FText, FLessName> FMacros;

	inline UBOOL IsBlank(TCHAR Char)		{ return Char == ' ' || (Char >= '\t' && Char <= '\r'); }
	inline UBOOL IsLineEnd(TCHAR Char)		{ return Char == '\r' || Char == '\n'; }
	inline UBOOL IsMacroChar(TCHAR Char)	{ return appIsAlnum(Char) || Char == '#'; }

	// Takes out the comments. All lines stay where they are.
	FText RemoveComments(const FText& Text, const FText& File, FFeedbackContext* Warn)
	{
		FText Result;
		Result.reserve(Text.size());
		size_t i = 0;
		while (i < Text.size())
		{
			const TCHAR Char = Text[i];
			const TCHAR Second = i + 1 < Text.size() ? Text[i + 1] : 0;
			if (Char == '"' || Char == '\'')
			{
				// Up to the same sign again. Nobody ends a text with the end of the line, the compiler complains later.
				Result += Char;
				for (++i; i < Text.size(); ++i)
				{
					Result += Text[i];
					if (Text[i] == '\\' && i + 1 < Text.size())
						Result += Text[++i];
					else if (Text[i] == Char)
						break;
				}
				++i;
			}
			else if (Char == '/' && Second == '/')
				while (i < Text.size() && !IsLineEnd(Text[i]))
					++i;
			else if (Char == '/' && Second == '*')
			{
				const size_t End = Text.find("*/", i + 2);
				if (End == FText::npos)
					Warn->Logf(NAME_Warning, TEXT("%s:%i: A comment without an end"), File.c_str(), (INT)std::count(Text.begin(), Text.begin() + i, '\n') + 1);
				UBOOL HasLines = 0;
				for (i += 2; i < Text.size() && i < End; ++i)
					if (IsLineEnd(Text[i]))
					{
						Result += Text[i];
						HasLines = 1;
					}
				i += 2;
				if (!HasLines)
					Result += ' ';
			}
			else
			{
				Result += Char;
				++i;
			}
		}
		return Result;
	}

	class FMacroReader
	{
	public:
		FMacroReader(const TCHAR* InPackage, const FString& InFile, FFeedbackContext* InWarn)
			: Package(InPackage), Warn(InWarn)
		{
			if (ParseParam(appCmdLine(), TEXT("debug")))
				Macros["debug"] = "...";
			File = *InFile;
		}

		FText Run(const FText& Text)
		{
			Open(RemoveComments(Text, File, Warn), File, NULL);
			FText Result;
			Result.reserve(Text.size());
			while (!Sources.empty())
			{
				const TCHAR Char = Get();
				if (Char == '`')
				{
					FText Plain;
					if (ReadMacro(Plain) && IsOn())
						Result += Plain;
				}
				else if (Char && (IsOn() || IsLineEnd(Char)))
					Result += Char;
			}
			if (!Conditions.empty())
				Warn->Logf(NAME_Warning, TEXT("%s: `if without `endif"), File.c_str());
			return Result;
		}

	private:
		// The text that is read: a file, or what a macro stands for.
		struct FSource
		{
			FText	Text, Name;
			size_t	Pos;
			INT		Line;
			UBOOL	IsFile;
			FMacros	Parms;
			UBOOL	HasEnded;		// Its end was reported once, so that no name goes on behind it.
		};
		struct FCondition { UBOOL IsTrue, IsOuterOn; };

		const FText				Package;
		FText					File;
		FFeedbackContext* const	Warn;
		std::vector<FSource>	Sources;
		std::vector<FCondition>	Conditions;
		FMacros					Macros;

		UBOOL IsOn() const
		{
			return Conditions.empty() || (Conditions.back().IsTrue && Conditions.back().IsOuterOn);
		}

		void Open(const FText& Text, const FText& Name, const FTexts* Parms)
		{
			FSource Source;
			Source.Text = Text;
			Source.Name = Name;
			Source.Pos = 0;
			Source.Line = 0;
			Source.IsFile = !Parms;
			Source.HasEnded = 0;
			if (Parms && !Parms->empty())
			{
				Source.Parms["0"] = Name;
				Source.Parms["#"] = appItoa((INT)Parms->size());
				for (size_t i = 0; i < Parms->size(); ++i)
					Source.Parms[appItoa((INT)i + 1)] = (*Parms)[i];
			}
			Sources.push_back(Source);
		}

		// 0 at the end of each source.
		TCHAR Get()
		{
			UBOOL HasFileEnded = 0;
			while (!Sources.empty() && Sources.back().HasEnded)
			{
				HasFileEnded |= Sources.back().IsFile;
				Sources.pop_back();
			}
			if (Sources.empty())
				return 0;
			FSource& Source = Sources.back();
			if (HasFileEnded)
				Insert(FText("#linenumber ") + appItoa(Source.Line) + "\n");
			if (Source.Pos >= Source.Text.size())
			{
				Source.HasEnded = 1;
				return 0;
			}
			const TCHAR Char = Source.Text[Source.Pos++];
			if (Char == '\n')
				++Source.Line;
			return Char;
		}

		TCHAR Peek() const
		{
			return Sources.empty() || Sources.back().Pos >= Sources.back().Text.size() ? 0 : Sources.back().Text[Sources.back().Pos];
		}

		// Text that is read next. The lines in it do not count.
		void Insert(const FText& Text)
		{
			FSource& Source = Sources.back();
			Source.Text.replace(0, Source.Pos, Text);
			Source.Pos = 0;
			for (size_t i = 0; i < Text.size(); ++i)
				Source.Line -= Text[i] == '\n';
		}

		void Complain(EName Kind, const FText& Message)
		{
			const FSource* const Source = Sources.empty() ? NULL : &Sources.back();
			Warn->Logf(Kind, TEXT("%s:%i: %s"), Source ? Source->Name.c_str() : File.c_str(), Source ? Source->Line + 1 : 0, Message.c_str());
		}

		// What follows the sign. Text gets the part between `( and `), which has no macros.
		UBOOL ReadMacro(FText& Text)
		{
			if (Peek() == '(')
			{
				Get();
				Text = ReadPlain();
				return 1;
			}
			const FText Name = ReadName();
			const UBOOL IsCondition = Name == "if" || Name == "else" || Name == "endif";
			if (IsOn() || IsCondition)
				Expand(Name);
			return 0;
		}

		FText ReadName()
		{
			const UBOOL HasBraces = Peek() == '{';
			if (HasBraces)
				Get();
			FText Name;
			while (IsMacroChar(Peek()))
				Name += Get();
			if (HasBraces)
			{
				if (Peek() == '}')
					Get();
				else
					Complain(NAME_Warning, "The name of a macro has no closing brace");
			}
			return Name;
		}

		FText ReadPlain()
		{
			FText Text;
			for (INT Depth = 1; ; )
			{
				const TCHAR Char = Get();
				if (!Char)
				{
					Complain(NAME_Warning, "`( without `)");
					return Text;
				}
				if (Char == '`' && Peek() == '(')
					++Depth;
				if (Char == '`' && Peek() == ')' && --Depth == 0)
				{
					Get();
					return Text;
				}
				Text += Char;
			}
		}

		// One of those in brackets, up to the comma or bracket behind it. Macros in it are replaced.
		FText ReadParameter()
		{
			FText Text;
			while (IsBlank(Peek()))
				Get();
			for (INT Depth = 1; ; )
			{
				const TCHAR Char = Get();
				if (!Char)
				{
					// It can be the end of a macro in the parameter.
					if (Sources.size() > 1)
						continue;
					Complain(NAME_Warning, "The parameters of a macro have no closing bracket");
					return Text;
				}
				if (Char == '(')
					++Depth;
				else if (Char == ')' ? --Depth == 0 : Char == ',' && Depth == 1)
				{
					Insert(FText(1, Char));
					return Text;
				}
				if (Char != '`')
				{
					if (IsOn())
						Text += Char;
				}
				else
				{
					FText Plain;
					if (ReadMacro(Plain))
						Text += Plain;
				}
			}
		}

		FTexts ReadParameters()
		{
			FTexts Parms;
			if (Peek() != '(')
				return Parms;
			do
			{
				Get();
				Parms.push_back(ReadParameter());
			}
			while (Peek() == ',');
			Get();
			return Parms;
		}

		const FText* Find(const FText& Name) const
		{
			if (!Sources.empty())
			{
				const FMacros::const_iterator Parm = Sources.back().Parms.find(Name);
				if (Parm != Sources.back().Parms.end())
					return &Parm->second;
			}
			const FMacros::const_iterator Macro = Macros.find(Name);
			return Macro != Macros.end() ? &Macro->second : NULL;
		}

		void Expand(const FText& Name)
		{
			if (Name == "if")
			{
				// In a part that is off nobody looks at the parameter.
				const UBOOL IsOuterOn = IsOn();
				const FTexts Parms = ReadParameters();
				if (Parms.size() != 1)
					Complain(NAME_Warning, "`if needs one parameter");
				const FCondition Condition = { !Parms.empty() && !Parms[0].empty(), IsOuterOn };
				Conditions.push_back(Condition);
			}
			else if (Name == "else")
			{
				if (Conditions.empty())
					Complain(NAME_Warning, "`else without `if");
				else
					Conditions.back().IsTrue = !Conditions.back().IsTrue;
			}
			else if (Name == "endif")
			{
				if (Conditions.empty())
					Complain(NAME_Warning, "`endif without `if");
				else
					Conditions.pop_back();
			}
			else if (Name == "define")
			{
				const FTexts Parms = ReadParameters();
				if (Parms.empty() || Parms.size() > 2)
					Complain(NAME_Warning, "`define needs a name and a text");
				else if (Parms[0].empty() || appIsDigit(Parms[0][0]))
					Complain(NAME_Error, "The name of a macro can't start with a digit");
				if (!Parms.empty())
					Macros[Parms[0]] = Parms.size() > 1 ? Parms[1] : FText();
			}
			else if (Name == "undefine" || Name == "isdefined" || Name == "notdefined" || Name == "include")
			{
				const FTexts Parms = ReadParameters();
				if (Parms.size() != 1)
					Complain(NAME_Warning, "`" + Name + " needs one parameter");
				else if (Name == "undefine")
					Macros.erase(Parms[0]);
				else if (Name == "include")
					Include(Parms[0]);
				else if (!Find(Parms[0]) == (Name == "notdefined"))
					Insert("1");
			}
			else if (const FText* Found = Find(Name))
			{
				const FText Text = *Found;
				const FTexts Parms = ReadParameters();
				if (Sources.size() >= 64)
					appThrowf(TEXT("%s: The macro %s contains itself"), Sources.front().Name.c_str(), Name.c_str());
				Open(Text, Name, &Parms);
			}
			else if (Name.empty() || !appIsDigit(Name[0]))		// Parameters that were left out are empty.
				Complain(NAME_Error, "There is no macro " + Name);
		}

		// Files beside the scripts of the package, unless the name says where it is.
		UBOOL Load(const FText& Name, FString& Text)
		{
			const UBOOL IsPath = !Name.empty() && (Name[0] == '.' || Name[0] == '\\' || Name[0] == '/');
			if ((!IsPath && appLoadFileToString(Text, *(appPackageSource(Package.c_str()) * TEXT("Classes") * Name.c_str())))
				|| appLoadFileToString(Text, Name.c_str()))
				return 1;
			// "../" is the folder with all the packages.
			const UBOOL IsBeside = Name.size() > 3 && Name[0] == '.' && Name[1] == '.';
			for (INT Index = 0; Index < GScriptFolders.Num(); ++Index)
			{
				const FString& Folder = GScriptFolders(Index);
				if (IsBeside ? appLoadFileToString(Text, *(Folder * (Name.c_str() + 3)))
					: !IsPath && appLoadFileToString(Text, *(Folder * Package.c_str() * TEXT("Classes") * Name.c_str())))
					return 1;
			}
			return 0;
		}

		void Include(const FText& Name)
		{
			FString Text;
			if (!Load(Name, Text))
				Complain(NAME_Error, "Can't read " + Name);
			else if (Sources.size() >= 64)
				appThrowf(TEXT("%s: %s includes itself"), Sources.front().Name.c_str(), Name.c_str());
			else
				Open(RemoveComments(*Text, Name, Warn), Name, NULL);
		}
	};
}

FString PreprocessScript(const FString& Text, const TCHAR* Package, const FString& File, FFeedbackContext* Warn)
{
	guard(PreprocessScript);
	return FMacroReader(Package, File, Warn).Run(*Text).c_str();
	unguard;
}
