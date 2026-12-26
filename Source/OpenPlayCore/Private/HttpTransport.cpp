#include "OpenPlayCore/HttpTransport.h"

#include "OpenPlayCore/Ids.h"

namespace OpenPlay
{
	const char* ToString(EHttpMethod Method)
	{
		return Method == EHttpMethod::Get ? "GET" : "POST";
	}

	std::string_view HttpResponse::FindHeader(std::string_view Name) const
	{
		const std::string Wanted = LowerAscii(Name);
		for (const HttpHeader& Header : Headers)
		{
			if (LowerAscii(Header.Name) == Wanted)
			{
				return Header.Value;
			}
		}
		return {};
	}

	bool HttpResponse::HasHeader(std::string_view Name) const
	{
		const std::string Wanted = LowerAscii(Name);
		for (const HttpHeader& Header : Headers)
		{
			if (LowerAscii(Header.Name) == Wanted)
			{
				return true;
			}
		}
		return false;
	}

	IHttpTransport::~IHttpTransport() = default;

	void IHttpTransport::Poll() {}
}
