// What the editor knows of the script language.
#include "ScriptLanguage.h"

#include <algorithm>
#include <string.h>
#include <unordered_set>

static const char* const Keywords[] =
{
	"abstract", "array", "arraycount", "assert", "auto", "automated", "break", "cacheexempt", "case", "class", "coerce", "collapsecategories",
	"config", "const", "continue", "cpptext", "default", "defaultproperties", "delegate", "dependson", "deprecated", "do", "dontcollapsecategories",
	"editconst", "editconstarray", "editfindable", "editinline", "editinlinenew", "editinlinenotify", "editinlineuse", "else", "enum", "enumcount",
	"event", "exec", "export", "extends", "false", "final", "for", "foreach", "function", "global", "globalconfig", "goto", "hidecategories",
	"hidedropdown", "if", "ignores", "input", "instanced", "invariant", "iterator", "latent", "local", "localized", "namelessexec", "native", "nativereplication",
	"new", "noexport", "none", "noteditinlinenew", "notplaceable", "operator", "optional", "out", "parseconfig", "perobjectconfig", "placeable",
	"postoperator", "preoperator", "private", "protected", "public", "reliable", "replication", "return", "rng", "safereplace", "self", "showcategories",
	"simulated", "singular", "skip", "state", "static", "stop", "struct", "super", "switch", "transient", "travel", "true", "unreliable", "until",
	"var", "vect", "while", "within", "rot", "nousercreate", "exportstructs", "crosslevel", "multicast",
};
static const char* const Types[] =
	{ "bool", "button", "byte", "color", "float", "int", "map", "name", "object", "actor", "plane", "coords", "quat", "range", "rangevector", "rotator", "string", "vector" };

static std::string Lower(const std::string& Word)
{
	std::string Result = Word;
	for (char& Char : Result)
		Char = (Char >= 'A' && Char <= 'Z') ? Char + 32 : Char;
	return Result;
}

bool IsSame(const std::string& A, const char* B)
{
	return A.size() == strlen(B) && !appStrnicmp(A.c_str(), B, (INT)A.size());
}

bool IsSame(const std::string& A, const std::string& B)
{
	return A.size() == B.size() && IsSame(A, B.c_str());
}

bool IsKeyword(const std::string& Word)
{
	static const std::unordered_set<std::string> All(Keywords, Keywords + ARRAY_COUNT(Keywords));
	return All.count(Lower(Word)) != 0;
}

static bool IsType(const std::string& Word)
{
	static const std::unordered_set<std::string> All(Types, Types + ARRAY_COUNT(Types));
	return All.count(Lower(Word)) != 0;
}

void AddKeywords(std::vector<std::string>& Words)
{
	Words.insert(Words.end(), Keywords, Keywords + ARRAY_COUNT(Keywords));
	Words.insert(Words.end(), Types, Types + ARRAY_COUNT(Types));
}

static bool IsDigit(char Char)	{ return Char >= '0' && Char <= '9'; }

// Where the word, number or text that starts at a place ends.
static size_t FindEnd(const std::string& Line, size_t Start)
{
	size_t End = Start + 1;
	const char First = Line[Start];
	if (First == '"' || First == '\'')
	{
		for (; End < Line.size() && Line[End] != First; ++End)
			if (Line[End] == '\\')
				++End;
		return Min(End + 1, Line.size());
	}
	if (IsDigit(First))
	{
		while (End < Line.size() && (IsWordChar(Line[End]) || Line[End] == '.'))
			++End;
		return End;
	}
	if (IsWordChar(First))
		while (End < Line.size() && IsWordChar(Line[End]))
			++End;
	return End;
}

