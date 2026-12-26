#include "OpenPlayFileStore.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OpenPlayConvert.h"

FOpenPlayFileStore::FOpenPlayFileStore()
	: Folder(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("OpenPlay")))
{
}

bool FOpenPlayFileStore::Load(const std::string& Key, std::string& OutRecord)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *PathOf(Key), FILEREAD_Silent))
	{
		return false;
	}
	OutRecord.assign(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<std::size_t>(Bytes.Num()));
	return true;
}

bool FOpenPlayFileStore::Save(const std::string& Key, const std::string& Record)
{
	const FString Path = PathOf(Key);
	const FString Fresh = Path + TEXT(".new");
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(Record.data()), static_cast<int32>(Record.size()));
	// Write next to the old record first: a crash in between leaves one of the two whole.
	return FFileHelper::SaveArrayToFile(Bytes, *Fresh) && IFileManager::Get().Move(*Path, *Fresh, true);
}

bool FOpenPlayFileStore::Remove(const std::string& Key)
{
	const FString Path = PathOf(Key);
	IFileManager::Get().Delete(*(Path + TEXT(".new")), false, true, true);
	IFileManager::Get().Delete(*Path, false, true, true);
	return !IFileManager::Get().FileExists(*Path);
}

FString FOpenPlayFileStore::PathOf(const std::string& Key) const
{
	return FPaths::Combine(Folder, OpenPlay::Engine::ToString(Key) + TEXT(".json"));
}
