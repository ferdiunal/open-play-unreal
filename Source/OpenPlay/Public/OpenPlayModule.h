#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

#include "OpenPlayCore/SecretStore.h"

#include <functional>
#include <memory>

OPENPLAY_API DECLARE_LOG_CATEGORY_EXTERN(LogOpenPlay, Log, All);

/** The Open Play module. */
class OPENPLAY_API FOpenPlayModule : public IModuleInterface
{
public:
	using FSecretStoreFactory = std::function<std::shared_ptr<OpenPlay::ISecretStore>()>;

	static FOpenPlayModule& Get();

	/**
	 * Sets where sign-ins are kept, for example the save data of a console or the keychain of a phone. Call it before
	 * the first game instance starts. An empty function goes back to files under `Saved/OpenPlay`.
	 */
	void SetSecretStoreFactory(FSecretStoreFactory InFactory) { SecretStoreFactory = std::move(InFactory); }

	/** For the subsystem. */
	std::shared_ptr<OpenPlay::ISecretStore> MakeSecretStore() const;

	virtual void StartupModule() override;

private:
	FSecretStoreFactory SecretStoreFactory;
};