void ColorLine(const std::string& Line, bool& bComment, std::vector<BYTE>* Colors)
{
	if (Colors)
		Colors->assign(Line.size(), COLOR_Text);
	const auto Paint = [&](size_t From, size_t To, EScriptColor Color)
	{
		if (Colors)
			for (size_t Place = From; Place < To && Place < Line.size(); ++Place)
				(*Colors)[Place] = Color;
	};
	const size_t First = Line.find_first_not_of(" \t");
	for (size_t Place = 0; Place < Line.size(); )
	{
		const char Char = Line[Place];
		const char Next = Place + 1 < Line.size() ? Line[Place + 1] : 0;
		if (bComment || (Char == '/' && Next == '*'))
		{
			const size_t End = Line.find("*/", bComment ? Place : Place + 2);
			bComment = End == std::string::npos;
			const size_t Behind = bComment ? Line.size() : End + 2;
			Paint(Place, Behind, COLOR_Comment);
			Place = Behind;
			continue;
		}
		if (Char == '/' && Next == '/')
		{
			Paint(Place, Line.size(), COLOR_Comment);
			return;
		}
		if (Char == '#' && Place == First)
		{
			Paint(Place, Line.size(), COLOR_Macro);
			return;
		}
		size_t End = FindEnd(Line, Place);
		if (Char == '`')
		{
			while (End < Line.size() && IsWordChar(Line[End]))
				++End;
			Paint(Place, End, COLOR_Macro);
		}
		else if (Char == '"')
			Paint(Place, End, COLOR_String);
		else if (Char == '\'')
			Paint(Place, End, COLOR_Name);
		else if (IsDigit(Char))
			Paint(Place, End, COLOR_Number);
		else if (IsWordChar(Char))
		{
			const std::string Word = Line.substr(Place, End - Place);
			// "Object.Color" is a variable, not a type.
			const bool bMember = Place > 0 && Line[Place - 1] == '.';
			if (IsType(Word) && !bMember)
				Paint(Place, End, COLOR_Type);
			else if (IsKeyword(Word))
				Paint(Place, End, COLOR_Keyword);
		}
		else if (Char > ' ' && Char < 127)
			Paint(Place, End, COLOR_Sign);
		Place = End;
	}
}

bool FScriptWord::Is(const char* Other) const
{
	return IsSame(Text, Other);
}

void ReadWords(const std::vector<std::string>& Lines, std::vector<FScriptWord>& Words, INT EndLine, INT EndColumn)
{
	bool bComment = false;
	for (INT Number = 0; Number < (INT)Lines.size() && Number <= EndLine; ++Number)
	{
		const std::string Line = Number == EndLine ? Lines[Number].substr(0, Min<size_t>(EndColumn, Lines[Number].size())) : Lines[Number];
		for (size_t Place = 0; Place < Line.size(); )
		{
			const char Char = Line[Place];
			const char Next = Place + 1 < Line.size() ? Line[Place + 1] : 0;
			if (bComment || (Char == '/' && Next == '*'))
			{
				const size_t End = Line.find("*/", bComment ? Place : Place + 2);
				bComment = End == std::string::npos;
				Place = bComment ? Line.size() : End + 2;
				continue;
			}
			if ((Char == '/' && Next == '/') || (Char == '#' && Line.find_first_not_of(" \t") == Place))
				break;
			if ((BYTE)Char <= ' ')
			{
				++Place;
				continue;
			}
			const size_t End = FindEnd(Line, Place);
			FScriptWord Word;
			Word.Text = Line.substr(Place, End - Place);
			Word.Line = Number;
			Word.Column = (INT)Place;
			Word.Kind = IsDigit(Char) ? '0' : IsWordChar(Char) ? 'w' : Char;
			Words.push_back(Word);
			Place = End;
		}
	}
}

/*-----------------------------------------------------------------------------
	The parts of a script.
-----------------------------------------------------------------------------*/

namespace
{
	class FPartReader
	{
	public:
		FPartReader(const std::vector<FScriptWord>& InWords, std::vector<FScriptPart>& InParts) : Words(InWords), Parts(InParts) {}

		void Read()
		{
			while (Place < Words.size())
				if (!ReadPart(""))
					++Place;
		}

	private:
		const std::vector<FScriptWord>&	Words;
		std::vector<FScriptPart>&		Parts;
		size_t							Place = 0;

		bool Is(size_t Index, const char* Text) const	{ return Index < Words.size() && Words[Index].Is(Text); }

		std::string Join(size_t From, size_t To) const
		{
			std::string Text;
			for (size_t Index = From; Index < To && Index < Words.size(); ++Index)
			{
				if (Index > From && (Words[Index].Line != Words[Index - 1].Line || Words[Index].Column != Words[Index - 1].Column + (INT)Words[Index - 1].Text.size()))
					Text += ' ';
				Text += Words[Index].Text;
			}
			return Text;
		}

		// Behind the sign that belongs to the one at the place.
		void SkipGroup(char Open, char Close)
		{
			INT Depth = 0;
			for (; Place < Words.size(); ++Place)
			{
				if (Words[Place].Kind == Open)
					++Depth;
				else if (Words[Place].Kind == Close && --Depth <= 0)
				{
					++Place;
					return;
				}
			}
		}
		void SkipTo(const char* Signs)
		{
			while (Place < Words.size() && !strchr(Signs, Words[Place].Kind))
				++Place;
		}

		FScriptPart& Add(EPartKind Kind, const std::string& Name, size_t From, size_t To)
		{
			FScriptPart Part;
			Part.Kind = Kind;
			Part.Name = Name;
			Part.Line = Part.EndLine = From < Words.size() ? Words[From].Line : 0;
			Part.Text = Join(From, To);
			Parts.push_back(Part);
			return Parts.back();
		}
		INT LastLine() const	{ return Place ? Words[Min(Place, Words.size()) - 1].Line : 0; }

