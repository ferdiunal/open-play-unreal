#include "OpenPlaySubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OpenPlayConvert.h"
#include "OpenPlayHttpTransport.h"
#include "OpenPlayModule.h"
#include "OpenPlaySettings.h"
#include "OpenPlayWebSocket.h"

UOpenPlaySubsystem* UOpenPlaySubsystem::Find(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UOpenPlaySubsystem>() : nullptr;
}

void UOpenPlaySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Start(FString(), FString(), FString());
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOpenPlaySubsystem::Tick));
}

void UOpenPlaySubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(Ticker);
	Stop();
	Super::Deinitialize();
}

bool UOpenPlaySubsystem::Restart(const FString& BaseUrl, const FString& EnvironmentId, const FString& Profile)
{
	return Start(BaseUrl, EnvironmentId, Profile);
}

bool UOpenPlaySubsystem::Start(const FString& BaseUrl, const FString& EnvironmentId, const FString& Profile)
{
	Stop();
	const UOpenPlaySettings& Settings = *GetDefault<UOpenPlaySettings>();
	Store = FOpenPlayModule::Get().MakeSecretStore();

	OpenPlay::ClientOptions Options;
	Options.BaseUrl = OpenPlay::Engine::ToText(BaseUrl.IsEmpty() ? Settings.BaseUrl : BaseUrl);
	Options.EnvironmentId = OpenPlay::Engine::ToText(EnvironmentId.IsEmpty() ? Settings.EnvironmentId : EnvironmentId);
	if (!Settings.Origin.IsEmpty())
	{
		Options.Origin = OpenPlay::Engine::ToText(Settings.Origin);
	}
	Options.Profile = OpenPlay::Engine::ToText(Profile.IsEmpty() ? FindProfile() : Profile);
#if !UE_BUILD_SHIPPING
	Options.bDevelopmentBuild = true;
	if (Settings.bSimulateBadLine)
	{
		OpenPlay::SimulatedLinkOptions BadLine;
		BadLine.LatencyMs = Settings.LatencyMs;
		BadLine.JitterMs = Settings.JitterMs;
		BadLine.LossPercent = Settings.LossPercent;
		Options.SimulatedLink = BadLine;
	}
#endif
	Options.Transport = std::make_shared<FOpenPlayHttpTransport>();
	Options.MakeSocket = []() -> std::unique_ptr<OpenPlay::IRealtimeSocket> { return std::make_unique<FOpenPlayWebSocket>(); };
	Options.Store = Store;

	OpenPlay::TResult<std::unique_ptr<OpenPlay::Client>> Made = OpenPlay::Client::Create(std::move(Options));
	SetupProblem = OpenPlay::Engine::ToEngine(Made.GetError());
	if (!Made.IsOk())
	{
		UE_LOG(LogOpenPlay, Error, TEXT("Open Play cannot start: %s. Check the Open Play page of the project settings."), *SetupProblem.Message);
		return false;
	}
	Client = std::move(Made.GetValue());
	Listen();
	return true;
}

void UOpenPlaySubsystem::Stop()
{
	Subscriptions.clear();
	ServerSubscriptions.clear();
	// Destroying the client may end calls that look at this object: it must not find a half-destroyed one.
	const std::unique_ptr<OpenPlay::Client> Old = std::move(Client);
}

bool UOpenPlaySubsystem::Tick(float)
{
	if (Client)
	{
		// A callback may restart or end the subsystem: nothing after this line may use the client.
		Client->Tick();
	}
	return true;
}

FString UOpenPlaySubsystem::FindProfile() const
{
	FString Profile;
#if WITH_EDITOR
	const FWorldContext* Context = GetGameInstance() ? GetGameInstance()->GetWorldContext() : nullptr;
	if (Context && Context->PIEInstance > 0)
	{
		return FString::Printf(TEXT("editor-%d"), Context->PIEInstance);
	}
#endif
	FParse::Value(FCommandLine::Get(), TEXT("-OpenPlayProfile="), Profile);
	return Profile;
}

