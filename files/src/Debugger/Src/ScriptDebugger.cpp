// The side of the game: stops the script where the editor wants it and tells what the variables are.
#include "Engine.h"
#include "ScriptDebugger.h"

#include <map>
#include <unordered_map>

#include <SDL3/SDL.h>

#include "DebugLink.h"
#include "TypeNames.h"

static DOUBLE StoppedTime = 0.0;

DOUBLE TakeDebuggedTime()
{
	const DOUBLE Time = StoppedTime;
	StoppedTime = 0.0;
	return Time;
}

static std::string Lower(std::string Text)
{
	for (char& Letter : Text)
		Letter = (char)appToLower(Letter);
	return Text;
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

namespace
{
	// A variable, one item of it, or an object that is in none.
	struct FPlace
	{
		UProperty*	Property = NULL;
		BYTE*		Data = NULL;
		UBOOL		bAllItems = 0;		// Of a variable with a fixed number of them.
		UObject*	Object = NULL;
		UStruct*	Struct = NULL;		// Values of a class without an object: its defaults.
		UBOOL		bConstant = 0;		// Only Text.
		std::string	Text;

		UBOOL IsValid() const	{ return Property || Object || Struct || bConstant; }
	};

	struct FRow
	{
		std::string	Name, Type, Text;
		UBOOL		bOpens;
	};
}

static FPlace PlaceOf(UProperty* Property, BYTE* Base)
{
	FPlace Place;
	Place.Property = Property;
	Place.Data = Base + Property->Offset;
	Place.bAllItems = Property->ArrayDim > 1;
	return Place;
}

static FPlace Constant(const std::string& Text)
{
	FPlace Place;
	Place.bConstant = 1;
	Place.Text = Text;
	return Place;
}

static UObject* ObjectOf(const FPlace& Place)
{
	if (Place.Object)
		return Place.Object;
	return !Place.bAllItems && Place.Property && Place.Property->IsA(UObjectProperty::StaticClass()) ? *(UObject**)Place.Data : NULL;
}

// What has the variables inside of a value.
static UStruct* Inside(const FPlace& Place, BYTE*& Base)
{
	if (UObject* const Object = ObjectOf(Place))
	{
		Base = (BYTE*)Object;
		return Object->GetClass();
	}
	Base = Place.Data;
	if (Place.Struct)
		return Place.Struct;
	const UStructProperty* const Property = Place.bAllItems ? NULL : Cast<UStructProperty>(Place.Property);
	return Property ? Property->Struct : NULL;
}

static UArrayProperty* ListOf(const FPlace& Place)
{
	return Place.bAllItems ? NULL : Cast<UArrayProperty>(Place.Property);
}

static INT CountOf(const FPlace& Place)
{
	return Place.bAllItems ? Place.Property->ArrayDim : ListOf(Place) ? ((FArray*)Place.Data)->Num() : 0;
}

static FPlace ItemOf(const FPlace& Place, INT Index)
{
	FPlace Item;
	if (Index < 0 || Index >= CountOf(Place))
		return Item;
	if (UArrayProperty* const List = ListOf(Place))
	{
		Item.Property = List->Inner;
		Item.Data = (BYTE*)((FArray*)Place.Data)->GetData() + Index * List->Inner->ElementSize;
	}
	else
	{
		Item.Property = Place.Property;
		Item.Data = Place.Data + Index * Place.Property->ElementSize;
	}
	return Item;
}

static std::string TextOf(const FPlace& Place)
{
	enum { MAX_TEXT = 400 };
	if (Place.bConstant)
		return Place.Text;
	if (!Place.Property)
		return Place.Object ? Place.Object->GetFullName() : "";
	if (Place.bAllItems || ListOf(Place))
		return *FString::Printf(TEXT("%i items"), CountOf(Place));
	std::string Text;
	if (Place.Property->IsA(UStrProperty::StaticClass()))
		Text = std::string("\"") + **(FString*)Place.Data + "\"";
	else if (const UStructProperty* const Property = Cast<UStructProperty>(Place.Property))
	{
		// All of it. The export leaves out what is 0.
		for (TFieldIterator<UProperty> It(Property->Struct); It && Text.size() <= MAX_TEXT; ++It)
			Text += (Text.empty() ? "(" : ",") + std::string(It->GetName()) + "=" + TextOf(PlaceOf(*It, Place.Data));
		Text += ")";
	}
	else
	{
		// As in the export of properties: nobody asks how long it gets.
		static TCHAR Buffer[65536];
		Buffer[0] = 0;
		Place.Property->ExportTextItem(Buffer, Place.Data, NULL, PPF_Delimited);
		Text = Buffer;
	}
	return Text.size() > MAX_TEXT ? Text.substr(0, MAX_TEXT) + "..." : Text;
}

static FRow RowOf(const std::string& Name, const FPlace& Place)
{
	BYTE* Base;
	FRow Row;
	Row.Name = Name;
	Row.Type = Place.Property ? *DescribeType(Place.Property) : Place.Object ? Place.Object->GetClass()->GetName() : "";
	if (Place.bAllItems)
		Row.Type += *FString::Printf(TEXT("[%i]"), Place.Property->ArrayDim);
	Row.Text = TextOf(Place);
	Row.bOpens = CountOf(Place) > 0 || Inside(Place, Base);
	return Row;
}

/*-----------------------------------------------------------------------------
	Expressions: variables with what is inside of them, comparisons.
-----------------------------------------------------------------------------*/

namespace
{
	class FExpression
	{
	public:
		FExpression(const std::string& InText, FFrame* InFrame) : Text(InText), Frame(InFrame) {}

		FPlace Run()
		{
			const FPlace Result = Compare();
			Skip();
			return Pos == Text.size() ? Result : FPlace();
		}

	private:
		const std::string	Text;
		FFrame*				Frame;
		size_t				Pos = 0;

		void Skip()
		{
			while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\t'))
				++Pos;
		}

		UBOOL Match(const char* Sign)
		{
			Skip();
			const size_t Length = strlen(Sign);
			if (Text.compare(Pos, Length, Sign))
				return 0;
			Pos += Length;
			return 1;
		}

		std::string Word()
		{
			Skip();
			const size_t Start = Pos;
			while (Pos < Text.size() && (appIsAlnum(Text[Pos]) || Text[Pos] == '_'))
				++Pos;
			return Text.substr(Start, Pos - Start);
		}

		static UBOOL IsTrue(const FPlace& Place)
		{
			const std::string Value = Lower(TextOf(Place));
			return Place.IsValid() && Value != "false" && Value != "none" && Value != "\"\"" && Value != "" && (!IsNumber(Value) || appAtof(Value.c_str()) != 0.f);
		}

		static UBOOL IsNumber(const std::string& Value)
		{
			return Value.find_first_not_of("+-.0123456789") == std::string::npos && Value.find_first_of("0123456789") != std::string::npos;
		}

		static std::string Bare(const std::string& Value)
		{
			const size_t Quote = Value.find_first_of("'\"");
			return Lower(Quote != std::string::npos && Value.size() > Quote + 1 ? Value.substr(Quote + 1, Value.size() - Quote - 2) : Value);
		}

		FPlace Compare()
		{
			const FPlace Left = Term();
			static const char* const Signs[] = { "==", "!=", "~=", "<=", ">=", "<", ">" };
			for (const char* const Sign : Signs)
				if (Match(Sign))
				{
					const FPlace Right = Term();
					if (!Left.IsValid() || !Right.IsValid())
						return FPlace();
					const std::string A = TextOf(Left), B = TextOf(Right);
					const DOUBLE Order = IsNumber(A) && IsNumber(B) ? (DOUBLE)appAtof(A.c_str()) - appAtof(B.c_str()) : (DOUBLE)Bare(A).compare(Bare(B));
					const UBOOL bEqual = Order == 0.0;
					const UBOOL bResult = *Sign == '!' ? !bEqual : *Sign == '<' ? Order < 0.0 || (Sign[1] && bEqual) : *Sign == '>' ? Order > 0.0 || (Sign[1] && bEqual) : bEqual;
					return Constant(bResult ? "True" : "False");
				}
			return Left;
		}

		FPlace Term()
		{
			Skip();
			if (Pos < Text.size() && Text[Pos] == '!' && Text.compare(Pos, 2, "!="))
			{
				++Pos;
				const FPlace Value = Term();
				return Value.IsValid() ? Constant(IsTrue(Value) ? "False" : "True") : Value;
			}
			if (Match("("))
			{
				const FPlace Value = Compare();
				return Match(")") ? Value : FPlace();
			}
			if (Pos < Text.size() && (Text[Pos] == '"' || Text[Pos] == '\''))
			{
				const size_t End = Text.find(Text[Pos], Pos + 1);
				if (End == std::string::npos)
					return FPlace();
				const std::string Value = Text.substr(Pos, End + 1 - Pos);
				Pos = End + 1;
				return Constant(Value);
			}
			if (Pos < Text.size() && (appIsDigit(Text[Pos]) || Text[Pos] == '-' || Text[Pos] == '.'))
			{
				const size_t Start = Pos++;
				while (Pos < Text.size() && (appIsDigit(Text[Pos]) || Text[Pos] == '.'))
					++Pos;
				return Constant(Text.substr(Start, Pos - Start));
			}
			return Chain();
		}

		static FPlace Member(UStruct* Struct, BYTE* Base, const std::string& Name)
		{
			for (TFieldIterator<UProperty> It(Struct); It; ++It)
				if (!appStricmp(It->GetName(), Name.c_str()))
					return PlaceOf(*It, Base);
			return FPlace();
		}

		FPlace First(const std::string& Name)
		{
			FPlace Place;
			if (Name == "self")
				Place.Object = Frame->Object;
			else if (Name == "true" || Name == "false" || Name == "none")
				return Constant(Name == "true" ? "True" : Name == "false" ? "False" : "None");
			else if (Name == "default")
			{
				Place.Struct = Frame->Object->GetClass();
				Place.Data = Frame->Object->GetClass()->GetDefaultsSafe(0);
			}
			else
			{
				Place = LocalOf(Frame, Name);
				if (!Place.IsValid())
					Place = Member(Frame->Object->GetClass(), (BYTE*)Frame->Object, Name);
			}
			return Place;
		}

		FPlace Chain()
		{
			const std::string Name = Lower(Word());
			FPlace Place;
			if (Name.empty())
				return Place;
			if (Match("("))
			{
				// Another class for the same object.
				UClass* const Class = FindObject<UClass>(ANY_PACKAGE, Name.c_str());
				Place = Compare();
				if (!Class || !Match(")"))
					return FPlace();
				UObject* const Object = ObjectOf(Place);
				Place = FPlace();
				if (!Object || !Object->IsA(Class))
					return Constant("None");
				Place.Object = Object;
			}
			else
				Place = First(Name);
			while (Place.IsValid())
				if (Match("["))
				{
					const FPlace Index = Compare();
					if (!Match("]") || !Index.IsValid())
						return FPlace();
					Place = ItemOf(Place, appAtoi(TextOf(Index).c_str()));
				}
				else if (Match("."))
				{
					const std::string Next = Word();
					BYTE* Base = NULL;
					if (!appStricmp(Next.c_str(), TEXT("default")))
					{
						UObject* const Object = ObjectOf(Place);
						UClass* const Class = Object && Object->IsA(UClass::StaticClass()) ? (UClass*)Object : Object ? Object->GetClass() : NULL;
						Place = FPlace();
						Place.Struct = Class;
						Place.Data = Class ? Class->GetDefaultsSafe(0) : NULL;
						continue;
					}
					if (ListOf(Place) && !appStricmp(Next.c_str(), TEXT("length")))
						return Constant(*FString::Printf(TEXT("%i"), CountOf(Place)));
					UStruct* const Struct = Inside(Place, Base);
					Place = Struct ? Member(Struct, Base, Next) : FPlace();
				}
				else
					break;
			return Place;
		}

	public:
		// Of a parameter that belongs to the caller the frame only knows where it is.
		static FPlace LocalPlace(FFrame* Frame, UProperty* Property)
		{
			FPlace Place = PlaceOf(Property, Frame->Locals);
			if (Property->PropertyFlags & CPF_OutParm)
				for (const FOutParmRec* Parm = Frame->OutParms; Parm; Parm = Parm->NextOutParm)
					if (Parm->Property == Property)
						Place.Data = Parm->PropAddr;
			return Place;
		}

		static FPlace LocalOf(FFrame* Frame, const std::string& Name)
		{
			if (Frame->Node->IsA(UFunction::StaticClass()))
				for (TFieldIterator<UProperty> It(Frame->Node); It && It.GetStruct() == Frame->Node; ++It)
					if (!appStricmp(It->GetName(), Name.c_str()))
						return LocalPlace(Frame, *It);
			return FPlace();
		}

		static UBOOL Holds(const std::string& Condition, FFrame* Frame)
		{
			return IsTrue(FExpression(Condition, Frame).Run());
		}
	};

	/*-----------------------------------------------------------------------------
		The debugger.
	-----------------------------------------------------------------------------*/

	struct FBreakpoint
	{
		INT			CodeSize;		// Of the code that the editor knows.
		std::string	Condition;
	};
	typedef std::map<INT, FBreakpoint> FBreakpoints;

	struct FCall
	{
		FFrame*				Frame;
		UStruct*			Node;
		const FBreakpoints*	Breakpoints;
	};

	class FScriptDebugger : public UDebugger
	{
	public:
		FDebugLink Link;

		UBOOL WaitForStart()
		{
			for (const DOUBLE Start = appSeconds(); !bStarted && Link.IsOpen() && appSeconds() - Start < 20.0; )
			{
				Link.Wait(20);
				ReadMessages();
			}
			return bStarted && Link.IsOpen();
		}

		void Enter(FFrame& Stack)
		{
			Calls.push_back({ &Stack, Stack.Node, BreakpointsOf(Stack.Node) });
		}

		void Leave()
		{
			Calls.pop_back();
			// What C++ calls next is something else. Only steps into functions go on there.
			if (Calls.empty() && StepDepth != MAXINT)
				StepDepth = -1;
		}

		void Statement(FFrame& Stack)
		{
			if (Calls.empty())
				return;
			FCall& Call = Calls.back();
			if (Call.Node != Stack.Node)
			{
				Call.Node = Stack.Node;
				Call.Breakpoints = BreakpointsOf(Stack.Node);
			}
			if (bPause)
				Stop("pause");
			else if ((INT)Calls.size() <= StepDepth)
				Stop("step");
			else if (Call.Breakpoints)
			{
				const FBreakpoints::const_iterator Found = Call.Breakpoints->find(Stack.Position());
				if (Found != Call.Breakpoints->end() && (Found->second.Condition.empty() || FExpression::Holds(Found->second.Condition, &Stack)))
					Stop("break");
			}
		}

		void Tick()
		{
			Calls.clear();
			ReadMessages();
			if (Link.IsOpen())
				return;
			GDebugger = NULL;
			debugf(TEXT("The debugger has gone"));
		}

		void DebugInfo(const UObject*, const FFrame*, BYTE, INT, INT) {}

		void NotifyGC()
		{
			Known.clear();
			for (FCall& Call : Calls)
				Call.Breakpoints = BreakpointsOf(Call.Node);
		}

		void NotifyAccessedNone()
		{
			if (bStopAtNone)
				Stop("none");
		}

		UBOOL NotifyAssertionFailed(const INT Line)
		{
			if (!Link.IsOpen())
				return 0;
			Stop("assert");
			return 1;
		}

		UBOOL NotifyInfiniteLoop()
		{
			if (!Link.IsOpen())
				return 0;
			Stop("loop");
			return 1;
		}

	private:
		std::vector<FCall>								Calls;			// The last one runs.
		std::map<std::string, FBreakpoints>				Wanted;			// By the path of the function.
		std::unordered_map<UStruct*, const FBreakpoints*>	Known;
		INT		StepDepth = -1;			// Stops at the next statement with no more calls than this.
		UBOOL	bStarted = 0, bPause = 0, bStopped = 0, bStopAtNone = 0;

		const FBreakpoints* BreakpointsOf(UStruct* Node)
		{
			const auto Found = Known.find(Node);
			if (Found != Known.end())
				return Found->second;
			const auto Path = Wanted.find(Lower(Node->GetPathName()));
			const FBreakpoints* Result = NULL;
			if (Path != Wanted.end() && Path->second.size())
			{
				// The editor has the code of another version.
				if (Path->second.begin()->second.CodeSize == Node->Script.Num())
					Result = &Path->second;
				else
					Link.Send({ "other", Node->GetPathName() });
			}
			Known[Node] = Result;
			return Result;
		}

		void Stop(const char* Reason)
		{
			if (bStopped || Calls.empty() || !Link.IsOpen())
				return;
			const DOUBLE Start = appSeconds();
			bStopped = 1;
			bPause = 0;
			StepDepth = -1;

			// The player needs the mouse for the editor.
			INT Count = 0;
			SDL_Window** const Windows = SDL_GetWindows(&Count);
			std::vector<SDL_Window*> Holding, Grabbing;
			for (INT Index = 0; Index < Count; ++Index)
			{
				if (SDL_GetWindowRelativeMouseMode(Windows[Index]))
				{
					SDL_SetWindowRelativeMouseMode(Windows[Index], false);
					Holding.push_back(Windows[Index]);
				}
				if (SDL_GetWindowMouseGrab(Windows[Index]))
				{
					SDL_SetWindowMouseGrab(Windows[Index], false);
					Grabbing.push_back(Windows[Index]);
				}
			}
			SDL_free(Windows);

			SendStop(Reason);
			while (bStopped && Link.IsOpen())
			{
				Link.Wait(15);
				ReadMessages();
				SDL_PumpEvents();
			}
			bStopped = 0;
			for (SDL_Window* const Window : Grabbing)
				SDL_SetWindowMouseGrab(Window, true);
			for (SDL_Window* const Window : Holding)
				SDL_SetWindowRelativeMouseMode(Window, true);
			GInitRunaway();
			StoppedTime += appSeconds() - Start;
		}

		// The calls follow, the running one first: path, place in the code, size of the code, object.
		void SendStop(const char* Reason)
		{
			FDebugFields Fields = { "stopped", Reason };
			for (size_t Index = Calls.size(); Index-- > 0; )
			{
				const FFrame& Frame = *Calls[Index].Frame;
				Fields.push_back(Frame.Node->GetPathName());
				Fields.push_back(std::to_string(Frame.Code ? Frame.Position() : 0));
				Fields.push_back(std::to_string(Frame.Node->Script.Num()));
				Fields.push_back(Frame.Object->GetFullName());
			}
			Link.Send(Fields);
		}

		void Go(INT Depth)
		{
			StepDepth = Depth;
			bStopped = 0;
		}

		void ReadMessages()
		{
			for (FDebugFields Fields; Link.Receive(Fields); )
			{
				Fields.resize(Max<size_t>(Fields.size(), 5));
				Handle(Fields);
			}
		}

		void Handle(const FDebugFields& Fields)
		{
			const std::string& Word = Fields[0];
			if (Word == "start")
				bStarted = 1;
			else if (Word == "break")
			{
				Wanted[Lower(Fields[1])][appAtoi(Fields[2].c_str())] = { appAtoi(Fields[3].c_str()), Fields[4] };
				NotifyGC();
			}
			else if (Word == "clear")
			{
				Wanted.clear();
				NotifyGC();
			}
			else if (Word == "none")
				bStopAtNone = Fields[1] == "1";
			else if (Word == "pause")
				bPause = !bStopped;
			else if (Word == "quit")
			{
				appRequestExit(0);
				Wanted.clear();
				NotifyGC();
				Go(-1);
			}
			else if (!bStopped)
				return;
			else if (Word == "go")
				Go(-1);
			else if (Word == "into")
				Go(MAXINT);
			else if (Word == "over")
				Go((INT)Calls.size());
			else if (Word == "out")
				Go((INT)Calls.size() - 1 > 0 ? (INT)Calls.size() - 1 : -1);
			else
			{
				const INT Index = (INT)Calls.size() - 1 - appAtoi(Fields[2].c_str());
				if (Index >= 0 && Index < (INT)Calls.size())
					Answer(Word, Fields, Calls[Index].Frame);
			}
		}

		void Answer(const std::string& Word, const FDebugFields& Fields, FFrame* Frame)
		{
			FDebugFields Out = { Word, Fields[1] };
			const auto Add = [&Out](const FRow& Row)
			{
				Out.push_back(Row.Name);
				Out.push_back(Row.Type);
				Out.push_back(Row.Text);
				Out.push_back(Row.bOpens ? "1" : "0");
			};
			const FPlace Place = Fields[3].empty() ? FPlace() : FExpression(Fields[3], Frame).Run();
			if (Word == "set")
			{
				if (Place.Property && !Place.bAllItems)
					Place.Property->ImportText(Fields[4].c_str(), Place.Data, PPF_Delimited);
				return;
			}
			if (Word == "value")
			{
				if (Place.IsValid())
					Add(RowOf(Fields[3], Place));
			}
			else if (Word == "inside")
			{
				enum { MAX_ITEMS = 1000 };
				BYTE* Base = NULL;
				if (Fields[3].empty())
				{
					FPlace Self;
					Self.Object = Frame->Object;
					Add(RowOf("Self", Self));
					if (Frame->Node->IsA(UFunction::StaticClass()))
						for (TFieldIterator<UProperty> It(Frame->Node); It && It.GetStruct() == Frame->Node; ++It)
							if (!(It->PropertyFlags & CPF_ReturnParm))
								Add(RowOf(It->GetName(), FExpression::LocalPlace(Frame, *It)));
				}
				else if (const INT Count = CountOf(Place))
					for (INT Index = 0; Index < Min<INT>(Count, MAX_ITEMS); ++Index)
						Add(RowOf("[" + std::to_string(Index) + "]", ItemOf(Place, Index)));
				else if (UStruct* const Struct = Inside(Place, Base))
					for (TFieldIterator<UProperty> It(Struct); It; ++It)
						Add(RowOf(It->GetName(), PlaceOf(*It, Base)));
			}
			else
				return;
			Link.Send(Out);
		}
	};
}

void StartDebugger()
{
	guard(StartDebugger);
	INT Port = 0;
	TCHAR Key[64] = TEXT("");
	if (!Parse(appCmdLine(), TEXT("DEBUGGER="), Port) || !Port)
		return;
	Parse(appCmdLine(), TEXT("DEBUGKEY="), Key, ARRAY_COUNT(Key));
	static FScriptDebugger Debugger;
	if (Debugger.Link.Connect(Port))
	{
		Debugger.Link.Send({ "hello", Key });
		if (Debugger.WaitForStart())
		{
			GDebugger = &Debugger;
			debugf(TEXT("The editor follows the scripts"));
			return;
		}
	}
	debugf(NAME_Warning, TEXT("There is no debugger at port %i"), Port);
	unguard;
}
