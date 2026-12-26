#include "OpenPlayModule.h"

#include "OpenPlayFileStore.h"

DEFINE_LOG_CATEGORY(LogOpenPlay);

FOpenPlayModule& FOpenPlayModule::Get()
{
	return FModuleManager::LoadModuleChecked<FOpenPlayModule>(TEXT("OpenPlay"));
}

std::shared_ptr<OpenPlay::ISecretStore> FOpenPlayModule::MakeSecretStore() const
{
	std::shared_ptr<OpenPlay::ISecretStore> Store = SecretStoreFactory ? SecretStoreFactory() : nullptr;
	return Store ? Store : std::make_shared<FOpenPlayFileStore>();
}

void FOpenPlayModule::StartupModule()
{
	// Both must be there before the first call, and loading a module is only allowed on the game thread.
	FModuleManager::Get().LoadModuleChecked(TEXT("HTTP"));
	FModuleManager::Get().LoadModuleChecked(TEXT("WebSockets"));
}

IMPLEMENT_MODULE(FOpenPlayModule, OpenPlay)
