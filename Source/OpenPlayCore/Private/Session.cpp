#include "OpenPlayCore/Session.h"

#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <utility>

namespace OpenPlay
{
	namespace SessionPrivate
	{
		static constexpr const char* AuthPrefix = "/v1/auth/";
		static constexpr const char* RefreshPath = "/v1/auth/refresh";
		static constexpr const char* GuestPath = "/v1/auth/sign-in/guest";
		static constexpr const char* TokensField = "tokens";

		/** Paths where a 401 is the answer itself and not a reason to renew the tokens. */
		static constexpr const char* NoRefreshPrefixes[] = {
			"/v1/auth/refresh",
			"/v1/auth/logout",
			"/v1/auth/sign-in/",
			"/v1/auth/sign-up/",
			"/v1/auth/native/",
			"/v1/auth/forgot-password",
			"/v1/auth/reset-password",
			"/v1/auth/oauth/claim/",
		};

		static bool IsRefreshable(std::string_view Path)
		{
			for (const char* const Prefix : NoRefreshPrefixes)
			{
				if (Path.starts_with(Prefix))
				{
					return false;
				}
			}
			return true;
		}

		/** Reads the token pair of a sign-in answer. The access token next to it is never read. */
		static bool ReadTokens(const JsonValue& Envelope, std::string& OutSessionToken, std::string& OutRefreshToken)
		{
			const JsonValue& Tokens = Envelope.At(TokensField);
			OutSessionToken = Tokens.At("session_token").AsString();
			OutRefreshToken = Tokens.At("refresh_token").AsString();
			return IsTokenText(OutSessionToken) && IsTokenText(OutRefreshToken);
		}

		static bool ReadPlayer(const JsonValue& Envelope, Player& Out)
		{
			const JsonValue& Record = Envelope.At("player");
			if (!IsUuid(Record.At("id").AsString()))
			{
				return false;
			}
			Out.Id = LowerAscii(Record.At("id").AsString());
			Out.DisplayName = Record.At("display_name").AsString();
			Out.bIsGuest = !Record.Has("is_guest") || Record.At("is_guest").AsBool();
			Out.bIsNew = Envelope.At("is_new_player").AsBool();
			Out.Email = Record.At("email").AsString();
			return true;
		}
	}

	const char* ToString(ESessionStatus Status)
	{
		switch (Status)
		{
		case ESessionStatus::SignedOut:
			return "SIGNED_OUT";
		case ESessionStatus::Authenticating:
			return "AUTHENTICATING";
		case ESessionStatus::Authenticated:
			return "AUTHENTICATED";
		case ESessionStatus::ReauthRequired:
			return "REAUTH_REQUIRED";
		case ESessionStatus::Banned:
			return "BANNED";
		}
		return "";
	}

	Session::Session(std::shared_ptr<Runtime> InRuntime, std::shared_ptr<IHttpTransport> InTransport, std::shared_ptr<ISecretStore> InStore,
		std::string InBaseUrl, std::string InEnvironmentId, std::string InStoreKey)
		: Context(std::move(InRuntime))
		, Store(std::move(InStore))
		, StoreKey(std::move(InStoreKey))
		, Api(Context, std::move(InTransport), std::move(InBaseUrl), std::move(InEnvironmentId), [this]() { return Held().SessionToken; })
	{
	}

	Session::~Session() = default;

	// --- Secrets ---

	const Session::Secrets& Session::Held()
	{
		if (!bLoaded)
		{
			bLoaded = true;
			std::string Record;
			JsonValue Read;
			if (Store && Store->Load(StoreKey, Record) && ParseJson(Record, Read, 65536) == EJsonProblem::None && Read.At("version").AsInt() == 1)
			{
				const std::string& SessionToken = Read.At("session_token").AsString();
				const std::string& RefreshToken = Read.At("refresh_token").AsString();
				if (IsTokenText(SessionToken) && IsTokenText(RefreshToken))
				{
					Stored.SessionToken = SessionToken;
					Stored.RefreshToken = RefreshToken;
				}
				if (IsHex64(Read.At("guest_secret").AsString()))
				{
					Stored.GuestSecret = Read.At("guest_secret").AsString();
				}
			}
		}
		return Stored;
	}

