#include "OpenPlayNetClock.h"

#include "HAL/PlatformTime.h"

UOpenPlayNetClock* UOpenPlayNetClock::MakeNetClock(UObject* Outer, double SendIntervalMs)
{
	UOpenPlayNetClock* Made = NewObject<UOpenPlayNetClock>(Outer ? Outer : GetTransientPackage());
	Made->Clock.emplace(SendIntervalMs);
	return Made;
}

bool UOpenPlayNetClock::Observe(double RemoteMs)
{
	return Clock && Clock->Observe(RemoteMs, FPlatformTime::Seconds() * 1000.0);
}

double UOpenPlayNetClock::Advance(float DeltaSeconds)
{
	return Clock ? Clock->Advance(static_cast<double>(DeltaSeconds) * 1000.0) : 0.0;
}
