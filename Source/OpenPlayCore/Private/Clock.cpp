#include "OpenPlayCore/Clock.h"

#include <chrono>

namespace OpenPlay
{
	IClock::~IClock() = default;

	std::int64_t StandardClock::MonotonicMs() const
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::int64_t StandardClock::UnixMs() const
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	}
}