		bool ReadPart(const std::string& State)
		{
			const size_t Start = Place;
			const FScriptWord& Word = Words[Place];
			if (Word.Kind != 'w' || (State.size() && Word.Is("class")))
				return false;
			if (Word.Is("class"))
			{
				SkipTo(";");
				Add(PART_Class, Start + 1 < Words.size() ? Words[Start + 1].Text : "", Start, Place).EndLine = LastLine();
			}
			else if (Word.Is("var"))
				ReadVariables(Start);
			else if (Word.Is("const"))
			{
				SkipTo(";");
				Add(PART_Constant, Start + 1 < Words.size() ? Words[Start + 1].Text : "", Start, Place);
			}
			else if (Word.Is("enum") || Word.Is("struct"))
			{
				SkipTo("{;");
				size_t Name = Start + 1;
				while (Name + 1 < Place && Words[Name + 1].Kind == 'w' && !Words[Name + 1].Is("extends"))
					++Name;
				const bool bEnum = Word.Is("enum");
				const size_t Head = Place;
				SkipGroup('{', '}');
				Add(bEnum ? PART_Enum : PART_Struct, Name < Words.size() ? Words[Name].Text : "", Start, bEnum ? Place : Head).EndLine = LastLine();
			}
			else if (Word.Is("replication"))
			{
				SkipGroup('{', '}');
				Add(PART_Replication, "replication", Start, Start + 1).EndLine = LastLine();
			}
			else if (Word.Is("defaultproperties") || Word.Is("cpptext"))
			{
				SkipGroup('{', '}');
				if (Word.Is("defaultproperties"))
					Add(PART_Defaults, "defaultproperties", Start, Start + 1).EndLine = LastLine();
			}
			else
				return ReadFunctionOrState(State);
			return true;
		}

		void ReadVariables(size_t Start)
		{
			// The type is the word, or what ends with ">", "}" or a name behind a dot, in front of the first name.
			++Place;
			if (Place < Words.size() && Words[Place].Kind == '(')
				SkipGroup('(', ')');
			const size_t First = Place;
			while (Place < Words.size() && Words[Place].Kind != ';' && Words[Place].Kind != ',' && Words[Place].Kind != '[')
			{
				if ((Words[Place].Is("enum") || Words[Place].Is("struct")) && !IsName(Place))
				{
					const size_t Head = Place;
					SkipTo("{;");
					if (Place >= Words.size() || Words[Place].Kind == ';')
						break;
					const std::string Name = Words[Place - 1].Text;
					const bool bEnum = Words[Head].Is("enum");
					SkipGroup('{', '}');
					Add(bEnum ? PART_Enum : PART_Struct, Name, Head, Place).EndLine = LastLine();
				}
				else if (Words[Place].Kind == '<')
					SkipGroup('<', '>');
				else
					++Place;
			}
			if (Place >= Words.size() || Place == First)
				return;
			const size_t FirstName = Place - 1;
			const std::string Type = Join(First, FirstName);
			for (size_t Name = FirstName; Name < Words.size(); )
			{
				FScriptPart& Part = Add(PART_Variable, Words[Name].Text, Start, FirstName);
				Part.Line = Words[Name].Line;
				Part.Type = Type;
				Part.Text += " " + Part.Name;
				SkipTo(",;");
				Part.EndLine = LastLine();
				if (Place >= Words.size() || Words[Place].Kind == ';')
					break;
				Name = ++Place;
			}
		}
		bool IsName(size_t Index) const	{ return Index + 1 < Words.size() && (Words[Index + 1].Kind == ';' || Words[Index + 1].Kind == ','); }

