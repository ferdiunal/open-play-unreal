#pragma once

#include "OpenPlayCore/Export.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** The HTTP methods the SDK uses. */
	enum class EHttpMethod : std::uint8_t
	{
		Get,
		Post,
	};

	/** `GET` or `POST`. */
	OPENPLAYCORE_API const char* ToString(EHttpMethod Method);

	/** One HTTP header. */
	struct HttpHeader
	{
		std::string Name;
		std::string Value;
	};

	/** A request for the transport to send. Holds a token: never log it. */
	struct HttpRequest
	{
		EHttpMethod Method = EHttpMethod::Get;
		std::string Url;
		std::vector<HttpHeader> Headers;
		std::string Body;
		/** The transport answers `Timeout` when the whole answer has not arrived by then. */
		int TimeoutMs = 15000;
		/** The transport answers `TooLarge` when the body grows beyond this. */
		std::size_t MaxResponseBytes = 2097152;
	};

	/** Why no usable answer came back. */
	enum class EHttpFailure : std::uint8_t
	{
		None,
		Network,
		Timeout,
		Cancelled,
		TooLarge,
	};

	/** What came back. */
	struct OPENPLAYCORE_API HttpResponse
	{
		EHttpFailure Failure = EHttpFailure::None;
		int Status = 0;
		std::vector<HttpHeader> Headers;
		std::string Body;

		/** The value of a header, in any letter case, or an empty text. */
		std::string_view FindHeader(std::string_view Name) const;
		bool HasHeader(std::string_view Name) const;
	};

	/**
	 * Sends HTTP requests for the SDK.
	 *
	 * Redirects must not be followed: the answer with the 3xx status is passed on as it is. Certificates must be
	 * checked. The answer may be given at any time on the thread that ticks the SDK, also from inside `Send`. An answer
	 * that comes after `Cancel`, or after the client was destroyed, does no harm.
	 */
	class OPENPLAYCORE_API IHttpTransport
	{
	public:
		using ResponseCallback = std::function<void(HttpResponse)>;

		virtual ~IHttpTransport();

		/** Starts a request and returns a number for `Cancel`, never 0. */
		virtual std::uint64_t Send(HttpRequest Request, ResponseCallback OnResponse) = 0;

		/** Stops a request. The answer does not have to be reported any more. */
		virtual void Cancel(std::uint64_t Handle) = 0;

		/** Called once per tick, for transports that must be asked for their results. */
		virtual void Poll();
	};
}
