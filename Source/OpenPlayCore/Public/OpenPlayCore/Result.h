#pragma once

#include "OpenPlayCore/Error.h"

#include <functional>
#include <utility>

namespace OpenPlay
{
	/** The value of an operation that has nothing to say but "done". */
	struct Nothing
	{
	};

	/** What an operation ended with: a value, or an error. */
	template <typename ValueType>
	class TResult
	{
	public:
		/** A success. */
		static TResult Ok(ValueType InValue)
		{
			TResult Result;
			Result.Stored = std::move(InValue);
			return Result;
		}

		/** A failure. */
		static TResult Fail(Error InError)
		{
			TResult Result;
			Result.Problem = std::move(InError);
			if (!Result.Problem.IsError())
			{
				Result.Problem.Kind = EErrorKind::Contract;
			}
			return Result;
		}

		/** True on success. */
		bool IsOk() const { return !Problem.IsError(); }
		explicit operator bool() const { return IsOk(); }

		/** The value; a default value when the operation failed. */
		const ValueType& GetValue() const { return Stored; }
		ValueType& GetValue() { return Stored; }

		/** The error; its kind is `None` on success. */
		const Error& GetError() const { return Problem; }

	private:
		TResult() = default;

		ValueType Stored{};
		Error Problem;
	};

	using VoidResult = TResult<Nothing>;

	/** Receives the outcome of an operation. */
	template <typename ValueType>
	using TCallback = std::function<void(const TResult<ValueType>&)>;

	using VoidCallback = TCallback<Nothing>;
}
