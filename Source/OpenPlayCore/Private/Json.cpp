#include "OpenPlayCore/Json.h"

#include <algorithm>
#include <charconv>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <unordered_set>
#include <utility>

namespace OpenPlay
{
	namespace JsonPrivate
	{
		static const std::string EmptyText;
		static const std::vector<JsonValue> NoItems;
		static const std::vector<JsonMember> NoMembers;

		/** Objects with more members than this look their names up in a set while they are read. */
		static constexpr std::size_t SmallObject = 16;

		static void AppendUtf8(std::string& Out, std::uint32_t CodePoint)
		{
			const auto Add = [&Out](std::uint32_t Byte) { Out.push_back(static_cast<char>(static_cast<unsigned char>(Byte))); };
			if (CodePoint < 0x80)
			{
				Add(CodePoint);
			}
			else if (CodePoint < 0x800)
			{
				Add(0xC0 | (CodePoint >> 6));
				Add(0x80 | (CodePoint & 0x3F));
			}
			else if (CodePoint < 0x10000)
			{
				Add(0xE0 | (CodePoint >> 12));
				Add(0x80 | ((CodePoint >> 6) & 0x3F));
				Add(0x80 | (CodePoint & 0x3F));
			}
			else
			{
				Add(0xF0 | (CodePoint >> 18));
				Add(0x80 | ((CodePoint >> 12) & 0x3F));
				Add(0x80 | ((CodePoint >> 6) & 0x3F));
				Add(0x80 | (CodePoint & 0x3F));
			}
		}

		/** Reads one document. The text is known to be correct UTF-8. */
		class Reader
		{
		public:
			explicit Reader(std::string_view InText)
				: Text(InText)
			{
			}

			EJsonProblem Document(JsonValue& Out)
			{
				SkipBlanks();
				if (!Value(Out, 0))
				{
					return Problem;
				}
				SkipBlanks();
				return Position == Text.size() ? EJsonProblem::None : EJsonProblem::Syntax;
			}

		private:
			bool Fail(EJsonProblem InProblem)
			{
				Problem = InProblem;
				return false;
			}

			bool AtEnd() const { return Position >= Text.size(); }
			char Peek() const { return Text[Position]; }

			bool Take(char Letter)
			{
				if (AtEnd() || Peek() != Letter)
				{
					return false;
				}
				++Position;
				return true;
			}

			void SkipBlanks()
			{
				while (!AtEnd() && (Peek() == ' ' || Peek() == '\n' || Peek() == '\r' || Peek() == '\t'))
				{
					++Position;
				}
			}

			bool Value(JsonValue& Out, int Depth)
			{
				if (++ValueCount > JsonMaxValues)
				{
					return Fail(EJsonProblem::TooManyValues);
				}
				if (Depth > JsonMaxDepth)
				{
					return Fail(EJsonProblem::TooDeep);
				}
				if (AtEnd())
				{
					return Fail(EJsonProblem::Syntax);
				}
				switch (Peek())
				{
				case '{':
					return Object(Out, Depth);
				case '[':
					return Array(Out, Depth);
				case '"':
				{
					std::string Read;
					if (!String(Read))
					{
						return false;
					}
					Out = JsonValue(std::move(Read));
					return true;
				}
				case 't':
					Out = JsonValue(true);
					return Word("true");
				case 'f':
					Out = JsonValue(false);
					return Word("false");
				case 'n':
					Out = JsonValue();
					return Word("null");
				default:
					return Number(Out);
				}
			}

			bool Word(std::string_view Expected)
			{
				if (Text.substr(Position, Expected.size()) != Expected)
				{
					return Fail(EJsonProblem::Syntax);
				}
				Position += Expected.size();
				return true;
			}