	bool Session::StoreSecrets(Secrets Next)
	{
		// The copy in memory is replaced first: a refresh token the server has already spent must never be used again.
		bLoaded = true;
		Stored = std::move(Next);
		if (!Store)
		{
			return true;
		}
		if (Stored.SessionToken.empty() && Stored.RefreshToken.empty() && Stored.GuestSecret.empty())
		{
			bStoreFailed = !Store->Remove(StoreKey);
			return !bStoreFailed;
		}
		const JsonValue Record = JsonValue::MakeObject({
			{"version", 1},
			{"session_token", Stored.SessionToken},
			{"refresh_token", Stored.RefreshToken},
			{"guest_secret", Stored.GuestSecret},
		});
		std::string Text;
		bStoreFailed = WriteJson(Record, Text) != EJsonProblem::None || !Store->Save(StoreKey, Text);
		return !bStoreFailed;
	}

	void Session::StoreTokens(const std::string& SessionToken, const std::string& RefreshToken)
	{
		Secrets Next = Held();
		Next.SessionToken = SessionToken;
		Next.RefreshToken = RefreshToken;
		StoreSecrets(std::move(Next));
	}

	bool Session::HasStoredSession()
	{
		return HasTokens();
	}

	void Session::SetStatus(ESessionStatus Next)
	{
		if (Status != Next)
		{
			Status = Next;
			OnStatusChanged.Emit(*Context, Life, Next);
			if (Observer)
			{
				Observer();
			}
		}
	}

	void Session::Adopt(const Player& Next)
	{
		const bool bOther = Current.Id != Next.Id;
		Current = Next;
		SetStatus(ESessionStatus::Authenticated);
		if (bOther && Observer)
		{
			Observer();
		}
		OnSignedIn.Emit(*Context, Life, Next);
	}

	// --- Sign-in ---

	template <typename ValueType>
	bool Session::RefuseWhenBusy(const TPending<ValueType>& Pending, const char* OperationName)
	{
		if (bBusy)
		{
			Pending.Finish(TResult<ValueType>::Fail(Error::Local(EErrorKind::State, OperationName, "session_busy")));
			return true;
		}
		bBusy = true;
		return false;
	}

	Operation Session::SignInGuest(TCallback<Player> Callback)
	{
		const TPending<Player> Pending(Context, Life, std::move(Callback));
		if (RefuseWhenBusy(Pending, "sign_in_guest"))
		{
			return Pending.GetOperation();
		}
		const ESessionStatus Previous = Status;
		SetStatus(ESessionStatus::Authenticating);
		SendGuest(IsHex64(Held().GuestSecret), Previous, Pending);
		return Pending.GetOperation();
	}

	void Session::SendGuest(bool bStoredSecret, ESessionStatus Previous, TPending<Player> Pending)
	{
		if (!bStoredSecret)
		{
			Secrets Next = Held();
			Next.GuestSecret = NewRandomHex(Context->GetRandom(), 32);
			if (!IsHex64(Next.GuestSecret))
			{
				FinishSignIn(TResult<ApiAnswer>::Fail(Error::Local(EErrorKind::Configuration, "sign_in_guest", "no_randomness")), Previous, Pending);
				return;
			}
			// Stored before it is sent: if the answer is lost, the next try comes back to the same account.
			StoreSecrets(std::move(Next));
		}
		ApiRequest Request;
		Request.Method = EHttpMethod::Post;
		Request.Path = SessionPrivate::GuestPath;
		Request.Body = JsonValue::MakeObject({{"bootstrap_token", Held().GuestSecret}});
		Request.Operation = "sign_in_guest";
		Api.Start(std::move(Request),
			[this, bStoredSecret, Previous, Pending](TResult<ApiAnswer> Result)
			{
				if (!Result.IsOk() && bStoredSecret && Result.GetError().Status == 403 && !Result.GetError().IsBanned())
				{
					// The server does not know this guest any more: start a new one, once.
					SendGuest(false, Previous, Pending);
					return;
				}
				FinishSignIn(Result, Previous, Pending);
			});
	}

