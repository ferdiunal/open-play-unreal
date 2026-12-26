#include "OpenPlayCore/Plugins.h"

#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	namespace PluginsPrivate
	{
		static constexpr int MostRetries = 5;

		static bool IsName(std::string_view Text)
		{
			if (Text.empty() || Text.size() > 128)
			{
				return false;
			}
			return std::all_of(Text.begin(), Text.end(),
				[](char Letter) { return (Letter >= 'a' && Letter <= 'z') || (Letter >= '0' && Letter <= '9') || Letter == '.' || Letter == '_' || Letter == '-'; });
		}

		static std::string MakePath(const char* Kind, std::string_view PluginId, std::string_view MessageId)
		{
			if (!IsName(PluginId) || !IsName(MessageId))
			{
				return {};
			}
			std::string Path = "/v1/plugins/";
			Path += PluginId;
			Path += "/";
			Path += Kind;
			Path += "/";
			Path += MessageId;
			Path += ".input";
			return Path;
		}

		static std::vector<HttpHeader> MakeHeaders(std::string_view MessageId, const PluginOptions& Options)
		{
			std::vector<HttpHeader> Headers;
			Headers.push_back({"x-crx-schema-version", std::to_string(Options.SchemaVersion)});
			Headers.push_back({"x-crx-message-type", std::string(MessageId) + ".input"});
			if (!Options.RequestId.empty())
			{
				Headers.push_back({"x-request-id", Options.RequestId});
			}
			return Headers;
		}

		static bool AppendQuery(const JsonValue& Payload, std::string& Path)
		{
			bool bFirst = true;
			for (const JsonMember& Member : Payload.Members())
			{
				std::string Text;
				if (Member.Value.IsString())
				{
					Text = Member.Value.AsString();
				}
				else if (WriteJson(Member.Value, Text, true) != EJsonProblem::None)
				{
					return false;
				}
				Path += bFirst ? "?" : "&";
				bFirst = false;
				Path += Detail::UriEncode(Member.Name) + "=" + Detail::UriEncode(Text);
			}
			return true;
		}

		static bool IsWorthRetrying(const Error& Problem)
		{
			if (Problem.Kind == EErrorKind::Network || Problem.Kind == EErrorKind::Timeout)
			{
				return true;
			}
			const int Status = Problem.Status;
			return Status == 408 || Status == 500 || Status == 502 || Status == 503 || Status == 504 || Problem.Code == EErrorCode::IdempotencyInFlight;
		}

		static std::int64_t PauseMs(int Attempt)
		{
			return (std::min)(std::int64_t{200} << (Attempt - 1), std::int64_t{2000});
		}
	}

	Plugins::Plugins(std::shared_ptr<Runtime> InRuntime, IApi& InApi)
		: Context(std::move(InRuntime))
		, Api(InApi)
	{
	}

	Plugins::~Plugins()
	{
		for (const auto& [Handle, Active] : Calls)
		{
			Context->CancelTimer(Active.Timer);
			Api.Abort(Active.ApiHandle);
		}
	}

	std::function<void()> Plugins::MakeAbort(std::uint64_t Handle)
	{
		return [this, Alive = Life.Watch(), Handle]()
		{
			if (!Alive.expired())
			{
				Abort(Handle);
			}
		};
	}

	Operation Plugins::Query(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, TCallback<JsonValue> Callback)
	{
		const TPending<JsonValue> Pending(Context, Life, std::move(Callback));
		const std::uint64_t Handle = StartQuery(
			PluginId, MessageId, std::move(Payload), std::move(Options), [Pending](TResult<JsonValue> Result) { Pending.Finish(std::move(Result)); });
		Pending.OnAbort(MakeAbort(Handle));
		return Pending.GetOperation();
	}

	Operation Plugins::Command(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, TCallback<JsonValue> Callback)
	{
		return Send(Prepare(PluginId, MessageId, std::move(Payload), std::move(Options)), std::move(Callback));
	}

	PreparedCommand Plugins::Prepare(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options)
	{
		PreparedCommand Prepared;
		Prepared.PluginId = PluginId;
		Prepared.MessageId = MessageId;
		Prepared.Payload = Payload.IsNull() ? JsonValue::MakeObject() : std::move(Payload);
		Prepared.Options = std::move(Options);
		if (Prepared.Options.IdempotencyKey.empty())
		{
			Prepared.Options.IdempotencyKey = NewUuid(Context->GetRandom());
		}
		return Prepared;
	}

	Operation Plugins::Send(const PreparedCommand& Prepared, TCallback<JsonValue> Callback)
	{
		const TPending<JsonValue> Pending(Context, Life, std::move(Callback));
		const std::uint64_t Handle = StartCommand(Prepared, [Pending](TResult<JsonValue> Result) { Pending.Finish(std::move(Result)); });
		Pending.OnAbort(MakeAbort(Handle));
		return Pending.GetOperation();
	}

	std::uint64_t Plugins::StartQuery(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, Continuation Continue)
	{
		std::string Path = PluginsPrivate::MakePath("queries", PluginId, MessageId);
		if (Path.empty())
		{
			return StartFailed(MessageId, "invalid_message", std::move(Continue));
		}
		ActiveCall Active;
		if (Options.bUseGet)
		{
			if (!PluginsPrivate::AppendQuery(Payload, Path))
			{
				return StartFailed(MessageId, "unsendable_body", std::move(Continue));
			}
			Active.Request.Method = EHttpMethod::Get;
		}
		else
		{
			Active.Request.Method = EHttpMethod::Post;
			Active.Request.Body = Payload.IsNull() ? JsonValue::MakeObject() : std::move(Payload);
		}
		Active.Request.Path = std::move(Path);
		Active.Request.Headers = PluginsPrivate::MakeHeaders(MessageId, Options);
		Active.Request.Operation = MessageId;
		Active.MaxRetries = std::clamp(Options.MaxRetries, 0, PluginsPrivate::MostRetries);
		Active.Int64Members = std::move(Options.Int64Members);
		Active.Continue = std::move(Continue);
		return StartActive(std::move(Active));
	}

	std::uint64_t Plugins::StartCommand(const PreparedCommand& Prepared, Continuation Continue)
	{
		const PluginOptions& Options = Prepared.Options;
		ActiveCall Active;
		Active.Request.Path = PluginsPrivate::MakePath("commands", Prepared.PluginId, Prepared.MessageId);
		if (Active.Request.Path.empty())
		{
			return StartFailed(Prepared.MessageId, "invalid_message", std::move(Continue));
		}
		if (Options.ExpectedVersion.has_value() && *Options.ExpectedVersion < 0)
		{
			return StartFailed(Prepared.MessageId, "invalid_expected_version", std::move(Continue));
		}
		if (!IsTokenText(Options.IdempotencyKey, 200))
		{
			return StartFailed(Prepared.MessageId, "invalid_idempotency_key", std::move(Continue));
		}
		Active.Request.Method = EHttpMethod::Post;
		Active.Request.Body = Prepared.Payload;
		Active.Request.Headers = PluginsPrivate::MakeHeaders(Prepared.MessageId, Options);
		Active.Request.Headers.push_back({"Idempotency-Key", Options.IdempotencyKey});
		if (Options.ExpectedVersion.has_value())
		{
			Active.Request.Headers.push_back({"If-Match", "\"" + Int64ToText(*Options.ExpectedVersion) + "\""});
		}
		Active.Request.Operation = Prepared.MessageId;
		Active.MaxRetries = std::clamp(Options.MaxRetries, 0, PluginsPrivate::MostRetries);
		Active.IdempotencyKey = Options.IdempotencyKey;
		Active.Int64Members = Options.Int64Members;
		Active.Continue = std::move(Continue);
		return StartActive(std::move(Active));
	}

	Operation Plugins::Lookup(const PreparedCommand& Prepared, TCallback<CommandLookup> Callback)
	{
		using LookupResult = TResult<CommandLookup>;
		const TPending<CommandLookup> Pending(Context, Life, std::move(Callback));
		std::string Path = PluginsPrivate::MakePath("commands", Prepared.PluginId, Prepared.MessageId);
		if (Path.empty())
		{
			Pending.Finish(LookupResult::Fail(Error::Local(EErrorKind::Contract, Prepared.MessageId, "invalid_message")));
			return Pending.GetOperation();
		}
		const std::string Version = std::to_string(Prepared.Options.SchemaVersion);
		Path += "/result?idempotency_key=" + Detail::UriEncode(Prepared.Options.IdempotencyKey);
		Path += "&output_message_type=" + Detail::UriEncode(Prepared.MessageId) + ".output&output_schema_version=" + Version;
		ApiRequest Request;
		Request.Path = std::move(Path);
		Request.Headers.push_back({"x-crx-schema-version", Version});
		Request.Operation = Prepared.MessageId;
		const std::uint64_t Handle = Api.Start(std::move(Request),
			[Pending, Int64Members = Prepared.Options.Int64Members, OperationName = Prepared.MessageId, Alive = Life.Watch()](TResult<ApiAnswer> Result)
			{
				if (Alive.expired())
				{
					return;
				}
				CommandLookup Found;
				if (Result.IsOk())
				{
					if (Result.GetValue().Status != 202)
					{
						TResult<JsonValue> Decoded = Decode(std::move(Result.GetValue()), Int64Members, OperationName);
						if (!Decoded.IsOk())
						{
							Pending.Finish(LookupResult::Fail(Decoded.GetError()));
							return;
						}
						Found.Outcome = ELookupOutcome::Committed;
						Found.Value = std::move(Decoded.GetValue());
					}
					Pending.Finish(LookupResult::Ok(std::move(Found)));
					return;
				}
				switch (Result.GetError().Status)
				{
				case 404:
					Found.Outcome = ELookupOutcome::NotFound;
					break;
				case 410:
					Found.Outcome = ELookupOutcome::Expired;
					break;
				case 422:
					Found.Outcome = ELookupOutcome::Rejected;
					Found.Reason = Result.GetError().Reason;
					break;
				default:
					Pending.Finish(LookupResult::Fail(Result.GetError()));
					return;
				}
				Pending.Finish(LookupResult::Ok(std::move(Found)));
			});
		Pending.OnAbort(
			[this, Alive = Life.Watch(), Handle]()
			{
				if (!Alive.expired())
				{
					Api.Abort(Handle);
				}
			});
		return Pending.GetOperation();
	}

	std::uint64_t Plugins::StartFailed(std::string_view OperationName, const char* Reason, Continuation Continue)
	{
		const std::uint64_t Handle = ++LastHandle;
		Calls[Handle].Continue = std::move(Continue);
		Context->PostWork(Life,
			[this, Handle, Problem = Error::Local(EErrorKind::Contract, OperationName, Reason)]() { Complete(Handle, TResult<JsonValue>::Fail(Problem)); });
		return Handle;
	}

	std::uint64_t Plugins::StartActive(ActiveCall Active)
	{
		const std::uint64_t Handle = ++LastHandle;
		Active.Label = DiagnosticOperation(ToString(Active.Request.Method), Active.Request.Path);
		Active.Request.Attempt = 0;
		Calls[Handle] = std::move(Active);
		Send(Handle);
		return Handle;
	}

	void Plugins::Send(std::uint64_t Handle)
	{
		const auto Found = Calls.find(Handle);
		if (Found == Calls.end())
		{
			return;
		}
		ActiveCall& Active = Found->second;
		Active.Timer = 0;
		++Active.Request.Attempt;
		Active.ApiHandle = Api.Start(Active.Request, [this, Alive = Life.Watch(), Handle](TResult<ApiAnswer> Result)
			{
				if (!Alive.expired())
				{
					Finish(Handle, std::move(Result));
				}
			});
	}

	void Plugins::Finish(std::uint64_t Handle, TResult<ApiAnswer> Result)
	{
		const auto Found = Calls.find(Handle);
		if (Found == Calls.end())
		{
			return;
		}
		ActiveCall& Active = Found->second;
		const int Attempt = Active.Request.Attempt;
		if (Result.IsOk())
		{
			Complete(Handle, Decode(std::move(Result.GetValue()), Active.Int64Members, Active.Request.Operation));
			return;
		}
		Error Problem = Result.GetError();
		if (Attempt <= Active.MaxRetries && PluginsPrivate::IsWorthRetrying(Problem))
		{
			const std::int64_t PauseMs = PluginsPrivate::PauseMs(Attempt);
			DiagnosticEvent Event;
			Event.Kind = EDiagnosticKind::Retry;
			Event.Operation = Active.Label;
			Event.Status = Problem.Status;
			Event.DurationMs = PauseMs;
			Event.Attempt = Attempt + 1;
			Event.ErrorKind = Problem.Kind;
			Event.Code = Problem.Code;
			Context->Report(std::move(Event));
			Active.Timer = Context->StartTimer(Life, PauseMs, [this, Handle]() { Send(Handle); });
			return;
		}
		Problem.Attempts = Attempt;
		if (!Active.IdempotencyKey.empty() && (Problem.Kind == EErrorKind::Network || Problem.Kind == EErrorKind::Timeout))
		{
			Problem.Kind = EErrorKind::UnknownOutcome;
			Problem.IdempotencyKey = Active.IdempotencyKey;
		}
		Complete(Handle, TResult<JsonValue>::Fail(std::move(Problem)));
	}

	void Plugins::Complete(std::uint64_t Handle, TResult<JsonValue> Result)
	{
		const auto Found = Calls.find(Handle);
		if (Found != Calls.end())
		{
			const Continuation Next = std::move(Found->second.Continue);
			Calls.erase(Found);
			Next(std::move(Result));
		}
	}

	void Plugins::Abort(std::uint64_t Handle)
	{
		const auto Found = Calls.find(Handle);
		if (Found != Calls.end())
		{
			Context->CancelTimer(Found->second.Timer);
			const std::uint64_t ApiHandle = Found->second.ApiHandle;
			Calls.erase(Found);
			Api.Abort(ApiHandle);
		}
	}

	TResult<JsonValue> Plugins::Decode(ApiAnswer Answer, const std::vector<std::string>& Int64Members, const std::string& OperationName)
	{
		if (Answer.Status != 200 || !Answer.Json.IsObject())
		{
			Error Problem = Error::Local(EErrorKind::Contract, OperationName, "unexpected_answer");
			Problem.Status = Answer.Status;
			return TResult<JsonValue>::Fail(std::move(Problem));
		}
		if (!Int64Members.empty() && !ConvertInt64Members(Answer.Json, Int64Members))
		{
			return TResult<JsonValue>::Fail(Error::Local(EErrorKind::Contract, OperationName, "bad_int64"));
		}
		return TResult<JsonValue>::Ok(std::move(Answer.Json));
	}
}
