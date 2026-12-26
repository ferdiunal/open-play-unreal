#include "OpenPlayWebSocket.h"

#include "OpenPlayConvert.h"
#include "WebSocketsModule.h"

FOpenPlayWebSocket::~FOpenPlayWebSocket()
{
	if (!Socket.IsValid())
	{
		return;
	}
	Socket->OnConnected().RemoveAll(this);
	Socket->OnConnectionError().RemoveAll(this);
	Socket->OnClosed().RemoveAll(this);
	Socket->OnMessage().RemoveAll(this);
	Socket->OnBinaryMessage().RemoveAll(this);
	if (!bEnded)
	{
		Socket->Close();
	}
}

bool FOpenPlayWebSocket::Connect(const std::string& Url, const std::string& Origin, const std::string& Protocol)
{
	if (Socket.IsValid())
	{
		return false;
	}
	TArray<FString> Protocols;
	Protocols.Add(OpenPlay::Engine::ToString(Protocol));
	TMap<FString, FString> Headers;
	Headers.Add(TEXT("Origin"), OpenPlay::Engine::ToString(Origin));

	NoteConnecting();
	const TSharedRef<IWebSocket> Created = FWebSocketsModule::Get().CreateWebSocket(OpenPlay::Engine::ToString(Url), Protocols, Headers);
	Socket = Created;
	Created->OnConnected().AddRaw(this, &FOpenPlayWebSocket::HandleConnected);
	Created->OnConnectionError().AddRaw(this, &FOpenPlayWebSocket::HandleConnectionError);
	Created->OnClosed().AddRaw(this, &FOpenPlayWebSocket::HandleClosed);
	Created->OnMessage().AddRaw(this, &FOpenPlayWebSocket::HandleMessage);
	Created->OnBinaryMessage().AddRaw(this, &FOpenPlayWebSocket::HandleBinary);
	Created->Connect();
	return true;
}

bool FOpenPlayWebSocket::SendText(std::string_view Text)
{
	if (!Socket.IsValid() || !Socket->IsConnected())
	{
		return false;
	}
	Socket->Send(OpenPlay::Engine::ToString(Text));
	return true;
}

void FOpenPlayWebSocket::Close(int Code, std::string_view Reason)
{
	if (Socket.IsValid() && !bEnded)
	{
		NoteClosing();
		Socket->Close(Code, OpenPlay::Engine::ToString(Reason));
	}
}

void FOpenPlayWebSocket::HandleConnected()
{
	NoteOpened();
}

void FOpenPlayWebSocket::HandleConnectionError(const FString&)
{
	// The text of the engine can hold the address: it is not passed on.
	bEnded = true;
	NoteConnectFailed();
}

void FOpenPlayWebSocket::HandleClosed(int32 Code, const FString& Reason, bool)
{
	// The socket of the engine is running this call: it is let go of in the destructor, not here.
	bEnded = true;
	NoteClosed(Code > 0 ? Code : -1, OpenPlay::Engine::ToText(Reason));
}

void FOpenPlayWebSocket::HandleMessage(const FString& Text)
{
	NoteText(OpenPlay::Engine::ToText(Text));
}

void FOpenPlayWebSocket::HandleBinary(const void*, SIZE_T, bool)
{
	NoteBinary();
}
