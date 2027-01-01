// The log of the editor: the file, and the lines that its panel shows. Questions and progress come up as windows.
#pragma once

#include <functional>

#include "Engine.h"
#include "Messages.h"

class FEditorLog : public FLogFile
{
public:
	enum { MAX_LINES = 5000 };

	struct FLine
	{
		FString	Text;
		EName	Event;
	};
	TArray<FLine>	Lines;
	INT				Count = 0;		// Ever written, so that the panel knows about new ones.

	virtual void Serialize(const TCHAR* Text, EName Event);
};

class FEditorMessages : public FConsoleMessages
{
public:
	// Shows how far a long task is. Less than zero stands for a task that does not know.
	std::function<void(const TCHAR* Task, FLOAT Done)> Progress;

	virtual UBOOL YesNof(const TCHAR* Format, ...);
	virtual void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow);
	virtual UBOOL VARARGS StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...);
};

extern FEditorLog GEditorLog;
extern FEditorMessages GEditorMessages;
