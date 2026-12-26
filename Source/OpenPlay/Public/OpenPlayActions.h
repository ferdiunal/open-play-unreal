#pragma once

#include "CoreMinimal.h"
#include "Engine/CancellableAsyncAction.h"

#include "OpenPlayTypes.h"

#include "OpenPlayCore/Client.h"

#include "OpenPlayActions.generated.h"

class UOpenPlayRelayRoom;
class UOpenPlaySubsystem;
struct FOpenPlayActionAccess;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayPlayerResult, FOpenPlayPlayer, Player, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenPlayDoneResult, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayTextResult, FString, Value, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRoomListResult, FOpenPlayRoomPage, Page, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRoomResult, FOpenPlayRoomAccess, Access, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRelayResult, UOpenPlayRelayRoom*, Room, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayPartyResult, FOpenPlayParty, Party, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayMatchPassResult, FOpenPlayMatchPass, Pass, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayHistoryResult, FOpenPlayHistoryPage, Page, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayRatingResult, FOpenPlayRating, Rating, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayLadderResult, FOpenPlayLadder, Ladder, FOpenPlayError, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOpenPlayTicketResult, FOpenPlayMatchPlayer, Player, FOpenPlayError, Error);

/**
 * Base of the Open Play nodes. A node ends once, with `On Success` or `On Failure`; the value is only good on success
 * and the error only says something on failure. Cancelling a node drops its answer: a command that has already left the
 * device may still be carried out.
 */
UCLASS(Abstract)
class OPENPLAY_API UOpenPlayAction : public UCancellableAsyncAction
{
	GENERATED_BODY()

public:
	virtual void Activate() override;
	virtual void Cancel() override;

protected:
	friend struct FOpenPlayActionAccess;

	/** Ends the node with an error that was found on this side. */
	virtual void Refuse(const FOpenPlayError& Error);

	TWeakObjectPtr<UOpenPlaySubsystem> Subsystem;
	TFunction<OpenPlay::Operation(UOpenPlaySubsystem&, OpenPlay::Client&)> Start;
	OpenPlay::Operation Running;
};

/** Signs a player in. */
UCLASS()
class OPENPLAY_API UOpenPlayPlayerAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayPlayerResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayPlayerResult OnFailure;

	/** Signs in without an account. The first call makes a new player; later calls on this device come back to the same one. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPlayerAction* SignInAsGuest(UObject* WorldContextObject);

	/** Creates an account with an email address and signs in. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPlayerAction* SignUpWithEmail(UObject* WorldContextObject, FString Email, FString Password, FString DisplayName);

	/** Signs in with an email address. A wrong password and an unknown address look the same. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPlayerAction* SignInWithEmail(UObject* WorldContextObject, FString Email, FString Password);

	/** Signs in with a Google ID token the game got from the platform, and the nonce it asked for it with. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPlayerAction* SignInWithGoogle(UObject* WorldContextObject, FString IdToken, FString Nonce);

	/** Continues the sign-in of the last run. Fails with the reason `no_session` when there is none that still works: show the sign-in screen then. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPlayerAction* RestoreSession(UObject* WorldContextObject);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayPlayer& Player, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Runs a call that has no value. */
UCLASS()
class OPENPLAY_API UOpenPlayDoneAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayDoneResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayDoneResult OnFailure;

	/** Signs out and forgets the stored sign-in, also a guest account: a guest cannot come back. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* SignOut(UObject* WorldContextObject);

	/** Connects to the realtime service. Entering a relay room does it too. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Realtime", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* ConnectRealtime(UObject* WorldContextObject);

	/** Gives the seat back. When the host leaves, the room is closed. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* LeaveRoom(UObject* WorldContextObject, FString RoomId);

	/** Takes a player's seat away, as the host. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* KickFromRoom(UObject* WorldContextObject, FString RoomId, FString PlayerId);

	/** Closes the room without a result, as the host. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* CloseRoom(UObject* WorldContextObject, FString RoomId);

	/** Leaves the party. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* LeaveParty(UObject* WorldContextObject);

	/** Joins the queue of a mode, alone or with the party. No regions means any. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* JoinQueue(UObject* WorldContextObject, FString Mode, TArray<FString> Regions);

	/** Leaves the queue. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* LeaveQueue(UObject* WorldContextObject);

	/** Accepts the match that was found. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* AcceptMatch(UObject* WorldContextObject, FString SessionId);

	/** Declines the match that was found. That can cost the player some time before the next queue. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* DeclineMatch(UObject* WorldContextObject, FString SessionId);

	/** Reports a player of a match. The note may be empty and has at most 280 characters. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* ReportPlayer(UObject* WorldContextObject, FString SessionId, FString PlayerId, EOpenPlayReportCategory Reason, FString Note);

	/** Makes this process a game server and tells Open Play about it. The settings and the key come from environment variables, never from the project. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* RegisterGameServer(UObject* WorldContextObject);

	/** Tells Open Play that this game server is going away. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* DeregisterGameServer(UObject* WorldContextObject);

	/** The map is loaded and players can connect. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* ReportServerReady(UObject* WorldContextObject);

	/** The match begins. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* StartServerMatch(UObject* WorldContextObject);

	/** Gives the match back without a result. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* CancelServerMatch(UObject* WorldContextObject, EOpenPlayServerCancelReason Reason);

	/** A player will not come back to the match. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* ReportPlayerLeft(UObject* WorldContextObject, FString PlayerId, EOpenPlayLeaveReason Reason);

	/** Ends the match of a game server with its result. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayDoneAction* SubmitMatchResults(UObject* WorldContextObject, FOpenPlayMatchResult Result);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Runs a call whose value is a text. */
