// The files that keep pictures which are made larger once, see Shapes.ini. For the renderers, which have the engine.
#pragma once

#include "TextureUpscale.h"

// Fills in what is known about the file, and takes the result from it if it is there.
inline void LoadEnlarged(FTextureUpscaleJob& Job, const FString& Name)
{
	guard(LoadEnlarged);
	Job.File = *FString::Printf(TEXT("Enlarged/%s.tex"), *Name.Locs());
	Job.Checksum = 0;
	for (const std::vector<BYTE>& Level : Job.Mips)
		Job.Checksum = appMemCrc(Level.data(), Level.size(), Job.Checksum);
	TArray<BYTE> Data;
	if (GFileManager->FileSize(Job.File.c_str()) > 0 && appLoadFileToArray(Data, Job.File.c_str()) && Data.Num())
		UnpackUpscaled(Job, &Data(0), Data.Num());
	unguard;
}

inline void SaveEnlarged(const FTextureUpscaleJob& Job)
{
	guard(SaveEnlarged);
	if (Job.File.empty() || Job.Loaded)
		return;
	const std::vector<uint8_t> Packed = PackUpscaled(Job);
	TArray<BYTE> Data;
	Data.Add(Packed.size());
	appMemcpy(&Data(0), Packed.data(), Packed.size());
	GFileManager->MakeDirectory(TEXT("Enlarged"), 1);
	if (!appSaveArrayToFile(Data, Job.File.c_str()))
		debugf(NAME_Warning, TEXT("%s can not be written"), Job.File.c_str());
	unguard;
}
