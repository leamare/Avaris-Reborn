#include "CorePrivate.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdint.h>
#include <time.h>

class FEventUnix : public FEvent
{
	pthread_mutex_t Mutex;
	pthread_cond_t Condition;
	UBOOL bManualReset;
	UBOOL bSignaled;
public:
	FEventUnix() : bManualReset(0), bSignaled(0)
	{
		pthread_mutex_init(&Mutex, NULL);
		pthread_cond_init(&Condition, NULL);
	}
	~FEventUnix()
	{
		pthread_cond_destroy(&Condition);
		pthread_mutex_destroy(&Mutex);
	}
	UBOOL Create(UBOOL InManualReset, const UTCHAR* InName)
	{
		bManualReset = InManualReset;
		bSignaled = 0;
		return 1;
	}
	void Lock()
	{
		Wait(INFINITE);
	}
	void Unlock()
	{
		Pulse();
	}
	void Trigger()
	{
		pthread_mutex_lock(&Mutex);
		bSignaled = 1;
		pthread_cond_broadcast(&Condition);
		pthread_mutex_unlock(&Mutex);
	}
	void Reset()
	{
		pthread_mutex_lock(&Mutex);
		bSignaled = 0;
		pthread_mutex_unlock(&Mutex);
	}
	void Pulse()
	{
		pthread_mutex_lock(&Mutex);
		bSignaled = 1;
		if (bManualReset)
			pthread_cond_broadcast(&Condition);
		else
			pthread_cond_signal(&Condition);
		pthread_mutex_unlock(&Mutex);
	}
	UBOOL Wait(DWORD WaitTime)
	{
		pthread_mutex_lock(&Mutex);
		if (WaitTime == INFINITE)
		{
			while (!bSignaled)
				pthread_cond_wait(&Condition, &Mutex);
		}
		else
		{
			timespec Deadline;
			clock_gettime(CLOCK_REALTIME, &Deadline);
			Deadline.tv_sec += WaitTime / 1000;
			Deadline.tv_nsec += (WaitTime % 1000) * 1000000;
			if (Deadline.tv_nsec >= 1000000000)
			{
				Deadline.tv_sec++;
				Deadline.tv_nsec -= 1000000000;
			}
			while (!bSignaled)
			{
				if (pthread_cond_timedwait(&Condition, &Mutex, &Deadline) == ETIMEDOUT)
					break;
			}
		}
		UBOOL Result = bSignaled;
		if (Result && !bManualReset)
			bSignaled = 0;
		pthread_mutex_unlock(&Mutex);
		return Result;
	}
};

class FMutexUnix : public FMutex
{
	pthread_mutex_t Mutex;
	UBOOL bCreated;
public:
	FMutexUnix() : bCreated(0) {}
	~FMutexUnix()
	{
		if (bCreated)
			pthread_mutex_destroy(&Mutex);
	}
	UBOOL Create(const UTCHAR* InName)
	{
		pthread_mutexattr_t Attributes;
		pthread_mutexattr_init(&Attributes);
		pthread_mutexattr_settype(&Attributes, PTHREAD_MUTEX_RECURSIVE);
		bCreated = pthread_mutex_init(&Mutex, &Attributes) == 0;
		pthread_mutexattr_destroy(&Attributes);
		return bCreated;
	}
	void Lock()
	{
		pthread_mutex_lock(&Mutex);
	}
	void Unlock()
	{
		pthread_mutex_unlock(&Mutex);
	}
};

class FSemaphoreUnix : public FSemaphore
{
	sem_t Semaphore;
	UBOOL bCreated;
public:
	FSemaphoreUnix() : bCreated(0) {}
	~FSemaphoreUnix()
	{
		if (bCreated)
			sem_destroy(&Semaphore);
	}
	UBOOL Create(DWORD InNumLocks, const UTCHAR* InName)
	{
		bCreated = sem_init(&Semaphore, 0, 0) == 0;
		return bCreated;
	}
	void Lock()
	{
		while (sem_wait(&Semaphore) != 0 && errno == EINTR) {}
	}
	void Unlock()
	{
		sem_post(&Semaphore);
	}
};

