#pragma once

#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/MatchTypes.h"
#include "OpenPlayCore/Plugins.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace OpenPlay
{
	/** The player's state before and after a change. */
	struct MatchStateChange
	{
		/** Not set for the first poll. */
		std::optional<MatchSnapshot> Previous;
		MatchSnapshot Current;
	};

	/**
	 * Parties, the queue, matches on game servers, history and rating.
	 *
	 * The server does not call the game: while something can happen this object asks every two seconds where the player
	 * stands and turns the differences into events. Joining a queue or a party starts it, and it stops by itself when
	 * nothing is going on or the match is ready. Call `StartPolling` after a restore to pick up a match that is still
	 * running. Cancelling one of these calls only drops the callback.
	 */
	class OPENPLAYCORE_API MatchClient
	{
	public:
		/** The plugins object must outlive this one. */
		MatchClient(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls);
		MatchClient(const MatchClient&) = delete;
		MatchClient& operator=(const MatchClient&) = delete;

		/** The player's state, match or room changed; also called for the first poll. */
		TEvent<MatchStateChange> OnStateChanged;
		/** A match was found: accept it before `AcceptDeadlineMs`. Once for each match. */
		TEvent<MatchSnapshot> OnMatchFound;
		/** The game server is ready: ask for the pass. Once for each match. */
		TEvent<MatchSnapshot> OnMatchReady;
		/** The player is not in the queue any more and has no match. */
		TEvent<MatchSnapshot> OnQueueStopped;
		TEvent<Error> OnPollFailed;

		/** Creates a party. An empty mode leaves it open. */
		Operation CreateParty(const std::string& Mode, TCallback<PartyInfo> Callback);
		Operation JoinParty(const std::string& Code, TCallback<PartyInfo> Callback);
		Operation LeaveParty(VoidCallback Callback);
		Operation KickFromParty(const std::string& PlayerId, TCallback<PartyInfo> Callback);

		/** Joins the queue of a mode, alone or with the party. No regions means any. */
		Operation JoinQueue(const std::string& Mode, const std::vector<std::string>& Regions, TCallback<QueueInfo> Callback);
		Operation LeaveQueue(VoidCallback Callback);

		Operation Accept(const std::string& SessionId, TCallback<AcceptInfo> Callback);
		Operation Decline(const std::string& SessionId, TCallback<AcceptInfo> Callback);
		/** Reads the current match with its players. */
		Operation GetCurrentMatch(TCallback<CurrentMatch> Callback);
		/** Gets the way into a match whose game server is ready. */
		Operation GetPass(const std::string& SessionId, TCallback<MatchPass> Callback);

		/** Reads finished matches. `Before` is `HistoryPage::NextBefore` of the page before. */
		Operation GetHistory(std::optional<std::int64_t> Before, TCallback<HistoryPage> Callback);
		Operation GetRating(const std::string& Mode, TCallback<PlayerRating> Callback);
		Operation GetLadder(const std::string& Mode, TCallback<Ladder> Callback);
		/** Reports a player of a match. The note may be empty and has at most 280 characters. The value is the id of the report. */
		Operation ReportPlayer(
			const std::string& SessionId, const std::string& PlayerId, EReportCategory Category, const std::string& Note, TCallback<std::string> Callback);

		/** Asks once where the player stands, and tells the listeners what changed. */
		Operation PollOnce(TCallback<MatchSnapshot> Callback);
		/** Starts asking, at once or after one pause. */
		void StartPolling(bool bAfterPause = false);
		void StopPolling() { bPolling = false; }
		bool IsPolling() const { return bPolling; }
		/** The time between two polls; at least 100 ms, 2000 ms when it is not set. */
		void SetPollIntervalMs(std::int64_t IntervalMs);
		/** What the latest poll saw. */
		const std::optional<MatchSnapshot>& GetLastSnapshot() const { return LastSnapshot; }

		/** For the SDK. */
		void Tick(std::int64_t NowMs);

	private:
		void StartPoll(std::function<void(const TResult<MatchSnapshot>&)> Done);
		void Announce(const std::optional<MatchSnapshot>& Previous, const MatchSnapshot& Current);

		std::shared_ptr<Runtime> Context;
		Plugins& PluginCalls;
		std::int64_t PollIntervalMs = 2000;
		std::int64_t NextPollMs = 0;
		bool bPolling = false;
		bool bInFlight = false;
		std::optional<MatchSnapshot> LastSnapshot;
		LifeToken Life;
	};
}
