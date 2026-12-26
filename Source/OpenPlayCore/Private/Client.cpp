#include "OpenPlayCore/Client.h"

#include "OpenPlayCore/Ids.h"

#include <array>
#include <utility>

namespace OpenPlay
{
	namespace ClientPrivate
	{
		static constexpr const char* ConfigureName = "configure";

		static TResult<std::unique_ptr<Client>> Refuse(const char* Reason)
		{
			return TResult<std::unique_ptr<Client>>::Fail(Error::Local(EErrorKind::Configuration, ConfigureName, Reason));
		}

		static SocketFactory OnBadLine(SocketFactory MakeSocket, const SimulatedLinkOptions& Options, const std::shared_ptr<Runtime>& Context)
		{
			return [MakeSocket = std::move(MakeSocket), Options, Context]() -> std::unique_ptr<IRealtimeSocket>
			{
				std::unique_ptr<IRealtimeSocket> Socket = MakeSocket();
				if (!Socket)
				{
					return nullptr;
				}
				std::array<std::uint8_t, 8> Bytes{};
				Context->GetRandom().Fill(Bytes.data(), Bytes.size());
				std::uint64_t Seed = 0;
				for (const std::uint8_t Byte : Bytes)
				{
					Seed = (Seed << 8) | Byte;
				}
				return std::make_unique<SimulatedSocket>(std::move(Socket), Options, Context->GetSharedClock(), Seed);
			};
		}
	}

	TResult<std::unique_ptr<Client>> Client::Create(ClientOptions Options)
	{
		using ClientPrivate::Refuse;
		const std::string BaseUrl = NormalizeBaseUrl(Options.BaseUrl);
		if (BaseUrl.empty() || !IsUuid(Options.EnvironmentId))
		{
			return Refuse("invalid_base_url_or_environment");
		}
		if (*Options.Realtime.Problem() != '\0')
		{
			return Refuse(Options.Realtime.Problem());
		}
		const std::string Origin = Options.Origin.has_value() ? NormalizeOrigin(*Options.Origin) : DeriveOrigin(BaseUrl);
		if (Origin.empty())
		{
			return Refuse("invalid_origin");
		}
		if (Options.SimulatedLink.has_value())
		{
			if (!Options.bDevelopmentBuild)
			{
				return Refuse("simulate_link_in_release");
			}
			if (*Options.SimulatedLink->Problem() != '\0')
			{
				return Refuse(Options.SimulatedLink->Problem());
			}
		}
		if (!Options.Profile.empty() && !IsProfileName(Options.Profile))
		{
			return Refuse("invalid_profile");
		}
		if (!Options.Transport)
		{
			return Refuse("no_transport");
		}
		return TResult<std::unique_ptr<Client>>::Ok(std::unique_ptr<Client>(new Client(Options, BaseUrl, Origin)));
	}

	Client::Client(const ClientOptions& Options, const std::string& BaseUrl, const std::string& Origin)
		: Context(Runtime::Create(Options.Clock, Options.Random))
		, Transport(Options.Transport)
	{
		const std::string EnvironmentId = LowerAscii(Options.EnvironmentId);
		const std::shared_ptr<ISecretStore> Store = Options.Store ? Options.Store : std::make_shared<MemorySecretStore>();
		PlayerSession =
			std::make_unique<Session>(Context, Transport, Store, BaseUrl, EnvironmentId, SecretStoreKey(BaseUrl, EnvironmentId, Options.Profile));
		PlayerPlugins = std::make_unique<Plugins>(Context, *PlayerSession);
		Match = std::make_unique<MatchClient>(Context, *PlayerPlugins);
		SocketFactory MakeSocket = Options.MakeSocket;
		if (MakeSocket && Options.SimulatedLink.has_value())
		{
			MakeSocket = ClientPrivate::OnBadLine(std::move(MakeSocket), *Options.SimulatedLink, Context);
		}
		Line = std::make_unique<Realtime>(Context, *PlayerSession, Origin, Options.Realtime, std::move(MakeSocket));
		RoomCalls = std::make_unique<Rooms>(Context, *PlayerPlugins, [this]() { return PlayerSession->GetPlayer().Id; });
	}

	Client::~Client()
	{
		// Events that are still waiting for the listener are dropped with it.
		Context->SetDiagnosticListener(nullptr);
	}

	void Client::Tick()
	{
		Tick(Context->GetClock().MonotonicMs());
	}

	void Client::Tick(std::int64_t NowMs)
	{
		if (bTicking)
		{
			return;
		}
		bTicking = true;
		// Functions of the game may destroy this object. Everything that is used after they ran is held here.
		const std::shared_ptr<Runtime> HeldContext = Context;
		const std::weak_ptr<const void> Alive = Life.Watch();
		Transport->Poll();
		HeldContext->Advance(NowMs);
		Match->Tick(NowMs);
		Line->Tick(NowMs);
		std::vector<std::weak_ptr<RelayRoom>> StillThere;
		for (const std::weak_ptr<RelayRoom>& Each : RelayRooms)
		{
			if (const std::shared_ptr<RelayRoom> Room = Each.lock())
			{
				Room->Tick(NowMs);
				StillThere.push_back(Each);
			}
		}
		RelayRooms = std::move(StillThere);
		if (Server)
		{
			Server->Match->Tick(NowMs);
		}
		// This one asks the game for the phase and the seats of its room.
		RoomCalls->Tick(NowMs);
		if (Alive.expired())
		{
			return;
		}
		HeldContext->RunWork();
		bTicking = false;
		HeldContext->Deliver();
		// Nothing of this object may be touched here any more.
	}

	std::shared_ptr<RelayRoom> Client::MakeRelayRoom()
	{
		std::shared_ptr<RelayRoom> Room = std::make_shared<RelayRoom>(Context, *Line);
		RelayRooms.push_back(Room);
		return Room;
	}

	VoidResult Client::ConfigureServer(MatchServerConfig Config)
	{
		Config.BaseUrl = NormalizeBaseUrl(Config.BaseUrl);
		Config.EnvironmentId = LowerAscii(Config.EnvironmentId);
		Config.ServerId = LowerAscii(Config.ServerId);
		if (Config.BaseUrl.empty() || !IsUuid(Config.EnvironmentId) || !IsUuid(Config.ServerId) || !IsTokenText(Config.ServerKey))
		{
			return VoidResult::Fail(Error::Local(EErrorKind::Configuration, "configure_server", "invalid_server_config"));
		}
		auto Parts = std::make_unique<ServerParts>();
		Parts->Api = std::make_unique<ApiClient>(Context, Transport, Config.BaseUrl, Config.EnvironmentId, [Key = Config.ServerKey]() { return Key; });
		Parts->Calls = std::make_unique<Plugins>(Context, *Parts->Api);
		Parts->Match = std::make_unique<MatchServer>(Context, *Parts->Calls, std::move(Config));
		Server = std::move(Parts);
		return VoidResult::Ok({});
	}
}
