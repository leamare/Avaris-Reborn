// The log of the editor: the file, and the lines that its panel shows. Questions and progress come up as windows.
#include <SDL3/SDL.h>

#include "EditorLog.h"

FEditorLog GEditorLog;
FEditorMessages GEditorMessages;

void FEditorLog::Serialize(const TCHAR* Text, EName Event)
{
	FLogFile::Serialize(Text, Event);
	if (Event == NAME_Title || !GIsStarted)
		return;
	if (Lines.Num() >= MAX_LINES)
		Lines.Remove(0, MAX_LINES / 10);
	FLine& Line = *new(Lines) FLine;
	Line.Text = Text;
	Line.Event = Event;
	++Count;
}

UBOOL FEditorMessages::YesNof(const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	static const SDL_MessageBoxButtonData Buttons[] =
	{
		{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No" },
		{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes" },
	};
	const SDL_MessageBoxData Box = { SDL_MESSAGEBOX_WARNING, NULL, "Avaris Editor", appToAnsi(Text), 2, Buttons, NULL };
	int Chosen = 0;
	return SDL_ShowMessageBox(&Box, &Chosen) && Chosen == 1;
}

void FEditorMessages::BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow)
{
	FConsoleMessages::BeginSlowTask(Task, StatusWindow);
	if (Progress)
		Progress(Task, -1.f);
}

UBOOL VARARGS FEditorMessages::StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...)
{
	if (Progress)
	{
		TCHAR Text[4096];
		GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
		Progress(Text, Denominator > 0 ? Clamp((FLOAT)Numerator / Denominator, 0.f, 1.f) : -1.f);
	}
	return 1;
}

void FEditorMessages::MapCheck_Add(INT Type, void* Actor, const TCHAR* Message)
{
	FProblem& Problem = *new(Problems) FProblem;
	Problem.Type = Type;
	Problem.Actor = Actor ? ((AActor*)Actor)->GetFName() : FName(NAME_None);
	Problem.Text = Message;
}
