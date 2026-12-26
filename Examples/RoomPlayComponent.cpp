#include "RoomPlayComponent.h"

#include "OpenPlayConvert.h"
#include "OpenPlayModule.h"
#include "OpenPlaySubsystem.h"

namespace
{
	/** The text of an error holds no token and no player data: it is safe to log. */
	void Report(const OpenPlay::Error& Problem)
	{
		UE_LOG(LogOpenPlay, Warning, TEXT("%s"), *OpenPlay::Engine::ToString(Problem.Describe()));
	}
}

OpenPlay::Client* URoomPlayComponent::FindClient() const
{
	const UOpenPlaySubsystem* Subsystem = UOpenPlaySubsystem::Find(this);
	return Subsystem ? Subsystem->GetClient() : nullptr;
}

void URoomPlayComponent::Play()
{
	OpenPlay::Client* Client = FindClient();
	if (!Client)
	{
		return; // The project settings are wrong; the subsystem has logged why.
	}
	// Results come later, at the end of a frame: this object may be gone by then.
	Client->GetSession().SignInGuest(
		[Weak = TWeakObjectPtr<URoomPlayComponent>(this)](const OpenPlay::TResult<OpenPlay::Player>& Result)
		{
			URoomPlayComponent* Self = Weak.Get();
			OpenPlay::Client* Found = Self ? Self->FindClient() : nullptr;
			if (!Result.IsOk())
			{
				Report(Result.GetError());
			}
			else if (Found)
			{
				Self->TakeSeat(*Found);
			}
		});
}

void URoomPlayComponent::TakeSeat(OpenPlay::Client& Client)
{
	OpenPlay::RoomCreateOptions Room;
	Room.Name = "Friday night";
	Room.Map = "harbour";
	Room.Mode = "five_v_five";
	Room.Build = "1.4.0"; // Players of another version do not see this room.
	Client.GetRooms().QuickJoinOrCreate(Room,
		[Weak = TWeakObjectPtr<URoomPlayComponent>(this)](const OpenPlay::TResult<OpenPlay::RoomAccess>& Result)
		{
			URoomPlayComponent* Self = Weak.Get();
			if (!Result.IsOk())
			{
				Report(Result.GetError());
			}
			else if (Self)
			{
				Self->Enter(Result.GetValue());
			}
		});
}

void URoomPlayComponent::Enter(const OpenPlay::RoomAccess& Access)
{
	OpenPlay::Client* Client = FindClient();
	if (!Client)
	{
		return;
	}
	RoomId = Access.RoomId;
	Relay = Client->MakeRelayRoom();
	// Never trust the text of another player: read it with `OpenPlay::ParseJson` and check every value.
	Subscriptions.push_back(Relay->OnHostState.Add([](const std::string& Body) { /* Draw the state of the host. */ (void)Body; }));
	Subscriptions.push_back(Relay->OnGuestInput.Add([](const OpenPlay::RelayInput& Input) { /* Move the player `Input.PlayerId`. */ (void)Input; }));
	Subscriptions.push_back(Relay->OnRoomLost.Add([this](const std::string&) { bPlaying = false; }));
	Relay->Join(Access.GetRelayInfo(),
		[Weak = TWeakObjectPtr<URoomPlayComponent>(this)](const OpenPlay::VoidResult& Result)
		{
			URoomPlayComponent* Self = Weak.Get();
			if (!Result.IsOk())
			{
				Report(Result.GetError());
			}
			else if (Self)
			{
				Self->StartHosting();
			}
		});
}

void URoomPlayComponent::StartHosting()
{
	OpenPlay::Client* Client = FindClient();
	if (!Client || !Relay)
	{
		return;
	}
	bPlaying = true;
	if (!Relay->IsHost())
	{
		Client->GetRooms().StartSeatWatch(RoomId); // The server does not call when a guest loses the seat.
		return;
	}
	OpenPlay::RoomHeartbeat Heartbeat;
	Heartbeat.Relay = Relay;
	Heartbeat.Phase = []() { return OpenPlay::ERoomPhase::Live; };
	Client->GetRooms().StartHeartbeat(RoomId, std::move(Heartbeat)); // Without it the room closes after 30 seconds.
}

void URoomPlayComponent::PublishState(const std::string& Body)
{
	if (bPlaying)
	{
		Relay->PublishState(Body); // False means dropped. Each text must make sense without the one before it.
	}
}

void URoomPlayComponent::PublishInput(const std::string& Body)
{
	if (bPlaying)
	{
		Relay->PublishInput(Body);
	}
}

void URoomPlayComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bPlaying = false;
	Subscriptions.clear();
	Relay.reset();
	OpenPlay::Client* Client = FindClient();
	if (Client && !RoomId.empty())
	{
		Client->GetRooms().Leave(RoomId, nullptr); // When the host leaves, the room is closed.
	}
	Super::EndPlay(Reason);
}