class FSynchronizeFactoryUnix : public FSynchronizeFactory
{
public:
	void Init() {}
	FCriticalSection* CreateCriticalSection()
	{
		return new FCriticalSection;
	}
	FEvent* CreateSynchEvent(UBOOL bIsManualReset, const UTCHAR* InName)
	{
		FEventUnix* Event = new FEventUnix;
		if (!Event->Create(bIsManualReset, InName))
		{
			delete Event;
			return NULL;
		}
		return Event;
	}
	FSemaphore* CreateSemaphore(DWORD InNumLocks, const UTCHAR* InName)
	{
		FSemaphoreUnix* Semaphore = new FSemaphoreUnix;
		if (!Semaphore->Create(InNumLocks, InName))
		{
			delete Semaphore;
			return NULL;
		}
		return Semaphore;
	}
	FMutex* CreateMutex(const UTCHAR* InName)
	{
		FMutexUnix* Mutex = new FMutexUnix;
		if (!Mutex->Create(InName))
		{
			delete Mutex;
			return NULL;
		}
		return Mutex;
	}
	void Destroy(FSynchronize* InSynchObj)
	{
		delete InSynchObj;
	}
};

class FRunnableThreadUnix : public FRunnableThread
{
	pthread_t Thread;
	pthread_mutex_t StateMutex;
	pthread_cond_t FinishedCondition;
	FRunnable* Runnable;
	EThreadPriority ThreadPriority;
	UBOOL bAutoDeleteSelf;
	UBOOL bAutoDeleteRunnable;
	UBOOL bCreated;
	UBOOL bFinished;
	UBOOL bJoined;
public:
	FRunnableThreadUnix()
		: Runnable(NULL), ThreadPriority(TPri_Normal), bAutoDeleteSelf(0),
		  bAutoDeleteRunnable(0), bCreated(0), bFinished(0), bJoined(0)
	{
		pthread_mutex_init(&StateMutex, NULL);
		pthread_cond_init(&FinishedCondition, NULL);
	}
	~FRunnableThreadUnix()
	{
		if (bCreated && !bJoined)
			Kill(TRUE, INFINITE);
		if (bAutoDeleteRunnable && Runnable)
		{
			delete Runnable;
			Runnable = NULL;
		}
		pthread_cond_destroy(&FinishedCondition);
		pthread_mutex_destroy(&StateMutex);
	}
	UBOOL Create(FRunnable* InRunnable, UBOOL InAutoDeleteSelf,
		UBOOL InAutoDeleteRunnable, DWORD InStackSize, EThreadPriority InPriority)
	{
		Runnable = InRunnable;
		bAutoDeleteSelf = InAutoDeleteSelf;
		bAutoDeleteRunnable = InAutoDeleteRunnable;
		ThreadPriority = InPriority;
		pthread_attr_t Attributes;
		pthread_attr_init(&Attributes);
		if (InStackSize)
			pthread_attr_setstacksize(&Attributes, InStackSize);
		bCreated = pthread_create(&Thread, &Attributes, ThreadEntry, this) == 0;
		pthread_attr_destroy(&Attributes);
		return bCreated;
	}
	void SetThreadPriority(EThreadPriority NewPriority)
	{
		ThreadPriority = NewPriority;
	}
	void SetProcessorAffinity(DWORD ProcessorNum)
	{
#ifdef __linux__
		cpu_set_t CPUs;
		CPU_ZERO(&CPUs);
		CPU_SET(ProcessorNum, &CPUs);
		pthread_setaffinity_np(Thread, sizeof(CPUs), &CPUs);
#endif
	}
	void Suspend(UBOOL bShouldPause)
	{
		debugf(NAME_Warning, TEXT("Runnable-thread suspension is not supported by the POSIX backend"));
	}
	UBOOL Kill(UBOOL bShouldWait, DWORD MaxWaitTime)
	{
		pthread_mutex_lock(&StateMutex);
		if (!bCreated)
		{
			pthread_mutex_unlock(&StateMutex);
			return 1;
		}
		if (Runnable)
			Runnable->Stop();
		const UBOOL Result = bFinished;
		pthread_mutex_unlock(&StateMutex);
		return bShouldWait ? Wait(MaxWaitTime) : Result;
	}
	void WaitForCompletion()
	{
		Wait(INFINITE);
	}
private:
	static void* ThreadEntry(void* Context)
	{
		DWORD Result = ((FRunnableThreadUnix*)Context)->Run();
		return (void*)(uintptr_t)Result;
	}
	DWORD Run()
	{
		DWORD ExitCode = 1;
		if (Runnable->Init())
		{
			ExitCode = Runnable->Run();
			Runnable->Exit();
		}
		if (bAutoDeleteRunnable)
		{
			pthread_mutex_lock(&StateMutex);
			delete Runnable;
			Runnable = NULL;
			pthread_mutex_unlock(&StateMutex);
		}
		pthread_mutex_lock(&StateMutex);
		bFinished = 1;
		pthread_cond_broadcast(&FinishedCondition);
		pthread_mutex_unlock(&StateMutex);
		if (bAutoDeleteSelf)
		{
			bCreated = 0;
			pthread_detach(pthread_self());
			delete this;
		}
		return ExitCode;
	}
	UBOOL Wait(DWORD WaitTime)
	{
		if (!bCreated)
			return 1;
		pthread_mutex_lock(&StateMutex);
		if (WaitTime == INFINITE)
		{
			while (!bFinished)
				pthread_cond_wait(&FinishedCondition, &StateMutex);
		}
		else
		{
			timespec Deadline;
			clock_gettime(CLOCK_REALTIME, &Deadline);
			Deadline.tv_sec += WaitTime / 1000;
			Deadline.tv_nsec += (WaitTime % 1000) * 1000000;
			if (Deadline.tv_nsec >= 1000000000)
			{
				Deadline.tv_sec++;
				Deadline.tv_nsec -= 1000000000;
			}
			while (!bFinished)
			{
				if (pthread_cond_timedwait(&FinishedCondition, &StateMutex, &Deadline) == ETIMEDOUT)
					break;
			}
		}
		UBOOL Result = bFinished;
		pthread_mutex_unlock(&StateMutex);
		if (Result && !bJoined)
		{
			pthread_join(Thread, NULL);
			bJoined = 1;
		}
		return Result;
	}
};

