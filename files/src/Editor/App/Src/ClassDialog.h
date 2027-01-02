// Asks how a class is to be called that is made from something in the map, and tells how it went.
#pragma once

#include <functional>

#include "Engine.h"

class FClassDialog
{
public:
	// Writes the script and gives its path, or nothing if it went wrong.
	typedef std::function<FString(const TCHAR* Package, const TCHAR* Class, FString& Problem)> FWriter;

	void Open(const TCHAR* Suggested);		// The name without the digits at its end.
	// In every frame. Options are further lines of the dialog. OpenScript is called while the frame is made.
	void Show(const FWriter& Write, const std::function<void(const FString& Path)>& OpenScript, const std::function<void()>& Options = nullptr);

private:
	UBOOL			bOpening = 0;
	char			ClassName[64] = "", PackageName[64] = "MyPackage";
	FString			Path, Problem;
};
