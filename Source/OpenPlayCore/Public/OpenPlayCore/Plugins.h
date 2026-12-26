#pragma once

#include "OpenPlayCore/ApiClient.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** Settings of one plugin call. */
	struct PluginOptions
	{
		int SchemaVersion = 1;
		/** Members of the answer that carry a 64-bit number as text; they become numbers. */
		std::vector<std::string> Int64Members;
		/** Tries after the first one, 0 to 5. */
		int MaxRetries = 2;
		/** Only for queries: send the payload in the address instead of a body. */
		bool bUseGet = false;
		/** Only for commands: the key that makes a repeated command count once. Empty for a new random one. */
		std::string IdempotencyKey;
		/** Only for commands: fail with a conflict unless the stored version is this one. */
		std::optional<std::int64_t> ExpectedVersion;
		/** Sent along for support requests; may be empty. */
		std::string RequestId;
	};

	/** A command with its key, ready to be sent, looked up or sent again. */
	struct PreparedCommand
	{
		std::string PluginId;
		std::string MessageId;
		JsonValue Payload;
		/** `IdempotencyKey` is always set here. */
		PluginOptions Options;
	};

	/** How the lookup of a command ended. */
	enum class ELookupOutcome : std::uint8_t
	{
		/** The command was carried out; the value is its answer. */
		Committed,
		/** It is still being worked on; ask again shortly. */
		Pending,
		/** The server never got it: it may be sent again with the same key. */
		NotFound,
		/** The record is gone; read the state with a query instead. */
		Expired,
		/** A rule refused it; the reason says which. */
		Rejected,
	};

	/** What the server knows about a command. */
	struct CommandLookup
	{
		ELookupOutcome Outcome = ELookupOutcome::Pending;
		JsonValue Value;
		std::string Reason;
	};

	/**
	 * Calls the queries and commands of the server's plugins.
	 *
	 * A call that failed on the way is tried again after a pause, a command always with the same key, so it counts
	 * once. A command whose outcome stays unknown ends with `UnknownOutcome` and its key: use `Lookup`, or send it
	 * again with that key.
	 */
	class OPENPLAYCORE_API Plugins
	{
	public:
		/** Receives the outcome as work of the SDK. */
		using Continuation = std::function<void(TResult<JsonValue>)>;

		/** The API object must outlive this one. */
		Plugins(std::shared_ptr<Runtime> InRuntime, IApi& InApi);
		~Plugins();

		/** Runs a query, for example `match` and `match.rating.get`; the value is the answer object. */
		Operation Query(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, TCallback<JsonValue> Callback);

		/** Runs a command; the value is the answer object. */
		Operation Command(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, TCallback<JsonValue> Callback);

		/** Makes a command ready and gives it its key, without sending it. */
		PreparedCommand Prepare(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options = {});

		/** Sends a prepared command, for the first time or again. */
		Operation Send(const PreparedCommand& Prepared, TCallback<JsonValue> Callback);

		/** Asks the server what became of a command, without sending it again. */
		Operation Lookup(const PreparedCommand& Prepared, TCallback<CommandLookup> Callback);

		/** For the SDK: the same calls with a continuation. Returns a number for `Abort`. */
		std::uint64_t StartQuery(std::string_view PluginId, std::string_view MessageId, JsonValue Payload, PluginOptions Options, Continuation Continue);
		std::uint64_t StartCommand(const PreparedCommand& Prepared, Continuation Continue);
		void Abort(std::uint64_t Handle);

	private:
		struct ActiveCall
		{
			ApiRequest Request;
			std::string Label;
			int MaxRetries = 0;
			std::string IdempotencyKey;
			std::vector<std::string> Int64Members;
			std::uint64_t ApiHandle = 0;
			std::uint64_t Timer = 0;
			Continuation Continue;
		};

		std::uint64_t StartFailed(std::string_view OperationName, const char* Reason, Continuation Continue);
		std::uint64_t StartActive(ActiveCall Active);
		void Send(std::uint64_t Handle);
		void Finish(std::uint64_t Handle, TResult<ApiAnswer> Result);
		void Complete(std::uint64_t Handle, TResult<JsonValue> Result);
		static TResult<JsonValue> Decode(ApiAnswer Answer, const std::vector<std::string>& Int64Members, const std::string& OperationName);
		std::function<void()> MakeAbort(std::uint64_t Handle);

		std::shared_ptr<Runtime> Context;
		IApi& Api;
		std::map<std::uint64_t, ActiveCall> Calls;
		std::uint64_t LastHandle = 0;
		LifeToken Life;
	};
}
