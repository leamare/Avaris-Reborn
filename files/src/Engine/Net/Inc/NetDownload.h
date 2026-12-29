// Getting the packages that a player misses, before the game begins. UNetConnection::ReceiveFile starts a download,
// FNetworkNotify::NotifyReceivedFile tells how it ended.
#pragma once

// The part that all ways to download have in common: the file on this side.
class ENGINE_API UDownload : public UObject
{
	DECLARE_ABSTRACT_CLASS(UDownload, UObject, CLASS_Transient | CLASS_Config, Engine);
	NO_DEFAULT_CONSTRUCTOR(UDownload);

	UNetConnection*	Connection;
	INT				PackageIndex;		// In the package map of the connection.
	FPackageInfo*	Info;
	FString			DownloadParams;		// Setting: what a server tells the players. Empty if this way is switched off.
	UBOOL			UseCompression;		// Setting: the files on the web server are packed.
	FArchive*		RecvFileAr;
	TCHAR			TempFilename[256];
	TCHAR			Error[256];			// Empty while everything goes well.
	INT				Transfered;
	UBOOL			SkippedFile;
	UBOOL			IsCompressed;		// This file is packed.

	void StaticConstructor();
	void Destroy();
	void Serialize(FArchive& Ar);

	virtual UBOOL TrySkipFile();
	virtual void ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params = NULL, UBOOL InCompression = 0);
	virtual void ReceiveData(BYTE* Data, INT Count);
	virtual void Tick() {}
	virtual void DownloadError(const TCHAR* Message);
	virtual void DownloadDone();

private:
	bool OpenFile();
	void CloseFile();
	void ShowProgress();
	void Unpack();
	void StoreInCache();
};

// The game server sends the file itself.
class ENGINE_API UChannelDownload : public UDownload
{
	DECLARE_CLASS(UChannelDownload, UDownload, CLASS_Transient | CLASS_Config, Engine);
	NO_DEFAULT_CONSTRUCTOR(UChannelDownload);

	UFileChannel* Ch;

	void StaticConstructor();
	void Destroy();
	void Serialize(FArchive& Ar);

	UBOOL TrySkipFile();
	void ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params = NULL, UBOOL InCompression = 0);
};