			bool Object(JsonValue& Out, int Depth)
			{
				++Position;
				Out = JsonValue::MakeObject();
				std::unordered_set<std::string> Seen;
				SkipBlanks();
				if (Take('}'))
				{
					return true;
				}
				while (true)
				{
					SkipBlanks();
					if (AtEnd() || Peek() != '"')
					{
						return Fail(EJsonProblem::Syntax);
					}
					std::string Name;
					if (!String(Name))
					{
						return false;
					}
					const std::size_t Count = Out.Members().size();
					bool bDuplicate = false;
					if (Count < SmallObject)
					{
						bDuplicate = Out.Has(Name);
					}
					else
					{
						if (Seen.empty())
						{
							for (const JsonMember& Member : Out.Members())
							{
								Seen.insert(Member.Name);
							}
						}
						bDuplicate = !Seen.insert(Name).second;
					}
					if (bDuplicate)
					{
						return Fail(EJsonProblem::DuplicateKey);
					}
					SkipBlanks();
					if (!Take(':'))
					{
						return Fail(EJsonProblem::Syntax);
					}
					SkipBlanks();
					JsonValue Item;
					if (!Value(Item, Depth + 1))
					{
						return false;
					}
					Out.AppendMember(std::move(Name), std::move(Item));
					SkipBlanks();
					if (Take('}'))
					{
						return true;
					}
					if (!Take(','))
					{
						return Fail(EJsonProblem::Syntax);
					}
				}
			}

			bool Array(JsonValue& Out, int Depth)
			{
				++Position;
				Out = JsonValue::MakeArray();
				SkipBlanks();
				if (Take(']'))
				{
					return true;
				}
				while (true)
				{
					SkipBlanks();
					JsonValue Item;
					if (!Value(Item, Depth + 1))
					{
						return false;
					}
					Out.Push(std::move(Item));
					SkipBlanks();
					if (Take(']'))
					{
						return true;
					}
					if (!Take(','))
					{
						return Fail(EJsonProblem::Syntax);
					}
				}
			}

			std::size_t SkipDigits()
			{
				const std::size_t Start = Position;
				while (!AtEnd() && Peek() >= '0' && Peek() <= '9')
				{
					++Position;
				}
				return Position - Start;
			}

			bool Number(JsonValue& Out)
			{
				const std::size_t Start = Position;
				Take('-');
				if (!Take('0') && SkipDigits() == 0)
				{
					return Fail(EJsonProblem::Syntax);
				}
				bool bFraction = false;
				if (Take('.'))
				{
					bFraction = true;
					if (SkipDigits() == 0)
					{
						return Fail(EJsonProblem::Syntax);
					}
				}
				if (Take('e') || Take('E'))
				{
					bFraction = true;
					if (!Take('+'))
					{
						Take('-');
					}
					const std::size_t ExponentStart = Position;
					const std::size_t DigitCount = SkipDigits();
					if (DigitCount == 0)
					{
						return Fail(EJsonProblem::Syntax);
					}
					int Exponent = 0;
					if (DigitCount <= 6)
					{
						std::from_chars(Text.data() + ExponentStart, Text.data() + Position, Exponent);
					}
					if (DigitCount > 6 || Exponent > 308)
					{
						return Fail(EJsonProblem::NumberOutOfRange);
					}
				}
				const std::string_view Token = Text.substr(Start, Position - Start);
				if (Token.size() > 1024)
				{
					return Fail(EJsonProblem::NumberOutOfRange);
				}
				if (bFraction)
				{
					return Fraction(Token, Out);
				}
				std::int64_t Whole = 0;
				if (std::from_chars(Token.data(), Token.data() + Token.size(), Whole).ec != std::errc{})
				{
					return Fail(EJsonProblem::NumberOutOfRange);
				}
				Out = JsonValue(Whole);
				return true;
			}

