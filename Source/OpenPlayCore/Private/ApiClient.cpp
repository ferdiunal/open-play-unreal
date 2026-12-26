#include "OpenPlayCore/ApiClient.h"

#include "OpenPlayCore/Ids.h"
#include "OpenPlayCore/Version.h"
#include "TextTools.h"

namespace OpenPlay
{
	namespace ApiClientPrivate
	{
		static bool IsPath(std::string_view Path)
		{
			if (!Path.starts_with('/') || Path.starts_with("//"))
			{
				return false;
			}
			for (const char Letter : Path)
			{
				if (Letter < 0x21 || Letter > 0x7E || Letter == '\\' || Letter == '#')
				{
					return false;
				}
			}
			std::string_view Rest = Path.substr(0, Path.find('?'));
			while (!Rest.empty())
			{
				Rest.remove_prefix(1);
				const std::size_t Slash = Rest.find('/');
				const std::string_view Segment = Rest.substr(0, Slash);
				if (Segment == "." || Segment == "..")
				{
					return false;
				}
				Rest = Slash == std::string_view::npos ? std::string_view{} : Rest.substr(Slash);
			}
			return true;
		}

		static Error Problem(EErrorKind Kind, const std::string& Operation, int Status, std::string_view Reason)
		{
			Error Made = Error::Local(Kind, Operation, Reason);
			Made.Status = Status;
			Made.Attempts = 1;
			return Made;
		}

		static EErrorCode CodeForStatus(int Status)
		{
			switch (Status)
			{
			case 400:
				return EErrorCode::InvalidArgument;
			case 401:
				return EErrorCode::Unauthorized;
			case 403:
				return EErrorCode::Forbidden;
			case 404:
				return EErrorCode::NotFound;
			case 409:
				return EErrorCode::Conflict;
			case 410:
				return EErrorCode::IdempotencyExpired;
			case 422:
				return EErrorCode::Unprocessable;
			case 429:
				return EErrorCode::RateLimited;
			default:
				return Status >= 500 ? EErrorCode::Internal : EErrorCode::Unknown;
			}
		}

		static bool IsRetryableStatus(int Status)
		{
			return Status == 408 || Status == 429 || Status == 500 || Status == 502 || Status == 503 || Status == 504;
		}
	}

	IApi::~IApi() = default;

	ApiClient::ApiClient(std::shared_ptr<Runtime> InRuntime, std::shared_ptr<IHttpTransport> InTransport, std::string InBaseUrl, std::string InEnvironmentId,
		std::function<std::string()> InTokenSource)
		: Context(std::move(InRuntime))
		, Transport(std::move(InTransport))
		, BaseUrl(std::move(InBaseUrl))
		, EnvironmentId(LowerAscii(InEnvironmentId))
		, TokenSource(std::move(InTokenSource))
	{
	}

	ApiClient::~ApiClient()
	{
		for (const auto& [Handle, Call] : Calls)
		{
			Context->CancelTimer(Call.Watchdog);
			if (Call.TransportHandle != 0)
			{
				Transport->Cancel(Call.TransportHandle);
			}
		}
	}

	std::uint64_t ApiClient::Start(ApiRequest Request, Continuation Continue)
	{
		return StartCall(std::move(Request), true, std::move(Continue));
	}

