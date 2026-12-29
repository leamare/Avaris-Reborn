// Started from the network code of OpenUT2k4 (Net/UE2NetDownload.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for Unreal Championship 2.
//
// A file arrives under a temporary name and moves to the cache as <GUID>.uxx when it is complete.
// cache.ini there keeps the names.
#include "Engine.h"
#include "UnNet.h"
#include "FConfigCacheIni.h"

IMPLEMENT_CLASS(UDownload);
IMPLEMENT_CLASS(UChannelDownload);

static const FLOAT ProgressSeconds = 4.f;

static FString InCache(const TCHAR* Name)
{
	return GSys->CachePath + PATH_SEPARATOR + Name;
}

/*-----------------------------------------------------------------------------
	Any download.
-----------------------------------------------------------------------------*/

void UDownload::StaticConstructor()
{
	DownloadParams = TEXT("");
	UseCompression = 0;
}

void UDownload::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Ar << Connection;
}

void UDownload::Destroy()
{
	if (RecvFileAr)
	{
		CloseFile();
		GFileManager->Delete(TempFilename);
	}
	if (Connection && Connection->Download == this)
		Connection->Download = NULL;
	Connection = NULL;
	Super::Destroy();
}

void UDownload::ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression)
{
	Connection = InConnection;
	PackageIndex = InPackageIndex;
	Info = &(*Connection->PackageMap->List)(PackageIndex);
}

// The player can do without some files, a different announcer for example.
UBOOL UDownload::TrySkipFile()
{
	if (!RecvFileAr || !(Info->PackageFlags & PKG_ClientOptional))
		return 0;
	SkippedFile = 1;
	return 1;
}

// The first error is the one that counts.
void UDownload::DownloadError(const TCHAR* Message)
{
	if (!*Error)
		appStrncpy(Error, Message, ARRAY_COUNT(Error));
}

bool UDownload::OpenFile()
{
	if (RecvFileAr)
		return true;
	debugf(NAME_DevNet, TEXT("Receiving package '%s'"), Info->Parent->GetName());
	GFileManager->MakeDirectory(*GSys->CachePath, 0);
	appCreateTempFilename(*GSys->CachePath, TempFilename);
	RecvFileAr = GFileManager->CreateFileWriter(TempFilename);
	if (!RecvFileAr)
		DownloadError(LocalizeError(TEXT("NetOpen"), TEXT("Engine")));
	return RecvFileAr != NULL;
}

void UDownload::CloseFile()
{
	delete RecvFileAr;
	RecvFileAr = NULL;
}

// Without data it only shows the name of the file.
void UDownload::ReceiveData(BYTE* Data, INT Count)
{
	if (*Error || !OpenFile())
		return;

	// The server has told the size. Whoever sends more fills the disk.
	if (!IsCompressed && Count > Info->FileSize - Transfered)
	{
		DownloadError(LocalizeError(TEXT("NetSize"), TEXT("Engine")));
		return;
	}
	if (Count > 0)
		RecvFileAr->Serialize(Data, Count);
	if (RecvFileAr->IsError())
	{
		DownloadError(*FString::Printf(LocalizeError(TEXT("NetWrite"), TEXT("Engine")), TempFilename));
		return;
	}
	Transfered += Count;
	ShowProgress();
}

void UDownload::ShowProgress()
{
	const TCHAR* Kind = Info->PackageFlags & PKG_ClientOptional ? TEXT("ReceiveOptionalFile") : TEXT("ReceiveFile");
	const FString Name = FString::Printf(LocalizeProgress(Kind, TEXT("Engine")), Info->Parent->GetName());
	const FLOAT Percent = Info->DownloadSize > 0 ? 100.f * Transfered / Info->DownloadSize : 0.f;
	const FString Size = FString::Printf(LocalizeProgress(TEXT("ReceiveSize"), TEXT("Engine")), Info->DownloadSize / 1024, Percent);
	Connection->Driver->Notify->NotifyProgress(*Name, *Size, ProgressSeconds);
}

