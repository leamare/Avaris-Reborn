// The messages of a program with windows: UnrealEd. It needs Window.h and the dialogs of the editor.
#pragma once

#include "Messages.h"

class FWindowErrors : public FErrorReport
{
protected:
	virtual void Show(const TCHAR* Text)
	{
		if (!GIsClient && !GIsEditor && GIsStarted)
			return;
		const FString Title = GConfig ? LocalizeError(TEXT("Critical"), TEXT("Window")) : TEXT("Critical Error At Startup");
		try
		{
			WCrashBoxDialog Dialog(*Title, Text);
			GIsCriticalError = 0;		// Or the window would not answer.
			Dialog.DoModal();
			GIsCriticalError = 1;
		}
		catch (...)
		{
			GIsCriticalError = 1;
			MessageBox(NULL, Text, *Title, MB_OK | MB_ICONERROR | MB_TASKMODAL);
		}
	}
};

class FWindowMessages : public FFeedbackContext
{
public:
	// The editor sets these when it has made its dialogs.
	DWORD	hWndProgressBar;
	DWORD	hWndProgressText;
	DWORD	hWndProgressDlg;
	DWORD	hWndMapCheckDlg;

	FWindowMessages() : hWndProgressBar(0), hWndProgressText(0), hWndProgressDlg(0), hWndMapCheckDlg(0), SlowTasks(0) {}

	virtual void Serialize(const TCHAR* Text, EName Event)
	{
		if (Event == NAME_UserPrompt && (GIsClient || GIsEditor))
			MessageBox(NULL, Text, LocalizeError(TEXT("Warning"), TEXT("Core")), MB_OK | MB_TASKMODAL);
		else
			debugf(NAME_Warning, TEXT("%s"), Text);
	}
	virtual UBOOL YesNof(const TCHAR* Format, ...)
	{
		TCHAR Question[4096];
		GET_VARARGS(Question, ARRAY_COUNT(Question), Format, Format);
		return (GIsClient || GIsEditor)
			&& MessageBox(NULL, Question, LocalizeError(TEXT("Question"), TEXT("Core")), MB_YESNO | MB_TASKMODAL) == IDYES;
	}

	virtual void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow)
	{
		ShowWindow((HWND)hWndProgressDlg, SW_SHOW);
		if (hWndProgressBar)
			SendMessage((HWND)hWndProgressBar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
		ShowProgress(Task);
		++SlowTasks;
		GIsSlowTask = 1;
	}
	virtual UBOOL VARARGS StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...)
	{
		TCHAR Text[4096];
		GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
		if (GIsSlowTask)
		{
			if (hWndProgressBar)
				SendMessage((HWND)hWndProgressBar, PBM_SETPOS, Denominator ? INT(100.0 * Numerator / Denominator) : 0, 0);
			ShowProgress(Text);
		}
		return 1;
	}
	virtual void EndSlowTask()
	{
		check(SlowTasks > 0);
		GIsSlowTask = --SlowTasks > 0;
		if (!GIsSlowTask)
			ShowWindow((HWND)hWndProgressDlg, SW_HIDE);
	}
	virtual void SetContext(FContextSupplier* Supplier) {}

	// The window with the mistakes of a map.
	virtual void MapCheck_Show()				{ TellMapCheck(WM_MC_SHOW); }
	virtual void MapCheck_ShowConditionally()	{ TellMapCheck(WM_MC_SHOW_COND); }	// Only when there are any.
	virtual void MapCheck_Hide()				{ TellMapCheck(WM_MC_HIDE); }
	virtual void MapCheck_Clear()				{ TellMapCheck(WM_MC_CLEAR); }
	virtual void MapCheck_Add(INT Type, void* Actor, const TCHAR* Message)
	{
		MAPCHECK Mistake;
		Mistake.Type = Type;
		Mistake.Actor = (AActor*)Actor;
		Mistake.Message = Message;
		TellMapCheck(WM_MC_ADD, &Mistake);
	}

private:
	INT	SlowTasks;

	void TellMapCheck(INT Command, const void* Data = NULL)
	{
		SendMessage((HWND)hWndMapCheckDlg, WM_COMMAND, Command, (LPARAM)Data);
	}
	void ShowProgress(const TCHAR* Text)
	{
		if (!hWndProgressBar || !hWndProgressText)
			return;
		SendMessage((HWND)hWndProgressText, WM_SETTEXT, 0, (LPARAM)Text);
		for (DWORD Window : { hWndProgressDlg, hWndProgressText, hWndProgressBar })
			UpdateWindow((HWND)Window);
		MSG Message;
		while (PeekMessage(&Message, (HWND)hWndProgressDlg, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&Message);
			DispatchMessage(&Message);
		}
	}
};
