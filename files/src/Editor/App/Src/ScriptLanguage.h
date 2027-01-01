// What the editor knows of the script language: the colours of its words and the parts of a text.
#pragma once

#include <string>
#include <vector>

#include "Engine.h"

enum EScriptColor
{
	COLOR_Text, COLOR_Keyword, COLOR_Type, COLOR_Number, COLOR_String, COLOR_Name, COLOR_Comment, COLOR_Macro, COLOR_Sign,
	COLOR_MAX
};

inline bool IsWordChar(char Char)	{ return (Char >= 'a' && Char <= 'z') || (Char >= 'A' && Char <= 'Z') || (Char >= '0' && Char <= '9') || Char == '_'; }

// Gives each character of the line its colour. bComment says whether the line starts inside of a comment, and then
// whether the next one does.
void ColorLine(const std::string& Line, bool& bComment, std::vector<BYTE>* Colors);

bool IsKeyword(const std::string& Word);
void AddKeywords(std::vector<std::string>& Words);

struct FScriptWord
{
	std::string	Text;
	INT			Line, Column;
	char		Kind;			// 'w' for a word, '0' for a number, '"' and '\'' for those, or the sign itself.

	bool Is(const char* Other) const;		// Without regard to case.
};

// The words up to a place, or all. Comments are left out.
void ReadWords(const std::vector<std::string>& Lines, std::vector<FScriptWord>& Words, INT EndLine = MAXINT, INT EndColumn = MAXINT);

enum EPartKind { PART_Class, PART_Variable, PART_Constant, PART_Enum, PART_Struct, PART_Function, PART_State, PART_Defaults, PART_Replication };

// Something that is declared in a script.
struct FScriptPart
{
	EPartKind	Kind;
	std::string	Name, Type;		// The type of a variable, or "event", "delegate" and so on.
	std::string	State;			// That a function is in.
	INT			Line, EndLine;
	std::string	Text;			// The declaration in one line.
};
void FindParts(const std::vector<std::string>& Lines, std::vector<FScriptPart>& Parts);

// The declaration of a local variable or parameter in front of a place.
struct FScriptLocal
{
	std::string	Name, Type, Inner;	// Of an array or a class: what is between < and >.
	INT			Line, Column;
};
void FindLocals(const std::vector<std::string>& Lines, const std::vector<FScriptPart>& Parts, INT Line, std::vector<FScriptLocal>& Locals);

bool IsSame(const std::string& A, const char* B);
bool IsSame(const std::string& A, const std::string& B);
