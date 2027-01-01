// The debugger for scripts: starts the game, stops it at lines and shows its calls and variables.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "DebugLink.h"
#include "ScriptWindow.h"

struct SDL_Process;

class FDebugPanel
{
public:
	UBOOL	bOpen = 0;

	explicit FDebugPanel(FScriptWindow& InScripts);
	~FDebugPanel();
	FDebugPanel(const FDebugPanel&) = delete;

	// What it asks of the window of the editor.
	std::function<void(std::function<void()> Task)>				Later;
	std::function<SDL_Process*(const TArray<FString>& Options)>	StartGame;	// With the map as it is now.
	std::function<void()>										ComeForward;

	void LoadSettings();
	void SaveSettings() const;
	void Show();
	UBOOL Key(ImGuiKeyChord Keys);				// Gives 1 if the key was for the debugger.
	UBOOL Update();								// Reads what the game says. Gives 1 if something is new.
	UBOOL IsRunning() const						{ return Process != NULL; }
	UBOOL IsStopped() const						{ return !Calls.empty(); }
	UBOOL IsActive() const						{ return bActive; }

	void Start();								// Or go on.
	void Stop();

private:
	struct FBreakpoint
	{
		INT			Id;
		std::string	Class;						// "Engine.Pawn".
		INT			Line;
		std::string	Condition;
		UBOOL		bEnabled = 1;
		UBOOL		bUnreachable = 0;			// As far as the code is known.
	};

	struct FCall
	{
		std::string	Path, Object;
		INT			Offset, CodeSize;
		INT			Line = -1;
		UBOOL		bOtherCode = 0;				// The game has another version of it.
	};

	// A variable as the game tells it.
	struct FRow
	{
		std::string	Name, Type, Text;
		UBOOL		bOpens = 0, bChanged = 0;
	};
	struct FAnswer
	{
		std::vector<FRow>	Rows;
		INT					AskedAt = 0, KnownAt = 0;	// The stops that these belong to.
	};

	// The functions of a class.
	struct FClassCode
	{
		std::vector<FStatements>	Functions;
	};

	FScriptWindow&				Scripts;
	UBOOL						bActive = 0;

	std::vector<FBreakpoint>	Breakpoints;
	INT							NextId = 1;
	UBOOL						bStopAtNone = 0;
	std::vector<std::string>	Watches;
	char						NewWatch[256] = "";
	ImGuiTextFilter				VariableFilter;

	// The game.
	SDL_Process*				Process = NULL;
	FDebugLink					Link;
	std::string					Password;
	UBOOL						bConnected = 0;
	DOUBLE						QuitTime = 0.0;			// When it was asked to end.
	std::map<std::string, FClassCode>	Codes;			// By the class. As the game has them, so changes come with the next start.

	// Where it has stopped.
	std::vector<FCall>			Calls;					// The running one first.
	INT							CurrentCall = 0;
	INT							StopCount = 0;
	std::string					Reason;

	// A step goes on until another line begins.
	struct FStep
	{
		const char*	Word = NULL;						// What the game is told. NULL if there is none.
		std::string	Path;
		INT			Line = -1;
		size_t		Depth = 0;
	} Step;

	std::map<std::string, FAnswer>	Values, Insides;	// By the number of the call and the expression.
	std::map<INT, std::string>	Questions;
	INT							NextQuestion = 1;
	std::string					Editing;				// The expression whose value is being typed.
	char						NewValue[1024] = "";
	UBOOL						bEditFocus = 0;

	static UClass* FindClass(const std::string& Path);
	const FClassCode& CodeOf(const std::string& Class);
	const FStatements* FindCode(const std::string& Path);
	void Place(FBreakpoint& Breakpoint);
	void SendBreakpoints();
	void ShowMarks();
	void ReadMarks();
	void Toggle(FScriptDocument& Document, INT Line);

	void Handle(FDebugFields& Fields);
	void Stopped(const FDebugFields& Fields);
	void Ended();
	void Resume();
	void Go(const char* Word);
	void Select(INT Call);

	FAnswer& Ask(const char* Word, const std::string& Expression);
	std::string DescribeValue(FScriptDocument& Document, const FTextPlace& Place);

	void ShowBar();
	void ShowCalls();
	void ShowVariables();
	void ShowWatches();
	void ShowBreakpoints();
	void ShowRow(const FRow& Row, const std::string& Expression, INT Watch = -1);
	void ShowInside(const std::string& Expression);
};
