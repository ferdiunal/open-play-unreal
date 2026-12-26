#include "OpenPlayCore/Runtime.h"

#include <algorithm>

namespace OpenPlay
{
	std::shared_ptr<Runtime> Runtime::Create(std::shared_ptr<IClock> InClock, std::shared_ptr<IRandom> InRandom)
	{
		if (!InClock)
		{
			InClock = std::make_shared<StandardClock>();
		}
		if (!InRandom)
		{
			InRandom = std::make_shared<StandardRandom>();
		}
		return std::shared_ptr<Runtime>(new Runtime(std::move(InClock), std::move(InRandom)));
	}

	Runtime::Runtime(std::shared_ptr<IClock> InClock, std::shared_ptr<IRandom> InRandom)
		: Clock(std::move(InClock))
		, Random(std::move(InRandom))
	{
	}

	void Runtime::Advance(std::int64_t NowMs)
	{
		// Work of a timer may start other timers; those that are due as well wait for the next tick.
		std::vector<Timer> Due;
		for (auto Each = Timers.begin(); Each != Timers.end();)
		{
			if (Each->DueMs <= NowMs)
			{
				Due.push_back(std::move(*Each));
				Each = Timers.erase(Each);
			}
			else
			{
				++Each;
			}
		}
		std::stable_sort(Due.begin(), Due.end(), [](const Timer& Left, const Timer& Right) { return Left.DueMs < Right.DueMs; });
		for (Timer& Each : Due)
		{
			WorkQueue.push_back(QueuedCall{std::move(Each.Owner), std::move(Each.Work)});
		}
		RunWork();
	}

	void Runtime::RunWork()
	{
		if (bRunningWork)
		{
			return;
		}
		bRunningWork = true;
		while (!WorkQueue.empty())
		{
			std::vector<QueuedCall> Batch;
			Batch.swap(WorkQueue);
			for (const QueuedCall& Each : Batch)
			{
				if (!Each.Owner.expired())
				{
					Each.Call();
				}
			}
		}
		bRunningWork = false;
	}

	void Runtime::Deliver()
	{
		if (bDelivering)
		{
			return;
		}
		bDelivering = true;
		std::vector<QueuedCall> Batch;
		Batch.swap(DeliveryQueue);
		for (QueuedCall& Each : Batch)
		{
			if (!Each.Owner.expired())
			{
				Each.Call();
			}
			// What the call held is let go here, before the next one runs.
			Each.Call = nullptr;
		}
		bDelivering = false;
	}

	void Runtime::PostWork(const LifeToken& Owner, std::function<void()> Work)
	{
		WorkQueue.push_back(QueuedCall{Owner.Watch(), std::move(Work)});
	}

	void Runtime::PostDelivery(const LifeToken& Owner, std::function<void()> Call)
	{
		DeliveryQueue.push_back(QueuedCall{Owner.Watch(), std::move(Call)});
	}

	std::uint64_t Runtime::StartTimer(const LifeToken& Owner, std::int64_t DelayMs, std::function<void()> Work)
	{
		Timers.push_back(Timer{++LastTimer, Clock->MonotonicMs() + (std::max)(std::int64_t{0}, DelayMs), Owner.Watch(), std::move(Work)});
		return LastTimer;
	}

	void Runtime::CancelTimer(std::uint64_t InTimer)
	{
		std::erase_if(Timers, [InTimer](const Timer& Each) { return Each.Id == InTimer; });
	}

	void Runtime::SetDiagnosticListener(DiagnosticListener InListener)
	{
		Listener = InListener ? std::make_shared<const DiagnosticListener>(std::move(InListener)) : nullptr;
	}

	void Runtime::Report(DiagnosticEvent Event)
	{
		if (Listener)
		{
			PostDelivery(Life,
				[Held = std::weak_ptr<const DiagnosticListener>(Listener), Event = std::move(Event)]()
				{
					if (const std::shared_ptr<const DiagnosticListener> Target = Held.lock())
					{
						(*Target)(Event);
					}
				});
		}
	}

	void Operation::Cancel()
	{
		if (!State || State->bEnded || State->bCancelled)
		{
			return;
		}
		const std::shared_ptr<SharedState> Held = State;
		Held->bCancelled = true;
		const std::function<void()> Abort = std::exchange(Held->Abort, nullptr);
		if (Abort)
		{
			Abort();
		}
		const std::function<void()> Drop = std::exchange(Held->DropCallback, nullptr);
		if (Drop)
		{
			Drop();
		}
	}

	bool Operation::IsActive() const
	{
		return State && !State->bEnded && !State->bCancelled && !State->OwnerAlive.expired();
	}
}
