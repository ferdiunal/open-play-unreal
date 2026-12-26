#pragma once

#include "OpenPlayCore/Clock.h"
#include "OpenPlayCore/RealtimeSocket.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>

namespace OpenPlay
{
	/** A bad line for tests. The client refuses it unless the host says that this is a development build. */
	struct OPENPLAYCORE_API SimulatedLinkOptions
	{
		/** Added to every message in each direction: 0 to 2000. */
		int LatencyMs = 0;
		/** Up to this much more, at random: 0 to 1000. */
		int JitterMs = 0;
		/** Share of the messages that get lost on the way and are sent again: 0 to 50. */
		int LossPercent = 0;
		/** How long sending again takes: 0 to 5000. Everything behind the message waits as well. */
		int RetransmitMs = 200;
		/** The same number gives the same line again. */
		std::optional<std::int64_t> Seed;

		/** Empty when the values are in range, otherwise a short reason. */
		const char* Problem() const;
	};

	/**
	 * A socket on a bad line: delay, variation and loss on top of a real socket.
	 *
	 * The connection is a stream, so nothing disappears and the order stays. Connecting and closing are not delayed; a
	 * message that is on its way when the socket closes is lost. The idea is Mirror's `LatencySimulation` (MIT, see
	 * THIRD-PARTY-NOTICES.md), written anew for a stream.
	 */
	class OPENPLAYCORE_API SimulatedSocket final : public IRealtimeSocket
	{
	public:
		/** `InSeed` is used when the options have none. */
		SimulatedSocket(std::unique_ptr<IRealtimeSocket> InInner, const SimulatedLinkOptions& InOptions, std::shared_ptr<IClock> InClock, std::uint64_t InSeed);

		bool Connect(const std::string& Url, const std::string& Origin, const std::string& Protocol) override;
		void Poll() override;
		ESocketState GetState() const override { return Inner->GetState(); }
		bool SendText(std::string_view Text) override;
		bool Receive(std::string& OutText) override;
		void Close(int Code, std::string_view Reason) override;
		int GetCloseCode() const override { return Inner->GetCloseCode(); }
		std::string GetCloseReason() const override { return Inner->GetCloseReason(); }
		ESocketFailure GetFailure() const override { return Inner->GetFailure(); }

	private:
		struct Travelling
		{
			std::int64_t DueMs = 0;
			std::string Text;
		};

		void Put(std::deque<Travelling>& Queue, std::int64_t NowMs, std::string Text);
		void Flush(std::int64_t NowMs);
		/** A random whole number from 0 to `Most`. */
		int NextRandom(int Most);

		std::unique_ptr<IRealtimeSocket> Inner;
		SimulatedLinkOptions Options;
		std::shared_ptr<IClock> Clock;
		std::uint64_t RandomState = 0;
		std::deque<Travelling> Outbound;
		std::deque<Travelling> Inbound;
	};
}
