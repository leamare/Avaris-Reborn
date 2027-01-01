// Asks for a file.
#pragma once

#include "Engine.h"

void SortNames(TArray<FString>& Names);

class FFileDialog
{
public:
	enum EResult { Nothing, Chosen, Cancelled };

	// The extension is without a dot. Path may name a file or only a directory that ends with a slash.
	void Open(const TCHAR* Title, const TCHAR* Path, const TCHAR* Extension, UBOOL bSave);
	EResult Show(FString& Path);		// In every frame while it is open.

private:
	FString			Title, Directory, Extension, Problem;
	char			Name[256] = "", Filter[64] = "";
	UBOOL			bSave = 0, bOpening = 0;
	TArray<FString>	Files, Directories;

	void Read();
	UBOOL Check();
};