	std::uint64_t ApiClient::StartCall(ApiRequest Request, bool bWithToken, Continuation Continue)
	{
		const std::uint64_t Handle = ++LastHandle;
		ActiveCall& Call = Calls[Handle];
		Call.Operation = Request.Operation;
		Call.Attempt = Request.Attempt;
		Call.StartedAtMs = Context->GetClock().MonotonicMs();
		Call.Continue = std::move(Continue);

		HttpRequest Http;
		const char* const Refused = Prepare(Request, bWithToken, Http);
		if (*Refused != '\0')
		{
			const EErrorKind Kind = std::string_view(Refused) == "not_configured" ? EErrorKind::Configuration : EErrorKind::Contract;
			Context->PostWork(Life,
				[this, Handle, Problem = Error::Local(Kind, Request.Operation, Refused)]()
				{
					const auto Found = Calls.find(Handle);
					if (Found != Calls.end())
					{
						const Continuation Next = std::move(Found->second.Continue);
						Calls.erase(Found);
						Next(TResult<ApiAnswer>::Fail(Problem));
					}
				});
			return Handle;
		}
		Call.Label = DiagnosticOperation(ToString(Request.Method), Request.Path);

		const std::weak_ptr<const void> Alive = Life.Watch();
		const int TimeoutMs = Http.TimeoutMs;
		Call.Watchdog = Context->StartTimer(Life, std::int64_t{TimeoutMs} + TransportGraceMs,
			[this, Handle]()
			{
				const auto Found = Calls.find(Handle);
				if (Found != Calls.end())
				{
					Transport->Cancel(Found->second.TransportHandle);
					HttpResponse Late;
					Late.Failure = EHttpFailure::Timeout;
					Finish(Handle, std::move(Late));
				}
			});
		// The transport may answer from inside `Send`, much later, or after this object is gone.
		const std::uint64_t TransportHandle = Transport->Send(std::move(Http),
			[this, Alive, Handle](HttpResponse Response)
			{
				if (!Alive.expired())
				{
					Context->PostWork(Life, [this, Handle, Held = std::move(Response)]() { Finish(Handle, Held); });
				}
			});
		const auto Found = Calls.find(Handle);
		if (Found != Calls.end())
		{
			Found->second.TransportHandle = TransportHandle;
		}
		return Handle;
	}

	void ApiClient::Abort(std::uint64_t Handle)
	{
		const auto Found = Calls.find(Handle);
		if (Found == Calls.end())
		{
			return;
		}
		const std::uint64_t TransportHandle = Found->second.TransportHandle;
		Context->CancelTimer(Found->second.Watchdog);
		Calls.erase(Found);
		if (TransportHandle != 0)
		{
			Transport->Cancel(TransportHandle);
		}
	}

	const char* ApiClient::Prepare(const ApiRequest& Request, bool bWithToken, HttpRequest& OutRequest) const
	{
		if (BaseUrl.empty() || !Transport || (!EnvironmentId.empty() && !IsUuid(EnvironmentId)))
		{
			return "not_configured";
		}
		if (!ApiClientPrivate::IsPath(Request.Path))
		{
			return "invalid_path";
		}
		OutRequest.Method = Request.Method;
		OutRequest.Url = BaseUrl + Request.Path;
		OutRequest.Headers.push_back({"Accept", "application/json"});
		OutRequest.Headers.push_back({"User-Agent", SdkUserAgent});
		if (!EnvironmentId.empty())
		{
			OutRequest.Headers.push_back({"x-crx-env", EnvironmentId});
		}
		if (bWithToken && TokenSource)
		{
			const std::string Token = TokenSource();
			if (!Token.empty())
			{
				OutRequest.Headers.push_back({"Authorization", "Bearer " + Token});
			}
		}
		for (const HttpHeader& Header : Request.Headers)
		{
			if (!IsTokenText(Header.Name, 128) || !IsTokenText(Header.Value, 256))
			{
				return "invalid_header";
			}
			OutRequest.Headers.push_back(Header);
		}
		if (Request.Body.has_value())
		{
			if (WriteJson(*Request.Body, OutRequest.Body) != EJsonProblem::None)
			{
				return "unsendable_body";
			}
			if (OutRequest.Body.size() > MaxRequestBytes)
			{
				return "body_too_large";
			}
			OutRequest.Headers.push_back({"Content-Type", "application/json"});
		}
		return "";
	}

	void ApiClient::Finish(std::uint64_t Handle, HttpResponse Response)
	{
		const auto Found = Calls.find(Handle);
		if (Found == Calls.end())
		{
			return;
		}
		const ActiveCall Call = std::move(Found->second);
		Calls.erase(Found);
		Context->CancelTimer(Call.Watchdog);
		if (Response.Failure == EHttpFailure::None && Response.Body.size() > HttpRequest{}.MaxResponseBytes)
		{
			Response.Failure = EHttpFailure::TooLarge;
		}
		TResult<ApiAnswer> Result = Read(Response, Call.Operation);
		Report(Call, Response, Result);
		Call.Continue(std::move(Result));
	}