	Operation Session::SignIn(const char* Path, JsonValue Body, const char* OperationName, TCallback<Player> Callback)
	{
		const TPending<Player> Pending(Context, Life, std::move(Callback));
		if (Body.IsNull())
		{
			Pending.Finish(TResult<Player>::Fail(Error::Local(EErrorKind::Contract, OperationName, "invalid_input")));
			return Pending.GetOperation();
		}
		if (RefuseWhenBusy(Pending, OperationName))
		{
			return Pending.GetOperation();
		}
		const ESessionStatus Previous = Status;
		SetStatus(ESessionStatus::Authenticating);
		ApiRequest Request;
		Request.Method = EHttpMethod::Post;
		Request.Path = Path;
		Request.Body = std::move(Body);
		Request.Operation = OperationName;
		Api.Start(std::move(Request), [this, Previous, Pending](TResult<ApiAnswer> Result) { FinishSignIn(Result, Previous, Pending); });
		return Pending.GetOperation();
	}

	Operation Session::SignUpEmail(const std::string& Email, const std::string& Password, const std::string& DisplayName, TCallback<Player> Callback)
	{
		JsonValue Body;
		if (Detail::IsPlainText(Email, 3, 320) && Detail::IsPlainText(Password, 1, 1024) && Detail::IsPlainText(DisplayName, 1, 256))
		{
			Body = JsonValue::MakeObject({{"email", Email}, {"password", Password}, {"display_name", DisplayName}});
		}
		return SignIn("/v1/auth/sign-up/email", std::move(Body), "sign_up_email", std::move(Callback));
	}

	Operation Session::SignInEmail(const std::string& Email, const std::string& Password, TCallback<Player> Callback)
	{
		JsonValue Body;
		if (Detail::IsPlainText(Email, 3, 320) && Detail::IsPlainText(Password, 1, 1024))
		{
			Body = JsonValue::MakeObject({{"email", Email}, {"password", Password}});
		}
		return SignIn("/v1/auth/sign-in/email", std::move(Body), "sign_in_email", std::move(Callback));
	}

	Operation Session::SignInGoogle(const std::string& IdToken, const std::string& Nonce, TCallback<Player> Callback)
	{
		JsonValue Body;
		if (IsTokenText(IdToken, 8192) && IsTokenText(Nonce, 512))
		{
			Body = JsonValue::MakeObject({{"id_token", IdToken}, {"nonce", Nonce}});
		}
		return SignIn("/v1/auth/native/google", std::move(Body), "sign_in_google", std::move(Callback));
	}

	void Session::FinishSignIn(const TResult<ApiAnswer>& Result, ESessionStatus Previous, const TPending<Player>& Pending)
	{
		bBusy = false;
		if (!Result.IsOk())
		{
			if (Result.GetError().IsBanned())
			{
				SetStatus(ESessionStatus::Banned);
			}
			else
			{
				SetStatus(Previous == ESessionStatus::Authenticated ? ESessionStatus::Authenticated : ESessionStatus::SignedOut);
			}
			Pending.Finish(TResult<Player>::Fail(Result.GetError()));
			return;
		}
		const JsonValue& Envelope = Result.GetValue().Json;
		Player Next;
		std::string SessionToken;
		std::string RefreshToken;
		++OwnerNumber;
		if (!SessionPrivate::ReadTokens(Envelope, SessionToken, RefreshToken) || !SessionPrivate::ReadPlayer(Envelope, Next))
		{
			StoreTokens("", "");
			SetStatus(ESessionStatus::SignedOut);
			Pending.Finish(TResult<Player>::Fail(Error::Local(EErrorKind::Contract, "sign_in", "bad_envelope")));
			return;
		}
		Secrets Kept = Held();
		Kept.SessionToken = SessionToken;
		Kept.RefreshToken = RefreshToken;
		if (!Next.bIsGuest)
		{
			Kept.GuestSecret.clear();
		}
		StoreSecrets(std::move(Kept));
		Adopt(Next);
		Pending.Finish(TResult<Player>::Ok(std::move(Next)));
	}

