#include "OpenPlayCore/RealtimeFrames.h"

#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <algorithm>
#include <initializer_list>

namespace OpenPlay
{
	namespace RealtimeFramesPrivate
	{
		static constexpr std::size_t MaxTicketLength = 4096;
		static constexpr std::size_t MaxNonceLength = 128;
		static constexpr std::size_t MaxIdentifierLength = 96;
		static constexpr std::size_t MaxMessageTypeLength = 256;
		static constexpr std::int64_t MaxSchemaVersion = 4294967295;

		template <typename EnumType>
		struct WireName
		{
			const char* Wire;
			EnumType Value;
		};

		static constexpr WireName<EFrameType> ServerFrameTypes[] = {
			{"Ready", EFrameType::Ready},
			{"Joined", EFrameType::Joined},
			{"Left", EFrameType::Left},
			{"Ack", EFrameType::Ack},
			{"Snapshot", EFrameType::Snapshot},
			{"Pong", EFrameType::Pong},
			{"Error", EFrameType::Error},
			{"CommandResult", EFrameType::CommandResult},
			{"DurableRecovery", EFrameType::DurableRecovery},
			{"DurableEvent", EFrameType::DurableEvent},
		};

		static constexpr WireName<EAckStatus> AckStatuses[] = {
			{"Applied", EAckStatus::Applied},
			{"Replayed", EAckStatus::Replayed},
			{"Stale", EAckStatus::Stale},
			{"Mismatch", EAckStatus::Mismatch},
			{"ResyncRequired", EAckStatus::ResyncRequired},
		};

		static constexpr WireName<ERealtimeErrorCode> ErrorCodes[] = {
			{"UnexpectedFrame", ERealtimeErrorCode::UnexpectedFrame},
			{"UnsupportedProtocol", ERealtimeErrorCode::UnsupportedProtocol},
			{"InvalidPayload", ERealtimeErrorCode::InvalidPayload},
			{"AuthenticationFailed", ERealtimeErrorCode::AuthenticationFailed},
			{"PermissionDenied", ERealtimeErrorCode::PermissionDenied},
			{"PayloadTooLarge", ERealtimeErrorCode::PayloadTooLarge},
			{"CapacityExceeded", ERealtimeErrorCode::CapacityExceeded},
			{"Unavailable", ERealtimeErrorCode::Unavailable},
			{"ResyncRequired", ERealtimeErrorCode::ResyncRequired},
		};

		struct TargetName
		{
			const char* Wire;
			EJoinTargetKind Kind;
			/** The field that carries the id, or empty. */
			const char* IdField;
		};

		static constexpr TargetName Targets[] = {
			{"PlayerSelf", EJoinTargetKind::PlayerSelf, ""},
			{"Room", EJoinTargetKind::Room, "roomId"},
			{"Scene", EJoinTargetKind::Scene, "sceneId"},
			{"InterestSet", EJoinTargetKind::InterestSet, "interestSetId"},
		};

		static bool IsIdentifier(std::string_view Text)
		{
			if (Text.empty() || Text.size() > MaxIdentifierLength)
			{
				return false;
			}
			return std::all_of(Text.begin(), Text.end(),
				[](char Letter)
				{
					return (Letter >= '0' && Letter <= '9') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= 'a' && Letter <= 'z') || Letter == '.'
						|| Letter == '_' || Letter == ':' || Letter == '-';
				});
		}

		static JsonValue Begin(EFrameType Type)
		{
			return JsonValue::MakeObject({{"type", ToString(Type)}, {"protocolVersion", RealtimeProtocolVersion}});
		}

		static std::string Finish(const JsonValue& Frame, std::size_t MaxBytes)
		{
			std::string Text;
			if (WriteJson(Frame, Text) != EJsonProblem::None || Text.size() > MaxBytes)
			{
				return {};
			}
			return Text;
		}

		/** Reads the fields of one object and remembers the first problem. */
		class FieldReader
		{
		public:
			explicit FieldReader(const JsonValue& InRoot)
				: Root(InRoot)
			{
			}

			const char* Problem = "";

			void Fail(const char* Why)
			{
				if (*Problem == '\0')
				{
					Problem = Why;
				}
			}

