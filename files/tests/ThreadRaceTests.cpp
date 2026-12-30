#include "CorePrivate.h"
#include "SystemMalloc.h"

#include <atomic>
#include <cstdio>
#include <thread>

static FSystemMalloc Malloc;

class FCompletionRunnable : public FRunnable
{
public:
	std::atomic<bool> StopRequested;
	std::atomic<int>* Finished;
	explicit FCompletionRunnable(bool CompleteImmediately, std::atomic<int>* InFinished)
		: StopRequested(CompleteImmediately), Finished(InFinished) {}
	UBOOL Init() override { return 1; }
	DWORD Run() override
	{
		while (!StopRequested.load(std::memory_order_acquire))
			std::this_thread::yield();
		return 0;
	}
	void Stop() override { StopRequested.store(true, std::memory_order_release); }
	void Exit() override { Finished->store(1, std::memory_order_release); }
};

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
	for (int Index = 0; Index < 250; ++Index)
	{
		for (int Immediate = 0; Immediate < 2; ++Immediate)
		{
			std::atomic<int> Finished{0};
			FCompletionRunnable* Runnable = new FCompletionRunnable(Immediate != 0, &Finished);
			FRunnableThread* Thread = GThreadFactory->CreateThread(Runnable, FALSE, TRUE);
			if (!Thread)
			{
				std::fprintf(stderr, "unable to create completion thread\n");
				return 1;
			}
			if (Immediate)
				while (!Finished.load(std::memory_order_acquire))
					std::this_thread::yield();
			if (!Thread->Kill(TRUE, INFINITE))
			{
				std::fprintf(stderr, "completion/cancellation thread did not finish\n");
				return 1;
			}
			GThreadFactory->Destroy(Thread);
			if (Finished.load(std::memory_order_acquire) != 1)
			{
				std::fprintf(stderr, "runnable did not complete\n");
				return 1;
			}
		}
	}
	std::printf("ThreadRaceTests: 500 completion/cancellation cycles passed\n");
	return 0;
}
