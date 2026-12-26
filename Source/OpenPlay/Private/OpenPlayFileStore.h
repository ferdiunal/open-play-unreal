#pragma once

#include "CoreMinimal.h"

#include "OpenPlayCore/SecretStore.h"

#include <string>

/**
 * Keeps the player's sign-in in files under `Saved/OpenPlay`.
 *
 * Whoever can read the files of this user of the device can read them. Platforms with a better place, or without
 * files of their own, set another store with `FOpenPlayModule::SetSecretStoreFactory`.
 */
class FOpenPlayFileStore final : public OpenPlay::ISecretStore
{
public:
	FOpenPlayFileStore();

	virtual bool Load(const std::string& Key, std::string& OutRecord) override;
	virtual bool Save(const std::string& Key, const std::string& Record) override;
	virtual bool Remove(const std::string& Key) override;

private:
	FString PathOf(const std::string& Key) const;

	FString Folder;
};
