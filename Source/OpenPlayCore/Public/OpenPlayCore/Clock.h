#pragma once

#include "OpenPlayCore/Export.h"

#include <cstdint>

namespace OpenPlay
{
	/** Where the SDK reads the time. */
	class OPENPLAYCORE_API IClock
	{
	public:
		virtual ~IClock();

		/** Milliseconds since some fixed moment; never goes back. `Client::Tick` expects this same time. */
		virtual std::int64_t MonotonicMs() const = 0;

		/** Milliseconds since 1970-01-01 UTC. Only used to check the expiry of match tickets. */
		virtual std::int64_t UnixMs() const = 0;
	};

	/** The clock of the standard library. */
	class OPENPLAYCORE_API StandardClock final : public IClock
	{
	public:
		std::int64_t MonotonicMs() const override;
		std::int64_t UnixMs() const override;
	};
}
