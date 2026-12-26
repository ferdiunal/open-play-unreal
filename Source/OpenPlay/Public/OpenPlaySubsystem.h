#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "OpenPlayTypes.h"

#include "OpenPlayCore/Client.h"

#include <memory>
#include <vector>

#include "OpenPlaySubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlaySessionStatusEvent, EOpenPlaySessionStatus, Status);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayPlayerEvent, FOpenPlayPlayer, Player);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayRealtimeStateEvent, EOpenPlayRealtimeState, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlaySnapshotEvent, FOpenPlayMatchSnapshot, Snapshot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayErrorEvent, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlaySeatsEvent, const TArray<FOpenPlayRoomSeat>&, Seats);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayIdEvent, FString, Id);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRoomLostEvent, FString, RoomId, FString, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayAssignmentEvent, FOpenPlayAssignment, Assignment);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayPlayersEvent, const TArray<FString>&, PlayerIds);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayLineEvent, FString, Line);

/**
 * Open Play for one running game.
 *
 * It reads the address and the environment from the project settings, keeps the player's sign-in and moves everything
 * on once per frame, also while a map loads. All calls and events are on the game thread. The nodes under `Open Play`
 * start calls; this object has the events and the current state. From C++, `GetClient` gives the whole SDK.
 *
 * Every play window of the editor after the first one is a player of its own. Outside the editor
 * `-OpenPlayProfile=name` does the same for a second copy of the game.
 */
UCLASS()
class OPENPLAY_API UOpenPlaySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem of the game an object belongs to, or null. */
	static UOpenPlaySubsystem* Find(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * The SDK, or null when the settings are wrong; `GetSetupProblem` then says why. Do not keep the pointer: `Restart`
	 * makes a new one.
	 */
	OpenPlay::Client* GetClient() const { return Client.get(); }

	/** What is wrong with the settings; the kind is `None` when all is well. */
	UFUNCTION(BlueprintPure, Category = "Open Play")
	FOpenPlayError GetSetupProblem() const { return SetupProblem; }

	/**
	 * Starts over with another address, environment or profile, for example for a test server. Empty texts mean the
	 * ones of the project settings. Whatever was running is dropped without an answer. Returns false when the values
	 * are wrong.
	 */
	UFUNCTION(BlueprintCallable, Category = "Open Play")
	bool Restart(const FString& BaseUrl, const FString& EnvironmentId, const FString& Profile);

	UFUNCTION(BlueprintPure, Category = "Open Play|Player")
	EOpenPlaySessionStatus GetSessionStatus() const;

	UFUNCTION(BlueprintPure, Category = "Open Play|Player")
	bool IsSignedIn() const;

	/** The signed-in player; the id is empty when nobody is. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Player")
	FOpenPlayPlayer GetPlayer() const;

	UFUNCTION(BlueprintPure, Category = "Open Play|Realtime")
	EOpenPlayRealtimeState GetRealtimeState() const;

	/** How good the line to Open Play is. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Realtime")
	FOpenPlayLink GetLink() const;

	/** The latest seats of the room this player hosts. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Rooms")
	TArray<FOpenPlayRoomSeat> GetRoomSeats() const;

	/** Starts asking where the player stands. Joining a queue or a party does it too. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking")
	void StartMatchPolling();

	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking")
	void StopMatchPolling();

	/** What the latest poll saw. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Matchmaking")
	FOpenPlayMatchSnapshot GetMatchSnapshot() const;

	/** How many players are connected; a game server tells Open Play with its heartbeat. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server")
	void SetServerPlayerCount(int32 Count);

	/** The game server takes no new match after this one. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server")
	void SetServerDraining();

	/**
	 * Makes this process a game server, with the settings from its environment variables (`CRX_API_URL`,
	 * `CRX_ENVIRONMENT_ID`, `CRX_SERVER_KEY`, `CRX_REGION`, `CRX_BUILD`, `CRX_ENDPOINT_ENET` and more). Returns null
	 * and fills the error when something is missing. Calling it again gives the same server.
	 */
	OpenPlay::MatchServer* ConfigureGameServer(OpenPlay::Error& OutError);

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlaySessionStatusEvent OnSessionStatusChanged;

	/** A player is signed in, by a sign-in or a restore. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayPlayerEvent OnSignedIn;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Realtime")
	FOpenPlayRealtimeStateEvent OnRealtimeStateChanged;

	/** The player's state, match or room changed. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlaySnapshotEvent OnMatchStateChanged;

	/** A match was found: accept it in time. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlaySnapshotEvent OnMatchFound;

	/** The game server is ready: ask for the pass and connect. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlaySnapshotEvent OnMatchReady;

	/** The player is not in the queue any more and has no match. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlaySnapshotEvent OnQueueStopped;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayErrorEvent OnMatchPollFailed;

	/** The seats of the room this player hosts have changed. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlaySeatsEvent OnRoomSeatsChanged;

	/** The host could not report that the room is alive. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayErrorEvent OnRoomHeartbeatFailed;

	/** The host took this player's seat away; the value is the room id. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayIdEvent OnRoomSeatLost;

	/** The room is gone. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayRoomLostEvent OnRoomClosed;

	/** The game server got a match. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayAssignmentEvent OnAssignmentReceived;

	/** The match was taken away again; the value is its id. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayIdEvent OnAssignmentRevoked;

	/** These players must leave the match. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayPlayersEvent OnPlayersRemoved;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayErrorEvent OnServerHeartbeatFailed;

	/**
	 * One line for everything the SDK does, for a debug window. It never holds a token, a password or the id of a
	 * player. The same lines go to the log category `LogOpenPlay` as `Verbose`.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Diagnostics")
	FOpenPlayLineEvent OnDiagnostic;

private:
	bool Start(const FString& BaseUrl, const FString& EnvironmentId, const FString& Profile);
	void Stop();
	bool Tick(float DeltaSeconds);
	void Listen();
	void ListenToServer(OpenPlay::MatchServer& Server);
	/** Two copies of the game on one device must not share a guest account. */
	FString FindProfile() const;

	std::unique_ptr<OpenPlay::Client> Client;
	std::shared_ptr<OpenPlay::ISecretStore> Store;
	std::vector<OpenPlay::Subscription> Subscriptions;
	std::vector<OpenPlay::Subscription> ServerSubscriptions;
	FTSTicker::FDelegateHandle Ticker;
	FOpenPlayError SetupProblem;
};
