#include "OpenPlayActions.h"

#include "OpenPlayConvert.h"
#include "OpenPlayRelayRoom.h"
#include "OpenPlaySubsystem.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

/** What the nodes share. Keeps the templates out of the header, which the reflection of the engine reads. */
struct FOpenPlayActionAccess
{
	template <typename ActionType, typename StartType>
	static ActionType* Make(UObject* WorldContextObject, StartType Start)
	{
		ActionType* Action = NewObject<ActionType>();
		Action->Subsystem = UOpenPlaySubsystem::Find(WorldContextObject);
		Action->Start = [Action, Start = std::move(Start)](UOpenPlaySubsystem& Subsystem, OpenPlay::Client& Client)
		{
			return Start(Action, Subsystem, Client);
		};
		Action->RegisterWithGameInstance(WorldContextObject);
		return Action;
	}

	/** Passes the value on, or the error. */
	template <typename ValueType, typename ActionType>
	static OpenPlay::TCallback<ValueType> Answer(ActionType* Action)
	{
		return [Weak = TWeakObjectPtr<ActionType>(Action)](const OpenPlay::TResult<ValueType>& Result)
		{
			if (ActionType* Self = Weak.Get())
			{
				Self->Tell(Result.IsOk(), ToValue(Result.GetValue()), OpenPlay::Engine::ToEngine(Result.GetError()));
				Self->SetReadyToDestroy();
			}
		};
	}

	/** Drops the value: the node only says whether it worked. */
	template <typename ValueType>
	static OpenPlay::TCallback<ValueType> Done(UOpenPlayDoneAction* Action)
	{
		return [Weak = TWeakObjectPtr<UOpenPlayDoneAction>(Action)](const OpenPlay::TResult<ValueType>& Result)
		{
			if (UOpenPlayDoneAction* Self = Weak.Get())
			{
				Self->Tell(Result.IsOk(), OpenPlay::Engine::ToEngine(Result.GetError()));
				Self->SetReadyToDestroy();
			}
		};
	}

	static OpenPlay::TCallback<std::optional<OpenPlay::Player>> Restored(UOpenPlayPlayerAction* Action)
	{
		return [Weak = TWeakObjectPtr<UOpenPlayPlayerAction>(Action)](const OpenPlay::TResult<std::optional<OpenPlay::Player>>& Result)
		{
			UOpenPlayPlayerAction* Self = Weak.Get();
			if (!Self)
			{
				return;
			}
			if (Result.IsOk() && !Result.GetValue())
			{
				Refuse(*Self, OpenPlay::Error::Local(OpenPlay::EErrorKind::State, "restore", "no_session"));
				return;
			}
			Self->Tell(Result.IsOk(), Result.GetValue() ? OpenPlay::Engine::ToEngine(*Result.GetValue()) : FOpenPlayPlayer(),
				OpenPlay::Engine::ToEngine(Result.GetError()));
			Self->SetReadyToDestroy();
		};
	}

	static OpenPlay::VoidCallback Entered(UOpenPlayRelayAction* Action)
	{
		return [Weak = TWeakObjectPtr<UOpenPlayRelayAction>(Action)](const OpenPlay::VoidResult& Result)
		{
			if (UOpenPlayRelayAction* Self = Weak.Get())
			{
				Self->Tell(Result.IsOk(), Result.IsOk() ? Self->Entering.Get() : nullptr, OpenPlay::Engine::ToEngine(Result.GetError()));
				Self->SetReadyToDestroy();
			}
		};
	}

	/** Ends a node that could not start. */
	static OpenPlay::Operation Refuse(UOpenPlayAction& Action, const OpenPlay::Error& Problem)
	{
		Action.Refuse(OpenPlay::Engine::ToEngine(Problem));
		return OpenPlay::Operation();
	}

private:
	template <typename ValueType>
	static auto ToValue(const ValueType& Value)
	{
		return OpenPlay::Engine::ToEngine(Value);
	}

	static FString ToValue(const std::string& Value) { return OpenPlay::Engine::ToString(Value); }
};

namespace
{
	std::vector<std::string> ToTexts(const TArray<FString>& Values)
	{
		std::vector<std::string> Texts;
		for (const FString& Value : Values)
		{
			Texts.push_back(OpenPlay::Engine::ToText(Value));
		}
		return Texts;
	}