	Operation Session::Restore(TCallback<std::optional<Player>> Callback)
	{
		using RestoreResult = TResult<std::optional<Player>>;
		const TPending<std::optional<Player>> Pending(Context, Life, std::move(Callback));
		if (RefuseWhenBusy(Pending, "restore"))
		{
			return Pending.GetOperation();
		}
		if (!HasTokens())
		{
			bBusy = false;
			SetStatus(ESessionStatus::SignedOut);
			Pending.Finish(RestoreResult::Ok(std::nullopt));
			return Pending.GetOperation();
		}
		const ESessionStatus Previous = Status;
		SetStatus(ESessionStatus::Authenticating);
		ApiRequest Request;
		Request.Path = "/v1/auth/session";
		Request.Operation = "restore";
		Start(std::move(Request),
			[this, Previous, Pending](TResult<ApiAnswer> Result)
			{
				bBusy = false;
				if (!Result.IsOk())
				{
					if (Result.GetError().IsBanned() || Status == ESessionStatus::Banned)
					{
						// Said by the answer itself, or by the refresh that was tried on the way.
						SetStatus(ESessionStatus::Banned);
						Error Problem = Result.GetError();
						Problem.Kind = EErrorKind::Auth;
						Problem.Code = EErrorCode::AccountBanned;
						Pending.Finish(RestoreResult::Fail(std::move(Problem)));
						return;
					}
					if (Result.GetError().Kind == EErrorKind::Auth || Result.GetError().Status == 403)
					{
						SetStatus(ESessionStatus::SignedOut);
						Pending.Finish(RestoreResult::Ok(std::nullopt));
						return;
					}
					SetStatus(Previous != ESessionStatus::Authenticating ? Previous : ESessionStatus::ReauthRequired);
					Pending.Finish(RestoreResult::Fail(Result.GetError()));
					return;
				}
				const JsonValue& Record = Result.GetValue().Json;
				if (LowerAscii(Record.At("environment_id").AsString()) != GetEnvironmentId() || !IsUuid(Record.At("player_id").AsString()))
				{
					SetStatus(ESessionStatus::SignedOut);
					Pending.Finish(RestoreResult::Fail(Error::Local(EErrorKind::Contract, "restore", "bad_session")));
					return;
				}
				Player Next;
				Next.Id = LowerAscii(Record.At("player_id").AsString());
				Next.DisplayName = Record.At("displayName").AsString();
				Next.bIsGuest = !Record.Has("is_guest") || Record.At("is_guest").AsBool();
				Next.Email = Record.At("email").AsString();
				Adopt(Next);
				Pending.Finish(RestoreResult::Ok(std::optional<Player>(std::move(Next))));
			});
		return Pending.GetOperation();
	}

	Operation Session::RenameSelf(const std::string& DisplayName, TCallback<std::string> Callback)
	{
		const TPending<std::string> Pending(Context, Life, std::move(Callback));
		if (!Detail::IsPlainText(Detail::Trim(DisplayName), 2, 256) || !Detail::IsPlainText(DisplayName, 2, 1024))
		{
			Pending.Finish(TResult<std::string>::Fail(Error::Local(EErrorKind::Contract, "rename_self", "invalid_input")));
			return Pending.GetOperation();
		}
		ApiRequest Request;
		Request.Method = EHttpMethod::Post;
		Request.Path = "/v1/auth/session/display-name";
		Request.Body = JsonValue::MakeObject({{"displayName", DisplayName}});
		Request.Operation = "rename_self";
		Start(std::move(Request),
			[this, RenamedId = Current.Id, Pending](TResult<ApiAnswer> Result)
			{
				if (!Result.IsOk())
				{
					Pending.Finish(TResult<std::string>::Fail(Result.GetError()));
					return;
				}
				const std::string& Kept = Result.GetValue().Json.At("displayName").AsString();
				if (Kept.empty())
				{
					Pending.Finish(TResult<std::string>::Fail(Error::Local(EErrorKind::Contract, "rename_self", "bad_answer")));
					return;
				}
				if (Current.Id == RenamedId)
				{
					Current.DisplayName = Kept;
				}
				Pending.Finish(TResult<std::string>::Ok(Kept));
			});
		return Pending.GetOperation();
	}

	// --- Logout ---

