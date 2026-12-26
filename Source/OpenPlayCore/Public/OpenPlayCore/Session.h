#pragma once

#include "OpenPlayCore/ApiClient.h"
#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/SecretStore.h"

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
	/** Where the player's sign-in stands. */
	enum class ESessionStatus : std::uint8_t
	{
		SignedOut,
		/** A sign-in is running. */
		Authenticating,
		Authenticated,
		/** The session could not be continued; the player must sign in again. */
		ReauthRequired,
		/** The account is banned. */
		Banned,
	};

	/** Name of a status, for example `REAUTH_REQUIRED`. */
	OPENPLAYCORE_API const char* ToString(ESessionStatus Status);

	/** The signed-in player. */
	struct Player
	{
		/** Lower-case UUID. Names are not unique; this is. */
		std::string Id;
		std::string DisplayName;
		bool bIsGuest = true;
		/** True when this sign-in created the account. */
		bool bIsNew = false;
		/** Empty for a guest. */
		std::string Email;
	};

	/**
	 * The player's sign-in, and the way to call the API as that player.
	 *
	 * The tokens stay inside: they are kept in the secret store and are never part of a result, an event or an error.
	 * When the server answers 401 the token pair is renewed once, shared by all calls that wait for it, and the call
	 * is sent again. Only one sign-in, restore or logout runs at a time; a second one ends with the reason
	 * `session_busy`.
	 */
	class OPENPLAYCORE_API Session final : public IApi
	{
	public:
		/** `InBaseUrl` must be the result of `NormalizeBaseUrl`, `InStoreKey` one of `SecretStoreKey`. */
		Session(std::shared_ptr<Runtime> InRuntime, std::shared_ptr<IHttpTransport> InTransport, std::shared_ptr<ISecretStore> InStore, std::string InBaseUrl,
			std::string InEnvironmentId, std::string InStoreKey);
		~Session() override;

		/** The status changed. */
		TEvent<ESessionStatus> OnStatusChanged;
		/** A player is signed in, by a sign-in or a restore. */
		TEvent<Player> OnSignedIn;

		/**
		 * Signs in as a guest.
		 *
		 * The first call creates the account; later calls come back to the same player. The secret that makes this work
		 * is stored before it is sent, so a lost answer is repaired by calling this again.
		 */
		Operation SignInGuest(TCallback<Player> Callback);

		/** Creates an account with an email address and signs in. */
		Operation SignUpEmail(const std::string& Email, const std::string& Password, const std::string& DisplayName, TCallback<Player> Callback);

		/** Signs in with an email address. A wrong password and an unknown address look the same: status 403. */
		Operation SignInEmail(const std::string& Email, const std::string& Password, TCallback<Player> Callback);

		/** Signs in with a Google ID token the game got from the platform, and the nonce it asked for it with. */
		Operation SignInGoogle(const std::string& IdToken, const std::string& Nonce, TCallback<Player> Callback);

		/** Continues the stored session. The value is empty when there is none that still works. */
		Operation Restore(TCallback<std::optional<Player>> Callback);

		/**
		 * Changes the player's own display name; the value is the name as the server stored it.
		 *
		 * The server takes 2 to 24 characters and makes every run of spaces one space.
		 */
		Operation RenameSelf(const std::string& DisplayName, TCallback<std::string> Callback);

		/** Renews the token pair now. Seldom needed: a call that needs it does it itself. */
		Operation Refresh(VoidCallback Callback);

		/**
		 * Signs out and forgets the stored session, also the guest account. When the answer is lost the error is
		 * `UnknownOutcome`, nothing is forgotten, and the call can be repeated.
		 */
		Operation Logout(VoidCallback Callback);

		/** Makes any call of the API as the player. */
		Operation Call(ApiRequest Request, TCallback<ApiAnswer> Callback);

		ESessionStatus GetStatus() const { return Status; }
		bool IsSignedIn() const { return Status == ESessionStatus::Authenticated; }
		/** The signed-in player; empty when nobody is. */
		const Player& GetPlayer() const { return Current; }
		/** True while there is a token pair, also before `Restore`. */
		bool HasStoredSession();
		/** True when the last write to the secret store failed: the player is then asked to sign in again next time. */
		bool HasStoreProblem() const { return bStoreFailed; }

		const std::string& GetBaseUrl() const { return Api.GetBaseUrl(); }
		const std::string& GetEnvironmentId() const { return Api.GetEnvironmentId(); }

		std::uint64_t Start(ApiRequest Request, Continuation Continue) override;
		void Abort(std::uint64_t Handle) override;

		/** For the SDK: called at once when the status or the player changed. */
		void SetInternalObserver(std::function<void()> InObserver) { Observer = std::move(InObserver); }

	private:
		struct Secrets
		{
			std::string SessionToken;
			std::string RefreshToken;
			std::string GuestSecret;
		};
		/** A call that may be sent a second time after a refresh. */
		struct ActiveCall
		{
			std::uint64_t ApiHandle = 0;
			ApiRequest Request;
			std::string SentToken;
			std::uint64_t Owner = 0;
			Continuation Continue;
		};
		using RefreshWaiter = std::function<void(const VoidResult&)>;

		const Secrets& Held();
		bool HasTokens() { return !Held().SessionToken.empty() && !Held().RefreshToken.empty(); }
		bool StoreSecrets(Secrets Next);
		void StoreTokens(const std::string& SessionToken, const std::string& RefreshToken);
		void SetStatus(ESessionStatus Next);
		void Adopt(const Player& Next);

		Operation SignIn(const char* Path, JsonValue Body, const char* OperationName, TCallback<Player> Callback);
		void SendGuest(bool bStoredSecret, ESessionStatus Previous, TPending<Player> Pending);
		void FinishSignIn(const TResult<ApiAnswer>& Result, ESessionStatus Previous, const TPending<Player>& Pending);
		void SendLogout(TPending<Nothing> Pending);
		void FinishSignOut();
		template <typename ValueType>
		bool RefuseWhenBusy(const TPending<ValueType>& Pending, const char* OperationName);

		void SendCall(std::uint64_t Handle);
		void FinishCall(std::uint64_t Handle, TResult<ApiAnswer> Result);
		void Rotate(const std::string& StaleToken, RefreshWaiter Waiter);
		void FinishRotate(const std::string& SentRefreshToken, const TResult<ApiAnswer>& Result);

		std::shared_ptr<Runtime> Context;
		std::shared_ptr<ISecretStore> Store;
		std::string StoreKey;
		ApiClient Api;
		ESessionStatus Status = ESessionStatus::SignedOut;
		Player Current;
		Secrets Stored;
		bool bLoaded = false;
		bool bStoreFailed = false;
		/** A sign-in, restore or logout is running. */
		bool bBusy = false;
		bool bRotating = false;
		/** Grows whenever the tokens may belong to somebody else than before. */
		std::uint64_t OwnerNumber = 1;
		std::vector<RefreshWaiter> Waiters;
		std::map<std::uint64_t, ActiveCall> Calls;
		std::uint64_t LastHandle = 0;
		std::function<void()> Observer;
		LifeToken Life;
	};
}
