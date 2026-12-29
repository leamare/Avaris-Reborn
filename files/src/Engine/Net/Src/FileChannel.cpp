// Sends a package to a player who does not have it. The player asks for it with its GUID and gets the plain file.
#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(UFileChannel);

void UFileChannel::StaticConstructor()
{
	ChannelClasses[CHTYPE_File] = GetClass();
	GetDefault<UFileChannel>()->ChType = CHTYPE_File;
}

void UFileChannel::Destroy()
{
	if (RouteDestroy())
		return;
	delete SendFileAr;
	SendFileAr = NULL;
	if (bOpenedLocally && Download)
	{
		Download->DownloadDone();
		delete Download;		// Can be gone already, then it is NULL.
	}
	Super::Destroy();
}

FString UFileChannel::Describe()
{
	const TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	const INT Size = Packages.IsValidIndex(PackageIndex) ? Packages(PackageIndex).FileSize : 0;
	const TCHAR* Name = bOpenedLocally ? (Download ? Download->TempFilename : TEXT("")) : SrcFilename;
	const INT Done = bOpenedLocally ? (Download ? Download->Transfered : 0) : SentData;
	return FString::Printf(TEXT("File='%s', %s=%i/%i "), Name, bOpenedLocally ? TEXT("Received") : TEXT("Sent"), Done, Size)
		+ UChannel::Describe();
}

void UFileChannel::CloseReliably()
{
	delete SendFileAr;
	SendFileAr = NULL;
	Close();
}

void UFileChannel::ReceivedBunch(FInBunch& Bunch)
{
	if (bOpenedLocally)
	{
		if (Download)
			Download->ReceiveData(Bunch.GetData(), Bunch.GetNumBytes());
		return;
	}

	if (SendFileAr)
	{
		// The player does not want the rest.
		FString Command;
		Bunch << Command;
		if (!Bunch.IsError() && Command == TEXT("SKIP"))
		{
			debugf(TEXT("The player skipped the download of '%s'"), SrcFilename);
			delete SendFileAr;
			SendFileAr = NULL;
			if (Connection->PackageMap->List->IsValidIndex(PackageIndex))
				Connection->PackageMap->List->Remove(PackageIndex);
			return;
		}
	}
	else if (StartSending(Bunch))
	{
		return;
	}
	debugf(NAME_DevNet, LocalizeError(TEXT("NetInvalid"), TEXT("Engine")));
	CloseReliably();
}

bool UFileChannel::StartSending(FInBunch& Bunch)
{
	FGuid Guid;
	Bunch << Guid;
	if (Bunch.IsError() || !Connection->Driver->AllowDownloads)
		return false;

	const INT MaxSize = Connection->Driver->MaxDownloadSize;
	TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	for (INT i = 0; i < Packages.Num(); ++i)
	{
		const FPackageInfo& Info = Packages(i);
		if (Info.Guid != Guid || !Info.URL.Len())
			continue;
		if (MaxSize > 0 && GFileManager->FileSize(*Info.URL) > MaxSize)
			return false;
		if (!Connection->Driver->Notify->NotifySendingFile(Connection, Guid))
			continue;
		appStrncpy(SrcFilename, *Info.URL, ARRAY_COUNT(SrcFilename));
		SendFileAr = GFileManager->CreateFileReader(SrcFilename);
		if (SendFileAr)
		{
			debugf(NAME_DevNet, LocalizeProgress(TEXT("NetSend"), TEXT("Engine")), SrcFilename);
			PackageIndex = i;
			return true;
		}
	}
	return false;
}

void UFileChannel::Tick()
{
	UChannel::Tick();
	Connection->bTimeSensitive = 1;

	// In a local network the line does not have to be spared.
	static const UBOOL bLan = ParseParam(appCmdLine(), TEXT("lanplay"));
	while (SendFileAr && !bClosing && IsNetReady(bLan))
	{
		if (!Connection->PackageMap->List->IsValidIndex(PackageIndex))
		{
			CloseReliably();		// Skipping another file has taken it from the list.
			break;
		}
		const INT Room = MaxSendBytes();
		if (!Room)
			break;
		const INT Remaining = ::Max(0, (*Connection->PackageMap->List)(PackageIndex).FileSize - SentData);
		INT Size = ::Min(Room, Remaining);

		BYTE Buffer[2048];
		Size = ::Min(Size, (INT)sizeof(Buffer));
		SendFileAr->Serialize(Buffer, Size);
		if (SendFileAr->IsError())
		{
			debugf(NAME_Warning, TEXT("Cannot read '%s' any more"), SrcFilename);
			CloseReliably();		// The player sees that something is missing.
			break;
		}
		FOutBunch Bunch(this, Size == Remaining);
		Bunch.bReliable = true;
		Bunch.Serialize(Buffer, Size);
		check(!Bunch.IsError());
		SentData += Size;
		SendBunch(&Bunch, 0);
		Connection->FlushNet();
		if (Size == Remaining)
		{
			delete SendFileAr;
			SendFileAr = NULL;
		}
	}
}
