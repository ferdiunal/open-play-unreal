#include "OpenPlayHttpTransport.h"

#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "OpenPlayConvert.h"
#include "Serialization/Archive.h"

namespace
{
	/** Collects a body on the thread of the HTTP module and stops the request when it gets too large. */
	class FBoundedBody final : public FArchive
	{
	public:
		explicit FBoundedBody(int64 InMaxBytes)
			: MaxBytes(InMaxBytes)
		{
			SetIsSaving(true);
		}

		virtual void Serialize(void* Data, int64 Length) override
		{
			if (bTooLarge || Length <= 0)
			{
				return;
			}
			if (static_cast<int64>(Bytes.size()) + Length > MaxBytes)
			{
				bTooLarge = true;
				SetError();
				return;
			}
			Bytes.append(static_cast<const char*>(Data), static_cast<std::size_t>(Length));
		}

		virtual FString GetArchiveName() const override { return TEXT("OpenPlayBody"); }

		std::string Bytes;
		bool bTooLarge = false;

	private:
		int64 MaxBytes;
	};

	/** Scheme, host and port of an address. */
	FString RootOf(const FString& Url)
	{
		const int32 Scheme = Url.Find(TEXT("://"));
		if (Scheme == INDEX_NONE)
		{
			return FString();
		}
		int32 End = Scheme + 3;
		while (End < Url.Len() && Url[End] != TEXT('/') && Url[End] != TEXT('?') && Url[End] != TEXT('#'))
		{
			++End;
		}
		return Url.Left(End).ToLower();
	}
}

struct FOpenPlayHttpTransport::FActiveRequest
{
	FHttpRequestPtr Request;
	TSharedPtr<FBoundedBody> Body;
	FString Root;
	ResponseCallback OnResponse;
};

FOpenPlayHttpTransport::FOpenPlayHttpTransport()
	: Self(std::make_shared<FOpenPlayHttpTransport*>(this))
{
}

FOpenPlayHttpTransport::~FOpenPlayHttpTransport()
{
	Self.reset();
	for (const TPair<uint64, TSharedPtr<FActiveRequest>>& Each : Requests)
	{
		Each.Value->Request->OnProcessRequestComplete().Unbind();
		Each.Value->Request->CancelRequest();
	}
}

std::uint64_t FOpenPlayHttpTransport::Send(OpenPlay::HttpRequest Request, ResponseCallback OnResponse)
{
	const uint64 Handle = ++LastHandle;
	const TSharedPtr<FActiveRequest> Active = MakeShared<FActiveRequest>();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Engine = FHttpModule::Get().CreateRequest();
	const TSharedRef<FBoundedBody> Body = MakeShared<FBoundedBody>(static_cast<int64>(Request.MaxResponseBytes));
	const FString Url = OpenPlay::Engine::ToString(Request.Url);

	Active->Request = Engine;
	Active->Body = Body;
	Active->Root = RootOf(Url);
	Active->OnResponse = std::move(OnResponse);
	Requests.Add(Handle, Active);

	Engine->SetURL(Url);
	Engine->SetVerb(Request.Method == OpenPlay::EHttpMethod::Post ? TEXT("POST") : TEXT("GET"));
	for (const OpenPlay::HttpHeader& Header : Request.Headers)
	{
		Engine->SetHeader(OpenPlay::Engine::ToString(Header.Name), OpenPlay::Engine::ToString(Header.Value));
	}
	if (!Request.Body.empty())
	{
		TArray<uint8> Content;
		Content.Append(reinterpret_cast<const uint8*>(Request.Body.data()), static_cast<int32>(Request.Body.size()));
		Engine->SetContent(MoveTemp(Content));
	}
	Engine->SetTimeout(static_cast<float>(Request.TimeoutMs) / 1000.0f);
	Engine->SetResponseBodyReceiveStream(Body);
	Engine->OnProcessRequestComplete().BindLambda(
		[Weak = std::weak_ptr<FOpenPlayHttpTransport*>(Self), Handle](FHttpRequestPtr Done, FHttpResponsePtr Response, bool bConnected)
		{
			if (const std::shared_ptr<FOpenPlayHttpTransport*> Alive = Weak.lock())
			{
				(*Alive)->Finish(Handle, Done, Response, bConnected);
			}
		});
	if (!Engine->ProcessRequest())
	{
		Finish(Handle, Engine, nullptr, false);
	}
	return Handle;
}

void FOpenPlayHttpTransport::Cancel(std::uint64_t Handle)
{
	TSharedPtr<FActiveRequest> Active;
	if (Requests.RemoveAndCopyValue(static_cast<uint64>(Handle), Active))
	{
		Active->Request->OnProcessRequestComplete().Unbind();
		Active->Request->CancelRequest();
	}
}

void FOpenPlayHttpTransport::Finish(uint64 Handle, FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
	TSharedPtr<FActiveRequest> Active;
	if (!Requests.RemoveAndCopyValue(Handle, Active))
	{
		return;
	}
	OpenPlay::HttpResponse Answer;
	if (Active->Body->bTooLarge)
	{
		Answer.Failure = OpenPlay::EHttpFailure::TooLarge;
	}
	else if (!bConnected || !Response.IsValid() || Response->GetResponseCode() <= 0)
	{
		const bool bTimedOut = Request.IsValid() && Request->GetFailureReason() == EHttpFailureReason::TimedOut;
		Answer.Failure = bTimedOut ? OpenPlay::EHttpFailure::Timeout : OpenPlay::EHttpFailure::Network;
	}
	else if (const FString Root = RootOf(Response->GetEffectiveURL()); !Root.IsEmpty() && Root != Active->Root)
	{
		// The engine may follow a redirect by itself. An answer from another server is not one of Open Play.
		Answer.Failure = OpenPlay::EHttpFailure::Network;
	}
	else
	{
		Answer.Status = Response->GetResponseCode();
		for (const FString& Line : Response->GetAllHeaders())
		{
			FString Name;
			FString Value;
			if (Line.Split(TEXT(":"), &Name, &Value))
			{
				Answer.Headers.push_back({OpenPlay::Engine::ToText(Name.TrimStartAndEnd()), OpenPlay::Engine::ToText(Value.TrimStartAndEnd())});
			}
		}
		Answer.Body = std::move(Active->Body->Bytes);
	}
	const ResponseCallback OnResponse = std::move(Active->OnResponse);
	OnResponse(std::move(Answer));
}
