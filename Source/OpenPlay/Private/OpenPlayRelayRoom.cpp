#include "OpenPlayRelayRoom.h"

#include "OpenPlayConvert.h"
#include "OpenPlaySubsystem.h"

UOpenPlayRelayRoom* UOpenPlayRelayRoom::Make(UOpenPlaySubsystem& Subsystem, const FOpenPlayRoomAccess& Access)
{
	UOpenPlayRelayRoom* Room = NewObject<UOpenPlayRelayRoom>(&Subsystem);
	Room->Owner = &Subsystem;
	Room->RoomId = Access.RoomId;
	Room->Info = OpenPlay::Engine::ToRelay(Access);
	if (OpenPlay::Client* Client = Subsystem.GetClient())
	{
		Room->Relay = Client->MakeRelayRoom();
	}
	return Room;
}

OpenPlay::Operation UOpenPlayRelayRoom::Join(OpenPlay::VoidCallback Callback)
{
	if (!Relay)
	{
		return OpenPlay::Operation();
	}
	Subscriptions.push_back(Relay->OnHostState.Add([this](const std::string& Body) { OnHostState.Broadcast(OpenPlay::Engine::ToString(Body)); }));
	Subscriptions.push_back(Relay->OnGuestInput.Add([this](const OpenPlay::RelayInput& Input)
		{ OnPlayerInput.Broadcast(OpenPlay::Engine::ToString(Input.PlayerId), OpenPlay::Engine::ToString(Input.Body)); }));
	Subscriptions.push_back(Relay->OnPeerSilent.Add([this](const std::string& PlayerId) { OnPlayerSilent.Broadcast(OpenPlay::Engine::ToString(PlayerId)); }));
	Subscriptions.push_back(Relay->OnRoomLost.Add([this](const std::string& Reason) { OnLost.Broadcast(OpenPlay::Engine::ToString(Reason)); }));
	// A player who has just taken a seat can be faster than the next heartbeat.
	Subscriptions.push_back(Relay->OnUnseatedInput.Add(
		[this](const std::string&)
		{
			if (OpenPlay::Rooms* Rooms = FindRooms(); Rooms && Rooms->IsHeartbeating())
			{
				Rooms->HeartbeatNow(nullptr);
			}
		}));
	return Relay->Join(Info, std::move(Callback));
}

bool UOpenPlayRelayRoom::PublishState(const FString& Body)
{
	return Relay && Relay->PublishState(OpenPlay::Engine::ToText(Body));
}

bool UOpenPlayRelayRoom::PublishInput(const FString& Body)
{
	return Relay && Relay->PublishInput(OpenPlay::Engine::ToText(Body));
}

void UOpenPlayRelayRoom::Leave()
{
	Subscriptions.clear();
	Relay.reset();
}

bool UOpenPlayRelayRoom::StartHosting()
{
	OpenPlay::Rooms* Rooms = FindRooms();
	if (!Rooms || !IsHost())
	{
		return false;
	}
	OpenPlay::RoomHeartbeat Heartbeat;
	Heartbeat.Relay = Relay;
	Heartbeat.Phase = [Weak = TWeakObjectPtr<UOpenPlayRelayRoom>(this)]()
	{
		const UOpenPlayRelayRoom* Self = Weak.Get();
		return Self ? static_cast<OpenPlay::ERoomPhase>(Self->Phase) : OpenPlay::ERoomPhase::Lobby;
	};
	return Rooms->StartHeartbeat(OpenPlay::Engine::ToText(RoomId), std::move(Heartbeat)).IsOk();
}

bool UOpenPlayRelayRoom::StartSeatWatch()
{
	OpenPlay::Rooms* Rooms = FindRooms();
	return Rooms && Rooms->StartSeatWatch(OpenPlay::Engine::ToText(RoomId)).IsOk();
}

FString UOpenPlayRelayRoom::GetHostPlayerId() const
{
	return OpenPlay::Engine::ToString(Info.HostPlayerId);
}

TArray<FString> UOpenPlayRelayRoom::GetSilentPlayers() const
{
	TArray<FString> PlayerIds;
	if (Relay)
	{
		for (const std::string& PlayerId : Relay->GetSilentPeers())
		{
			PlayerIds.Add(OpenPlay::Engine::ToString(PlayerId));
		}
	}
	return PlayerIds;
}

FOpenPlayError UOpenPlayRelayRoom::GetLastError() const
{
	return Relay ? OpenPlay::Engine::ToEngine(Relay->GetLastError()) : FOpenPlayError();
}

void UOpenPlayRelayRoom::BeginDestroy()
{
	Leave();
	Super::BeginDestroy();
}

OpenPlay::Rooms* UOpenPlayRelayRoom::FindRooms() const
{
	OpenPlay::Client* Client = Owner.IsValid() ? Owner->GetClient() : nullptr;
	return Client ? &Client->GetRooms() : nullptr;
}
