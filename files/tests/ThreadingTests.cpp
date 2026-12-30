#include "CorePrivate.h"
#include "SystemMalloc.h"

#include <stdio.h>
#include <stdlib.h>
#include <new>

static FSystemMalloc Malloc;

class FTestRunnable : public FRunnable
{
public:
	INT Initialized;
	INT Executed;
	INT CleanedUp;
	FTestRunnable() : Initialized(0), Executed(0), CleanedUp(0) {}
	UBOOL Init()
	{
		Initialized = 1;
		return 1;
	}
	DWORD Run()
	{
		Executed = 1;
		return 42;
	}
	void Stop() {}
	void Exit()
	{
		CleanedUp = 1;
	}
};

static INT Failures = 0;

static void Expect( UBOOL Condition, const ANSICHAR* Message )
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", Message);
		Failures++;
	}
}

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();

	{
		alignas(UArrayProperty) BYTE ArrayStorage[sizeof(UArrayProperty)] = {};
		alignas(UStrProperty) BYTE StringStorage[sizeof(UStrProperty)] = {};
		UArrayProperty* ArrayProperty = ::new (static_cast<void*>(ArrayStorage)) UArrayProperty;
		UStrProperty* StringProperty = ::new (static_cast<void*>(StringStorage)) UStrProperty;
		StringProperty->ElementSize = sizeof(FString);
		StringProperty->PropertyFlags = CPF_NeedCtorLink;
		ArrayProperty->Offset = sizeof(UObject);
		ArrayProperty->Inner = StringProperty;
		TArray<FString> Values;
		for (INT i = 0; i < 8; ++i)
			new(Values) FString(TEXT("GamePlay"));
		ArrayProperty->DestroyValue(&Values);
		Expect(Values.Num() == 0 && Values.GetData() == NULL, "array property destruction resets storage for replacement");
		if (Values.Num() != 0)
			_Exit(1);
		new(Values) FString(TEXT("GamePlay"));
		Expect(Values.Num() == 1 && appStrcmp(*Values(0), TEXT("GamePlay")) == 0, "replacement string array retains its new element");
	}

	FString Source(TEXT("?Team=255?EnergyWeapon=UCInventory.UCWeap_ShockRifle_New?ExplosiveWeapon=UCInventory.UCWeap_RocketLauncher?ThirdPerson=True"));
	FString Suffix = Source.Mid(52);
	Expect(Suffix.Len() == Source.Len() - 52 && appStrcmp(*Suffix, *Source + 52) == 0, "default-count Mid returns the requested suffix");
	FString Replaced = Source.Replace(TEXT("?Team=255"), TEXT("?Team=1"));
	Expect(appStrcmp(*Replaced, TEXT("?Team=1?EnergyWeapon=UCInventory.UCWeap_ShockRifle_New?ExplosiveWeapon=UCInventory.UCWeap_RocketLauncher?ThirdPerson=True")) == 0, "string replacement preserves its remaining suffix");

	Expect(appPointerIndex(NULL) == 0, "null pointer has a null handle");
	Expect(appPointerFromIndex(0) == NULL, "null handle resolves to null");
	INT FirstPointer = appPointerIndex(&Malloc);
	INT SecondPointer = appPointerIndex(&Failures);
	Expect(FirstPointer != SecondPointer, "live pointers have distinct handles");
	Expect(appPointerFromIndex(FirstPointer) == &Malloc, "first handle resolves to its pointer");
	Expect(appPointerFromIndex(SecondPointer) == &Failures, "second handle resolves to its pointer");