			/** Every required field is there and there is no other one. */
			void Exact(std::initializer_list<std::string_view> Required, std::string_view Optional = {})
			{
				for (const JsonMember& Member : Root.Members())
				{
					if (std::find(Required.begin(), Required.end(), Member.Name) == Required.end() && (Optional.empty() || Member.Name != Optional))
					{
						Fail("field_unknown");
						return;
					}
				}
				for (const std::string_view Name : Required)
				{
					if (!Root.Has(Name))
					{
						Fail("field_missing");
						return;
					}
				}
			}

			std::string Uuid(std::string_view Name)
			{
				const std::string& Text = Root.At(Name).AsString();
				if (!IsUuid(Text))
				{
					Fail("uuid_invalid");
					return {};
				}
				return LowerAscii(Text);
			}

			std::int64_t Counter(std::string_view Name, std::int64_t Smallest = 0)
			{
				std::int64_t Number = 0;
				if (!Int64FromText(Root.At(Name).AsString(), Number) || Number < Smallest)
				{
					Fail("counter_invalid");
					return 0;
				}
				return Number;
			}

			std::int64_t Integer(std::string_view Name, std::int64_t Smallest, std::int64_t Largest)
			{
				const JsonValue& Value = Root.At(Name);
				if (!Value.IsInt() || Value.AsInt() < Smallest || Value.AsInt() > Largest)
				{
					Fail("field_invalid");
					return 0;
				}
				return Value.AsInt();
			}

			bool Boolean(std::string_view Name)
			{
				const JsonValue& Value = Root.At(Name);
				if (!Value.IsBool())
				{
					Fail("field_invalid");
				}
				return Value.AsBool();
			}

			template <typename EnumType, std::size_t Count>
			EnumType Enum(std::string_view Name, const WireName<EnumType> (&Names)[Count], const char* Why)
			{
				const JsonValue& Value = Root.At(Name);
				for (const WireName<EnumType>& Each : Names)
				{
					if (Value.IsString() && Value.AsString() == Each.Wire)
					{
						return Each.Value;
					}
				}
				Fail(Why);
				return Names[0].Value;
			}

			void Target(std::string_view Name, ServerFrame& Out)
			{
				const JsonValue& Value = Root.At(Name);
				if (!Value.IsObject())
				{
					Fail("target_invalid");
					return;
				}
				for (const TargetName& Each : Targets)
				{
					if (Value.At("kind").AsString() != Each.Wire)
					{
						continue;
					}
					FieldReader Inner(Value);
					Out.TargetKind = Each.Kind;
					if (*Each.IdField == '\0')
					{
						Inner.Exact({"kind"});
					}
					else
					{
						Inner.Exact({"kind", Each.IdField});
						Out.TargetId = Inner.Uuid(Each.IdField);
					}
					if (*Inner.Problem != '\0')
					{
						Fail(Inner.Problem);
					}
					return;
				}
				Fail("target_kind_unknown");
			}

