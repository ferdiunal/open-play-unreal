#pragma once

#include "OpenPlayCore/Export.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace OpenPlay
{
	/** What a JSON value holds. */
	enum class EJsonType : std::uint8_t
	{
		Null,
		Bool,
		/** A signed 64-bit whole number, kept exactly. */
		Int,
		/** A number with a fraction or an exponent. It can be read but never sent. */
		Double,
		String,
		Array,
		Object,
	};

	struct JsonMember;

	/** A JSON value. Texts are UTF-8; an object keeps the order of its members. */
	class OPENPLAYCORE_API JsonValue
	{
	public:
		JsonValue();
		JsonValue(const JsonValue& Other);
		JsonValue(JsonValue&& Other) noexcept;
		JsonValue& operator=(const JsonValue& Other);
		JsonValue& operator=(JsonValue&& Other) noexcept;
		~JsonValue();

		JsonValue(std::nullptr_t);
		JsonValue(std::string InText);
		JsonValue(std::string_view InText);
		JsonValue(const char* InText);

		template <typename NumberType>
			requires(std::integral<NumberType> && !std::same_as<NumberType, bool> && (std::signed_integral<NumberType> || sizeof(NumberType) < 8))
		JsonValue(NumberType InNumber)
			: JsonValue(IntTag{}, static_cast<std::int64_t>(InNumber))
		{
		}

		template <typename BoolType>
			requires(std::same_as<BoolType, bool>)
		JsonValue(BoolType bInValue)
			: JsonValue(BoolTag{}, bInValue)
		{
		}

		/** A number with a fraction. */
		static JsonValue MakeDouble(double InNumber);
		/** An array, empty or with the given items. */
		static JsonValue MakeArray(std::initializer_list<JsonValue> InItems = {});
		/** An array of texts. */
		static JsonValue MakeArray(const std::vector<std::string>& InItems);
		/** An object, empty or with the given members. */
		static JsonValue MakeObject(std::initializer_list<JsonMember> InMembers = {});

		EJsonType Type() const;
		bool IsNull() const { return Type() == EJsonType::Null; }
		bool IsBool() const { return Type() == EJsonType::Bool; }
		bool IsInt() const { return Type() == EJsonType::Int; }
		bool IsDouble() const { return Type() == EJsonType::Double; }
		bool IsString() const { return Type() == EJsonType::String; }
		bool IsArray() const { return Type() == EJsonType::Array; }
		bool IsObject() const { return Type() == EJsonType::Object; }

		/** The value, or the fallback when it is something else. */
		bool AsBool(bool bFallback = false) const;
		std::int64_t AsInt(std::int64_t Fallback = 0) const;
		/** A whole number is converted as well. */
		double AsDouble(double Fallback = 0.0) const;
		/** The text, or an empty text when the value is something else. */
		const std::string& AsString() const;
		/** The items of an array, or nothing. */
		const std::vector<JsonValue>& Items() const;
		/** The members of an object, or nothing. */
		const std::vector<JsonMember>& Members() const;

		/** The member with this name, or null. */
		const JsonValue* Find(std::string_view Name) const;
		/** The member with this name, or a null value. */
		const JsonValue& At(std::string_view Name) const;
		bool Has(std::string_view Name) const { return Find(Name) != nullptr; }

		/** Sets a member. A value that is not an object becomes one. */
		JsonValue& Set(std::string_view Name, JsonValue InValue);
		/** Removes a member; returns whether it was there. */
		bool Remove(std::string_view Name);
		/** Appends an item. A value that is not an array becomes one. */
		JsonValue& Push(JsonValue InValue);
		/** Appends a member without looking for the name first; for parsers that checked it. */
		void AppendMember(std::string InName, JsonValue InValue);

		friend OPENPLAYCORE_API bool operator==(const JsonValue& Left, const JsonValue& Right);

	private:
		struct IntTag
		{
		};
		struct BoolTag
		{
		};
		JsonValue(IntTag, std::int64_t InNumber);
		JsonValue(BoolTag, bool bInValue);

		std::variant<std::monostate, bool, std::int64_t, double, std::string, std::vector<JsonValue>, std::vector<JsonMember>> Data;
	};

	/** One member of a JSON object. */
	struct OPENPLAYCORE_API JsonMember
	{
		std::string Name;
		JsonValue Value;

		friend OPENPLAYCORE_API bool operator==(const JsonMember& Left, const JsonMember& Right);
	};

	/** Why a text is not a JSON document the SDK accepts. */
	enum class EJsonProblem : std::uint8_t
	{
		None,
		TooLarge,
		TooDeep,
		TooManyValues,
		InvalidUtf8,
		Syntax,
		DuplicateKey,
		NumberOutOfRange,
		/** Only when writing: the wire never carries a number with a fraction. */
		FractionNotAllowed,
	};

	/** Limits of the JSON reader. */
	inline constexpr std::size_t JsonDefaultMaxBytes = 2097152;
	inline constexpr int JsonMaxDepth = 96;
	inline constexpr int JsonMaxValues = 200000;

	/**
	 * Reads one JSON document.
	 *
	 * Whole numbers are kept exactly and must fit 64 bits, the text must be correct UTF-8, and an object with the
	 * same name twice is refused.
	 */
	OPENPLAYCORE_API EJsonProblem ParseJson(std::string_view Text, JsonValue& OutValue, std::size_t MaxBytes = JsonDefaultMaxBytes);

	/** Writes a value as JSON without spaces, with sorted member names when asked. */
	OPENPLAYCORE_API EJsonProblem WriteJson(const JsonValue& Value, std::string& OutText, bool bSorted = false);

	/** True for correct UTF-8: no overlong forms, no surrogates, nothing above U+10FFFF. */
	OPENPLAYCORE_API bool IsValidUtf8(std::string_view Text);

	/** The usual decimal text of a 64-bit number, as plugin messages carry it. */
	OPENPLAYCORE_API std::string Int64ToText(std::int64_t Number);

	/** Reads that text back. Only the one correct form is accepted: no plus sign, no zeros in front, no `-0`. */
	OPENPLAYCORE_API bool Int64FromText(std::string_view Text, std::int64_t& OutNumber);

	/**
	 * Turns the 64-bit fields of an answer from text into numbers.
	 *
	 * A member whose name is listed must hold such a text, a whole number, null, or an array of those; anything else
	 * makes the call fail. All other members stay as they are. Nested objects are searched as well.
	 */
	OPENPLAYCORE_API bool ConvertInt64Members(JsonValue& Value, const std::vector<std::string>& Names);
}
