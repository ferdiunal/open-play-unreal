#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OpenPlayCore/NetClock.h"

#include <optional>

#include "OpenPlayNetClock.generated.h"

/**
 * The moment of a sender's time to draw a remote player at, so that movement is even on an uneven line.
 *
 * Call `Observe` for every state that arrives, then `Advance` once per frame, and draw the remote player between the
 * two states around `GetRenderMs`. From C++ use `OpenPlay::NetClock` directly.
 */
UCLASS(BlueprintType)
class OPENPLAY_API UOpenPlayNetClock : public UObject
{
	GENERATED_BODY()

public:
	/** Makes a clock for a sender that publishes every `SendIntervalMs` milliseconds. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Net tools", meta = (DefaultToSelf = "Outer"))
	static UOpenPlayNetClock* MakeNetClock(UObject* Outer, double SendIntervalMs);

	/** Notes a state the sender stamped `RemoteMs`. Returns false for one that came late or twice. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Net tools")
	bool Observe(double RemoteMs);

	/** Moves the clock by the time of one frame. Returns the moment to draw. */
	UFUNCTION(BlueprintCallable, Category = "Open Play|Net tools")
	double Advance(float DeltaSeconds);

	/** The sender's time to draw at, 0 before the first state. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Net tools")
	double GetRenderMs() const { return Clock ? Clock->GetRenderMs() : 0.0; }

	/** How uneven the states arrive. */
	UFUNCTION(BlueprintPure, Category = "Open Play|Net tools")
	double GetJitterMs() const { return Clock ? Clock->GetJitterMs() : 0.0; }

private:
	std::optional<OpenPlay::NetClock> Clock;
};