		private:
			const JsonValue& Root;
		};
	}

	const char* ToString(EAckStatus Status)
	{
		switch (Status)
		{
		case EAckStatus::Applied:
			return "APPLIED";
		case EAckStatus::Replayed:
			return "REPLAYED";
		case EAckStatus::Stale:
			return "STALE";
		case EAckStatus::Mismatch:
			return "MISMATCH";
		case EAckStatus::ResyncRequired:
			return "RESYNC_REQUIRED";
		}
		return "";
	}

	const char* ToString(ERealtimeErrorCode Code)
	{
		switch (Code)
		{
		case ERealtimeErrorCode::UnexpectedFrame:
			return "unexpected_frame";
		case ERealtimeErrorCode::UnsupportedProtocol:
			return "unsupported_protocol";
		case ERealtimeErrorCode::InvalidPayload:
			return "invalid_payload";
		case ERealtimeErrorCode::AuthenticationFailed:
			return "authentication_failed";
		case ERealtimeErrorCode::PermissionDenied:
			return "permission_denied";
		case ERealtimeErrorCode::PayloadTooLarge:
			return "payload_too_large";
		case ERealtimeErrorCode::CapacityExceeded:
			return "capacity_exceeded";
		case ERealtimeErrorCode::Unavailable:
			return "unavailable";
		case ERealtimeErrorCode::ResyncRequired:
			return "resync_required";
		}
		return "";
	}

	std::string EncodeAuthenticate(std::string_view Ticket)
	{
		if (!IsTokenText(Ticket, RealtimeFramesPrivate::MaxTicketLength))
		{
			return {};
		}
		JsonValue Frame = RealtimeFramesPrivate::Begin(EFrameType::Authenticate);
		Frame.Set("ticket", Ticket);
		return RealtimeFramesPrivate::Finish(Frame, MaxAuthenticateFrameBytes);
	}

	std::string EncodeJoinScene(std::string_view RequestId, std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId)
	{
		using namespace RealtimeFramesPrivate;
		if (!IsUuid(RequestId) || !IsIdentifier(PluginId) || !IsIdentifier(ModuleId) || !IsUuid(SceneId))
		{
			return {};
		}
		JsonValue Frame = Begin(EFrameType::Join);
		Frame.Set("requestId", LowerAscii(RequestId));
		Frame.Set("pluginId", PluginId);
		Frame.Set("moduleId", ModuleId);
		Frame.Set("target", JsonValue::MakeObject({{"kind", "Scene"}, {"sceneId", LowerAscii(SceneId)}}));
		return Finish(Frame, MaxClientFrameBytes);
	}

	std::string EncodeLeave(std::string_view RequestId, std::string_view SubscriptionId)
	{
		if (!IsUuid(RequestId) || !IsUuid(SubscriptionId))
		{
			return {};
		}
		JsonValue Frame = RealtimeFramesPrivate::Begin(EFrameType::Leave);
		Frame.Set("requestId", LowerAscii(RequestId));
		Frame.Set("subscriptionId", LowerAscii(SubscriptionId));
		return RealtimeFramesPrivate::Finish(Frame, MaxClientFrameBytes);
	}

	std::string EncodeInput(const InputFrame& Input)
	{
		using namespace RealtimeFramesPrivate;
		if (!IsUuid(Input.RequestId) || !IsUuid(Input.SubscriptionId) || !IsIdentifier(Input.PluginId) || !IsIdentifier(Input.ModuleId)
			|| !IsIdentifier(Input.MessageType) || Input.SchemaVersion < 1 || Input.SchemaVersion > MaxSchemaVersion || Input.SessionEpoch < 0
			|| Input.InputSeq < 0)
		{
			return {};
		}
		JsonValue Frame = Begin(EFrameType::Input);
		Frame.Set("requestId", LowerAscii(Input.RequestId));
		Frame.Set("pluginId", Input.PluginId);
		Frame.Set("moduleId", Input.ModuleId);
		Frame.Set("messageType", Input.MessageType);
		Frame.Set("schemaVersion", Input.SchemaVersion);
		Frame.Set("subscriptionId", LowerAscii(Input.SubscriptionId));
		Frame.Set("sessionEpoch", Int64ToText(Input.SessionEpoch));
		Frame.Set("inputSeq", Int64ToText(Input.InputSeq));
		Frame.Set("payload", Input.Payload);
		return Finish(Frame, MaxClientFrameBytes);
	}

	std::string EncodePing(std::string_view Nonce)
	{
		JsonValue Frame = RealtimeFramesPrivate::Begin(EFrameType::Ping);
		if (!Nonce.empty())
		{
			if (!IsTokenText(Nonce, RealtimeFramesPrivate::MaxNonceLength))
			{
				return {};
			}
			Frame.Set("nonce", Nonce);
		}
		return RealtimeFramesPrivate::Finish(Frame, MaxClientFrameBytes);
	}

	const char* DecodeServerFrame(std::string_view Text, ServerFrame& OutFrame)
	{
		using namespace RealtimeFramesPrivate;
		OutFrame = ServerFrame{};
		if (Text.size() > MaxServerFrameBytes)
		{
			return "frame_too_large";
		}
		JsonValue Root;
		if (ParseJson(Text, Root, MaxServerFrameBytes) != EJsonProblem::None)
		{
			return "frame_invalid";
		}
		if (!Root.IsObject())
		{
			return "frame_not_object";
		}
		if (!Root.At("type").IsString())
		{
			return "frame_type_missing";
		}
		ServerFrame Frame;
		for (const WireName<EFrameType>& Each : ServerFrameTypes)
		{
			if (Root.At("type").AsString() == Each.Wire)
			{
				Frame.Type = Each.Value;
			}
		}
		FieldReader Read(Root);
		switch (Frame.Type)
		{
		case EFrameType::Ready:
			Read.Exact({"type", "protocolVersion", "connectionId", "playerId", "sessionEpoch", "authorityGeneration"});
			Frame.ProtocolVersion = static_cast<int>(Read.Integer("protocolVersion", 0, 65535));
			Frame.ConnectionId = Read.Uuid("connectionId");
			Frame.PlayerId = Read.Uuid("playerId");
			Frame.SessionEpoch = Read.Counter("sessionEpoch");
			Frame.AuthorityGeneration = Read.Counter("authorityGeneration");
			break;
		case EFrameType::Joined:
			Read.Exact({"type", "requestId", "subscriptionId", "target"});
			Frame.RequestId = Read.Uuid("requestId");
			Frame.SubscriptionId = Read.Uuid("subscriptionId");
			Read.Target("target", Frame);
			break;
		case EFrameType::Left:
			Read.Exact({"type", "requestId", "subscriptionId"});
			Frame.RequestId = Read.Uuid("requestId");
			Frame.SubscriptionId = Read.Uuid("subscriptionId");
			break;
		case EFrameType::Ack:
			Read.Exact({"type", "requestId", "inputSeq", "status"}, "revision");
			Frame.RequestId = Read.Uuid("requestId");
			Frame.InputSeq = Read.Counter("inputSeq", 1);
			Frame.AckStatus = Read.Enum("status", AckStatuses, "ack_status_unknown");
			if (!Root.At("revision").IsNull())
			{
				Frame.Revision = Read.Counter("revision");
			}
			break;
		case EFrameType::Snapshot:
			Read.Exact({"type", "subscriptionId", "resourceId", "messageType", "schemaVersion", "streamEpoch", "revision", "payload"});
			Frame.SubscriptionId = Read.Uuid("subscriptionId");
			Frame.ResourceId = Read.Uuid("resourceId");
			Frame.MessageType = Root.At("messageType").AsString();
			if (!Detail::IsPlainText(Frame.MessageType, 1, MaxMessageTypeLength))
			{
				Read.Fail("field_invalid");
			}
			Frame.SchemaVersion = Read.Integer("schemaVersion", 1, MaxSchemaVersion);
			Frame.StreamEpoch = Read.Counter("streamEpoch");
			Frame.Revision = Read.Counter("revision");
			Frame.Payload = Root.At("payload");
			break;
		case EFrameType::Pong:
			Read.Exact({"type"}, "nonce");
			if (!Root.At("nonce").IsNull())
			{
				Frame.Nonce = Root.At("nonce").AsString();
				if (!IsTokenText(Frame.Nonce, MaxNonceLength))
				{
					Read.Fail("nonce_invalid");
				}
			}
			break;
		case EFrameType::Error:
			Read.Exact({"type", "code", "retryable"}, "requestId");
			if (!Root.At("requestId").IsNull())
			{
				Frame.RequestId = Read.Uuid("requestId");
			}
			Frame.ErrorCode = Read.Enum("code", ErrorCodes, "error_code_unknown");
			Frame.bRetryable = Read.Boolean("retryable");
			break;
		case EFrameType::CommandResult:
		case EFrameType::DurableRecovery:
		case EFrameType::DurableEvent:
			// Only their name matters: this client asks for none of them.
			break;
		case EFrameType::Unknown:
		case EFrameType::Authenticate:
		case EFrameType::Join:
		case EFrameType::Leave:
		case EFrameType::Input:
		case EFrameType::Ping:
			return "frame_type_unknown";
		}
		if (*Read.Problem == '\0')
		{
			OutFrame = std::move(Frame);
		}
		return Read.Problem;
	}
}
