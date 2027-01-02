// Asks for a file.
#pragma once

#include "Engine.h"

void SortNames(TArray<FString>& Names);

class FFileDialog
{
public:
	enum EResult { Nothing, Chosen, Cancelled };

	// The extension is without a dot, several have a semicolon between them. Path may name a file or only a directory
	// that ends with a slash.
	void Open(const TCHAR* Title, const TCHAR* Path, const TCHAR* Extension, UBOOL bSave, UBOOL bSeveral = 0);
	EResult Show(FString& Path);		// In every frame while it is open.
	// All that were chosen with Ctrl and Shift.
	TArray<FString> GetPaths() const;

private:
	FString			Title, Directory, Problem;
	TArray<FString>	Extensions;
	char			Name[256] = "", Filter[64] = "";
	UBOOL			bSave = 0, bOpening = 0, bSeveral = 0;
	UBOOL			bAgain = 0;				// The name was no good, so the keyboard goes back to it.
	TArray<FString>	Files, Directories, Selected;
	INT				LastSelected = INDEX_NONE;

	void Read();
	void Select(INT File);
	UBOOL Check();
};