	Operation Session::Logout(VoidCallback Callback)
	{
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (RefuseWhenBusy(Pending, "logout"))
		{
			return Pending.GetOperation();
		}
		if (bRotating)
		{
			// The refresh token that is stored now is being exchanged; wait for the one that replaces it.
			Waiters.push_back([this, Pending](const VoidResult&) { SendLogout(Pending); });
			return Pending.GetOperation();
		}
		SendLogout(Pending);
		return Pending.GetOperation();
	}

	void Session::SendLogout(TPending<Nothing> Pending)
	{
		if (!HasTokens())
		{
			bBusy = false;
			FinishSignOut();
			Pending.Finish(VoidResult::Ok({}));
			return;
		}
		ApiRequest Request;
		Request.Method = EHttpMethod::Post;
		Request.Path = "/v1/auth/logout";
		Request.Body = JsonValue::MakeObject({{"refresh_token", Held().RefreshToken}});
		Request.Operation = "logout";
		Api.Start(std::move(Request),
			[this, Pending](TResult<ApiAnswer> Result)
			{
				bBusy = false;
				const EErrorKind Kind = Result.GetError().Kind;
				if (Kind == EErrorKind::Network || Kind == EErrorKind::Timeout)
				{
					Error Uncertain = Error::Local(EErrorKind::UnknownOutcome, "logout", "");
					Uncertain.Attempts = Result.GetError().Attempts;
					Pending.Finish(VoidResult::Fail(std::move(Uncertain)));
					return;
				}
				FinishSignOut();
				Pending.Finish(VoidResult::Ok({}));
			});
	}

	void Session::FinishSignOut()
	{
		++OwnerNumber;
		Secrets Next;
		if (Status == ESessionStatus::Banned)
		{
			// A banned player does not get a new guest account by signing out.
			Next.GuestSecret = Held().GuestSecret;
		}
		StoreSecrets(std::move(Next));
		const bool bHadPlayer = !Current.Id.empty();
		Current = Player{};
		const ESessionStatus Previous = Status;
		SetStatus(Status == ESessionStatus::Banned ? ESessionStatus::Banned : ESessionStatus::SignedOut);
		if (bHadPlayer && Previous == Status && Observer)
		{
			Observer();
		}
	}

	// --- Calls ---

	Operation Session::Call(ApiRequest Request, TCallback<ApiAnswer> Callback)
	{
		const TPending<ApiAnswer> Pending(Context, Life, std::move(Callback));
		const std::uint64_t Handle = Start(std::move(Request), [Pending](TResult<ApiAnswer> Result) { Pending.Finish(std::move(Result)); });
		Pending.OnAbort(
			[this, Alive = Life.Watch(), Handle]()
			{
				if (!Alive.expired())
				{
					Abort(Handle);
				}
			});
		return Pending.GetOperation();
	}

	std::uint64_t Session::Start(ApiRequest Request, Continuation Continue)
	{
		const std::uint64_t Handle = ++LastHandle;
		ActiveCall& Call = Calls[Handle];
		Call.Request = std::move(Request);
		Call.Continue = std::move(Continue);
		Call.SentToken = Held().SessionToken;
		Call.Owner = OwnerNumber;
		SendCall(Handle);
		return Handle;
	}

	void Session::Abort(std::uint64_t Handle)
	{
		const auto Found = Calls.find(Handle);
		if (Found != Calls.end())
		{
			const std::uint64_t ApiHandle = Found->second.ApiHandle;
			Calls.erase(Found);
			Api.Abort(ApiHandle);
		}
	}

	void Session::SendCall(std::uint64_t Handle)
	{
		ActiveCall& Call = Calls[Handle];
		Call.ApiHandle = Api.Start(Call.Request, [this, Handle](TResult<ApiAnswer> Result) { FinishCall(Handle, std::move(Result)); });
	}