			bool Fraction(std::string_view Token, JsonValue& Out)
			{
				// `strtod` reads the decimal point of the C locale, which the game may have changed.
				std::string Local(Token);
				const std::lconv* const Locale = std::localeconv();
				const std::size_t Point = Local.find('.');
				if (Point != std::string::npos && Locale != nullptr && Locale->decimal_point != nullptr && *Locale->decimal_point != '\0')
				{
					Local.replace(Point, 1, Locale->decimal_point);
				}
				const double Read = std::strtod(Local.c_str(), nullptr);
				if (!std::isfinite(Read))
				{
					return Fail(EJsonProblem::NumberOutOfRange);
				}
				Out = JsonValue::MakeDouble(Read);
				return true;
			}

			bool Hex4(std::uint32_t& Out)
			{
				if (Text.size() - Position < 4)
				{
					return Fail(EJsonProblem::Syntax);
				}
				Out = 0;
				for (int Count = 0; Count < 4; ++Count)
				{
					const char Letter = Text[Position++];
					std::uint32_t Digit = 0;
					if (Letter >= '0' && Letter <= '9')
					{
						Digit = static_cast<std::uint32_t>(Letter - '0');
					}
					else if (Letter >= 'a' && Letter <= 'f')
					{
						Digit = static_cast<std::uint32_t>(Letter - 'a' + 10);
					}
					else if (Letter >= 'A' && Letter <= 'F')
					{
						Digit = static_cast<std::uint32_t>(Letter - 'A' + 10);
					}
					else
					{
						return Fail(EJsonProblem::Syntax);
					}
					Out = (Out << 4) | Digit;
				}
				return true;
			}

			bool Escape(std::string& Out)
			{
				if (AtEnd())
				{
					return Fail(EJsonProblem::Syntax);
				}
				const char Letter = Text[Position++];
				switch (Letter)
				{
				case '"':
				case '\\':
				case '/':
					Out.push_back(Letter);
					return true;
				case 'b':
					Out.push_back('\b');
					return true;
				case 'f':
					Out.push_back('\f');
					return true;
				case 'n':
					Out.push_back('\n');
					return true;
				case 'r':
					Out.push_back('\r');
					return true;
				case 't':
					Out.push_back('\t');
					return true;
				case 'u':
					break;
				default:
					return Fail(EJsonProblem::Syntax);
				}
				std::uint32_t CodePoint = 0;
				if (!Hex4(CodePoint))
				{
					return false;
				}
				if (CodePoint >= 0xD800 && CodePoint <= 0xDBFF)
				{
					std::uint32_t Low = 0;
					if (!Take('\\') || !Take('u'))
					{
						return Fail(EJsonProblem::Syntax);
					}
					if (!Hex4(Low))
					{
						return false;
					}
					if (Low < 0xDC00 || Low > 0xDFFF)
					{
						return Fail(EJsonProblem::Syntax);
					}
					CodePoint = 0x10000 + ((CodePoint - 0xD800) << 10) + (Low - 0xDC00);
				}
				else if (CodePoint == 0 || (CodePoint >= 0xDC00 && CodePoint <= 0xDFFF))
				{
					return Fail(EJsonProblem::Syntax);
				}
				AppendUtf8(Out, CodePoint);
				return true;
			}

			bool String(std::string& Out)
			{
				++Position;
				std::size_t RunStart = Position;
				while (!AtEnd())
				{
					const char Letter = Peek();
					if (Letter == '"')
					{
						Out.append(Text.substr(RunStart, Position - RunStart));
						++Position;
						return true;
					}
					if (static_cast<unsigned char>(Letter) < 0x20)
					{
						return Fail(EJsonProblem::Syntax);
					}
					if (Letter == '\\')
					{
						Out.append(Text.substr(RunStart, Position - RunStart));
						++Position;
						if (!Escape(Out))
						{
							return false;
						}
						RunStart = Position;
						continue;
					}
					++Position;
				}
				return Fail(EJsonProblem::Syntax);
			}

			std::string_view Text;
			std::size_t Position = 0;
			int ValueCount = 0;
			EJsonProblem Problem = EJsonProblem::Syntax;
		};

