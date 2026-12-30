// Where the messages of the engine go: into the log file, to the console, and at the end of a program that failed.
#pragma once

// The log. The file is made with the first message. Its name comes from LOG= or ABSLOG= on the command line or from the
// name of the program, unless somebody writes one into Filename before that.
class FLogFile : public FOutputDevice
{
public:
	FArchive*	LogAr;
	TCHAR		Filename[1024];

	CORE_API FLogFile();
	CORE_API virtual ~FLogFile();
	CORE_API virtual void Serialize(const TCHAR* Text, EName Event);
	CORE_API virtual void Flush();

private:
	UBOOL	bFailed;		// The file could not be made, and is not tried again.
	UBOOL	bInError;

	void Open();
	void Write(const TCHAR* Text, EName Event);
};

// Takes the message of an error that ends the program. The error goes up as an exception, every function on the way adds
// its name to GErrorHist, and the program calls HandleError at the end.
class FErrorReport : public FOutputDeviceError
{
public:
	CORE_API FErrorReport();
	CORE_API virtual void Serialize(const TCHAR* Text, EName Event);
	CORE_API virtual void HandleError();

protected:
	virtual void Show(const TCHAR* Text) = 0;

private:
	INT		MessageLength;	// Without the names of the functions.
	UBOOL	bFriendly;		// Made for the player, who need not see those names.
};

class FConsoleErrors : public FErrorReport
{
protected:
	CORE_API virtual void Show(const TCHAR* Text);
};

// Warnings and questions on the console.
class FConsoleMessages : public FFeedbackContext
{
public:
	FOutputDevice*	AuxOut;		// Gets everything too.

	CORE_API FConsoleMessages();
	CORE_API virtual void Serialize(const TCHAR* Text, EName Event);
	CORE_API virtual UBOOL YesNof(const TCHAR* Format, ...);
	CORE_API virtual void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow);
	CORE_API virtual void EndSlowTask();
	CORE_API virtual UBOOL VARARGS StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...);
	CORE_API virtual void SetContext(FContextSupplier* Supplier);

private:
	FContextSupplier*	Context;	// Knows where a warning comes from.
	INT					SlowTasks;
};