	template <typename CallType>
	OpenPlay::Operation WithServer(UOpenPlayAction& Action, OpenPlay::Client& Client, CallType Call)
	{
		OpenPlay::MatchServer* Server = Client.GetServer();
		return Server ? Call(*Server)
					  : FOpenPlayActionAccess::Refuse(Action, OpenPlay::Error::Local(OpenPlay::EErrorKind::State, "game_server", "not_registered"));
	}

	using FPluginCall = OpenPlay::Operation (OpenPlay::Plugins::*)(
		std::string_view, std::string_view, OpenPlay::JsonValue, OpenPlay::PluginOptions, OpenPlay::TCallback<OpenPlay::JsonValue>);

	OpenPlay::Operation CallPlugin(UOpenPlayTextAction& Action, OpenPlay::Client& Client, const FString& PluginId, const FString& MessageId,
		const FString& Payload, int32 SchemaVersion, FPluginCall Call)
	{
		OpenPlay::JsonValue Body = OpenPlay::JsonValue::MakeObject();
		if (!Payload.IsEmpty() && (OpenPlay::ParseJson(OpenPlay::Engine::ToText(Payload), Body) != OpenPlay::EJsonProblem::None || !Body.IsObject()))
		{
			return FOpenPlayActionAccess::Refuse(Action, OpenPlay::Error::Local(OpenPlay::EErrorKind::Contract, "plugin", "invalid_payload"));
		}
		OpenPlay::PluginOptions Options;
		Options.SchemaVersion = SchemaVersion;
		const OpenPlay::TCallback<std::string> Answer = FOpenPlayActionAccess::Answer<std::string>(&Action);
		return (Client.GetPlugins().*Call)(OpenPlay::Engine::ToText(PluginId), OpenPlay::Engine::ToText(MessageId), std::move(Body),
			std::move(Options),
			[Answer](const OpenPlay::TResult<OpenPlay::JsonValue>& Result)
			{
				std::string Text;
				if (!Result.IsOk())
				{
					Answer(OpenPlay::TResult<std::string>::Fail(Result.GetError()));
				}
				else if (OpenPlay::WriteJson(Result.GetValue(), Text) != OpenPlay::EJsonProblem::None)
				{
					Answer(OpenPlay::TResult<std::string>::Fail(OpenPlay::Error::Local(OpenPlay::EErrorKind::Contract, "plugin", "invalid_answer")));
				}
				else
				{
					Answer(OpenPlay::TResult<std::string>::Ok(std::move(Text)));
				}
			});
	}
} // namespace

void UOpenPlayAction::Activate()
{
	UOpenPlaySubsystem* Owner = Subsystem.Get();
	OpenPlay::Client* Client = Owner ? Owner->GetClient() : nullptr;
	if (!Client)
	{
		FOpenPlayActionAccess::Refuse(*this, OpenPlay::Error::Local(OpenPlay::EErrorKind::Configuration, "open_play", "not_configured"));
		return;
	}
	Running = Start(*Owner, *Client);
}

void UOpenPlayAction::Cancel()
{
	Running.Cancel();
	Super::Cancel();
}

void UOpenPlayAction::Refuse(const FOpenPlayError&)
{
	SetReadyToDestroy();
}

UOpenPlayPlayerAction* UOpenPlayPlayerAction::SignInAsGuest(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPlayerAction>(WorldContextObject,
		[](UOpenPlayPlayerAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetSession().SignInGuest(FOpenPlayActionAccess::Answer<OpenPlay::Player>(Action)); });
}

UOpenPlayPlayerAction* UOpenPlayPlayerAction::SignUpWithEmail(UObject* WorldContextObject, FString Email, FString Password, FString DisplayName)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPlayerAction>(WorldContextObject,
		[Email, Password, DisplayName](UOpenPlayPlayerAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetSession().SignUpEmail(OpenPlay::Engine::ToText(Email), OpenPlay::Engine::ToText(Password),
				OpenPlay::Engine::ToText(DisplayName), FOpenPlayActionAccess::Answer<OpenPlay::Player>(Action));
		});
}

UOpenPlayPlayerAction* UOpenPlayPlayerAction::SignInWithEmail(UObject* WorldContextObject, FString Email, FString Password)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPlayerAction>(WorldContextObject,
		[Email, Password](UOpenPlayPlayerAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetSession().SignInEmail(
				OpenPlay::Engine::ToText(Email), OpenPlay::Engine::ToText(Password), FOpenPlayActionAccess::Answer<OpenPlay::Player>(Action));
		});
}

