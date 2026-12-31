// Calls of functions on the other side of a connection.
#pragma once

// The parameters of a call: already in memory, or still in the code of the caller. Those are only read when they are needed,
// and only once for several connections.
struct FCallArguments
{
	UFunction*	Function;
	BYTE*		Values;
	FFrame*		Unread;

	FCallArguments(UFunction* InFunction, void* InValues, FFrame* Stack);
	~FCallArguments();
	void Read();

private:
	UBOOL		bOwnsValues;
};

void SendCall(AActor* Actor, UNetConnection* Connection, FCallArguments& Arguments, UBOOL bIsServer);
