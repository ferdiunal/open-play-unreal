#pragma once

#include "OpenPlayCore/Clock.h"
#include "OpenPlayCore/Diagnostics.h"
#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Lifetime.h"
#include "OpenPlayCore/Random.h"
#include "OpenPlayCore/Result.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace OpenPlay
{
	/**
	 * What every part of the SDK shares: the clock, the random numbers, timers and two queues.
	 *
	 * Work of the SDK itself and calls into the game are kept apart. A callback or an event of the game is only ever
	 * called from `Deliver`, when no other SDK code is running. That is why the game may do anything in a callback:
	 * start another call, cancel one, or destroy the whole client.
	 *
	 * A game does not need this class; `Client` owns one. All of it runs on one thread.
	 */
	class OPENPLAYCORE_API Runtime
	{
	public:
		/** Null for a part means the one of the standard library. */
		static std::shared_ptr<Runtime> Create(std::shared_ptr<IClock> InClock = nullptr, std::shared_ptr<IRandom> InRandom = nullptr);

		Runtime(const Runtime&) = delete;
		Runtime& operator=(const Runtime&) = delete;

		IClock& GetClock() const { return *Clock; }
		IRandom& GetRandom() const { return *Random; }
		const std::shared_ptr<IClock>& GetSharedClock() const { return Clock; }

		/** Runs the timers that are due, then all waiting work of the SDK. */
		void Advance(std::int64_t NowMs);

		/** Runs the waiting work of the SDK. */
		void RunWork();

		/**
		 * Calls the callbacks and listeners that were waiting when this began. Any SDK object may be destroyed by one of
		 * them, so the caller must hold its own reference to the runtime and touch nothing else afterwards.
		 */
		void Deliver();

		/** Queues work of the SDK. It is dropped when the owner is destroyed first. */
		void PostWork(const LifeToken& Owner, std::function<void()> Work);

		/** Queues a call into the game. It is dropped when the owner is destroyed first. */
		void PostDelivery(const LifeToken& Owner, std::function<void()> Call);

		/** Runs work of the SDK once after a pause. Returns a number for `CancelTimer`. */
		std::uint64_t StartTimer(const LifeToken& Owner, std::int64_t DelayMs, std::function<void()> Work);
		void CancelTimer(std::uint64_t Timer);

		/** Sets the one listener for diagnostics; an empty function removes it. */
		void SetDiagnosticListener(DiagnosticListener InListener);
		bool HasDiagnosticListener() const { return static_cast<bool>(Listener); }
		/** Passes an event to the listener, with the next delivery. */
		void Report(DiagnosticEvent Event);

	private:
		Runtime(std::shared_ptr<IClock> InClock, std::shared_ptr<IRandom> InRandom);

		struct QueuedCall
		{
			std::weak_ptr<const void> Owner;
			std::function<void()> Call;
		};
		struct Timer
		{
			std::uint64_t Id = 0;
			std::int64_t DueMs = 0;
			std::weak_ptr<const void> Owner;
			std::function<void()> Work;
		};

		std::shared_ptr<IClock> Clock;
		std::shared_ptr<IRandom> Random;
		std::vector<QueuedCall> WorkQueue;
		std::vector<QueuedCall> DeliveryQueue;
		std::vector<Timer> Timers;
		std::uint64_t LastTimer = 0;
		bool bRunningWork = false;
		bool bDelivering = false;
		std::shared_ptr<const DiagnosticListener> Listener;
		LifeToken Life;
	};

	/** Lets the game stop waiting for something it started. Copies stand for the same operation. */
	class OPENPLAYCORE_API Operation
	{
	public:
		Operation() = default;

		/**
		 * Drops the callback: it is not called any more. A request that nothing else depends on is stopped as well; a
		 * command that has already left the device may still be carried out by the server.
		 */
		void Cancel();

		/** True until the callback has been called, the operation was cancelled or the SDK object behind it is gone. */
		bool IsActive() const;

		/** What the copies of a handle share. */
		struct SharedState
		{
			bool bEnded = false;
			bool bCancelled = false;
			std::weak_ptr<const void> OwnerAlive;
			std::function<void()> DropCallback;
			std::function<void()> Abort;
		};

		explicit Operation(std::shared_ptr<SharedState> InState)
			: State(std::move(InState))
		{
		}

	private:
		std::shared_ptr<SharedState> State;
	};

	/** The SDK's side of an operation: finishes it once and brings the result to the game with the next delivery. */
	template <typename ValueType>
	class TPending
	{
	public:
		TPending(const std::shared_ptr<Runtime>& InRuntime, const LifeToken& InOwner, TCallback<ValueType> InCallback)
			: Data(std::make_shared<Shared>())
		{
			Data->Owner = &InOwner;
			Data->OwnerAlive = InOwner.Watch();
			Data->Target = InRuntime;
			Data->Callback = std::move(InCallback);
			Data->State = std::make_shared<Operation::SharedState>();
			Data->State->OwnerAlive = InOwner.Watch();
			Data->State->DropCallback = [Weak = std::weak_ptr<Shared>(Data)]()
			{
				if (const std::shared_ptr<Shared> Strong = Weak.lock())
				{
					// The callback may own the last reference to something of the game: let go of it outside.
					const TCallback<ValueType> Dropped = std::exchange(Strong->Callback, nullptr);
				}
			};
		}

		Operation GetOperation() const { return Operation(Data->State); }
		bool IsCancelled() const { return Data->State->bCancelled; }
		/** Sets what else to do when the game cancels. */
		void OnAbort(std::function<void()> Abort) const { Data->State->Abort = std::move(Abort); }

		/** Ends the operation. Only the first call counts. */
		void Finish(TResult<ValueType> Result) const
		{
			if (Data->bFinished || Data->OwnerAlive.expired())
			{
				return;
			}
			Data->bFinished = true;
			Data->State->Abort = nullptr;
			const std::shared_ptr<Runtime> Target = Data->Target.lock();
			if (!Target)
			{
				return;
			}
			Target->PostDelivery(*Data->Owner,
				[Held = Data, Result = std::move(Result)]()
				{
					if (Held->State->bCancelled)
					{
						return;
					}
					Held->State->bEnded = true;
					const TCallback<ValueType> Callback = std::exchange(Held->Callback, nullptr);
					if (Callback)
					{
						Callback(Result);
					}
				});
		}

	private:
		struct Shared
		{
			const LifeToken* Owner = nullptr;
			std::weak_ptr<const void> OwnerAlive;
			std::weak_ptr<Runtime> Target;
			TCallback<ValueType> Callback;
			std::shared_ptr<Operation::SharedState> State;
			bool bFinished = false;
		};

		std::shared_ptr<Shared> Data;
	};
}