		/** Writes one document. */
		class Writer
		{
		public:
			Writer(std::string& InOut, bool bInSorted)
				: Out(InOut)
				, bSorted(bInSorted)
			{
			}

			EJsonProblem Value(const JsonValue& From, int Depth)
			{
				if (++ValueCount > JsonMaxValues)
				{
					return EJsonProblem::TooManyValues;
				}
				if (Depth > JsonMaxDepth)
				{
					return EJsonProblem::TooDeep;
				}
				switch (From.Type())
				{
				case EJsonType::Null:
					Out += "null";
					return EJsonProblem::None;
				case EJsonType::Bool:
					Out += From.AsBool() ? "true" : "false";
					return EJsonProblem::None;
				case EJsonType::Int:
					Out += Int64ToText(From.AsInt());
					return EJsonProblem::None;
				case EJsonType::Double:
					return EJsonProblem::FractionNotAllowed;
				case EJsonType::String:
					return Quote(From.AsString());
				case EJsonType::Array:
					return Array(From.Items(), Depth);
				case EJsonType::Object:
					return Object(From.Members(), Depth);
				}
				return EJsonProblem::Syntax;
			}

		private:
			EJsonProblem Array(const std::vector<JsonValue>& Items, int Depth)
			{
				Out.push_back('[');
				bool bFirst = true;
				for (const JsonValue& Item : Items)
				{
					if (!bFirst)
					{
						Out.push_back(',');
					}
					bFirst = false;
					const EJsonProblem Problem = Value(Item, Depth + 1);
					if (Problem != EJsonProblem::None)
					{
						return Problem;
					}
				}
				Out.push_back(']');
				return EJsonProblem::None;
			}

			EJsonProblem Object(const std::vector<JsonMember>& Members, int Depth)
			{
				std::vector<const JsonMember*> Order;
				Order.reserve(Members.size());
				for (const JsonMember& Member : Members)
				{
					Order.push_back(&Member);
				}
				if (bSorted)
				{
					std::sort(Order.begin(), Order.end(), [](const JsonMember* Left, const JsonMember* Right) { return Left->Name < Right->Name; });
				}
				Out.push_back('{');
				bool bFirst = true;
				for (const JsonMember* const Member : Order)
				{
					if (!bFirst)
					{
						Out.push_back(',');
					}
					bFirst = false;
					EJsonProblem Problem = Quote(Member->Name);
					if (Problem != EJsonProblem::None)
					{
						return Problem;
					}
					Out.push_back(':');
					Problem = Value(Member->Value, Depth + 1);
					if (Problem != EJsonProblem::None)
					{
						return Problem;
					}
				}
				Out.push_back('}');
				return EJsonProblem::None;
			}

			EJsonProblem Quote(const std::string& Text)
			{
				static const char* const Digits = "0123456789abcdef";
				if (!IsValidUtf8(Text) || Text.find('\0') != std::string::npos)
				{
					return EJsonProblem::InvalidUtf8;
				}
				Out.push_back('"');
				for (const char Letter : Text)
				{
					switch (Letter)
					{
					case '"':
						Out += "\\\"";
						break;
					case '\\':
						Out += "\\\\";
						break;
					case '\b':
						Out += "\\b";
						break;
					case '\f':
						Out += "\\f";
						break;
					case '\n':
						Out += "\\n";
						break;
					case '\r':
						Out += "\\r";
						break;
					case '\t':
						Out += "\\t";
						break;
					default:
					{
						const unsigned char Byte = static_cast<unsigned char>(Letter);
						if (Byte < 0x20 || Byte == 0x7F)
						{
							Out += "\\u00";
							Out.push_back(Digits[Byte >> 4]);
							Out.push_back(Digits[Byte & 0x0F]);
						}
						else
						{
							Out.push_back(Letter);
						}
					}
					}
				}
				Out.push_back('"');
				return EJsonProblem::None;
			}