void UOpenPlaySubsystem::Listen()
{
	OpenPlay::Session& Session = Client->GetSession();
	Subscriptions.push_back(Session.OnStatusChanged.Add(
		[this](const OpenPlay::ESessionStatus& Status) { OnSessionStatusChanged.Broadcast(static_cast<EOpenPlaySessionStatus>(Status)); }));
	Subscriptions.push_back(Session.OnSignedIn.Add([this](const OpenPlay::Player& Player) { OnSignedIn.Broadcast(OpenPlay::Engine::ToEngine(Player)); }));

	Subscriptions.push_back(Client->GetRealtime().OnStateChanged.Add(
		[this](const OpenPlay::ERealtimeState& State) { OnRealtimeStateChanged.Broadcast(static_cast<EOpenPlayRealtimeState>(State)); }));

	OpenPlay::MatchClient& Match = Client->GetMatch();
	Subscriptions.push_back(Match.OnStateChanged.Add(
		[this](const OpenPlay::MatchStateChange& Change) { OnMatchStateChanged.Broadcast(OpenPlay::Engine::ToEngine(Change.Current)); }));
	Subscriptions.push_back(Match.OnMatchFound.Add(
		[this](const OpenPlay::MatchSnapshot& Snapshot) { OnMatchFound.Broadcast(OpenPlay::Engine::ToEngine(Snapshot)); }));
	Subscriptions.push_back(Match.OnMatchReady.Add(
		[this](const OpenPlay::MatchSnapshot& Snapshot) { OnMatchReady.Broadcast(OpenPlay::Engine::ToEngine(Snapshot)); }));
	Subscriptions.push_back(Match.OnQueueStopped.Add(
		[this](const OpenPlay::MatchSnapshot& Snapshot) { OnQueueStopped.Broadcast(OpenPlay::Engine::ToEngine(Snapshot)); }));
	Subscriptions.push_back(Match.OnPollFailed.Add(
		[this](const OpenPlay::Error& Problem) { OnMatchPollFailed.Broadcast(OpenPlay::Engine::ToEngine(Problem)); }));

	OpenPlay::Rooms& Rooms = Client->GetRooms();
	Subscriptions.push_back(Rooms.OnSeatsChanged.Add([this](const std::vector<OpenPlay::RoomSeat>&) { OnRoomSeatsChanged.Broadcast(GetRoomSeats()); }));
	Subscriptions.push_back(Rooms.OnHeartbeatFailed.Add(
		[this](const OpenPlay::Error& Problem) { OnRoomHeartbeatFailed.Broadcast(OpenPlay::Engine::ToEngine(Problem)); }));
	Subscriptions.push_back(Rooms.OnSeatLost.Add([this](const std::string& RoomId) { OnRoomSeatLost.Broadcast(OpenPlay::Engine::ToString(RoomId)); }));
	Subscriptions.push_back(Rooms.OnRoomLost.Add([this](const OpenPlay::RoomLoss& Loss)
		{ OnRoomClosed.Broadcast(OpenPlay::Engine::ToString(Loss.RoomId), OpenPlay::Engine::ToString(Loss.Reason)); }));

	Client->SetDiagnosticListener(
		[Weak = TWeakObjectPtr<UOpenPlaySubsystem>(this)](const OpenPlay::DiagnosticEvent& Event)
		{
			const FString Line = OpenPlay::Engine::ToString(Event.Describe());
			UE_LOG(LogOpenPlay, Verbose, TEXT("%s"), *Line);
			if (UOpenPlaySubsystem* Self = Weak.Get())
			{
				Self->OnDiagnostic.Broadcast(Line);
			}
		});
}

OpenPlay::MatchServer* UOpenPlaySubsystem::ConfigureGameServer(OpenPlay::Error& OutError)
{
	OutError = OpenPlay::Error();
	if (!Client)
	{
		OutError = OpenPlay::Error::Local(OpenPlay::EErrorKind::Configuration, "configure_server", "not_configured");
		return nullptr;
	}
	if (OpenPlay::MatchServer* Server = Client->GetServer())
	{
		return Server;
	}
	const auto Read = [](const char* Name)
	{ return OpenPlay::Engine::ToText(FPlatformMisc::GetEnvironmentVariable(*OpenPlay::Engine::ToString(Name))); };
	const OpenPlay::TResult<OpenPlay::MatchServerConfig> Config =
		OpenPlay::MatchServerConfig::FromEnvironment(Read, *Store, Client->GetRuntime()->GetRandom());
	if (!Config.IsOk())
	{
		OutError = Config.GetError();
		return nullptr;
	}
	const OpenPlay::VoidResult Done = Client->ConfigureServer(Config.GetValue());
	if (!Done.IsOk())
	{
		OutError = Done.GetError();
		return nullptr;
	}
	ListenToServer(*Client->GetServer());
	return Client->GetServer();
}

