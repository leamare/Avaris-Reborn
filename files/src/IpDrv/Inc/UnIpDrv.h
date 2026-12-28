// Everything that the network module offers.
#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifndef IPDRV_API
#define IPDRV_API DLL_IMPORT
#endif

#include "Engine.h"
#include "UnNet.h"
#include "Sockets.h"
#include "NetLinks.h"
#include "IpDrvClasses.h"

FString GameSpyGameName();
IPDRV_API FString GameSpyValidate(const TCHAR* Challenge);
