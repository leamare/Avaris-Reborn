// The compiler of scripts: classes made here from text have to compile, run and give the right values, and mistakes
// have to be found.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "ScriptCompiler.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <string>

extern "C" { TCHAR GPackage[] = TEXT("CompilerTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

// Keeps what the compiler says.
class FListener : public FFeedbackContext
{
public:
	std::string Said;
	FContextSupplier* Context = NULL;
	void Serialize(const TCHAR* Text, EName Event)
	{
		if (Event == NAME_Error)
			++ErrorCount;
		if (Event == NAME_Warning || Event == NAME_ExecWarning)
			++WarningCount;
		if (Event == NAME_Error || Event == NAME_Warning || Event == NAME_ExecWarning)
			Said += std::string(Context ? *Context->GetContext() : TEXT("")) + ": " + Text + "\n";
	}
	UBOOL YesNof(const TCHAR* Format, ...)					{ return 0; }
	void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow)	{}
	void EndSlowTask()										{}
	UBOOL VARARGS StatusUpdatef(INT Done, INT All, const TCHAR* Format, ...)	{ return 1; }
	void SetContext(FContextSupplier* InContext)				{ Context = InContext; }
	void Forget() { Said.clear(); ErrorCount = WarningCount = 0; }
};
static FListener Listener;
static UPackage* Package;
static INT ClassNumber = 0;

// What Core.u would bring along.
static const char* const Operators =
	"native(129) static final preoperator bool ! (bool A);\n"
	"native(130) static final operator(30) bool && (bool A, skip bool B);\n"
	"native(132) static final operator(32) bool || (bool A, skip bool B);\n"
	"native(242) static final operator(24) bool == (bool A, bool B);\n"
	"native(143) static final preoperator int - (int A);\n"
	"native(144) static final operator(16) int * (int A, int B);\n"
	"native(145) static final operator(16) int / (int A, int B);\n"
	"native(146) static final operator(20) int + (int A, int B);\n"
	"native(147) static final operator(20) int - (int A, int B);\n"
	"native(150) static final operator(24) bool < (int A, int B);\n"
	"native(151) static final operator(24) bool > (int A, int B);\n"
	"native(154) static final operator(24) bool == (int A, int B);\n"
	"native(155) static final operator(26) bool != (int A, int B);\n"
	"native(161) static final operator(34) int += (out int A, int B);\n"
	"native(165) static final postoperator int ++ (out int A);\n"
	"native(171) static final operator(16) float * (float A, float B);\n"
	"native(174) static final operator(20) float + (float A, float B);\n"
	"native(176) static final operator(24) bool < (float A, float B);\n"
	"native(112) static final operator(40) string $ (coerce string A, coerce string B);\n"
	"native(122) static final operator(24) bool == (string A, string B);\n"
	"native(114) static final operator(24) bool == (Object A, Object B);\n"
	"native(119) static final operator(26) bool != (Object A, Object B);\n";

static UClass* Import(const char* Name, const std::string& Text)
{
	return ImportScriptClass(Package, Name, Text.c_str(), RF_Public | RF_Standalone, &Listener);
}

enum EMarks { MARKS_None, MARKS_Lines, MARKS_Debugger };

static UBOOL Compile(UClass* Base, EMarks Marks)
{
	FCompileOptions Options;
	Options.Base = Base;
	Options.Silent = 1;
	Options.LineNumbers = Marks == MARKS_Lines;
	Options.DebugInfo = Marks == MARKS_Debugger;
	return CompileScripts(Options, &Listener);
}

// A class with this inside.
static UClass* Make(const std::string& Body, EMarks Marks = MARKS_None, const char* Base = "ScriptBase")
{
	Listener.Forget();
	const std::string Name = "Script" + std::to_string(++ClassNumber) + "Class";
	UClass* const Class = Import(Name.c_str(), "class " + Name + " extends " + Base + ";\n" + Body);
	return Class && Compile(Class, Marks) ? Class : NULL;
}

static INT Call(UObject* Object, const char* Name)
{
	INT Result = 0x7fffffff;
	UFunction* const Function = Object->FindFunction(FName(Name));
	if (Function)
		Object->ProcessEvent(Function, &Result);
	return Result;
}

// Whether "function int F()" with this body gives the number, whatever marks the code has.
static void ExpectResult(const std::string& Body, INT Result, const std::string& Members = "")
{
	for (INT Marks = MARKS_None; Marks <= MARKS_Debugger; ++Marks)
	{
		UClass* const Class = Make(Members + "\nfunction int F()\n{\n" + Body + "\n}\n", (EMarks)Marks);
		if (!Class)
			fprintf(stderr, "%s", Listener.Said.c_str());
		Expect(Class != NULL, ("compiles: " + Body).c_str());
		if (!Class)
			return;
		const INT Given = Call(UObject::StaticConstructObject(Class), "F");
		if (Given != Result)
			fprintf(stderr, "marks %i: %i instead of %i\n", Marks, Given, Result);
		Expect(Given == Result, Body.c_str());
	}
}

// Whether the compiler finds the mistake and says so in the right line.
static void ExpectError(const std::string& Body, const char* Message, INT Line = 0)
{
	const UClass* const Class = Make(Body);
	const bool HasLine = !Line || Listener.Said.find("(" + std::to_string(Line) + ")") != std::string::npos;
	if (Class || Listener.Said.find(Message) == std::string::npos || !HasLine)
	{
		fprintf(stderr, "said: %s", Listener.Said.c_str());
		Expect(false, Body.c_str());
	}
}

/*-----------------------------------------------------------------------------
	What works.
-----------------------------------------------------------------------------*/

static void TestExpressions()
{
	ExpectResult("return 2 + 3 * 4;", 14);
	ExpectResult("return (2 + 3) * 4;", 20);
	ExpectResult("return 20 - 3 - 4;", 13);
	ExpectResult("return -3 + 5;", 2);
	ExpectResult("return 0x1F;", 31);
	ExpectResult("return 2.6 * 2.0;", 5);
	ExpectResult("local string S; S = \"a\" $ 12 $ \"b\"; return int(S == \"a12b\");", 1);
	ExpectResult("local int A; A = 5; A += 2; A++; return A;", 8);
	ExpectResult("local byte B; B = 250; return B;", 250);
	ExpectResult("return Len3('abc');", 1, "function int Len3(name N) { if (N == 'abc') return 1; return 0; }\n"
		"native(254) static final operator(24) bool == (name A, name B);");
}

static void TestChoices()
{
	ExpectResult("return true ? 1 : 2;", 1);
	ExpectResult("return false ? 1 : 2;", 2);
	ExpectResult("return 1 < 2 ? 3 : 4;", 3);
	ExpectResult("return (5 > 2 && 1 > 2) ? 3 : 4;", 4);
	// The nearest bool is the condition.
	ExpectResult("return int(3 < (true) ? 4 : 2);", 1);
	ExpectResult("return int(3 < (false) ? 4 : 2);", 0);
	ExpectResult("local bool B; return B ? 1 : true ? 2 : 3;", 2);
	// The right side does not run if the left one decides.
	ExpectResult("local bool B; B = false && Touch(); B = true || Touch(); return Count;", 0,
		"var int Count;\nfunction bool Touch() { Count++; return true; }");
}

static void TestStatements()
{
	ExpectResult("local int i, Sum; for (i = 0; i < 10; i++) { if (i == 3) continue; if (i == 6) break; Sum += i; } return Sum;", 12);
	ExpectResult("local int i; while (i < 7) i++; return i;", 7);
	ExpectResult("local int i; do { i++; } until (i > 4); return i;", 5);
	ExpectResult("local int i; do i++; until (i > 4); return i;", 5);
	ExpectResult("if (1 > 2) return 1; else if (2 > 1) return 2; else return 3;", 2);
	ExpectResult("switch (2) { case 1: return 10; case 2: case 3: return 20; default: return 30; }", 20);
	ExpectResult("local int A; switch (7) { case 1: A = 1; break; default: A = 9; } return A;", 9);
	ExpectResult("local int A; switch (1) { case 1: A = 1; case 2: A += 5; break; case 3: A += 50; } return A;", 6);
	ExpectResult("local string S; S = \"x\"; switch (S) { case \"y\": return 1; case \"X\": return 2; } return 3;", 2);
	ExpectResult("local int i; goto Behind; i = 5; Behind: i++; return i;", 1);
}

static void TestMembers()
{
	ExpectResult("Fill(); return A.X + A.Y * 10;", 43, "struct Pair { var int X, Y; };\nvar Pair A;\nfunction Fill() { A.X = 3; A.Y = 4; }");
	ExpectResult("local int L[4]; L[2] = 6; L[1 + 1] += 1; return L[2] + ArrayCount(L);", 11);
	ExpectResult("local array<int> L; L.Length = 3; L[1] = 5; L.Insert(0, 2); L.Remove(4, 1); return L.Length * 10 + L[3];", 45);
	ExpectResult("local ScriptBase O; O = new(None) class'ScriptBase'; O.Number = 6; return O.Number + Self.Number;", 6);
	ExpectResult("return class'ScriptBase'.default.Preset + default.Preset;", 24);
	ExpectResult("return class'ScriptBase'.static.Twice(21);", 42);
	ExpectResult("return Overridden() * 10 + Super.Overridden();", 21, "function int Overridden() { return 2; }");
	ExpectResult("local Object O; O = Self; return int(ScriptBase(O) != None) + int(Commandlet(O) == None);", 2);
	ExpectResult("local int A; Give(A, 5); return A;", 5, "function Give(out int A, int B) { A = B; }");
	ExpectResult("return Some(1) * 10 + Some(1, 5);", 16, "function int Some(int A, optional int B) { return A + B; }");
	ExpectResult("return EColor.EnumCount * 10 + int(EColor.C_Green) + int(EColor.C_Blue);", 33, "enum EColor { C_Red, C_Green, C_Blue };");
	ExpectResult("return Limit * 2;", 24, "const Limit = 12;");
	ExpectResult("OnAsk = Answer; return OnAsk(4);", 40, "delegate int OnAsk(int A) { return A; }\nfunction int Answer(int A) { return A * 10; }");
	ExpectResult("return OnAsk(4);", 4, "delegate int OnAsk(int A) { return A; }");
	ExpectResult("local ScriptBase O; O = None; return O.Number + 1;", 1);
}

static void TestMacros()
{
	ExpectResult("return `Six + `Sum(2, 3);", 11, "`define(Six, 6)\n`define(Sum, `(`1 + `2`))");
	ExpectResult("/* return 1; */ return 2; // return 3;", 2);
}

static void TestDefaults()
{
	UClass* const Class = Make(
		"enum EMode { M_First, M_Second };\n"
		"struct Pair { var int X; var string Name; };\n"
		"const Seven = 7;\n"
		"var int A, L[3];\nvar float R;\nvar bool B;\nvar EMode Mode;\nvar Pair P;\nvar array<int> D;\nvar string S;\nvar ScriptBase O;\nvar class<Object> C;\n"
		"function int F() { return A + L[0] * 10 + L[2] * 100; }\n"
		"function int G() { return Mode * 1000 + P.X * 100 + D.Length * 10 + D[1]; }\n"
		"function int H() { return int(B) + int(S == \"a b\") + int(P.Name == \"c\") + int(O != None) + int(C == class'ScriptBase'); }\n"
		"function int I() { return O.Number; }\n"
		"defaultproperties\n{\n\tBegin Object Class=ScriptBase Name=Inner\n\t\tNumber=77\n\tEnd Object\n"
		"\tA=5\n\tL(0)=1\n\tL(2)=Seven\n\tR=1.5\n\tB=True\n\tMode=M_Second\n\tP=(X=3,Name=\"c\")\n\tD(0)=4\n\tD(1)=6\n\tS=\"a b\"\n\tO=ScriptBase'Inner'\n\tC=class'ScriptBase'\n}\n");
	if (!Class)
		fprintf(stderr, "%s", Listener.Said.c_str());
	Expect(Class != NULL, "a class with default properties compiles");
	if (!Class)
		return;
	UObject* const Object = UObject::StaticConstructObject(Class);
	Expect(Call(Object, "F") == 715, "default numbers");
	Expect(Call(Object, "G") == 1326, "default enumeration, structure and array");
	Expect(Call(Object, "H") == 5, "default texts, objects and classes");
	Expect(Call(Object, "I") == 77, "an object in the default properties");
	Expect(Listener.WarningCount == 0, "no warnings about them");

	Make("var int A;\ndefaultproperties\n{\n\tA=1\n\tNothing=2\n}\n");
	Expect(Listener.Said.find("Nothing") != std::string::npos, "an unknown default property is reported");
}

static void TestStates()
{
	UClass* const Class = Make(
		"var int A;\n"
		"function int F() { return 1; }\nfunction int G() { return Global.F(); }\n"
		"state One\n{\n\tfunction int F() { return 2; }\nBegin:\n\tA = 5;\n\tstop;\n}\n"
		"state Two extends One\n{\n\tignores G;\n}\n");
	if (!Class)
		fprintf(stderr, "%s", Listener.Said.c_str());
	Expect(Class != NULL, "a class with states compiles");
	if (!Class)
		return;
	UState* const One = FindField<UState>(Class, TEXT("One")), *const Two = FindField<UState>(Class, TEXT("Two"));
	Expect(One && Two && Two->GetSuperState() == One, "a state extends another");
	Expect(One && One->LabelTableOffset != MAXWORD, "a state has labels");
	Expect(One && One->FuncMap.Find(FName(TEXT("F"))), "a state has functions");
}

// Only what has changed is compiled again.
static void TestChanges()
{
	UClass* const Class = Make("function int F() { return 1; }");
	UClass* const Derived = Make("function int G() { return F() + 1; }", MARKS_None, Class->GetName());
	Expect(Class && Derived, "two classes compile");
	if (!Class || !Derived)
		return;
	Expect(AreScriptsUpToDate(Class, Listener), "they are up to date");
	Class->ScriptText->Text = FString(TEXT("class ")) + Class->GetName() + TEXT(" extends ScriptBase;\nvar int New;\nfunction int F() { return 5; }\n");
	Expect(!AreScriptsUpToDate(Class, Listener), "a change is seen");
	Expect(Compile(UObject::StaticClass(), MARKS_None), "both compile again");
	Expect(AreScriptsUpToDate(Class, Listener), "they are up to date again");
	Expect(Call(UObject::StaticConstructObject(Derived), "G") == 6, "the class that extends the changed one is compiled too");
}

/*-----------------------------------------------------------------------------
	What does not.
-----------------------------------------------------------------------------*/

static void TestErrors()
{
	ExpectError("function F() { local int A; A = \"x\"; }", "Type mismatch");
	ExpectError("function F()\n{\n\tB = 1;\n}", "'B'", 4);
	ExpectError("function F() { G(1); }\nfunction G() {}", "'G'");
	ExpectError("function F() { G(); }\nfunction G(int A) {}", "'G'");
	ExpectError("function F() { return 1; }", "");
	ExpectError("function F() { break; }", "'Break'");
	ExpectError("function F() { continue; }", "'Continue'");
	ExpectError("function F() { goto Nowhere; }", "Nowhere");
	ExpectError("function F() { if (1) return; }", "");
	ExpectError("function F() { 1 = 2; }", "");
	ExpectError("function F() { local int A; A = 1 + ; }", "");
	ExpectError("function F() { local int A; A = (1; }", "");
	ExpectError("function F() { ", "");
	ExpectError("function F() { switch (1) { default: break; case 1: break; } }", "default");
	ExpectError("var int A;\nvar int A;", "A", 3);
	ExpectError("var Nothing A;", "Nothing");
	ExpectError("function F() {}\nvar int A;", "");
	ExpectError("function F() {}\nfunction F() {}", "F");
	ExpectError("static function F() { Number = 1; }", "default values");
	ExpectError("function F() { local string S; S = \"open; }\n", "");
	Make("/* open");
	Expect(Listener.Said.find("comment") != std::string::npos, "a comment without an end is reported");
	ExpectError("struct S { var S Inner; };", "itself");
	ExpectError("function int Overridden(int A) { return 1; }", "Overridden");
	ExpectError("state A extends B { }", "B");
	ExpectError("var int A;\ndefaultproperties\n{\n\tBegin Object Class=Nothing Name=X\n\t\tA=2\n\tEnd Object\n}\n", "Nothing");

	// Every function with a mistake is named, not only the first one.
	ExpectError("function F() { X = 1; }\nfunction G() { Y = 1; }", "'Y'");
	Expect(Listener.ErrorCount == 2, "both mistakes are reported");

	Listener.Forget();
	Expect(!Import("Wrong", "clas Wrong extends Object;"), "a file without a class");
	Expect(Listener.ErrorCount == 1, "is reported");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = GIsEditor = 1;
	Package = UObject::CreatePackage(NULL, TEXT("TestScripts"));
	Import("ScriptBase", std::string("class ScriptBase extends Object;\nvar int Number;\nvar int Preset;\n") + Operators
		+ "static function int Twice(int A) { return A * 2; }\nfunction int Overridden() { return 1; }\n"
		"defaultproperties\n{\n\tPreset=12\n}\n");
	Expect(Compile(FindObject<UClass>(Package, TEXT("ScriptBase")), MARKS_None), "the base class compiles");
	fprintf(stderr, "%s", Listener.Said.c_str());
	if (!Failures)
	{
		TestExpressions();
		TestChoices();
		TestStatements();
		TestMembers();
		TestMacros();
		TestDefaults();
		TestStates();
		TestChanges();
		TestErrors();
	}
	if (!Failures)
		printf("The compiler of scripts works.\n");
	appPreExit();
	return Failures != 0;
}