#if SERIAL_POINTER_INDEX
	appPointerClear(FirstPointer);
	Expect(appPointerFromIndex(FirstPointer) == NULL, "released handle no longer resolves");
	Expect(appPointerFromIndex(-1) == NULL, "invalid handle resolves to null");
	Expect(appPointerIndex(&Failures) == SecondPointer, "existing pointers keep stable handles after another slot is freed");
	appPointerClear(SecondPointer);
	Expect(appPointerFromIndex(SecondPointer) == NULL, "deleting a pointer leaves no resolving alias");
	Expect(appPointerIndex(&Malloc) == FirstPointer, "first freed slot is reused for a new allocation");
	INT SerializedNull = SerialPointerIndex(NULL);
	INT RegistrationMarker = 0;
	Expect(GSerializedPointers[SerializedNull] == NULL, "registration null entry remains null");
	Expect(SerializedNull != SerialPointerIndex(&RegistrationMarker), "registration pointers never reuse a null entry");
	TPointerHandle<UObject> TypedHandle((UObject*)&Malloc);
	Expect(TypedHandle.Get() == (UObject*)&Malloc, "typed handle resolves its pointer");
	Expect(TypedHandle == (UObject*)&Malloc, "typed handle supports pointer comparison");
	TypedHandle = (UObject*)&Failures;
	Expect(TypedHandle.Get() == (UObject*)&Failures, "typed handle assignment updates its pointer");
	TypedHandle = NULL;
	Expect(TypedHandle.Get() == NULL, "typed handle supports null assignment");
	INT Repeated = appPointerIndex(&Malloc);
	appPointerClear(Repeated);
	appPointerClear(Repeated);
	INT FreshA = 0, FreshB = 0;
	INT AfterDoubleClearA = appPointerIndex(&FreshA);
	INT AfterDoubleClearB = appPointerIndex(&FreshB);
	Expect(AfterDoubleClearA != AfterDoubleClearB, "double-clearing a handle does not allocate one slot twice");
	Expect(appPointerFromIndex(AfterDoubleClearA) == &FreshA, "first allocation after double clear resolves correctly");
	Expect(appPointerFromIndex(AfterDoubleClearB) == &FreshB, "second allocation after double clear resolves correctly");
#endif

	Expect(GSynchronizeFactory != NULL, "synchronization factory exists");
	Expect(GThreadFactory != NULL, "thread factory exists");

	alignas(UStruct) BYTE CodeNodeStorage[sizeof(UStruct)] = {};
	UStruct* CodeNode = ::new (static_cast<void*>(CodeNodeStorage)) UStruct(NULL);
	CodeNode->Script.Add(1);
	CodeNode->Script(0) = EX_DebugInfo;
	FFrame CodeFrame(NULL, CodeNode, 0, NULL);
	Expect(CodeFrame.HasCode(), "frame recognizes valid bytecode before optional debug info");
	CodeFrame.Code++;
	Expect(!CodeFrame.HasCode(), "frame rejects the exact one-past-end bytecode pointer");
	CodeFrame.Code = NULL;
	Expect(!CodeFrame.HasCode(), "frame rejects a null bytecode pointer");
	CodeNode->Script.Empty();
	CodeFrame.Code = (BYTE*)CodeNode;
	Expect(!CodeFrame.HasCode(), "frame rejects empty script storage");

	if (Failures)
		return 1;

	FCriticalSection* Critical = GSynchronizeFactory->CreateCriticalSection();
	Expect(Critical != NULL, "critical section created");
	Critical->Lock();
	Critical->Lock();
	Critical->Unlock();
	Critical->Unlock();
	GSynchronizeFactory->Destroy(Critical);

	FEvent* Event = GSynchronizeFactory->CreateSynchEvent(TRUE, NULL);
	Expect(Event != NULL, "event created");
	Expect(!Event->Wait(1), "unsignaled event times out");
	Event->Trigger();
	Expect(Event->Wait(0) != 0, "triggered event wakes a waiter");
	Expect(Event->Wait(0) != 0, "manual-reset event stays signaled");
	Event->Reset();
	Expect(!Event->Wait(1), "reset event blocks again");
	GSynchronizeFactory->Destroy(Event);

	FSemaphore* Semaphore = GSynchronizeFactory->CreateSemaphore(1, NULL);
	Expect(Semaphore != NULL, "semaphore created");
	Semaphore->Unlock();
	Semaphore->Lock();
	GSynchronizeFactory->Destroy(Semaphore);

	FTestRunnable Runnable;
	FRunnableThread* Thread = GThreadFactory->CreateThread(&Runnable, FALSE, FALSE, 0, TPri_Normal);
	Expect(Thread != NULL, "runnable thread created");
	if (Thread)
	{
		Thread->WaitForCompletion();
		Expect(Runnable.Initialized != 0, "runnable initialized on its thread");
		Expect(Runnable.Executed != 0, "runnable executed");
		Expect(Runnable.CleanedUp != 0, "runnable cleaned up");
		GThreadFactory->Destroy(Thread);
	}

	if (Failures)
		return 1;
	printf("ThreadingTests: all checks passed\n");
	return 0;
}
