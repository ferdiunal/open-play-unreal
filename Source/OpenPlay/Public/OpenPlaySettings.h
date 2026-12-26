#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "OpenPlaySettings.generated.h"

/**
 * Open Play in the project settings, stored in `DefaultGame.ini`.
 *
 * Everything here ships with the game and can be read by anybody: there is no place for a server key.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Open Play"))
class OPENPLAY_API UOpenPlaySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Root of the API, for example `https://studio.example.com/api/studio`. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection")
	FString BaseUrl;

	/** Id of the environment of the game, from the panel. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection")
	FString EnvironmentId;

	/** Another origin for the realtime connection than the one of the address. Usually empty. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection", AdvancedDisplay)
	FString Origin;

	/** Makes the line bad on purpose. Ignored in a shipping build. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Bad line (development only)")
	bool bSimulateBadLine = false;

	/** Added to every message in each direction. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Bad line (development only)", meta = (ClampMin = "0", ClampMax = "2000", EditCondition = "bSimulateBadLine"))
	int32 LatencyMs = 60;

	/** Up to this much more, at random. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Bad line (development only)", meta = (ClampMin = "0", ClampMax = "1000", EditCondition = "bSimulateBadLine"))
	int32 JitterMs = 20;

	/** Share of the messages that have to be sent again. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Bad line (development only)", meta = (ClampMin = "0", ClampMax = "50", EditCondition = "bSimulateBadLine"))
	int32 LossPercent = 2;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
