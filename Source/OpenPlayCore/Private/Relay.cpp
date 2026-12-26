#include "OpenPlayCore/Relay.h"

#include "OpenPlayCore/Ids.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	namespace RelayPrivate
	{
		static constexpr const char* PluginName = "relay";
		static constexpr const char* ModuleName = "relay.channel";
		static constexpr const char* InputMessage = "relay.channel.publish";
		static constexpr const char* StateMessage = "relay.channel.state";
		static constexpr int SchemaVersion = 1;
		static constexpr std::int64_t UnseatedReportIntervalMs = 1000;
		static constexpr std::size_t MaxUnseatedSenders = 64;
		static constexpr const char* JoinName = "relay_join";
		static constexpr const char* PublishName = "relay_publish";

		static bool Contains(const std::vector<std::string>& List, const std::string& Id)
		{
			return std::find(List.begin(), List.end(), Id) != List.end();
		}

		static void AddOnce(std::vector<std::string>& List, const std::string& Id)
		{
			if (!Contains(List, Id))
			{
				List.push_back(Id);
			}
		}

		/** The server has no place left for the room: that is not about the speed of this player. */
		static Error MakeRoomError(const Error& Problem)
		{
			if (Problem.Kind == EErrorKind::Backpressure && Problem.Reason == ToString(ERealtimeErrorCode::CapacityExceeded))
			{
				Error Mapped = Error::Local(EErrorKind::Realtime, JoinName, "room_unavailable");
				Mapped.bRetryable = Problem.bRetryable;
				return Mapped;
			}
			return Problem;
		}
	}

	RelayRoom::RelayRoom(std::shared_ptr<Runtime> InRuntime, Realtime& InLine)
		: Context(std::move(InRuntime))
		, Line(InLine.GetWeak())
	{
		InLine.AddObserver(*this);
	}

	RelayRoom::~RelayRoom()
	{
		if (Realtime* const Target = Line.Get())
		{
			Target->RemoveObserver(*this);
			ReleaseHandles();
		}
	}

	// Joining and leaving.

	Operation RelayRoom::Join(const RelayRoomInfo& Info, VoidCallback Callback)
	{
		using namespace RelayPrivate;
		auto Next = std::make_unique<JoinState>(TPending<Nothing>(Context, Life, std::move(Callback)));
		const TPending<Nothing> Pending = Next->Pending;
		const auto Refuse = [&Pending](EErrorKind Kind, const char* Reason)
		{
			Pending.Finish(VoidResult::Fail(Error::Local(Kind, JoinName, Reason)));
			return Pending.GetOperation();
		};
		Next->HostScene = LowerAscii(Info.HostSceneId);
		Next->GuestScene = LowerAscii(Info.GuestSceneId);
		Next->HostPlayer = LowerAscii(Info.HostPlayerId);
		if (!IsUuid(Next->HostScene) || !IsUuid(Next->GuestScene) || Next->HostScene == Next->GuestScene || !IsUuid(Next->HostPlayer))
		{
			return Refuse(EErrorKind::Contract, "invalid_argument");
		}
		for (const std::string& Raw : Info.SeatedPlayerIds)
		{
			if (!IsUuid(Raw))
			{
				return Refuse(EErrorKind::Contract, "invalid_argument");
			}
			AddOnce(Next->Seats, LowerAscii(Raw));
		}
		AddOnce(Next->Seats, Next->HostPlayer);
		if (Joining || !HostHandle.empty() || !GuestHandle.empty())
		{
			return Refuse(EErrorKind::State, "already_joined");
		}
		Realtime* const Target = Line.Get();
		if (Target == nullptr)
		{
			return Refuse(EErrorKind::State, "closed");
		}
		Joining = std::move(Next);
		const std::function<void()> LeaveIfAlive = [this, Alive = Life.Watch()]()
		{
			if (!Alive.expired())
			{
				Leave();
			}
		};
		Pending.OnAbort(LeaveIfAlive);
		if (Target->IsReady())
		{
			JoinScenes();
			return Pending.GetOperation();
		}
		Target->StartConnect(
			[this, Alive = Life.Watch(), InEpoch = Epoch](const TResult<RealtimeConnection>& Result)
			{
				if (Alive.expired() || InEpoch != Epoch)
				{
					return;
				}
				if (Result.IsOk())
				{
					JoinScenes();
					return;
				}
				const std::unique_ptr<JoinState> Failed = std::move(Joining);
				++Epoch;
				Failed->Pending.Finish(VoidResult::Fail(Result.GetError()));
			});
		return Pending.GetOperation();
	}

	void RelayRoom::JoinScenes()
	{
		Realtime* const Target = Line.Get();
		HostPlayerId = Joining->HostPlayer;
		Seats = Joining->Seats;
		const std::int64_t NowMs = Now();
		HeardAtMs.clear();
		for (const std::string& Id : Seats)
		{
			HeardAtMs[Id] = NowMs;
		}
		Silent.clear();
		Joining->Waiting = 2;
		const std::string HostScene = Joining->HostScene;
		const std::string GuestScene = Joining->GuestScene;
		for (const bool bHostScene : {true, false})
		{
			Target->StartJoin(RelayPrivate::PluginName, RelayPrivate::ModuleName, bHostScene ? HostScene : GuestScene,
				[this, Alive = Life.Watch(), Weak = Line, InEpoch = Epoch, bHostScene](const TResult<std::string>& Result)
				{
					if (!Alive.expired())
					{
						FinishOne(InEpoch, bHostScene, Result);
					}
					else if (Realtime* const Remaining = Result.IsOk() ? Weak.Get() : nullptr)
					{
						Remaining->Leave(Result.GetValue());
					}
				});
		}
	}

	void RelayRoom::FinishOne(std::uint64_t InEpoch, bool bHostScene, const TResult<std::string>& Result)
	{
		if (InEpoch != Epoch)
		{
			// The room was left while the join was under way.
			if (Realtime* const Target = Result.IsOk() ? Line.Get() : nullptr)
			{
				Target->Leave(Result.GetValue());
			}
			return;
		}
		if (Result.IsOk())
		{
			(bHostScene ? HostHandle : GuestHandle) = Result.GetValue();
		}
		else if (!Joining->Problem.IsError() || bHostScene)
		{
			Joining->Problem = Result.GetError();
		}
		if (--Joining->Waiting > 0)
		{
			return;
		}
		const std::unique_ptr<JoinState> Done = std::move(Joining);
		if (Done->Problem.IsError())
		{
			++Epoch;
			ReleaseHandles();
			Reset();
			Done->Pending.Finish(VoidResult::Fail(RelayPrivate::MakeRoomError(Done->Problem)));
			return;
		}
		Done->Pending.Finish(VoidResult::Ok({}));
		Done->Pending.OnAbort(
			[this, Alive = Life.Watch()]()
			{
				if (!Alive.expired())
				{
					Leave();
				}
			});
	}

	void RelayRoom::Leave()
	{
		++Epoch;
		ReleaseHandles();
		Reset();
		if (const std::unique_ptr<JoinState> Stopped = std::move(Joining))
		{
			Stopped->Pending.Finish(VoidResult::Fail(Error::Local(EErrorKind::Cancelled, RelayPrivate::JoinName, "left")));
		}
	}

	bool RelayRoom::IsJoined() const
	{
		const Realtime* const Target = Line.Get();
		return HasRoom() && Target != nullptr && Target->IsJoined(HostHandle) && Target->IsJoined(GuestHandle);
	}

	bool RelayRoom::IsHost() const
	{
		return !HostPlayerId.empty() && GetSelfId() == HostPlayerId;
	}

	// Seats and silence.

	void RelayRoom::SetSeats(const std::vector<std::string>& PlayerIds)
	{
		std::vector<std::string> Next;
		for (const std::string& Raw : PlayerIds)
		{
			if (IsUuid(Raw))
			{
				RelayPrivate::AddOnce(Next, LowerAscii(Raw));
			}
		}
		if (!HostPlayerId.empty())
		{
			RelayPrivate::AddOnce(Next, HostPlayerId);
		}
		const std::int64_t NowMs = Now();
		for (const std::string& Id : Next)
		{
			if (!RelayPrivate::Contains(Seats, Id))
			{
				HeardAtMs[Id] = NowMs;
			}
		}
		std::erase_if(HeardAtMs, [&Next](const auto& Each) { return !RelayPrivate::Contains(Next, Each.first); });
		std::erase_if(Silent, [&Next](const std::string& Id) { return !RelayPrivate::Contains(Next, Id); });
		Seats = std::move(Next);
	}

	std::vector<std::string> RelayRoom::GetActiveSeats() const
	{
		std::vector<std::string> Active;
		std::copy_if(Seats.begin(), Seats.end(), std::back_inserter(Active), [this](const std::string& Id) { return !Silent.contains(Id); });
		return Active;
	}

	std::vector<std::string> RelayRoom::GetSilentPeers() const
	{
		std::vector<std::string> Quiet;
		std::copy_if(Seats.begin(), Seats.end(), std::back_inserter(Quiet), [this](const std::string& Id) { return Silent.contains(Id); });
		return Quiet;
	}

	void RelayRoom::Tick(std::int64_t NowMs)
	{
		if (!HasRoom())
		{
			return;
		}
		const bool bLineUp = IsJoined();
		for (const std::string& Id : GetWatchedPeers())
		{
			if (Silent.contains(Id))
			{
				continue;
			}
			std::int64_t& HeardAt = HeardAtMs.try_emplace(Id, NowMs).first->second;
			if (!bLineUp)
			{
				// The own line is down: nobody else can be blamed for the silence.
				HeardAt = NowMs;
			}
			else if (NowMs - HeardAt >= SilenceMs)
			{
				Silent.insert(Id);
				OnPeerSilent.Emit(*Context, Life, Id);
			}
		}
	}

	std::vector<std::string> RelayRoom::GetWatchedPeers() const
	{
		if (!IsHost())
		{
			return {HostPlayerId};
		}
		std::vector<std::string> Peers = Seats;
		std::erase(Peers, HostPlayerId);
		return Peers;
	}

	// Publishing.

	bool RelayRoom::PublishState(std::string_view Body)
	{
		if (HostHandle.empty())
		{
			return Drop(Error::Local(EErrorKind::State, RelayPrivate::PublishName, "not_joined"));
		}
		if (!IsHost())
		{
			return Drop(Error::Local(EErrorKind::State, RelayPrivate::PublishName, "not_host"));
		}
		return Publish(HostHandle, Body);
	}

	bool RelayRoom::PublishInput(std::string_view Body)
	{
		if (GuestHandle.empty())
		{
			return Drop(Error::Local(EErrorKind::State, RelayPrivate::PublishName, "not_joined"));
		}
		return Publish(GuestHandle, Body);
	}

	bool RelayRoom::Publish(const std::string& Handle, std::string_view Body)
	{
		using namespace RelayPrivate;
		if (Body.empty())
		{
			return Drop(Error::Local(EErrorKind::Contract, PublishName, "empty_body"));
		}
		if (Body.size() > MaxBodyBytes)
		{
			return Drop(Error::Local(EErrorKind::Contract, PublishName, "body_too_large"));
		}
		Realtime* const Target = Line.Get();
		if (Target == nullptr)
		{
			return Drop(Error::Local(EErrorKind::State, PublishName, "closed"));
		}
		const VoidResult Sent = Target->SubmitInput(Handle, InputMessage, SchemaVersion, JsonValue::MakeObject({{"body", Body}}));
		return Sent.IsOk() || Drop(Sent.GetError());
	}

	bool RelayRoom::Drop(Error Problem)
	{
		++DroppedBodies;
		LastError = std::move(Problem);
		return false;
	}

	// Receiving.

	void RelayRoom::HandleSnapshot(const RealtimeSnapshot& Snapshot)
	{
		const bool bHostScene = Snapshot.Handle == HostHandle;
		if (Snapshot.Handle.empty() || (!bHostScene && Snapshot.Handle != GuestHandle) || Snapshot.MessageType != RelayPrivate::StateMessage)
		{
			return;
		}
		const std::string& Body = Snapshot.Payload.At("body").AsString();
		const std::string& Sender = Snapshot.ResourceId;
		if (Body.empty() || Sender == GetSelfId())
		{
			return;
		}
		if (bHostScene)
		{
			if (Sender == HostPlayerId)
			{
				Hear(Sender);
				OnHostState.Emit(*Context, Life, Body);
			}
			return;
		}
		if (!RelayPrivate::Contains(Seats, Sender))
		{
			ReportUnseated(Sender);
			return;
		}
		Hear(Sender);
		OnGuestInput.Emit(*Context, Life, RelayInput{Sender, Body});
	}

	void RelayRoom::HandleSceneLost(const SceneLoss& Loss)
	{
		if (Loss.Handle.empty() || (Loss.Handle != HostHandle && Loss.Handle != GuestHandle))
		{
			return;
		}
		if (Joining)
		{
			// One of the two was lost before the other one was joined: the join fails.
			if (!Joining->Problem.IsError())
			{
				Joining->Problem = Error::Local(EErrorKind::Realtime, RelayPrivate::JoinName, Loss.Reason);
			}
			(Loss.Handle == HostHandle ? HostHandle : GuestHandle).clear();
			return;
		}
		++Epoch;
		ReleaseHandles();
		Reset();
		OnRoomLost.Emit(*Context, Life, Loss.Reason);
	}

	void RelayRoom::Hear(const std::string& PlayerId)
	{
		HeardAtMs[PlayerId] = Now();
		Silent.erase(PlayerId);
	}

	void RelayRoom::ReportUnseated(const std::string& PlayerId)
	{
		const std::int64_t NowMs = Now();
		const auto Known = UnseatedAtMs.find(PlayerId);
		if (Known != UnseatedAtMs.end() && NowMs - Known->second < RelayPrivate::UnseatedReportIntervalMs)
		{
			return;
		}
		if (UnseatedAtMs.size() >= RelayPrivate::MaxUnseatedSenders)
		{
			UnseatedAtMs.clear();
		}
		UnseatedAtMs[PlayerId] = NowMs;
		OnUnseatedInput.Emit(*Context, Life, PlayerId);
	}

	// Helpers.

	void RelayRoom::ReleaseHandles()
	{
		const std::string Handles[] = {std::exchange(HostHandle, std::string()), std::exchange(GuestHandle, std::string())};
		if (Realtime* const Target = Line.Get())
		{
			for (const std::string& Handle : Handles)
			{
				if (!Handle.empty())
				{
					Target->Leave(Handle);
				}
			}
		}
	}

	void RelayRoom::Reset()
	{
		HostPlayerId.clear();
		Seats.clear();
		HeardAtMs.clear();
		Silent.clear();
		UnseatedAtMs.clear();
	}

	std::string RelayRoom::GetSelfId() const
	{
		const Realtime* const Target = Line.Get();
		return Target == nullptr ? std::string() : Target->GetPlayerId();
	}
}
