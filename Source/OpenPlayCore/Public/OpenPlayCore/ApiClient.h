#pragma once

#include "OpenPlayCore/HttpTransport.h"
#include "OpenPlayCore/Json.h"
#include "OpenPlayCore/Runtime.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace OpenPlay
{
	/** One call of the Open Play API. */
	struct ApiRequest
	{
		EHttpMethod Method = EHttpMethod::Get;
		/** Starts with `/` and is appended to the API root; may have a query. */
		std::string Path;
		/** Sent as JSON when set. */
		std::optional<JsonValue> Body;
		std::vector<HttpHeader> Headers;
		/** Name for errors. */
		std::string Operation;
		/** 1 for the first try; only for diagnostics. */
		int Attempt = 1;
	};

	/** A good answer of the API. */
	struct ApiAnswer
	{
		int Status = 0;
		/** Null when the answer has no body. */
		JsonValue Json;
	};

	/** Something that makes API calls with somebody's rights: a player's session, or a game server's key. */
	class OPENPLAYCORE_API IApi
	{
	public:
		/** Receives the outcome as work of the SDK, never from inside `Start`. */
		using Continuation = std::function<void(TResult<ApiAnswer>)>;

		virtual ~IApi();

		/** Starts a call and returns a number for `Abort`. */
		virtual std::uint64_t Start(ApiRequest Request, Continuation Continue) = 0;
		/** Stops a call; its continuation is not called any more. */
		virtual void Abort(std::uint64_t Handle) = 0;
	};

	/** Makes single HTTP calls: builds the request, checks the answer and turns failures into errors. */
	class OPENPLAYCORE_API ApiClient final : public IApi
	{
	public:
		/** Largest request body in bytes. */
		static constexpr std::size_t MaxRequestBytes = 2097152;
		/** Largest error body that is read, in bytes. */
		static constexpr std::size_t MaxErrorBytes = 4096;
		/** How much longer than its own limit the transport may take before the request is given up here. */
		static constexpr int TransportGraceMs = 5000;

		/** `InBaseUrl` must be the result of `NormalizeBaseUrl`. The token is asked for with every request. */
		ApiClient(std::shared_ptr<Runtime> InRuntime, std::shared_ptr<IHttpTransport> InTransport, std::string InBaseUrl, std::string InEnvironmentId,
			std::function<std::string()> InTokenSource);
		~ApiClient() override;

		std::uint64_t Start(ApiRequest Request, Continuation Continue) override;
		void Abort(std::uint64_t Handle) override;

		/** Like `Start`, but without the token when `bWithToken` is false. */
		std::uint64_t StartCall(ApiRequest Request, bool bWithToken, Continuation Continue);

		const std::string& GetBaseUrl() const { return BaseUrl; }
		const std::string& GetEnvironmentId() const { return EnvironmentId; }

		/** Reads the error out of an answer with an error status. */
		static Error ErrorFromResponse(const HttpResponse& Response, std::string_view Operation);

	private:
		struct ActiveCall
		{
			std::uint64_t TransportHandle = 0;
			std::uint64_t Watchdog = 0;
			std::int64_t StartedAtMs = 0;
			std::string Operation;
			std::string Label;
			int Attempt = 1;
			Continuation Continue;
		};

		const char* Prepare(const ApiRequest& Request, bool bWithToken, HttpRequest& OutRequest) const;
		void Finish(std::uint64_t Handle, HttpResponse Response);
		static TResult<ApiAnswer> Read(const HttpResponse& Response, const std::string& Operation);
		void Report(const ActiveCall& Call, const HttpResponse& Response, const TResult<ApiAnswer>& Result);

		std::shared_ptr<Runtime> Context;
		std::shared_ptr<IHttpTransport> Transport;
		std::string BaseUrl;
		std::string EnvironmentId;
		std::function<std::string()> TokenSource;
		std::map<std::uint64_t, ActiveCall> Calls;
		std::set<std::string> ReportedDeprecations;
		std::uint64_t LastHandle = 0;
		LifeToken Life;
	};
}
