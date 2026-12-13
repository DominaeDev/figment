#pragma once

#include "chat/ChatTypes.h"
#include "io/XmlData.h"

namespace fig::data
{
	struct ChatLogMessage
	{
		fig::uuid responseId;
		fig::uuid subMessageId;
		fig::uuid speakerId;
		fig::chat::MessageType msgType;
		fig::chat::Role role;
		int32_t turn;
		int32_t subTurn;
		fig::timestamp timestamp;
		fig::string content;

		static auto XmlFields() noexcept
		{
			using namespace fig::chat;

			return Fields(
				Element { "MessageID",	&ChatLogMessage::responseId }
					.MustExist(),
				Element { "SubID",		&ChatLogMessage::subMessageId },
				Element { "SpeakerID",	&ChatLogMessage::speakerId }
					.SkipEmpty(),
				Element { "Turn",		&ChatLogMessage::turn },
				Element { "Subturn",	&ChatLogMessage::subTurn },
				Element { "Timestamp",	&ChatLogMessage::timestamp },
				Element { "Type",		&ChatLogMessage::msgType,
					[](auto& value) { return enum_serialize(value, MessageTypeMapping); },
					[](auto& value) { return enum_deserialize(value, MessageTypeMapping); }
				}	.MustExist(),
				Element { "Role",		&ChatLogMessage::role,
					[](auto& value) { return enum_serialize(value, RoleMapping); },
					[](auto& value) { return enum_deserialize(value, RoleMapping); }
				},
				Element { "Content",	&ChatLogMessage::content }
			);

			static_assert(IsXmlSerializable<ChatLogMessage>);
		}
	};
}