#pragma once

#include "chat/ChatCommands.h"
#include "llm/LLMTypes.h"

namespace fig::gui
{
	class ChatScreen;
}

namespace fig::chat
{
	class ChatCommandExecutor
	{
	public:
		struct Context
		{
			fig::llm::LLMInstancePtr pLLM;
			fig::observer_ptr<const fig::chat::ChatStaging> pStaging;
			fig::observer_ptr<fig::gui::ChatScreen> pChatFrame;
		};

		static bool Execute(ParsedChatCommand command, Context context);
	};
}
