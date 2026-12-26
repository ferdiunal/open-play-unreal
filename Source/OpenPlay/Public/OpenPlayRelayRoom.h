#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OpenPlayTypes.h"

#include "OpenPlayCore/Client.h"

#include <memory>
#include <vector>

#include "OpenPlayRelayRoom.generated.h"

class UOpenPlaySubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayRelayTextEvent, FString, Body);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRelayInputEvent, FString, PlayerId, FString, Body);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayRelayPlayerEvent, FString, PlayerId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayRelayLostEvent, FString, Reason);

/**
 * The two channels of a room: the host publishes the state of the game to everybody, everybody publishes inputs to the
 * host. The node `Enter Relay Room` makes one.
 *
 * Keep it in a variable: the room is left when nothing refers to this object any more. Texts have at most 3072 bytes
 * and may be dropped on a slow line, so each one should make sense without the one before it. Never trust the text of
 * another player.
 */
UCLASS(BlueprintType)
class OPENPLAY_API UOpenPlayRelayRoom : public UObject
{
	GENERATED_BODY()

public:
	/** The host published state. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayTextEvent OnHostState;

	/** A player with a seat published an input. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayInputEvent OnPlayerInput;

	/** Somebody has not been heard for six seconds. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayPlayerEvent OnPlayerSilent;

	/** The room could not be kept. */
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayLostEvent OnLost;

	/** Publishes the state of the game, as the host. Returns false when the text was dropped. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	bool PublishState(const FString& Body);

	/** Publishes an input. Returns false when the text was dropped. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	bool PublishInput(const FString& Body);

	/** Leaves both channels. The seat in the room stays: `Leave Room` gives it back. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	void Leave();

	/**
	 * Keeps the room alive, as the host: reports every five seconds that it still runs, who is heard and what the phase
	 * is. Without it the server closes the room. Returns false when that is not possible.
	 */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	bool StartHosting();

	/** What the host reports: `Lobby` before the match, `Live` during it. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	void SetPhase(EOpenPlayRoomPhase InPhase) { Phase = InPhase; }

	/** Looks every ten seconds whether this player still has a seat, as a guest. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay")
	bool StartSeatWatch();

	/** True while both channels can be used right now. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	bool IsJoined() const { return Relay && Relay->IsJoined(); }

	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	bool IsHost() const { return Relay && Relay->IsHost(); }

	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	FString GetRoomId() const { return RoomId; }

	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	FString GetHostPlayerId() const;

	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	TArray<FString> GetSilentPlayers() const;

	/** Why the latest text was dropped. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Relay")
	FOpenPlayError GetLastError() const;

	/** The relay room of the core, for C++. Null after `Leave`. */
	const std::shared_ptr<OpenPlay::RelayRoom>& GetRelay() const { return Relay; }

	/** For the SDK: makes the object and starts joining. */
	static UOpenPlayRelayRoom* Make(UOpenPlaySubsystem& Subsystem, const FOpenPlayRoomAccess& Access);
	OpenPlay::Operation Join(OpenPlay::VoidCallback Callback);

	virtual void BeginDestroy() override;

private:
	OpenPlay::Rooms* FindRooms() const;

	TWeakObjectPtr<UOpenPlaySubsystem> Owner;
	FString RoomId;
	OpenPlay::RelayRoomInfo Info;
	EOpenPlayRoomPhase Phase = EOpenPlayRoomPhase::Lobby;
	std::shared_ptr<OpenPlay::RelayRoom> Relay;
	std::vector<OpenPlay::Subscription> Subscriptions;
};