UOpenPlayPlayerAction* UOpenPlayPlayerAction::SignInWithGoogle(UObject* WorldContextObject, FString IdToken, FString Nonce)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPlayerAction>(WorldContextObject,
		[IdToken, Nonce](UOpenPlayPlayerAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetSession().SignInGoogle(
				OpenPlay::Engine::ToText(IdToken), OpenPlay::Engine::ToText(Nonce), FOpenPlayActionAccess::Answer<OpenPlay::Player>(Action));
		});
}

UOpenPlayPlayerAction* UOpenPlayPlayerAction::RestoreSession(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPlayerAction>(WorldContextObject,
		[](UOpenPlayPlayerAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetSession().Restore(FOpenPlayActionAccess::Restored(Action)); });
}

void UOpenPlayPlayerAction::Tell(bool bWorked, const FOpenPlayPlayer& Player, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Player, Error);
}

void UOpenPlayPlayerAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayPlayer(), Error);
	Super::Refuse(Error);
}

UOpenPlayDoneAction* UOpenPlayDoneAction::SignOut(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetSession().Logout(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::ConnectRealtime(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetRealtime().Connect(FOpenPlayActionAccess::Done<OpenPlay::RealtimeConnection>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::LeaveRoom(UObject* WorldContextObject, FString RoomId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[RoomId](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetRooms().Leave(OpenPlay::Engine::ToText(RoomId), FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::KickFromRoom(UObject* WorldContextObject, FString RoomId, FString PlayerId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[RoomId, PlayerId](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetRooms().Kick(
				OpenPlay::Engine::ToText(RoomId), OpenPlay::Engine::ToText(PlayerId), FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action));
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::CloseRoom(UObject* WorldContextObject, FString RoomId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[RoomId](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetRooms().Close(OpenPlay::Engine::ToText(RoomId), FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::LeaveParty(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().LeaveParty(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::JoinQueue(UObject* WorldContextObject, FString Mode, TArray<FString> Regions)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[Mode, Regions](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client) {
			return Client.GetMatch().JoinQueue(
				OpenPlay::Engine::ToText(Mode), ToTexts(Regions), FOpenPlayActionAccess::Done<OpenPlay::QueueInfo>(Action));
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::LeaveQueue(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().LeaveQueue(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::AcceptMatch(UObject* WorldContextObject, FString SessionId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[SessionId](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().Accept(OpenPlay::Engine::ToText(SessionId), FOpenPlayActionAccess::Done<OpenPlay::AcceptInfo>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::DeclineMatch(UObject* WorldContextObject, FString SessionId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[SessionId](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().Decline(OpenPlay::Engine::ToText(SessionId), FOpenPlayActionAccess::Done<OpenPlay::AcceptInfo>(Action)); });
}

UOpenPlayDoneAction* UOpenPlayDoneAction::ReportPlayer(
	UObject* WorldContextObject, FString SessionId, FString PlayerId, EOpenPlayReportCategory Reason, FString Note)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[SessionId, PlayerId, Reason, Note](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetMatch().ReportPlayer(OpenPlay::Engine::ToText(SessionId), OpenPlay::Engine::ToText(PlayerId),
				static_cast<OpenPlay::EReportCategory>(Reason), OpenPlay::Engine::ToText(Note), FOpenPlayActionAccess::Done<std::string>(Action));
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::RegisterGameServer(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem& Subsystem, OpenPlay::Client&)
		{
			OpenPlay::Error Problem;
			OpenPlay::MatchServer* Server = Subsystem.ConfigureGameServer(Problem);
			return Server ? Server->Register(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action))
						  : FOpenPlayActionAccess::Refuse(*Action, Problem);
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::DeregisterGameServer(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client,
				[Action](OpenPlay::MatchServer& Server) { return Server.Deregister(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::ReportServerReady(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client,
				[Action](OpenPlay::MatchServer& Server) { return Server.ReportReady(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::StartServerMatch(UObject* WorldContextObject)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client,
				[Action](OpenPlay::MatchServer& Server) { return Server.StartMatch(FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::CancelServerMatch(UObject* WorldContextObject, EOpenPlayServerCancelReason Reason)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[Reason](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client, [Action, Reason](OpenPlay::MatchServer& Server)
				{ return Server.CancelMatch(OpenPlay::Engine::ToCore(Reason), FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::ReportPlayerLeft(UObject* WorldContextObject, FString PlayerId, EOpenPlayLeaveReason Reason)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[PlayerId, Reason](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client,
				[Action, PlayerId, Reason](OpenPlay::MatchServer& Server)
				{
					return Server.ReportPlayerLeft(OpenPlay::Engine::ToText(PlayerId), static_cast<OpenPlay::ELeaveReason>(Reason),
						FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action));
				});
		});
}

UOpenPlayDoneAction* UOpenPlayDoneAction::SubmitMatchResults(UObject* WorldContextObject, FOpenPlayMatchResult Result)
{
	return FOpenPlayActionAccess::Make<UOpenPlayDoneAction>(WorldContextObject,
		[Result](UOpenPlayDoneAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client, [Action, Result](OpenPlay::MatchServer& Server)
				{ return Server.SubmitResults(OpenPlay::Engine::ToCore(Result), FOpenPlayActionAccess::Done<OpenPlay::Nothing>(Action)); });
		});
}

void UOpenPlayDoneAction::Tell(bool bWorked, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Error);
}

void UOpenPlayDoneAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, Error);
	Super::Refuse(Error);
}

UOpenPlayTextAction* UOpenPlayTextAction::RenamePlayer(UObject* WorldContextObject, FString DisplayName)
{
	return FOpenPlayActionAccess::Make<UOpenPlayTextAction>(WorldContextObject,
		[DisplayName](UOpenPlayTextAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetSession().RenameSelf(OpenPlay::Engine::ToText(DisplayName), FOpenPlayActionAccess::Answer<std::string>(Action)); });
}

UOpenPlayTextAction* UOpenPlayTextAction::FinishRoom(UObject* WorldContextObject, FString RoomId, FOpenPlayMatchResult Result)
{
	return FOpenPlayActionAccess::Make<UOpenPlayTextAction>(WorldContextObject,
		[RoomId, Result](UOpenPlayTextAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetRooms().Finish(
				OpenPlay::Engine::ToText(RoomId), OpenPlay::Engine::ToCore(Result), FOpenPlayActionAccess::Answer<std::string>(Action));
		});
}

UOpenPlayTextAction* UOpenPlayTextAction::RunPluginQuery(
	UObject* WorldContextObject, FString PluginId, FString MessageId, FString Payload, int32 SchemaVersion)
{
	return FOpenPlayActionAccess::Make<UOpenPlayTextAction>(WorldContextObject,
		[PluginId, MessageId, Payload, SchemaVersion](UOpenPlayTextAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return CallPlugin(*Action, Client, PluginId, MessageId, Payload, SchemaVersion, &OpenPlay::Plugins::Query); });
}

UOpenPlayTextAction* UOpenPlayTextAction::RunPluginCommand(
	UObject* WorldContextObject, FString PluginId, FString MessageId, FString Payload, int32 SchemaVersion)
{
	return FOpenPlayActionAccess::Make<UOpenPlayTextAction>(WorldContextObject,
		[PluginId, MessageId, Payload, SchemaVersion](UOpenPlayTextAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return CallPlugin(*Action, Client, PluginId, MessageId, Payload, SchemaVersion, &OpenPlay::Plugins::Command); });
}

void UOpenPlayTextAction::Tell(bool bWorked, const FString& Value, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Value, Error);
}

void UOpenPlayTextAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FString(), Error);
	Super::Refuse(Error);
}

UOpenPlayRoomListAction* UOpenPlayRoomListAction::ListRooms(UObject* WorldContextObject, FOpenPlayRoomFilter Filter)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRoomListAction>(WorldContextObject,
		[Filter](UOpenPlayRoomListAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetRooms().List(OpenPlay::Engine::ToCore(Filter), FOpenPlayActionAccess::Answer<OpenPlay::RoomPage>(Action)); });
}

void UOpenPlayRoomListAction::Tell(bool bWorked, const FOpenPlayRoomPage& Page, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Page, Error);
}

void UOpenPlayRoomListAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayRoomPage(), Error);
	Super::Refuse(Error);
}

UOpenPlayRoomAction* UOpenPlayRoomAction::CreateRoom(UObject* WorldContextObject, FOpenPlayRoomSettings Settings)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRoomAction>(WorldContextObject,
		[Settings](UOpenPlayRoomAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetRooms().Create(OpenPlay::Engine::ToCore(Settings), FOpenPlayActionAccess::Answer<OpenPlay::RoomAccess>(Action)); });
}

UOpenPlayRoomAction* UOpenPlayRoomAction::JoinRoom(UObject* WorldContextObject, FString RoomId, FString Password, FString Build, bool bWithParty)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRoomAction>(WorldContextObject,
		[RoomId, Password, Build, bWithParty](UOpenPlayRoomAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			OpenPlay::RoomJoinOptions Options;
			Options.Password = OpenPlay::Engine::ToText(Password);
			Options.Build = Build.IsEmpty() ? std::nullopt : std::optional<std::string>(OpenPlay::Engine::ToText(Build));
			Options.bWithParty = bWithParty;
			return Client.GetRooms().Join(OpenPlay::Engine::ToText(RoomId), Options, FOpenPlayActionAccess::Answer<OpenPlay::RoomAccess>(Action));
		});
}

UOpenPlayRoomAction* UOpenPlayRoomAction::QuickJoinRoom(UObject* WorldContextObject, FString Mode, FString Map, FString Build, bool bWithParty)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRoomAction>(WorldContextObject,
		[Mode, Map, Build, bWithParty](UOpenPlayRoomAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			OpenPlay::RoomQuickJoinOptions Options;
			Options.Mode = Mode.IsEmpty() ? std::nullopt : std::optional<std::string>(OpenPlay::Engine::ToText(Mode));
			Options.Map = Map.IsEmpty() ? std::nullopt : std::optional<std::string>(OpenPlay::Engine::ToText(Map));
			Options.Build = Build.IsEmpty() ? std::nullopt : std::optional<std::string>(OpenPlay::Engine::ToText(Build));
			Options.bWithParty = bWithParty;
			return Client.GetRooms().QuickJoin(Options, FOpenPlayActionAccess::Answer<OpenPlay::RoomAccess>(Action));
		});
}

UOpenPlayRoomAction* UOpenPlayRoomAction::QuickJoinOrCreateRoom(UObject* WorldContextObject, FOpenPlayRoomSettings Settings)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRoomAction>(WorldContextObject,
		[Settings](UOpenPlayRoomAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client) {
			return Client.GetRooms().QuickJoinOrCreate(
				OpenPlay::Engine::ToCore(Settings), FOpenPlayActionAccess::Answer<OpenPlay::RoomAccess>(Action));
		});
}

void UOpenPlayRoomAction::Tell(bool bWorked, const FOpenPlayRoomAccess& Access, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Access, Error);
}

void UOpenPlayRoomAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayRoomAccess(), Error);
	Super::Refuse(Error);
}

UOpenPlayRelayAction* UOpenPlayRelayAction::EnterRelayRoom(UObject* WorldContextObject, FOpenPlayRoomAccess Access)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRelayAction>(WorldContextObject,
		[Access](UOpenPlayRelayAction* Action, UOpenPlaySubsystem& Subsystem, OpenPlay::Client&)
		{
			Action->Entering = UOpenPlayRelayRoom::Make(Subsystem, Access);
			return Action->Entering->Join(FOpenPlayActionAccess::Entered(Action));
		});
}

void UOpenPlayRelayAction::Tell(bool bWorked, UOpenPlayRelayRoom* Room, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Room, Error);
}

void UOpenPlayRelayAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, nullptr, Error);
	Super::Refuse(Error);
}

UOpenPlayPartyAction* UOpenPlayPartyAction::CreateParty(UObject* WorldContextObject, FString Mode)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPartyAction>(WorldContextObject,
		[Mode](UOpenPlayPartyAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().CreateParty(OpenPlay::Engine::ToText(Mode), FOpenPlayActionAccess::Answer<OpenPlay::PartyInfo>(Action)); });
}

UOpenPlayPartyAction* UOpenPlayPartyAction::JoinParty(UObject* WorldContextObject, FString Code)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPartyAction>(WorldContextObject,
		[Code](UOpenPlayPartyAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().JoinParty(OpenPlay::Engine::ToText(Code), FOpenPlayActionAccess::Answer<OpenPlay::PartyInfo>(Action)); });
}

UOpenPlayPartyAction* UOpenPlayPartyAction::KickFromParty(UObject* WorldContextObject, FString PlayerId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayPartyAction>(WorldContextObject,
		[PlayerId](UOpenPlayPartyAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().KickFromParty(OpenPlay::Engine::ToText(PlayerId), FOpenPlayActionAccess::Answer<OpenPlay::PartyInfo>(Action)); });
}

void UOpenPlayPartyAction::Tell(bool bWorked, const FOpenPlayParty& Party, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Party, Error);
}

void UOpenPlayPartyAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayParty(), Error);
	Super::Refuse(Error);
}

