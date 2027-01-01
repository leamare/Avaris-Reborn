// The network driver of the game: one UDP socket for all connections, except for those to peers (see PeerDriver.h).
#pragma once

class DLL_EXPORT_CLASS UTcpipConnection : public UNetConnection
{
	DECLARE_CLASS(UTcpipConnection, UNetConnection, CLASS_Config | CLASS_Transient, IpDrv)
	NO_DEFAULT_CONSTRUCTOR(UTcpipConnection)

	FIpAddr			RemoteAddr;
	SOCKET			Socket;				// Belongs to the driver.
	FResolveInfo*	ResolveInfo;		// Until the address of the server is known.
	DOUBLE			OpenedTime;

	UTcpipConnection(SOCKET InSocket, UNetDriver* InDriver, const FIpAddr& InRemoteAddr, EConnectionState InState, const FURL& InURL);
	void Destroy();

	void LowLevelSend(void* Data, INT Count);
	FString LowLevelGetRemoteAddress();
	FString LowLevelDescribe();
};

class DLL_EXPORT_CLASS UTcpNetDriver : public UNetDriver
{
	DECLARE_CLASS(UTcpNetDriver, UNetDriver, CLASS_Transient | CLASS_Config, IpDrv)

	// Settings of a server.
	UBOOL			AllowPlayerPortUnreach;		// Some firewalls claim that a player is gone.
	UBOOL			LogPortUnreach;
	INT				MaxConnPerIPPerMinute;
	UBOOL			LogMaxConnPerIPPerMin;

	FIpAddr			LocalAddr;
	SOCKET			Socket;
	class FPeerHost*	PeerHost;			// If players can come through a rendezvous server.
	class FPeerGuest*	PeerGuest;			// While this computer joins through one.

	UTcpNetDriver();
	void StaticConstructor();

	UBOOL InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error);
	UBOOL InitListen(FNetworkNotify* InNotify, FURL& LocalURL, FString& Error);
	void TickDispatch(FLOAT DeltaTime);
	FString LowLevelGetNetworkNumber();
	void LowLevelDestroy();

	FSocketData GetSocketData();

	// RENDEZVOUS HOST address, RENDEZVOUS STATE key=value, tab, key=value..., RENDEZVOUS ADDRESS.
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);
	void AcceptPeer(class FPeer* Peer, const FIpAddr& Address);		// Owns the peer from now on.

private:
	UBOOL Open(UBOOL Client, FURL& URL, FString& Error);
	UTcpipConnection* FindConnection(const FIpAddr& Address);
	UTcpipConnection* AcceptConnection(const FIpAddr& Address, class FPeer* Peer = NULL);
	void TickPeers();
	void HandleUnreachable(const FIpAddr& Address);
};