UCLASS()
class OPENPLAY_API UOpenPlayTextAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayTextResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Player")
	FOpenPlayTextResult OnFailure;

	/** Changes the player's own display name; the value is the name as the server stored it. 2 to 24 characters. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Player", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayTextAction* RenamePlayer(UObject* WorldContextObject, FString DisplayName);

	/** Ends the match of a room with a result, as the host. The value is the id of the match in the history. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayTextAction* FinishRoom(UObject* WorldContextObject, FString RoomId, FOpenPlayMatchResult Result);

	/** Runs a query of a server plugin. Payload and value are JSON objects; 64-bit numbers are texts in both. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Plugins", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayTextAction* RunPluginQuery(UObject* WorldContextObject, FString PluginId, FString MessageId, FString Payload, int32 SchemaVersion = 1);

	/** Runs a command of a server plugin. It is sent again after a lost answer and still counts once. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Plugins", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayTextAction* RunPluginCommand(UObject* WorldContextObject, FString PluginId, FString MessageId, FString Payload, int32 SchemaVersion = 1);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FString& Value, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Reads the list of open rooms. */
UCLASS()
class OPENPLAY_API UOpenPlayRoomListAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayRoomListResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayRoomListResult OnFailure;

	/** Reads one page of the open rooms, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRoomListAction* ListRooms(UObject* WorldContextObject, FOpenPlayRoomFilter Filter);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayRoomPage& Page, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Takes a seat in a room. */
UCLASS()
class OPENPLAY_API UOpenPlayRoomAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayRoomResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Rooms")
	FOpenPlayRoomResult OnFailure;

	/** Creates a room; the player is its host. Enter the relay room next, and start hosting. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRoomAction* CreateRoom(UObject* WorldContextObject, FOpenPlayRoomSettings Settings);

	/** Joins a room. Password and build may be empty. With the party, the whole party of its leader gets seats. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRoomAction* JoinRoom(UObject* WorldContextObject, FString RoomId, FString Password, FString Build, bool bWithParty = false);

	/** Joins the best open room. Fails with the reason `no_open_room` when there is none. Empty texts do not filter. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRoomAction* QuickJoinRoom(UObject* WorldContextObject, FString Mode, FString Map, FString Build, bool bWithParty = false);

	/** Joins an open room of the same mode, map and build, or creates one: `Created` tells which. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Rooms", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRoomAction* QuickJoinOrCreateRoom(UObject* WorldContextObject, FOpenPlayRoomSettings Settings);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayRoomAccess& Access, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Enters the relay of a room. */
UCLASS()
class OPENPLAY_API UOpenPlayRelayAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Relay")
	FOpenPlayRelayResult OnFailure;

	/** Joins the two channels of a room the player has a seat in, and connects first when needed. Keep the room in a variable. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Relay", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRelayAction* EnterRelayRoom(UObject* WorldContextObject, FOpenPlayRoomAccess Access);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, UOpenPlayRelayRoom* Room, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;

	/** Keeps the room until the game has it. */
	UPROPERTY()
	TObjectPtr<UOpenPlayRelayRoom> Entering;
};

/** Works with the party. */
UCLASS()
class OPENPLAY_API UOpenPlayPartyAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayPartyResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayPartyResult OnFailure;

	/** Creates a party. An empty mode leaves it open. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPartyAction* CreateParty(UObject* WorldContextObject, FString Mode);

	/** Joins the party of a friend with its code. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPartyAction* JoinParty(UObject* WorldContextObject, FString Code);

	/** Removes a player from the party, as its leader. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayPartyAction* KickFromParty(UObject* WorldContextObject, FString PlayerId);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayParty& Party, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Gets the way into a match on a game server. */
UCLASS()
class OPENPLAY_API UOpenPlayMatchPassAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayMatchPassResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayMatchPassResult OnFailure;

	/** Gets the address of the game server and the ticket the player shows it. The ticket works once. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayMatchPassAction* GetMatchPass(UObject* WorldContextObject, FString SessionId);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayMatchPass& Pass, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Reads finished matches. */
UCLASS()
class OPENPLAY_API UOpenPlayHistoryAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayHistoryResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayHistoryResult OnFailure;

	/** Reads one page of the player's finished matches, newest first. `Before` is `NextBefore` of the page before, or 0. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayHistoryAction* GetMatchHistory(UObject* WorldContextObject, int64 Before = 0);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayHistoryPage& Page, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Reads the player's rating. */
UCLASS()
class OPENPLAY_API UOpenPlayRatingAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayRatingResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayRatingResult OnFailure;

	/** Reads the player's rating in one mode. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayRatingAction* GetRating(UObject* WorldContextObject, FString Mode);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayRating& Rating, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Reads the best players. */
UCLASS()
class OPENPLAY_API UOpenPlayLadderAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayLadderResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Matchmaking")
	FOpenPlayLadderResult OnFailure;

	/** Reads the best players of a mode. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Matchmaking", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayLadderAction* GetLadder(UObject* WorldContextObject, FString Mode);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayLadder& Ladder, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};

/** Checks the ticket of a player, on a game server. */
UCLASS()
class OPENPLAY_API UOpenPlayTicketAction : public UOpenPlayAction
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayTicketResult OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "Open Play|Game server")
	FOpenPlayTicketResult OnFailure;

	/** Checks the ticket a player sent and uses it up. Let nobody play before this succeeded. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Game server", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UOpenPlayTicketAction* ConsumeMatchTicket(UObject* WorldContextObject, FString Ticket);

private:
	friend struct FOpenPlayActionAccess;

	void Tell(bool bWorked, const FOpenPlayMatchPlayer& Player, const FOpenPlayError& Error);
	virtual void Refuse(const FOpenPlayError& Error) override;
};