UOpenPlayMatchPassAction* UOpenPlayMatchPassAction::GetMatchPass(UObject* WorldContextObject, FString SessionId)
{
	return FOpenPlayActionAccess::Make<UOpenPlayMatchPassAction>(WorldContextObject,
		[SessionId](UOpenPlayMatchPassAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().GetPass(OpenPlay::Engine::ToText(SessionId), FOpenPlayActionAccess::Answer<OpenPlay::MatchPass>(Action)); });
}

void UOpenPlayMatchPassAction::Tell(bool bWorked, const FOpenPlayMatchPass& Pass, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Pass, Error);
}

void UOpenPlayMatchPassAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayMatchPass(), Error);
	Super::Refuse(Error);
}

UOpenPlayHistoryAction* UOpenPlayHistoryAction::GetMatchHistory(UObject* WorldContextObject, int64 Before)
{
	return FOpenPlayActionAccess::Make<UOpenPlayHistoryAction>(WorldContextObject,
		[Before](UOpenPlayHistoryAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return Client.GetMatch().GetHistory(
				Before != 0 ? std::optional<std::int64_t>(Before) : std::nullopt, FOpenPlayActionAccess::Answer<OpenPlay::HistoryPage>(Action));
		});
}

void UOpenPlayHistoryAction::Tell(bool bWorked, const FOpenPlayHistoryPage& Page, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Page, Error);
}

void UOpenPlayHistoryAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayHistoryPage(), Error);
	Super::Refuse(Error);
}

UOpenPlayRatingAction* UOpenPlayRatingAction::GetRating(UObject* WorldContextObject, FString Mode)
{
	return FOpenPlayActionAccess::Make<UOpenPlayRatingAction>(WorldContextObject,
		[Mode](UOpenPlayRatingAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().GetRating(OpenPlay::Engine::ToText(Mode), FOpenPlayActionAccess::Answer<OpenPlay::PlayerRating>(Action)); });
}

void UOpenPlayRatingAction::Tell(bool bWorked, const FOpenPlayRating& Rating, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Rating, Error);
}

void UOpenPlayRatingAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayRating(), Error);
	Super::Refuse(Error);
}

UOpenPlayLadderAction* UOpenPlayLadderAction::GetLadder(UObject* WorldContextObject, FString Mode)
{
	return FOpenPlayActionAccess::Make<UOpenPlayLadderAction>(WorldContextObject,
		[Mode](UOpenPlayLadderAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{ return Client.GetMatch().GetLadder(OpenPlay::Engine::ToText(Mode), FOpenPlayActionAccess::Answer<OpenPlay::Ladder>(Action)); });
}

void UOpenPlayLadderAction::Tell(bool bWorked, const FOpenPlayLadder& Ladder, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Ladder, Error);
}

void UOpenPlayLadderAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayLadder(), Error);
	Super::Refuse(Error);
}

UOpenPlayTicketAction* UOpenPlayTicketAction::ConsumeMatchTicket(UObject* WorldContextObject, FString Ticket)
{
	return FOpenPlayActionAccess::Make<UOpenPlayTicketAction>(WorldContextObject,
		[Ticket](UOpenPlayTicketAction* Action, UOpenPlaySubsystem&, OpenPlay::Client& Client)
		{
			return WithServer(*Action, Client, [Action, Ticket](OpenPlay::MatchServer& Server)
				{ return Server.ConsumeTicket(OpenPlay::Engine::ToText(Ticket), FOpenPlayActionAccess::Answer<OpenPlay::AdmittedPlayer>(Action)); });
		});
}

void UOpenPlayTicketAction::Tell(bool bWorked, const FOpenPlayMatchPlayer& Player, const FOpenPlayError& Error)
{
	(bWorked ? OnSuccess : OnFailure).Broadcast(Player, Error);
}

void UOpenPlayTicketAction::Refuse(const FOpenPlayError& Error)
{
	Tell(false, FOpenPlayMatchPlayer(), Error);
	Super::Refuse(Error);
}