void UOpenPlaySubsystem::ListenToServer(OpenPlay::MatchServer& Server)
{
	ServerSubscriptions.clear();
	ServerSubscriptions.push_back(Server.OnAssignmentReceived.Add(
		[this](const OpenPlay::MatchAssignment& Assignment) { OnAssignmentReceived.Broadcast(OpenPlay::Engine::ToEngine(Assignment)); }));
	ServerSubscriptions.push_back(Server.OnAssignmentRevoked.Add(
		[this](const std::string& SessionId) { OnAssignmentRevoked.Broadcast(OpenPlay::Engine::ToString(SessionId)); }));
	ServerSubscriptions.push_back(Server.OnPlayersRemoved.Add(
		[this](const std::vector<std::string>& Ids)
		{
			TArray<FString> PlayerIds;
			for (const std::string& Id : Ids)
			{
				PlayerIds.Add(OpenPlay::Engine::ToString(Id));
			}
			OnPlayersRemoved.Broadcast(PlayerIds);
		}));
	ServerSubscriptions.push_back(Server.OnHeartbeatFailed.Add(
		[this](const OpenPlay::Error& Problem) { OnServerHeartbeatFailed.Broadcast(OpenPlay::Engine::ToEngine(Problem)); }));
}

EOpenPlaySessionStatus UOpenPlaySubsystem::GetSessionStatus() const
{
	return Client ? static_cast<EOpenPlaySessionStatus>(Client->GetSession().GetStatus()) : EOpenPlaySessionStatus::SignedOut;
}

bool UOpenPlaySubsystem::IsSignedIn() const
{
	return Client && Client->GetSession().IsSignedIn();
}

FOpenPlayPlayer UOpenPlaySubsystem::GetPlayer() const
{
	return Client ? OpenPlay::Engine::ToEngine(Client->GetSession().GetPlayer()) : FOpenPlayPlayer();
}

EOpenPlayRealtimeState UOpenPlaySubsystem::GetRealtimeState() const
{
	return Client ? static_cast<EOpenPlayRealtimeState>(Client->GetRealtime().GetState()) : EOpenPlayRealtimeState::Idle;
}

FOpenPlayLink UOpenPlaySubsystem::GetLink() const
{
	return Client ? OpenPlay::Engine::ToEngine(Client->GetRealtime().GetLinkMeter()) : FOpenPlayLink();
}

TArray<FOpenPlayRoomSeat> UOpenPlaySubsystem::GetRoomSeats() const
{
	TArray<FOpenPlayRoomSeat> Seats;
	if (Client)
	{
		for (const OpenPlay::RoomSeat& Seat : Client->GetRooms().GetSeats())
		{
			Seats.Add(OpenPlay::Engine::ToEngine(Seat));
		}
	}
	return Seats;
}

void UOpenPlaySubsystem::StartMatchPolling()
{
	if (Client)
	{
		Client->GetMatch().StartPolling();
	}
}

void UOpenPlaySubsystem::StopMatchPolling()
{
	if (Client)
	{
		Client->GetMatch().StopPolling();
	}
}

FOpenPlayMatchSnapshot UOpenPlaySubsystem::GetMatchSnapshot() const
{
	return Client && Client->GetMatch().GetLastSnapshot() ? OpenPlay::Engine::ToEngine(*Client->GetMatch().GetLastSnapshot()) : FOpenPlayMatchSnapshot();
}

void UOpenPlaySubsystem::SetServerPlayerCount(int32 Count)
{
	if (OpenPlay::MatchServer* Server = Client ? Client->GetServer() : nullptr)
	{
		Server->SetPlayerCount(Count);
	}
}

void UOpenPlaySubsystem::SetServerDraining()
{
	if (OpenPlay::MatchServer* Server = Client ? Client->GetServer() : nullptr)
	{
		Server->SetDraining();
	}
}