class FThreadFactoryUnix : public FThreadFactory
{
public:
	void Init() {}
	FRunnableThread* CreateThread(FRunnable* InRunnable, UBOOL bAutoDeleteSelf,
		UBOOL bAutoDeleteRunnable, DWORD InStackSize, EThreadPriority InThreadPri)
	{
		FRunnableThreadUnix* Thread = new FRunnableThreadUnix;
		if (!Thread->Create(InRunnable, bAutoDeleteSelf, bAutoDeleteRunnable, InStackSize, InThreadPri))
		{
			delete Thread;
			return NULL;
		}
		return Thread;
	}
	void Destroy(FRunnableThread* InThread)
	{
		delete InThread;
	}
};

static FSynchronizeFactoryUnix UnixSynchronizeFactory;
static FThreadFactoryUnix UnixThreadFactory;
CORE_API FSynchronizeFactory* GSynchronizeFactory = &UnixSynchronizeFactory;
CORE_API FThreadFactory* GThreadFactory = &UnixThreadFactory;

/*-----------------------------------------------------------------------------
	FCriticalSection.
-----------------------------------------------------------------------------*/

// One thread may lock it several times.
FCriticalSection::FCriticalSection()
{
	pthread_mutexattr_t Attributes;
	pthread_mutexattr_init(&Attributes);
	pthread_mutexattr_settype(&Attributes, PTHREAD_MUTEX_RECURSIVE);
	Handle = new pthread_mutex_t;
	verify(pthread_mutex_init((pthread_mutex_t*)Handle, &Attributes) == 0);
	pthread_mutexattr_destroy(&Attributes);
}

FCriticalSection::~FCriticalSection()
{
	pthread_mutex_destroy((pthread_mutex_t*)Handle);
	delete (pthread_mutex_t*)Handle;
}

void FCriticalSection::Lock()		{ pthread_mutex_lock((pthread_mutex_t*)Handle); }
void FCriticalSection::Unlock()		{ pthread_mutex_unlock((pthread_mutex_t*)Handle); }
