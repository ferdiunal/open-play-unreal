#pragma once

#include "OpenPlayCore/Export.h"

#include <map>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/**
	 * Keeps one record of text for each key between two runs of the game.
	 *
	 * The record holds the tokens of the player and the secret of a guest account: keep it where only this user of the
	 * device can read it, never sync it to another device and never log it. A key is made of `a-z`, `0-9` and `-` and
	 * works as a file name. All three functions are called on the thread that ticks the SDK and must not call the SDK.
	 */
	class OPENPLAYCORE_API ISecretStore
	{
	public:
		virtual ~ISecretStore();

		/** Reads a record. Returns false when there is none. */
		virtual bool Load(const std::string& Key, std::string& OutRecord) = 0;
		/** Writes a record, best so that the old one survives a crash. Returns false when it could not be written. */
		virtual bool Save(const std::string& Key, const std::string& Record) = 0;
		/** Deletes a record. Returns false when it is still there. */
		virtual bool Remove(const std::string& Key) = 0;
	};

	/** Keeps the records in memory only: the player is gone when the game ends. */
	class OPENPLAYCORE_API MemorySecretStore final : public ISecretStore
	{
	public:
		bool Load(const std::string& Key, std::string& OutRecord) override;
		bool Save(const std::string& Key, const std::string& Record) override;
		bool Remove(const std::string& Key) override;

	private:
		std::map<std::string, std::string> Records;
	};

	/** The key of a player's record: different for every API root, environment and profile. */
	OPENPLAYCORE_API std::string SecretStoreKey(std::string_view BaseUrl, std::string_view EnvironmentId, std::string_view Profile);
}
