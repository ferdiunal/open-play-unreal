#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "OpenPlayCore/Client.h"

#include <memory>
#include <string>
#include <vector>

#include "RoomPlayComponent.generated.h"

/** Takes a seat in a room, or opens one, and talks to the other players in it. */
UCLASS(ClassGroup = (OpenPlay), meta = (BlueprintSpawnableComponent))
class URoomPlayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Signs in and takes a seat. Call it once, from the game thread. */
	UFUNCTION(BlueprintCallable, Category = "Room")
	void Play();

	/** The host calls this about 20 times a second, a guest calls `PublishInput`. */
	void PublishState(const std::string& Body);
	void PublishInput(const std::string& Body);

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	OpenPlay::Client* FindClient() const;
	void TakeSeat(OpenPlay::Client& Client);
	void Enter(const OpenPlay::RoomAccess& Access);
	void StartHosting();

	std::string RoomId;
	bool bPlaying = false;
	std::shared_ptr<OpenPlay::RelayRoom> Relay;
	std::vector<OpenPlay::Subscription> Subscriptions;
};
