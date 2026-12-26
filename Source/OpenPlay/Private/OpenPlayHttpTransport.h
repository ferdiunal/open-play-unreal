#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"

#include "OpenPlayCore/HttpTransport.h"

#include <cstdint>
#include <memory>

/** Sends the requests of the core with the HTTP module of the engine. Used on the game thread only. */
class FOpenPlayHttpTransport final : public OpenPlay::IHttpTransport
{
public:
	FOpenPlayHttpTransport();
	virtual ~FOpenPlayHttpTransport() override;

	virtual std::uint64_t Send(OpenPlay::HttpRequest Request, ResponseCallback OnResponse) override;
	virtual void Cancel(std::uint64_t Handle) override;

private:
	struct FActiveRequest;

	void Finish(uint64 Handle, FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);

	TMap<uint64, TSharedPtr<FActiveRequest>> Requests;
	uint64 LastHandle = 0;
	/** Lets answers that come after this object find out that it is gone. */
	std::shared_ptr<FOpenPlayHttpTransport*> Self;
};