	TResult<ApiAnswer> ApiClient::Read(const HttpResponse& Response, const std::string& Operation)
	{
		using ApiClientPrivate::Problem;
		switch (Response.Failure)
		{
		case EHttpFailure::None:
			break;
		case EHttpFailure::Network:
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Network, Operation, 0, ""));
		case EHttpFailure::Timeout:
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Timeout, Operation, 0, ""));
		case EHttpFailure::Cancelled:
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Cancelled, Operation, 0, ""));
		case EHttpFailure::TooLarge:
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Contract, Operation, 0, "response_too_large"));
		}
		if (Response.Status >= 300 && Response.Status < 400)
		{
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Contract, Operation, Response.Status, "redirect"));
		}
		if (Response.Status < 200 || Response.Status > 299)
		{
			return TResult<ApiAnswer>::Fail(ErrorFromResponse(Response, Operation));
		}
		ApiAnswer Answer;
		Answer.Status = Response.Status;
		if (Response.Body.empty() && (Response.Status == 204 || Response.Status == 202))
		{
			return TResult<ApiAnswer>::Ok(std::move(Answer));
		}
		if (Detail::MediaType(Response.FindHeader("content-type")) != "application/json")
		{
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Contract, Operation, Response.Status, "not_json"));
		}
		if (ParseJson(Response.Body, Answer.Json) != EJsonProblem::None)
		{
			return TResult<ApiAnswer>::Fail(Problem(EErrorKind::Contract, Operation, Response.Status, "invalid_json"));
		}
		return TResult<ApiAnswer>::Ok(std::move(Answer));
	}

	Error ApiClient::ErrorFromResponse(const HttpResponse& Response, std::string_view Operation)
	{
		Error Made;
		Made.Status = Response.Status;
		Made.Operation = Operation;
		Made.Attempts = 1;
		Made.Code = ApiClientPrivate::CodeForStatus(Response.Status);
		Made.bRetryable = ApiClientPrivate::IsRetryableStatus(Response.Status);
		JsonValue Envelope;
		if (Detail::MediaType(Response.FindHeader("content-type")) == "application/json" && !Response.Body.empty()
			&& ParseJson(Response.Body, Envelope, MaxErrorBytes) == EJsonProblem::None)
		{
			if (!Envelope.At("code").AsString().empty())
			{
				Made.Code = ErrorCodeFromWire(Envelope.At("code").AsString());
			}
			Made.Reason = Detail::SafeToken(Envelope.At("reason").AsString());
			Made.RequestId = Detail::SafeToken(Envelope.At("requestId").AsString());
			Made.bRetryable = Envelope.At("retryable").AsBool(Made.bRetryable);
		}
		Made.Kind = Response.Status == 401 || Made.Code == EErrorCode::AccountBanned ? EErrorKind::Auth : EErrorKind::Http;
		return Made;
	}

	void ApiClient::Report(const ActiveCall& Call, const HttpResponse& Response, const TResult<ApiAnswer>& Result)
	{
		if (!Context->HasDiagnosticListener())
		{
			return;
		}
		DiagnosticEvent Event;
		Event.Kind = EDiagnosticKind::Request;
		Event.Operation = Call.Label;
		Event.Status = Response.Status;
		Event.DurationMs = Context->GetClock().MonotonicMs() - Call.StartedAtMs;
		Event.Attempt = Call.Attempt;
		Event.ErrorKind = Result.GetError().Kind;
		Event.Code = Result.GetError().Code;
		Event.Reason = Result.GetError().Reason;
		Context->Report(Event);
		if (Response.HasHeader("deprecation") && ReportedDeprecations.insert(Call.Label).second)
		{
			DiagnosticEvent Deprecated;
			Deprecated.Kind = EDiagnosticKind::Deprecated;
			Deprecated.Operation = Call.Label;
			Deprecated.Status = Response.Status;
			Context->Report(std::move(Deprecated));
		}
	}
}
