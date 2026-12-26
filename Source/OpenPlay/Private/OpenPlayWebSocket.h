#pragma once

#include "CoreMinimal.h"
#include "IWebSocket.h"

#include "OpenPlayCore/RealtimeSocket.h"

#include <string>
#include <string_view>

/** The WebSocket of the engine, as the core wants it. Used on the game thread only. */
class FOpenPlayWebSocket final : public OpenPlay::EventSocket
{
public:
	virtual ~FOpenPlayWebSocket() override;

	virtual bool Connect(const std::string& Url, const std::string& Origin, const std::string& Protocol) override;
	virtual bool SendText(std::string_view Text) override;
	virtual void Close(int Code, std::string_view Reason) override;

private:
	void HandleConnected();
	void HandleConnectionError(const FString& Message);
	void HandleClosed(int32 Code, const FString& Reason, bool bWasClean);
	void HandleMessage(const FString& Text);
	void HandleBinary(const void* Data, SIZE_T Size, bool bIsLastFragment);

	TSharedPtr<IWebSocket> Socket;
	/** The engine reported the end of the connection. */
	bool bEnded = false;
};
