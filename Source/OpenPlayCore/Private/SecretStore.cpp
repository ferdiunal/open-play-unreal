#include "OpenPlayCore/SecretStore.h"

#include "OpenPlayCore/Ids.h"
#include "OpenPlayCore/Sha256.h"

namespace OpenPlay
{
	ISecretStore::~ISecretStore() = default;

	bool MemorySecretStore::Load(const std::string& Key, std::string& OutRecord)
	{
		const auto Found = Records.find(Key);
		if (Found == Records.end())
		{
			return false;
		}
		OutRecord = Found->second;
		return true;
	}

	bool MemorySecretStore::Save(const std::string& Key, const std::string& Record)
	{
		Records[Key] = Record;
		return true;
	}

	bool MemorySecretStore::Remove(const std::string& Key)
	{
		Records.erase(Key);
		return true;
	}

	std::string SecretStoreKey(std::string_view BaseUrl, std::string_view EnvironmentId, std::string_view Profile)
	{
		std::string Identity(BaseUrl);
		Identity += "|" + LowerAscii(EnvironmentId) + "|";
		Identity += Profile;
		const Sha256Digest Digest = Sha256::Of(Identity);
		return "session-" + ToHex(Digest.data(), 12);
	}
}
