#pragma once

#include "OpenPlayCore/Export.h"

#include <memory>

namespace OpenPlay
{
	/** Tells others whether the object that holds it still exists. Every SDK object has one. */
	class LifeToken
	{
	public:
		LifeToken()
			: Alive(std::make_shared<char>('\0'))
		{
		}
		LifeToken(const LifeToken&) = delete;
		LifeToken& operator=(const LifeToken&) = delete;

		/** Expires when the holder is destroyed. */
		std::weak_ptr<const void> Watch() const { return Alive; }

	private:
		std::shared_ptr<const char> Alive;
	};

	/** A pointer that becomes null when the object behind it is destroyed. For one thread only. */
	template <typename ObjectType>
	class TWeakObject
	{
	public:
		TWeakObject() = default;
		TWeakObject(ObjectType* InObject, const LifeToken& InLife)
			: Object(InObject)
			, Life(InLife.Watch())
		{
		}

		/** The object, or null. */
		ObjectType* Get() const { return Life.expired() ? nullptr : Object; }

	private:
		ObjectType* Object = nullptr;
		std::weak_ptr<const void> Life;
	};
}
