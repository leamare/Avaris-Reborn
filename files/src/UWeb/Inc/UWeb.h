// The native part of the web server: what a request asked for and what is sent back.
// The members are in the order of WebRequest.uc and WebResponse.uc, which are compiled without a header of their own.
#pragma once

#include "Engine.h"

#if !_MSC_VER
	#define UWEB_API
#endif

// The scripts keep five integers for a map, too little for one where pointers have 64 bits. So there is a pointer to it.
template<class TMapType> struct TScriptMap
{
	TScriptMap()	{ appMemzero(Data, sizeof(Data)); }
	~TScriptMap()	{ Empty(); }

	TMapType* Find() const
	{
		TMapType* Map;
		appMemcpy(&Map, Data, sizeof(Map));
		return Map;
	}
	TMapType& Get()
	{
		TMapType* Map = Find();
		if (!Map)
			Set(Map = new TMapType);
		return *Map;
	}
	void Empty()
	{
		delete Find();
		Set(NULL);
	}

private:
	INT Data[5];

	void Set(TMapType* Map)	{ appMemcpy(Data, &Map, sizeof(Map)); }

	TScriptMap(const TScriptMap&);
	TScriptMap& operator=(const TScriptMap&);
};

class UWEB_API UWebRequest : public UObject
{
public:
	FStringNoInit	URI;
	FStringNoInit	Username;
	FStringNoInit	Password;
	INT				ContentLength;
	FStringNoInit	ContentType;
	BYTE			RequestType;
	TScriptMap<TMultiMap<FString, FString> >	VariableMap;

	DECLARE_FUNCTION(execDecodeBase64);
	DECLARE_FUNCTION(execAddVariable);
	DECLARE_FUNCTION(execGetVariable);
	DECLARE_FUNCTION(execGetVariableCount);
	DECLARE_FUNCTION(execGetVariableNumber);

	DECLARE_CLASS(UWebRequest, UObject, 0, UWeb)
	NO_DEFAULT_CONSTRUCTOR(UWebRequest)
};

class UWEB_API UWebResponse : public UObject
{
public:
	TScriptMap<TMap<FString, FString> >	ReplacementMap;
	FStringNoInit			IncludePath;
	class AWebConnection*	Connection GCC_PACK(4);
	BITFIELD				bSentText:1 GCC_PACK(4);
	BITFIELD				bSentResponse:1;

	DECLARE_FUNCTION(execSubst);
	DECLARE_FUNCTION(execClearSubst);
	DECLARE_FUNCTION(execIncludeUHTM);
	DECLARE_FUNCTION(execIncludeBinaryFile);

	DECLARE_CLASS(UWebResponse, UObject, 0, UWeb)
	NO_DEFAULT_CONSTRUCTOR(UWebResponse)

private:
	void SendText(const FString& Text);
	void SendBinary(const BYTE* Data, INT Count);
	UBOOL FindFile(const FString& Name, FString& Path) const;
};