		bool ReadFunctionOrState(const std::string& State)
		{
			const size_t Start = Place;
			// Which words may stand in front, and where the kind is.
			size_t Kind = Start;
			bool bFound = false;
			for (; Kind < Words.size() && Kind < Start + 24; ++Kind)
			{
				const FScriptWord& Word = Words[Kind];
				if (Word.Kind == '(')
				{
					INT Depth = 0;
					for (; Kind < Words.size(); ++Kind)
						if (Words[Kind].Kind == '(')
							++Depth;
						else if (Words[Kind].Kind == ')' && !--Depth)
							break;
					continue;
				}
				if (Word.Kind != 'w' || !IsKeyword(Word.Text))
					return false;
				if (Word.Is("function") || Word.Is("event") || Word.Is("delegate") || Word.Is("operator") || Word.Is("preoperator") || Word.Is("postoperator") || Word.Is("state"))
				{
					bFound = true;
					break;
				}
			}
			if (!bFound)
				return false;
			if (Words[Kind].Is("state"))
			{
				Place = Kind + 1;
				if (Place < Words.size() && Words[Place].Kind == '(')
					SkipGroup('(', ')');
				if (Place >= Words.size() || Words[Place].Kind != 'w' || State.size())
					return false;
				const std::string Name = Words[Place].Text;
				SkipTo("{;");
				const size_t Index = Parts.size();
				Add(PART_State, Name, Start, Place);
				INT Depth = 0;
				while (Place < Words.size())
				{
					const char Sign = Words[Place].Kind;
					if (Sign == '{')
						++Depth;
					else if (Sign == '}' && --Depth <= 0)
					{
						++Place;
						break;
					}
					else if (Sign == ';' && !Depth)
						break;
					if (Depth != 1 || Sign != 'w' || !ReadPart(Name))
						++Place;
				}
				Parts[Index].EndLine = LastLine();
				return true;
			}
			// An operator may have signs instead of a name.
			Place = Kind + 1;
			if (Words[Kind].Is("operator") && Place < Words.size() && Words[Place].Kind == '(')
				SkipGroup('(', ')');
			SkipTo("(;");
			if (Place >= Words.size() || Words[Place].Kind != '(' || Place == Kind + 1)
			{
				Place = Start;
				return false;
			}
			size_t Name = Place - 1;
			while (Name > Kind + 1 && Words[Name].Kind != 'w' && Words[Name - 1].Kind != 'w' && Words[Name - 1].Kind != '>')
				--Name;
			const std::string Title = Join(Name, Place);
			SkipGroup('(', ')');
			const size_t Head = Place;
			if (Is(Place, "const"))
				++Place;
			if (Place < Words.size() && Words[Place].Kind == '{')
				SkipGroup('{', '}');
			FScriptPart& Part = Add(PART_Function, Title, Start, Head);
			Part.Line = Words[Name].Line;
			Part.Type = Words[Kind].Text;
			Part.State = State;
			Part.EndLine = LastLine();
			return true;
		}
	};
}

void FindParts(const std::vector<std::string>& Lines, std::vector<FScriptPart>& Parts)
{
	std::vector<FScriptWord> Words;
	ReadWords(Lines, Words);
	FPartReader(Words, Parts).Read();
}

void FindLocals(const std::vector<std::string>& Lines, const std::vector<FScriptPart>& Parts, INT Line, std::vector<FScriptLocal>& Locals)
{
	const FScriptPart* Function = NULL;
	for (const FScriptPart& Part : Parts)
		if (Part.Kind == PART_Function && Part.Line <= Line && Part.EndLine >= Line)
			Function = &Part;
	if (!Function)
		return;
	const std::vector<std::string> Body(Lines.begin() + Function->Line, Lines.begin() + Min<size_t>(Function->EndLine + 1, Lines.size()));
	std::vector<FScriptWord> Words;
	ReadWords(Body, Words);
	// Reads "Type Name, Name" up to one of the signs. Each parameter has a type of its own.
	const auto ReadList = [&](size_t& Place, bool bParameters)
	{
		std::string Type, Inner;
		size_t Name = 0;
		const auto Store = [&]
		{
			if (!Name || !Type.size())
				return;
			FScriptLocal Local;
			Local.Name = Words[Name].Text;
			Local.Type = Type;
			Local.Inner = Inner;
			Local.Line = Words[Name].Line + Function->Line;
			Local.Column = Words[Name].Column;
			Locals.push_back(Local);
		};
		for (; Place < Words.size(); ++Place)
		{
			const FScriptWord& Word = Words[Place];
			if (Word.Kind == ';' || Word.Kind == ')')
				break;
			if (Word.Kind == ',')
			{
				Store();
				Name = 0;
				if (bParameters)
					Type = Inner = "";
			}
			else if (Word.Kind == '<')
			{
				if (Name)
					Type = Words[Name].Text;
				Name = 0;
				for (++Place; Place < Words.size() && Words[Place].Kind != '>'; ++Place)
					Inner = Words[Place].Text;
			}
			else if (Word.Kind == '[')
				while (Place + 1 < Words.size() && Words[Place].Kind != ']')
					++Place;
			else if (Word.Kind == 'w')
			{
				if (Name)
					Type = Words[Name].Text;
				Name = Place;
			}
		}
		Store();
	};
	for (size_t Place = 0; Place < Words.size(); ++Place)
		if (Words[Place].Kind == '(' )
		{
			ReadList(++Place, true);
			break;
		}
	for (size_t Place = 0; Place < Words.size(); ++Place)
		if (Words[Place].Is("local"))
			ReadList(++Place, false);
}
