#pragma once

#include "OpenPlayCore/Lifetime.h"
#include "OpenPlayCore/Runtime.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace OpenPlay
{
	/** Keeps a listener connected. The listener is removed when this is destroyed or reset. */
	class [[nodiscard]] Subscription
	{
	public:
		Subscription() = default;
		explicit Subscription(std::shared_ptr<bool> InActive)
			: Active(std::move(InActive))
		{
		}
		Subscription(Subscription&& Other) noexcept
			: Active(std::exchange(Other.Active, nullptr))
		{
		}
		Subscription& operator=(Subscription&& Other) noexcept
		{
			if (this != &Other)
			{
				Reset();
				Active = std::exchange(Other.Active, nullptr);
			}
			return *this;
		}
		Subscription(const Subscription&) = delete;
		Subscription& operator=(const Subscription&) = delete;
		~Subscription() { Reset(); }

		/** Removes the listener; it is not called any more, not even for something that already happened. */
		void Reset()
		{
			if (Active)
			{
				*Active = false;
				Active = nullptr;
			}
		}

		/** Leaves the listener connected for as long as the event exists. */
		void KeepForever() { Active = nullptr; }

	private:
		std::shared_ptr<bool> Active;
	};

	/**
	 * Something the game can listen to.
	 *
	 * Listeners are called with the next delivery, never from inside a call of the game, in the order in which things
	 * happened. They may add and remove listeners and destroy the object the event belongs to.
	 */
	template <typename... ArgumentTypes>
	class TEvent
	{
	public:
		using Listener = std::function<void(const ArgumentTypes&...)>;

		TEvent() = default;
		TEvent(const TEvent&) = delete;
		TEvent& operator=(const TEvent&) = delete;

		/** Adds a listener. Keep the subscription: without it the listener is removed at once. */
		[[nodiscard]] Subscription Add(Listener InListener)
		{
			Prune();
			Entries.push_back(std::make_shared<Entry>(Entry{std::make_shared<bool>(true), std::move(InListener)}));
			return Subscription(Entries.back()->Active);
		}

		/** For the SDK: whether anybody listens, so that a large value need not be copied for nobody. */
		bool HasListeners() const
		{
			return std::any_of(Entries.begin(), Entries.end(), [](const std::shared_ptr<Entry>& Each) { return *Each->Active; });
		}

		/** For the SDK: tells the listeners. */
		void Emit(Runtime& Target, const LifeToken& Owner, ArgumentTypes... Arguments)
		{
			Prune();
			if (Entries.empty())
			{
				return;
			}
			Target.PostDelivery(Owner,
				[Listeners = Entries, Alive = Owner.Watch(), Values = std::tuple<ArgumentTypes...>(std::move(Arguments)...)]()
				{
					for (const std::shared_ptr<Entry>& Each : Listeners)
					{
						if (Alive.expired())
						{
							return;
						}
						if (*Each->Active)
						{
							std::apply(Each->Call, Values);
						}
					}
				});
		}

	private:
		struct Entry
		{
			std::shared_ptr<bool> Active;
			Listener Call;
		};

		void Prune()
		{
			std::erase_if(Entries, [](const std::shared_ptr<Entry>& Each) { return !*Each->Active; });
		}

		std::vector<std::shared_ptr<Entry>> Entries;
	};
}