	void Session::FinishCall(std::uint64_t Handle, TResult<ApiAnswer> Result)
	{
		const auto Found = Calls.find(Handle);
		if (Found == Calls.end())
		{
			return;
		}
		ActiveCall& Call = Found->second;
		const std::string& Path = Call.Request.Path;
		if (!Result.IsOk() && Result.GetError().Status == 401 && !Call.SentToken.empty() && SessionPrivate::IsRefreshable(Path))
		{
			const std::string StaleToken = std::exchange(Call.SentToken, std::string{});
			Rotate(StaleToken,
				[this, Handle, Original = Result](const VoidResult& Rotated)
				{
					const auto Waiting = Calls.find(Handle);
					if (Waiting == Calls.end())
					{
						return;
					}
					// Never send the call again as somebody who signed in meanwhile.
					if (Rotated.IsOk() && Waiting->second.Owner == OwnerNumber)
					{
						SendCall(Handle);
						return;
					}
					const Continuation Next = std::move(Waiting->second.Continue);
					Calls.erase(Waiting);
					Next(Original);
				});
			return;
		}
		if (Result.IsOk() && Path.starts_with(SessionPrivate::AuthPrefix))
		{
			std::string SessionToken;
			std::string RefreshToken;
			if (!Path.starts_with(SessionPrivate::RefreshPath) && SessionPrivate::ReadTokens(Result.GetValue().Json, SessionToken, RefreshToken))
			{
				++OwnerNumber;
				StoreTokens(SessionToken, RefreshToken);
			}
			Result.GetValue().Json.Remove(SessionPrivate::TokensField);
		}
		const Continuation Next = std::move(Call.Continue);
		Calls.erase(Found);
		Next(std::move(Result));
	}

	// --- Refresh ---

	Operation Session::Refresh(VoidCallback Callback)
	{
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		Rotate("", [Pending](const VoidResult& Result) { Pending.Finish(Result); });
		return Pending.GetOperation();
	}

	void Session::Rotate(const std::string& StaleToken, RefreshWaiter Waiter)
	{
		if (!HasTokens())
		{
			Waiter(VoidResult::Fail(Error::Local(EErrorKind::Auth, "refresh", "no_session")));
			return;
		}
		if (!StaleToken.empty() && Held().SessionToken != StaleToken)
		{
			// Another call has already renewed the tokens since this one was sent.
			Waiter(VoidResult::Ok({}));
			return;
		}
		Waiters.push_back(std::move(Waiter));
		if (bRotating)
		{
			return;
		}
		bRotating = true;
		const std::string RefreshToken = Held().RefreshToken;
		ApiRequest Request;
		Request.Method = EHttpMethod::Post;
		Request.Path = SessionPrivate::RefreshPath;
		Request.Body = JsonValue::MakeObject({{"refresh_token", RefreshToken}});
		Request.Operation = "refresh";
		Api.StartCall(std::move(Request), false, [this, RefreshToken](TResult<ApiAnswer> Result) { FinishRotate(RefreshToken, Result); });
	}

	void Session::FinishRotate(const std::string& SentRefreshToken, const TResult<ApiAnswer>& Result)
	{
		VoidResult Outcome = VoidResult::Ok({});
		std::string SessionToken;
		std::string RefreshToken;
		if (Held().RefreshToken != SentRefreshToken)
		{
			// Somebody signed in or out while the answer was on its way: it does not belong to the current session.
			Outcome = VoidResult::Fail(Error::Local(EErrorKind::Auth, "refresh", "session_changed"));
		}
		else if (!Result.IsOk())
		{
			Outcome = VoidResult::Fail(Result.GetError());
			if (Result.GetError().Kind != EErrorKind::Cancelled)
			{
				// The server may have spent this refresh token already: never send it again.
				StoreTokens("", "");
				SetStatus(Result.GetError().IsBanned() ? ESessionStatus::Banned : ESessionStatus::ReauthRequired);
			}
		}
		else if (!SessionPrivate::ReadTokens(Result.GetValue().Json, SessionToken, RefreshToken))
		{
			StoreTokens("", "");
			SetStatus(ESessionStatus::ReauthRequired);
			Outcome = VoidResult::Fail(Error::Local(EErrorKind::Contract, "refresh", "no_tokens"));
		}
		else
		{
			// Stored before anything is sent again with it.
			StoreTokens(SessionToken, RefreshToken);
		}
		bRotating = false;
		const std::vector<RefreshWaiter> Waiting = std::exchange(Waiters, {});
		for (const RefreshWaiter& Waiter : Waiting)
		{
			Waiter(Outcome);
		}
	}
}