			std::string& Out;
			bool bSorted = false;
			int ValueCount = 0;
		};

		static bool ToInt64(JsonValue& Value)
		{
			if (Value.IsNull() || Value.IsInt())
			{
				return true;
			}
			if (Value.IsString())
			{
				std::int64_t Number = 0;
				if (!Int64FromText(Value.AsString(), Number))
				{
					return false;
				}
				Value = JsonValue(Number);
				return true;
			}
			if (Value.IsArray())
			{
				JsonValue Converted = JsonValue::MakeArray();
				for (JsonValue Item : Value.Items())
				{
					if (!ToInt64(Item))
					{
						return false;
					}
					Converted.Push(std::move(Item));
				}
				Value = std::move(Converted);
				return true;
			}
			return false;
		}
	}

	JsonValue::JsonValue() = default;
	JsonValue::JsonValue(const JsonValue& Other) = default;
	JsonValue::JsonValue(JsonValue&& Other) noexcept = default;
	JsonValue& JsonValue::operator=(const JsonValue& Other) = default;
	JsonValue& JsonValue::operator=(JsonValue&& Other) noexcept = default;
	JsonValue::~JsonValue() = default;

	JsonValue::JsonValue(std::nullptr_t) {}

	JsonValue::JsonValue(std::string InText)
		: Data(std::move(InText))
	{
	}

	JsonValue::JsonValue(std::string_view InText)
		: Data(std::string(InText))
	{
	}

	JsonValue::JsonValue(const char* InText)
		: Data(std::string(InText))
	{
	}

	JsonValue::JsonValue(IntTag, std::int64_t InNumber)
		: Data(InNumber)
	{
	}

	JsonValue::JsonValue(BoolTag, bool bInValue)
		: Data(bInValue)
	{
	}

	JsonValue JsonValue::MakeDouble(double InNumber)
	{
		JsonValue Value;
		Value.Data = InNumber;
		return Value;
	}

	JsonValue JsonValue::MakeArray(std::initializer_list<JsonValue> InItems)
	{
		JsonValue Value;
		Value.Data = std::vector<JsonValue>(InItems);
		return Value;
	}

	JsonValue JsonValue::MakeArray(const std::vector<std::string>& InItems)
	{
		JsonValue Value = MakeArray();
		for (const std::string& Item : InItems)
		{
			Value.Push(JsonValue(Item));
		}
		return Value;
	}

	JsonValue JsonValue::MakeObject(std::initializer_list<JsonMember> InMembers)
	{
		JsonValue Value;
		Value.Data = std::vector<JsonMember>(InMembers);
		return Value;
	}

	EJsonType JsonValue::Type() const
	{
		return static_cast<EJsonType>(Data.index());
	}

	bool JsonValue::AsBool(bool bFallback) const
	{
		const bool* const Found = std::get_if<bool>(&Data);
		return Found != nullptr ? *Found : bFallback;
	}

	std::int64_t JsonValue::AsInt(std::int64_t Fallback) const
	{
		const std::int64_t* const Found = std::get_if<std::int64_t>(&Data);
		return Found != nullptr ? *Found : Fallback;
	}

	double JsonValue::AsDouble(double Fallback) const
	{
		if (const double* const Found = std::get_if<double>(&Data))
		{
			return *Found;
		}
		const std::int64_t* const Whole = std::get_if<std::int64_t>(&Data);
		return Whole != nullptr ? static_cast<double>(*Whole) : Fallback;
	}

	const std::string& JsonValue::AsString() const
	{
		const std::string* const Found = std::get_if<std::string>(&Data);
		return Found != nullptr ? *Found : JsonPrivate::EmptyText;
	}

	const std::vector<JsonValue>& JsonValue::Items() const
	{
		const std::vector<JsonValue>* const Found = std::get_if<std::vector<JsonValue>>(&Data);
		return Found != nullptr ? *Found : JsonPrivate::NoItems;
	}

