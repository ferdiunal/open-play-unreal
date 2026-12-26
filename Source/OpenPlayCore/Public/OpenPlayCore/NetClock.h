#pragma once

#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Smoothing.h"

namespace OpenPlay
{
	/**
	 * The moment of a sender's time to draw a remote player at.
	 *
	 * A sender publishes its state at a steady rate and stamps each state with its own clock. Drawing the newest state
	 * as it arrives stutters. This clock says which moment to draw instead: a little behind the newest state, so there
	 * are states on both sides to blend, and moving on evenly. Its speed differs from the normal one by at most a few
	 * percent, so nothing jumps when the line changes.
	 *
	 * It never goes back. After a stall it waits until half of the buffer is there again; it skips forward only when it
	 * fell more than two buffers behind, and it starts over when the sender's clock did.
	 *
	 * Call `Observe` for every state that arrives, then `Advance` once per frame, then draw at `GetRenderMs`. All times
	 * are milliseconds. Adapted from Mirror's snapshot interpolation (MIT, see THIRD-PARTY-NOTICES.md); waiting instead
	 * of going back and counting a burst once are different on purpose.
	 */
	class OPENPLAYCORE_API NetClock
	{
	public:
		/**
		 * `SendIntervalMs` is how often the sender publishes. The buffer stays between the two limits; 0 leaves them at
		 * two and at fifteen send intervals.
		 */
		explicit NetClock(double SendIntervalMs, double InMinBufferMs = 0.0, double InMaxBufferMs = 0.0);

		/** Send intervals the buffer holds on top of the one that is being drawn; 1 is enough for an even line. */
		void SetTolerance(double InTolerance) { Tolerance = InTolerance; }

		/**
		 * Notes a state stamped `RemoteMs` by the sender that arrived at `LocalMs`. Returns false for one that is not
		 * newer than the newest: it came late or twice.
		 */
		bool Observe(double RemoteMs, double LocalMs);

		/** Moves the clock by the time of one frame, also when nothing arrived. Returns the moment to draw. */
		double Advance(double DeltaMs);

		/** The sender's time to draw at, 0 before the first state. */
		double GetRenderMs() const { return Render; }
		/** How far behind the newest state the clock wants to be. */
		double GetBufferMs() const;
		/** How uneven the states arrive. */
		double GetJitterMs() const { return Delivery.GetDeviation(); }
		/** How far the clock is from where it wants to be; positive when it is too far behind. */
		double GetDriftMs() const;
		/** 1 is normal, 0 while it waits. */
		double GetSpeed() const { return bWaiting ? 0.0 : Speed; }
		/** The stamp of the newest state. */
		double GetNewestMs() const { return Newest; }
		bool IsStarted() const { return bStarted; }

		/** How often it had to wait, to skip forward and to start over. */
		int GetWaitCount() const { return WaitCount; }
		int GetSkipCount() const { return SkipCount; }
		int GetRestartCount() const { return RestartCount; }

		/** Forgets everything, the measured line too. */
		void Reset();

	private:
		void Restart(double RemoteMs, double LocalMs);
		void Adjust();

		double IntervalMs = 1.0;
		double MinBufferMs = 0.0;
		double MaxBufferMs = 0.0;
		double Tolerance = 1.0;
		double Render = 0.0;
		double Speed = 1.0;
		double Newest = 0.0;
		double ArrivedAt = 0.0;
		bool bStarted = false;
		bool bJustStarted = false;
		bool bWaiting = false;
		bool bFresh = false;
		int WaitCount = 0;
		int SkipCount = 0;
		int RestartCount = 0;
		Smoothing Drift;
		Smoothing Delivery;
	};
}
