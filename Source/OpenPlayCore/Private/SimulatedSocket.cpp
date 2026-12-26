#include "OpenPlayCore/SimulatedSocket.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	const char* SimulatedLinkOptions::Problem() const
	{
		if (LatencyMs < 0 || LatencyMs > 2000)
		{
			return "simulate_link_latency_ms_out_of_range";
		}
		if (JitterMs < 0 || JitterMs > 1000)
		{
			return "simulate_link_jitter_ms_out_of_range";
		}
		if (LossPercent < 0 || LossPercent > 50)
		{
			return "simulate_link_loss_percent_out_of_range";
		}
		if (RetransmitMs < 0 || RetransmitMs > 5000)
		{
			return "simulate_link_retransmit_ms_out_of_range";
		}
		if (Seed.has_value() && (*Seed < 0 || *Seed > 9007199254740991))
		{
			return "simulate_link_seed_out_of_range";
		}
		return "";
	}

	SimulatedSocket::SimulatedSocket(
		std::unique_ptr<IRealtimeSocket> InInner, const SimulatedLinkOptions& InOptions, std::shared_ptr<IClock> InClock, std::uint64_t InSeed)
		: Inner(std::move(InInner))
		, Options(InOptions)
		, Clock(std::move(InClock))
		, RandomState(InOptions.Seed.has_value() ? static_cast<std::uint64_t>(*InOptions.Seed) : InSeed)
	{
	}

	bool SimulatedSocket::Connect(const std::string& Url, const std::string& Origin, const std::string& Protocol)
	{
		Outbound.clear();
		Inbound.clear();
		return Inner->Connect(Url, Origin, Protocol);
	}

	void SimulatedSocket::Poll()
	{
		const std::int64_t NowMs = Clock->MonotonicMs();
		Flush(NowMs);
		Inner->Poll();
		std::string Text;
		while (Inner->Receive(Text))
		{
			Put(Inbound, NowMs, std::move(Text));
		}
	}

	bool SimulatedSocket::SendText(std::string_view Text)
	{
		if (Inner->GetState() != ESocketState::Open)
		{
			return false;
		}
		const std::int64_t NowMs = Clock->MonotonicMs();
		Put(Outbound, NowMs, std::string(Text));
		Flush(NowMs);
		return true;
	}

	bool SimulatedSocket::Receive(std::string& OutText)
	{
		if (Inbound.empty() || Inbound.front().DueMs > Clock->MonotonicMs())
		{
			return false;
		}
		OutText = std::move(Inbound.front().Text);
		Inbound.pop_front();
		return true;
	}

	void SimulatedSocket::Close(int Code, std::string_view Reason)
	{
		Outbound.clear();
		Inbound.clear();
		Inner->Close(Code, Reason);
	}

	void SimulatedSocket::Put(std::deque<Travelling>& Queue, std::int64_t NowMs, std::string Text)
	{
		std::int64_t DueMs = NowMs + Options.LatencyMs;
		if (Options.JitterMs > 0)
		{
			DueMs += NextRandom(Options.JitterMs);
		}
		if (Options.LossPercent > 0 && NextRandom(99) < Options.LossPercent)
		{
			DueMs += Options.RetransmitMs;
		}
		if (!Queue.empty())
		{
			DueMs = (std::max)(DueMs, Queue.back().DueMs);
		}
		Queue.push_back(Travelling{DueMs, std::move(Text)});
	}

	void SimulatedSocket::Flush(std::int64_t NowMs)
	{
		while (!Outbound.empty() && Outbound.front().DueMs <= NowMs)
		{
			Inner->SendText(Outbound.front().Text);
			Outbound.pop_front();
		}
	}

	int SimulatedSocket::NextRandom(int Most)
	{
		// SplitMix64: small, and the same on every platform.
		RandomState += 0x9E3779B97F4A7C15u;
		std::uint64_t Mixed = RandomState;
		Mixed = (Mixed ^ (Mixed >> 30)) * 0xBF58476D1CE4E5B9u;
		Mixed = (Mixed ^ (Mixed >> 27)) * 0x94D049BB133111EBu;
		Mixed ^= Mixed >> 31;
		return static_cast<int>(Mixed % (static_cast<std::uint64_t>(Most) + 1));
	}
}