	const std::vector<JsonMember>& JsonValue::Members() const
	{
		const std::vector<JsonMember>* const Found = std::get_if<std::vector<JsonMember>>(&Data);
		return Found != nullptr ? *Found : JsonPrivate::NoMembers;
	}

	const JsonValue* JsonValue::Find(std::string_view Name) const
	{
		for (const JsonMember& Member : Members())
		{
			if (Member.Name == Name)
			{
				return &Member.Value;
			}
		}
		return nullptr;
	}

	const JsonValue& JsonValue::At(std::string_view Name) const
	{
		static const JsonValue Null;
		const JsonValue* const Found = Find(Name);
		return Found != nullptr ? *Found : Null;
	}

	JsonValue& JsonValue::Set(std::string_view Name, JsonValue InValue)
	{
		if (!IsObject())
		{
			Data = std::vector<JsonMember>();
		}
		std::vector<JsonMember>& List = *std::get_if<std::vector<JsonMember>>(&Data);
		for (JsonMember& Member : List)
		{
			if (Member.Name == Name)
			{
				Member.Value = std::move(InValue);
				return *this;
			}
		}
		List.push_back(JsonMember{std::string(Name), std::move(InValue)});
		return *this;
	}

	bool JsonValue::Remove(std::string_view Name)
	{
		std::vector<JsonMember>* const List = std::get_if<std::vector<JsonMember>>(&Data);
		if (List == nullptr)
		{
			return false;
		}
		return std::erase_if(*List, [Name](const JsonMember& Member) { return Member.Name == Name; }) > 0;
	}

	JsonValue& JsonValue::Push(JsonValue InValue)
	{
		if (!IsArray())
		{
			Data = std::vector<JsonValue>();
		}
		std::get_if<std::vector<JsonValue>>(&Data)->push_back(std::move(InValue));
		return *this;
	}

	void JsonValue::AppendMember(std::string InName, JsonValue InValue)
	{
		if (!IsObject())
		{
			Data = std::vector<JsonMember>();
		}
		std::get_if<std::vector<JsonMember>>(&Data)->push_back(JsonMember{std::move(InName), std::move(InValue)});
	}

	bool operator==(const JsonMember& Left, const JsonMember& Right)
	{
		return Left.Name == Right.Name && Left.Value == Right.Value;
	}

	bool operator==(const JsonValue& Left, const JsonValue& Right)
	{
		if (Left.Type() != Right.Type())
		{
			return false;
		}
		if (!Left.IsObject())
		{
			return Left.Data == Right.Data;
		}
		// The order of the members says nothing about whether two objects are the same.
		if (Left.Members().size() != Right.Members().size())
		{
			return false;
		}
		for (const JsonMember& Member : Left.Members())
		{
			const JsonValue* const Other = Right.Find(Member.Name);
			if (Other == nullptr || !(Member.Value == *Other))
			{
				return false;
			}
		}
		return true;
	}

	EJsonProblem ParseJson(std::string_view Text, JsonValue& OutValue, std::size_t MaxBytes)
	{
		OutValue = JsonValue();
		if (Text.size() > MaxBytes)
		{
			return EJsonProblem::TooLarge;
		}
		if (!IsValidUtf8(Text))
		{
			return EJsonProblem::InvalidUtf8;
		}
		JsonValue Read;
		const EJsonProblem Problem = JsonPrivate::Reader(Text).Document(Read);
		if (Problem == EJsonProblem::None)
		{
			OutValue = std::move(Read);
		}
		return Problem;
	}

	EJsonProblem WriteJson(const JsonValue& Value, std::string& OutText, bool bSorted)
	{
		OutText.clear();
		const EJsonProblem Problem = JsonPrivate::Writer(OutText, bSorted).Value(Value, 0);
		if (Problem != EJsonProblem::None)
		{
			OutText.clear();
		}
		return Problem;
	}

