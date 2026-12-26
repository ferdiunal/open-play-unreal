#pragma once

#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Smoothing.h"

#include <cstddef>
#include <cstdint>

namespace OpenPlay
{
	/** How a line feels in a fast game. */
	enum class ELinkQuality : std::uint8_t
	{
		/** Too few measurements yet. */
		Estimating,
		/** Hard to play: over 400 ms, or very uneven. */
		Poor,
		/** The delay is felt: up to 400 ms. */
		Fair,
		/** Good for nearly everybody: up to 200 ms. */
		Good,
		/** Up to 100 ms and even. */
		Excellent,
	};

	/** Name of a quality, for example `GOOD`. */
	OPENPLAYCORE_API const char* ToString(ELinkQuality Quality);

	/** Messages and bytes in both directions. */
	struct LinkTraffic
	{
		std::int64_t SentMessages = 0;
		std::int64_t SentBytes = 0;
		std::int64_t ReceivedMessages = 0;
		std::int64_t ReceivedBytes = 0;
	};

	/**
	 * How good a line is: the round trip, how much it varies, and the traffic.
	 *
	 * The realtime client keeps one for the line to Open Play. A game that measures the way to another player keeps one
	 * of its own and feeds it with `Sample`. The quality steps come from Mirror's `ConnectionQuality` (MIT, see
	 * THIRD-PARTY-NOTICES.md), with tighter limits for the variation.
	 */
	class OPENPLAYCORE_API LinkMeter
	{
	public:
		/** Notes one measured round trip in milliseconds; a negative one is ignored. */
		void Sample(double RoundTripMs);
		/** The averaged round trip, 0 before the first one. */
		double GetRoundTripMs() const { return RoundTrip.GetMean(); }
		/** How much the round trip varies. */
		double GetJitterMs() const { return RoundTrip.GetDeviation(); }
		/** How many round trips were measured since the last reset. */
		int GetSampleCount() const { return RoundTrip.GetCount(); }
		ELinkQuality GetQuality() const;
		/** The quality of a line with this round trip and this variation. */
		static ELinkQuality QualityOf(double RoundTripMs, double JitterMs);

		void CountSent(std::size_t Bytes);
		void CountReceived(std::size_t Bytes);
		/** Moves the traffic window; the owner of the meter calls it every frame. */
		void Tick(std::int64_t NowMs);
		/** All traffic so far. */
		const LinkTraffic& GetTotal() const { return Total; }
		/** The traffic of the last whole second. */
		const LinkTraffic& GetPerSecond() const { return PerSecond; }

		/** Forgets the round trips; the traffic stays. */
		void Reset() { RoundTrip.Reset(); }

	private:
		Smoothing RoundTrip{20};
		LinkTraffic Total;
		LinkTraffic WindowStart;
		LinkTraffic PerSecond;
		std::int64_t WindowAtMs = 0;
		bool bWindowOpen = false;
	};
}
