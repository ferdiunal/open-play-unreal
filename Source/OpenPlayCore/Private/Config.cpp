#include "OpenPlayCore/Config.h"

#include "OpenPlayCore/Ids.h"

namespace OpenPlay
{
	namespace ConfigPrivate
	{
		/** An address cut into its parts. The port keeps its colon. */
		struct Address
		{
			bool bSecure = false;
			std::string_view Authority;
			std::string_view Host;
			std::string_view Port;
			std::string_view Path;
		};

		static bool IsPort(std::string_view Text)
		{
			if (Text.size() < 2 || Text.size() > 6 || Text.front() != ':')
			{
				return false;
			}
			int Port = 0;
			for (const char Letter : Text.substr(1))
			{
				if (Letter < '0' || Letter > '9')
				{
					return false;
				}
				Port = Port * 10 + (Letter - '0');
			}
			return Port >= 1 && Port <= 65535;
		}

		static bool Split(std::string_view Raw, Address& Out)
		{
			for (const char Letter : Raw)
			{
				const unsigned char Byte = static_cast<unsigned char>(Letter);
				if (Byte < 0x21 || Byte > 0x7E || Letter == '\\' || Letter == '?' || Letter == '#' || Letter == '@')
				{
					return false;
				}
			}
			std::string_view Rest;
			if (Raw.starts_with("https://"))
			{
				Out.bSecure = true;
				Rest = Raw.substr(8);
			}
			else if (Raw.starts_with("http://"))
			{
				Rest = Raw.substr(7);
			}
			else
			{
				return false;
			}
			const std::size_t Slash = Rest.find('/');
			Out.Authority = Rest.substr(0, Slash);
			Out.Path = Slash == std::string_view::npos ? std::string_view{} : Rest.substr(Slash);
			Out.Host = Out.Authority;
			if (Out.Authority.starts_with('['))
			{
				const std::size_t Close = Out.Authority.find(']');
				if (Close == std::string_view::npos)
				{
					return false;
				}
				Out.Host = Out.Authority.substr(0, Close + 1);
				Out.Port = Out.Authority.substr(Close + 1);
			}
			else
			{
				const std::size_t Colon = Out.Authority.rfind(':');
				if (Colon != std::string_view::npos)
				{
					Out.Host = Out.Authority.substr(0, Colon);
					Out.Port = Out.Authority.substr(Colon);
				}
			}
			if (Out.Host.empty() || (!Out.Port.empty() && !IsPort(Out.Port)))
			{
				return false;
			}
			if (!Out.bSecure)
			{
				const std::string Host = LowerAscii(Out.Host);
				if (Host != "127.0.0.1" && Host != "localhost" && Host != "[::1]")
				{
					return false;
				}
			}
			while (Out.Path.ends_with('/'))
			{
				Out.Path.remove_suffix(1);
			}
			return true;
		}

		static std::string OriginOf(const Address& From)
		{
			std::string Origin = From.bSecure ? "https://" : "http://";
			Origin += LowerAscii(From.Host);
			if (!From.Port.empty())
			{
				int Port = 0;
				for (const char Letter : From.Port.substr(1))
				{
					Port = Port * 10 + (Letter - '0');
				}
				if (Port != (From.bSecure ? 443 : 80))
				{
					Origin += ":" + std::to_string(Port);
				}
			}
			return Origin;
		}
	}

	std::string NormalizeBaseUrl(std::string_view Raw)
	{
		ConfigPrivate::Address Parts;
		if (!ConfigPrivate::Split(Raw, Parts))
		{
			return {};
		}
		std::string Url = Parts.bSecure ? "https://" : "http://";
		Url += Parts.Authority;
		Url += Parts.Path;
		return Url;
	}

	std::string DeriveOrigin(std::string_view BaseUrl)
	{
		ConfigPrivate::Address Parts;
		return ConfigPrivate::Split(BaseUrl, Parts) ? ConfigPrivate::OriginOf(Parts) : std::string{};
	}

	std::string NormalizeOrigin(std::string_view Raw)
	{
		if (Raw.ends_with('/'))
		{
			Raw.remove_suffix(1);
		}
		ConfigPrivate::Address Parts;
		if (!ConfigPrivate::Split(Raw, Parts) || !Parts.Path.empty())
		{
			return {};
		}
		return ConfigPrivate::OriginOf(Parts);
	}

	std::string RealtimeUrl(std::string_view BaseUrl)
	{
		ConfigPrivate::Address Parts;
		if (!ConfigPrivate::Split(BaseUrl, Parts))
		{
			return {};
		}
		std::string Url = Parts.bSecure ? "wss://" : "ws://";
		Url += Parts.Authority;
		Url += Parts.Path;
		Url += "/v1/realtime/ws";
		return Url;
	}

	const char* RealtimeOptions::Problem() const
	{
		if (MaxPendingInputs < 1 || MaxPendingInputs > 32)
		{
			return "realtime_max_pending_inputs_out_of_range";
		}
		if (ReconnectBaseMs < 100 || ReconnectBaseMs > 10000)
		{
			return "realtime_reconnect_base_ms_out_of_range";
		}
		return "";
	}
}
