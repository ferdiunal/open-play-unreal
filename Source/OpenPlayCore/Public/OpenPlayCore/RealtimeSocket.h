#pragma once

#include "OpenPlayCore/Export.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/** Where a socket stands. */
	enum class ESocketState : std::uint8_t
	{
		Connecting,
		Open,
		Closing,
		/** Closed, or never opened. */
		Closed,
	};

	/** Why a socket closed by itself. */
	enum class ESocketFailure : std::uint8_t
	{
		None,
		ConnectFailed,
		/** The server did not select the sub-protocol that was asked for. */
		SubprotocolMismatch,
		/** A binary message came; the protocol only knows text. */
		BinaryMessage,
		/** A text message was not correct UTF-8. */
		InvalidUtf8,
	};

	/** Machine text of a failure, for example `subprotocol_mismatch`; empty for none. */
	OPENPLAYCORE_API const char* ToString(ESocketFailure Failure);

	/**
	 * The WebSocket the realtime client talks through. It is asked, not listened to: the client calls `Poll` once per
	 * tick and then takes the messages out. An implementation that is told about events derives from `EventSocket`.
	 */
	class OPENPLAYCORE_API IRealtimeSocket
	{
	public:
		virtual ~IRealtimeSocket();

		/**
		 * Starts connecting. `Origin` must be sent as the `Origin` header of the handshake and `Protocol` as the only
		 * sub-protocol. Returns false when nothing was started.
		 */
		virtual bool Connect(const std::string& Url, const std::string& Origin, const std::string& Protocol) = 0;
		/** Moves the connection on. */
		virtual void Poll() = 0;
		virtual ESocketState GetState() const = 0;
		/** Sends one text message. Returns false when it could not be sent. */
		virtual bool SendText(std::string_view Text) = 0;
		/** Takes the oldest received message. Returns false when there is none. Messages can still be taken after the socket closed. */
		virtual bool Receive(std::string& OutText) = 0;
		/** Closes the socket. The code is 1000 or between 3000 and 4999. */
		virtual void Close(int Code, std::string_view Reason) = 0;
		/** The code the socket was closed with, or -1 when the line just broke. */
		virtual int GetCloseCode() const = 0;
		virtual std::string GetCloseReason() const = 0;
		virtual ESocketFailure GetFailure() const = 0;
	};

	/** Makes a socket for one connection attempt. */
	using SocketFactory = std::function<std::unique_ptr<IRealtimeSocket>()>;

	/**
	 * Base of a socket whose engine reports events, such as Unreal's `IWebSocket`.
	 *
	 * The derived class starts, sends and closes, and calls the `Note` functions when something happened. All of it
	 * must be on the thread that ticks the SDK. Events may come at any time, also from inside `Connect` or `Close`.
	 */
	class OPENPLAYCORE_API EventSocket : public IRealtimeSocket
	{
	public:
		void Poll() override;
		ESocketState GetState() const override { return State; }
		bool Receive(std::string& OutText) override;
		int GetCloseCode() const override { return CloseCode; }
		std::string GetCloseReason() const override { return CloseReason; }
		ESocketFailure GetFailure() const override { return Failure; }

	protected:
		/** Call this first in `Connect`. */
		void NoteConnecting();
		/** The handshake is done. */
		void NoteOpened();
		/** A text message arrived. */
		void NoteText(std::string Text);
		/** A binary message arrived. */
		void NoteBinary();
		/** Call this in `Close`, before the engine's own close. */
		void NoteClosing();
		/** The socket is closed; the code is -1 when there was none. */
		void NoteClosed(int Code, std::string Reason);
		/** The connection could not be made. */
		void NoteConnectFailed();

	private:
		std::deque<std::string> Inbox;
		ESocketState State = ESocketState::Closed;
		ESocketFailure Failure = ESocketFailure::None;
		int CloseCode = -1;
		std::string CloseReason;
	};
}
