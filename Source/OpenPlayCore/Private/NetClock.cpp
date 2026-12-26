#include "OpenPlayCore/NetClock.h"

#include <algorithm>
#include <cmath>

namespace OpenPlay
{
	namespace NetClockPrivate
	{
		/** The clock runs this much faster while it is too far behind, and this much slower while it is too close. */
		static constexpr double CatchUpSpeed = 0.02;
		static constexpr double SlowDownSpeed = 0.04;
		/** It changes its speed when it is off by more than this many send intervals. */
		static constexpr double DriftIntervals = 1.0;
		static constexpr double DriftSeconds = 1.0;
		static constexpr double DeliverySeconds = 2.0;
		/** A state farther away than this belongs to another clock. */
		static constexpr double RestartMs = 1000.0;

		static int ValueCount(double Seconds, double IntervalMs)
		{
			return static_cast<int>(std::lround(Seconds * 1000.0 / IntervalMs));
		}
	}

	NetClock::NetClock(double SendIntervalMs, double InMinBufferMs, double InMaxBufferMs)
		: IntervalMs((std::max)(1.0, SendIntervalMs))
		, MinBufferMs(InMinBufferMs > 0.0 ? InMinBufferMs : 2.0 * IntervalMs)
		, MaxBufferMs((std::max)(MinBufferMs, InMaxBufferMs > 0.0 ? InMaxBufferMs : 15.0 * IntervalMs))
		, Drift(NetClockPrivate::ValueCount(NetClockPrivate::DriftSeconds, IntervalMs))
		, Delivery(NetClockPrivate::ValueCount(NetClockPrivate::DeliverySeconds, IntervalMs))
	{
	}

	bool NetClock::Observe(double RemoteMs, double LocalMs)
	{
		if (bStarted && RemoteMs <= Newest && Newest - RemoteMs <= NetClockPrivate::RestartMs)
		{
			return false;
		}
		if (!bStarted || std::fabs(RemoteMs - Render) > NetClockPrivate::RestartMs + GetBufferMs())
		{
			Restart(RemoteMs, LocalMs);
			return true;
		}
		// States that arrive together came out of one stall: only the first of them says when the line delivered.
		if (LocalMs > ArrivedAt)
		{
			Delivery.Add(LocalMs - ArrivedAt);
			ArrivedAt = LocalMs;
		}
		Newest = RemoteMs;
		bFresh = true;
		return true;
	}

	double NetClock::Advance(double DeltaMs)
	{
		if (!bStarted)
		{
			return 0.0;
		}
		if (bJustStarted)
		{
			// The time of this frame passed before the first state came.
			bJustStarted = false;
			return Render;
		}
		if (bWaiting && Newest - Render >= GetBufferMs() * 0.5)
		{
			bWaiting = false;
			Drift.Reset();
		}
		if (!bWaiting)
		{
			Render += (std::max)(0.0, DeltaMs) * Speed;
		}
		if (bFresh)
		{
			bFresh = false;
			Adjust();
		}
		return Render;
	}

	double NetClock::GetBufferMs() const
	{
		const double Wanted = IntervalMs * (1.0 + Tolerance) + GetJitterMs();
		return (std::min)((std::max)(Wanted, MinBufferMs), MaxBufferMs);
	}

	double NetClock::GetDriftMs() const
	{
		return Drift.GetCount() == 0 ? 0.0 : Drift.GetMean() - GetBufferMs();
	}

	void NetClock::Reset()
	{
		bStarted = false;
		bJustStarted = false;
		bWaiting = false;
		bFresh = false;
		Render = 0.0;
		Newest = 0.0;
		Speed = 1.0;
		Drift.Reset();
		Delivery.Reset();
	}

	void NetClock::Restart(double RemoteMs, double LocalMs)
	{
		if (bStarted)
		{
			++RestartCount;
		}
		bStarted = true;
		bJustStarted = true;
		Newest = RemoteMs;
		ArrivedAt = LocalMs;
		Render = RemoteMs - GetBufferMs();
		Speed = 1.0;
		bFresh = false;
		bWaiting = false;
		Drift.Reset();
	}

	void NetClock::Adjust()
	{
		const double Buffer = GetBufferMs();
		double Behind = Newest - Render;
		if (Behind < 0.0)
		{
			if (!bWaiting)
			{
				bWaiting = true;
				++WaitCount;
			}
			return;
		}
		if (bWaiting)
		{
			return;
		}
		if (Behind > 2.0 * Buffer)
		{
			Render = Newest - 2.0 * Buffer;
			Behind = 2.0 * Buffer;
			++SkipCount;
			Drift.Reset();
		}
		Drift.Add(Behind);
		const double Off = Drift.GetMean() - Buffer;
		const double Threshold = NetClockPrivate::DriftIntervals * IntervalMs;
		if (Off > Threshold)
		{
			Speed = 1.0 + NetClockPrivate::CatchUpSpeed;
		}
		else if (Off < -Threshold)
		{
			Speed = 1.0 - NetClockPrivate::SlowDownSpeed;
		}
		else
		{
			Speed = 1.0;
		}
	}
}