	bool IsValidUtf8(std::string_view Text)
	{
		std::size_t Index = 0;
		while (Index < Text.size())
		{
			const unsigned char First = static_cast<unsigned char>(Text[Index]);
			if (First < 0x80)
			{
				++Index;
				continue;
			}
			std::size_t Extra = 0;
			std::uint32_t CodePoint = 0;
			std::uint32_t Smallest = 0;
			if (First >= 0xC2 && First <= 0xDF)
			{
				Extra = 1;
				CodePoint = First & 0x1Fu;
				Smallest = 0x80;
			}
			else if (First >= 0xE0 && First <= 0xEF)
			{
				Extra = 2;
				CodePoint = First & 0x0Fu;
				Smallest = 0x800;
			}
			else if (First >= 0xF0 && First <= 0xF4)
			{
				Extra = 3;
				CodePoint = First & 0x07u;
				Smallest = 0x10000;
			}
			else
			{
				return false;
			}
			if (Text.size() - Index <= Extra)
			{
				return false;
			}
			for (std::size_t Part = 1; Part <= Extra; ++Part)
			{
				const unsigned char Next = static_cast<unsigned char>(Text[Index + Part]);
				if ((Next & 0xC0) != 0x80)
				{
					return false;
				}
				CodePoint = (CodePoint << 6) | (Next & 0x3Fu);
			}
			if (CodePoint < Smallest || CodePoint > 0x10FFFF || (CodePoint >= 0xD800 && CodePoint <= 0xDFFF))
			{
				return false;
			}
			Index += Extra + 1;
		}
		return true;
	}

	std::string Int64ToText(std::int64_t Number)
	{
		return std::to_string(Number);
	}

	bool Int64FromText(std::string_view Text, std::int64_t& OutNumber)
	{
		OutNumber = 0;
		std::string_view Digits = Text;
		if (Digits.starts_with('-'))
		{
			Digits.remove_prefix(1);
		}
		if (Digits.empty() || Digits.size() > 19)
		{
			return false;
		}
		for (const char Letter : Digits)
		{
			if (Letter < '0' || Letter > '9')
			{
				return false;
			}
		}
		if (Digits.front() == '0' && Text.size() > 1)
		{
			return false;
		}
		std::int64_t Number = 0;
		if (std::from_chars(Text.data(), Text.data() + Text.size(), Number).ec != std::errc{})
		{
			return false;
		}
		OutNumber = Number;
		return true;
	}

	namespace JsonPrivate
	{
		static bool Convert(const JsonValue& From, const std::vector<std::string>& Names, JsonValue& Out, int Depth)
		{
			if (Depth > JsonMaxDepth)
			{
				return false;
			}
			if (From.IsObject())
			{
				Out = JsonValue::MakeObject();
				for (const JsonMember& Member : From.Members())
				{
					JsonValue Item;
					if (std::find(Names.begin(), Names.end(), Member.Name) != Names.end())
					{
						Item = Member.Value;
						if (!ToInt64(Item))
						{
							return false;
						}
					}
					else if (!Convert(Member.Value, Names, Item, Depth + 1))
					{
						return false;
					}
					Out.AppendMember(Member.Name, std::move(Item));
				}
				return true;
			}
			if (From.IsArray())
			{
				Out = JsonValue::MakeArray();
				for (const JsonValue& Element : From.Items())
				{
					JsonValue Item;
					if (!Convert(Element, Names, Item, Depth + 1))
					{
						return false;
					}
					Out.Push(std::move(Item));
				}
				return true;
			}
			Out = From;
			return true;
		}
	}

	bool ConvertInt64Members(JsonValue& Value, const std::vector<std::string>& Names)
	{
		JsonValue Converted;
		if (!JsonPrivate::Convert(Value, Names, Converted, 0))
		{
			return false;
		}
		Value = std::move(Converted);
		return true;
	}
}
