#include "OpenPlayCore/RealtimeSocket.h"

#include "OpenPlayCore/Json.h"

#include <utility>

namespace OpenPlay
{
	const char* ToString(ESocketFailure Failure)
	{
		switch (Failure)
		{
		case ESocketFailure::None:
			return "";
		case ESocketFailure::ConnectFailed:
			return "connect_failed";
		case ESocketFailure::SubprotocolMismatch:
			return "subprotocol_mismatch";
		case ESocketFailure::BinaryMessage:
			return "binary_message";
		case ESocketFailure::InvalidUtf8:
			return "invalid_utf8";
		}
		return "";
	}

	IRealtimeSocket::~IRealtimeSocket() = default;

	void EventSocket::Poll() {}

	bool EventSocket::Receive(std::string& OutText)
	{
		if (Inbox.empty())
		{
			return false;
		}
		OutText = std::move(Inbox.front());
		Inbox.pop_front();
		return true;
	}

	void EventSocket::NoteConnecting()
	{
		Inbox.clear();
		State = ESocketState::Connecting;
		Failure = ESocketFailure::None;
		CloseCode = -1;
		CloseReason.clear();
	}

	void EventSocket::NoteOpened()
	{
		if (State == ESocketState::Connecting)
		{
			State = ESocketState::Open;
		}
	}

	void EventSocket::NoteText(std::string Text)
	{
		if (State != ESocketState::Open)
		{
			return;
		}
		if (!IsValidUtf8(Text))
		{
			Failure = ESocketFailure::InvalidUtf8;
			Close(1000, "");
			return;
		}
		Inbox.push_back(std::move(Text));
	}

	void EventSocket::NoteBinary()
	{
		if (State == ESocketState::Open)
		{
			Failure = ESocketFailure::BinaryMessage;
			Close(1000, "");
		}
	}

	void EventSocket::NoteClosing()
	{
		if (State != ESocketState::Closed)
		{
			State = ESocketState::Closing;
		}
	}

	void EventSocket::NoteClosed(int Code, std::string Reason)
	{
		if (State != ESocketState::Closed)
		{
			State = ESocketState::Closed;
			CloseCode = Code;
			CloseReason = std::move(Reason);
		}
	}

	void EventSocket::NoteConnectFailed()
	{
		if (State != ESocketState::Closed)
		{
			State = ESocketState::Closed;
			Failure = ESocketFailure::ConnectFailed;
		}
	}
}