// Nothing more will come. The caller deletes this object.
void UDownload::DownloadDone()
{
	CloseFile();
	FNetworkNotify* Notify = Connection->Driver->Notify;
	const TCHAR* Name = Info->Parent->GetName();

	if (SkippedFile)
	{
		debugf(TEXT("Skipped the download of '%s'"), Name);
		GFileManager->Delete(TempFilename);
		Notify->NotifyProgress(TEXT("Success"), *FString::Printf(TEXT("Skipped '%s'"), Name), ProgressSeconds);
		Notify->NotifyReceivedFile(Connection, PackageIndex, TEXT(""), 1);
		return;
	}

	if (!Transfered)
		DownloadError(*FString::Printf(LocalizeError(TEXT("NetRefused"), TEXT("Engine")), Name));
	if (!*Error && IsCompressed)
		Unpack();
	if (!*Error)
		StoreInCache();

	if (!*Error)
		Notify->NotifyProgress(TEXT("Success"), *FString::Printf(TEXT("Received '%s'"), Name), ProgressSeconds);
	else if (*TempFilename)
		GFileManager->Delete(TempFilename);
	Notify->NotifyReceivedFile(Connection, PackageIndex, Error, 0);
}

// Puts the plain file in the place of the packed one, which is a .uz2 file: blocks that zlib has packed one by one.
void UDownload::Unpack()
{
	const FString PackedName = TempFilename;
	const FString PackedFile = PackedName + COMPRESSED_EXTENSION;		// Copy wants to find it with this ending.
	appCreateTempFilename(*GSys->CachePath, TempFilename);
	if (!GFileManager->Move(*PackedFile, *PackedName))
		DownloadError(LocalizeError(TEXT("NetMove"), TEXT("Engine")));
	else if (GFileManager->Copy(TempFilename, *PackedName, 1, 1, 0, FILECOPY_Decompress, NULL) != COPY_OK)
		DownloadError(LocalizeError(TEXT("NetSize"), TEXT("Engine")));
	GFileManager->Delete(*PackedName);
	GFileManager->Delete(*PackedFile);
}

void UDownload::StoreInCache()
{
	if (GFileManager->FileSize(TempFilename) != Info->FileSize)
	{
		DownloadError(LocalizeError(TEXT("NetSize"), TEXT("Engine")));
		return;
	}
	const TCHAR* Guid = Info->Guid.String();
	if (!GFileManager->Move(*(InCache(Guid) + TEXT(".uxx")), TempFilename))
	{
		DownloadError(LocalizeError(TEXT("NetMove"), TEXT("Engine")));
		return;
	}
	FConfigCacheIni CacheIni;
	CacheIni.SetString(TEXT("Cache"), Info->Guid.String(), Info->URL.Len() ? *Info->URL : Info->Parent->GetName(), *InCache(TEXT("cache.ini")));
}

/*-----------------------------------------------------------------------------
	From the game server.
-----------------------------------------------------------------------------*/

void UChannelDownload::StaticConstructor()
{
	DownloadParams = TEXT("Enabled");
}

void UChannelDownload::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Ar << Ch;
}

void UChannelDownload::Destroy()
{
	if (Ch && Ch->Download == this)
		Ch->Download = NULL;
	Ch = NULL;
	Super::Destroy();
}

// The channel gives what arrives to this object and tells when it closes.
void UChannelDownload::ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression)
{
	Super::ReceiveFile(InConnection, InPackageIndex, Params, InCompression);
	Ch = (UFileChannel*)Connection->CreateChannel(CHTYPE_File, 1);
	if (!Ch)
	{
		DownloadError(LocalizeError(TEXT("ChAllocate"), TEXT("Engine")));
		DownloadDone();
		return;
	}
	Ch->Download = this;
	Ch->PackageIndex = PackageIndex;

	FOutBunch Request(Ch, 0);
	Request.bReliable = true;
	Request << Info->Guid;
	check(!Request.IsError());
	Ch->SendBunch(&Request, 0);
}

UBOOL UChannelDownload::TrySkipFile()
{
	if (!Ch || !Super::TrySkipFile())
		return 0;
	FOutBunch Request(Ch, 1);
	Request.bReliable = true;
	FString Command = TEXT("SKIP");
	Request << Command;
	Ch->SendBunch(&Request, 0);

	// A server that has sent everything already does not listen to the channel any more.
	Connection->Logf(TEXT("SKIP GUID=%s"), Info->Guid.String());
	return 1;
}
