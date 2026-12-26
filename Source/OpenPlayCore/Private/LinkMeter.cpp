#include "OpenPlayCore/LinkMeter.h"

#include <cmath>

namespace OpenPlay
{
	namespace LinkMeterPrivate
	{
		static constexpr int FewestSamples = 5;
		static constexpr std::int64_t WindowMs = 1000;

		static std::int64_t Rate(std::int64_t From, std::int64_t To, std::int64_t PassedMs)
		{
			return std::llround(static_cast<double>(To - From) * 1000.0 / static_cast<double>(PassedMs));
		}
	}

	const char* ToString(ELinkQuality Quality)
	{
		switch (Quality)
		{
		case ELinkQuality::Estimating:
			return "ESTIMATING";
		case ELinkQuality::Poor:
			return "POOR";
		case ELinkQuality::Fair:
			return "FAIR";
		case ELinkQuality::Good:
			return "GOOD";
		case ELinkQuality::Excellent:
			return "EXCELLENT";
		}
		return "";
	}

	void LinkMeter::Sample(double RoundTripMs)
	{
		if (RoundTripMs >= 0.0)
		{
			RoundTrip.Add(RoundTripMs);
		}
	}

	ELinkQuality LinkMeter::GetQuality() const
	{
		if (GetSampleCount() < LinkMeterPrivate::FewestSamples)
		{
			return ELinkQuality::Estimating;
		}
		return QualityOf(GetRoundTripMs(), GetJitterMs());
	}

	ELinkQuality LinkMeter::QualityOf(double RoundTripMs, double JitterMs)
	{
		if (RoundTripMs <= 100.0 && JitterMs <= 30.0)
		{
			return ELinkQuality::Excellent;
		}
		if (RoundTripMs <= 200.0 && JitterMs <= 60.0)
		{
			return ELinkQuality::Good;
		}
		if (RoundTripMs <= 400.0 && JitterMs <= 120.0)
		{
			return ELinkQuality::Fair;
		}
		return ELinkQuality::Poor;
	}

	void LinkMeter::CountSent(std::size_t Bytes)
	{
		++Total.SentMessages;
		Total.SentBytes += static_cast<std::int64_t>(Bytes);
	}

	void LinkMeter::CountReceived(std::size_t Bytes)
	{
		++Total.ReceivedMessages;
		Total.ReceivedBytes += static_cast<std::int64_t>(Bytes);
	}

	void LinkMeter::Tick(std::int64_t NowMs)
	{
		using LinkMeterPrivate::Rate;
		if (!bWindowOpen)
		{
			bWindowOpen = true;
			WindowAtMs = NowMs;
			WindowStart = Total;
			return;
		}
		const std::int64_t PassedMs = NowMs - WindowAtMs;
		if (PassedMs < LinkMeterPrivate::WindowMs)
		{
			return;
		}
		PerSecond.SentMessages = Rate(WindowStart.SentMessages, Total.SentMessages, PassedMs);
		PerSecond.SentBytes = Rate(WindowStart.SentBytes, Total.SentBytes, PassedMs);
		PerSecond.ReceivedMessages = Rate(WindowStart.ReceivedMessages, Total.ReceivedMessages, PassedMs);
		PerSecond.ReceivedBytes = Rate(WindowStart.ReceivedBytes, Total.ReceivedBytes, PassedMs);
		WindowAtMs = NowMs;
		WindowStart = Total;
	}
}
