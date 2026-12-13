#include <pch.h>
#include "chat/ChatSession.h"
#include "chat/ChatCommandExecutor.h"
#include "chat/ChatFormatter.h"
#include "text/TextEvaluator.h"
#include "data/Character.h"
#include "app/AppState.h"
#include "llm/LLMInstance.h"
#include "llm/LLMUtility.h"
#include "gui/MainFrame.h"
#include "gui/ChatScreen.h"
#include "gui/ChatScroll.h"
#include "gui/TextInput.h"

using namespace fig::gui;
using namespace fig::llm;
using namespace fig::io;

namespace fig::chat
{
	template<typename T>
	void queue_clear(std::queue<T>& q)
	{
		std::queue<T> empty;
		std::swap(q, empty);
	}

	struct ChatCommandFunctionContext
	{
		fig::observer_ptr<ChatScroll> pChatScroll;
		fig::observer_ptr<TextInput> pTextBox;
		LLMInstancePtr pLLM;
		ParsedChatCommandQueue& commandQueue;
	};

	struct CmdCtx
	{
		fig::observer_ptr<ChatScroll> pChatScroll;
		fig::observer_ptr<TextInput> pTextBox;
		fig::observer_ptr<fig::llm::LLMInstance> pLLM;
		fig::observer_ptr<const fig::chat::ChatStaging> pStaging;
		ParsedChatCommandQueue& commandQueue;
	};

	using ChatCommandFunction = std::function<bool(ParsedChatCommand, CmdCtx)>;

	enum class Requirement : uint32_t
	{
		None = 0,
		LLM = 1 << 0,
		GUI = 1 << 1,
	};
	using Requirements = EnumFlags<Requirement>;

	struct ChatCommandFunctionInfo
	{
		ChatCommandFunction func = nullptr;
		Requirements req = Requirements::None;
	};

	static Role RoleFromName(fig::string partial_name, fig::observer_ptr<LLMInstance> pLLM)
	{
		if (empty_or_whitespace(partial_name))
			return Role::Undefined;

		if (std::iswdigit(from_utf8(partial_name)[0]))
			return bot_from_index(std::stoi(partial_name) - 1);

		if (auto pSession = pLLM->GetSession().lock())
		{
			auto& staging = pSession->GetStaging();

			for (auto const& character : staging.GetCharacters())
			{
				if (begins_with(character.GetSpokenName(), partial_name, true))
					return staging.GetRoleOf(character.chatId);
			}
			return staging.GetRoleOf(partial_name);
		}

		return Role::Undefined;
	};

	static bool cmdUserMessage(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if constexpr (Debugging)
		{
			if (!(ctx.pLLM && ctx.pLLM->IsInitialized()))
			{
				static int turn = 0;
				auto msgType = ChatFormatter::DetectMessageType(cmd.text);
				ctx.pChatScroll->AddDummyMessage(turn % 2 == 0 ? "@USR" : "@BOT", turn % 2 == 0 ? Role::User : Role::Bot1, msgType, cmd.text);
				++turn;
				return true;
			}
		}
		else
		{
			if (!ctx.pLLM)
				return false;
		}
		return ctx.pLLM->SendMessage(cmd.text);
	}

	static bool cmdSystemMessage(ParsedChatCommand cmd, CmdCtx ctx)
	{
		return ctx.pLLM->PushMessage(Role::System, MessageType::SystemMessage, cmd.text);
	}

	static bool cmdInstigateDialogue(ParsedChatCommand cmd, CmdCtx ctx)
	{
		Role targetRole = RoleFromName(cmd.text, ctx.pLLM);
		return ctx.pLLM->Instigate(targetRole, MessageType::Dialogue, 1);
	}

	static bool cmdParrot(ParsedChatCommand cmd, CmdCtx ctx)
	{
		return ctx.pLLM->PushMessage(Role::Bot1, MessageType::Dialogue, cmd.text, { LLMTaskFlag::AllowTTS }, 1);
	}

	static bool cmdInstigateAction(ParsedChatCommand cmd, CmdCtx ctx)
	{
		Role targetRole = RoleFromName(cmd.text, ctx.pLLM);
		return ctx.pLLM->Instigate(targetRole, MessageType::Action, 1);
	}

	static bool cmdPassTurn(ParsedChatCommand cmd, CmdCtx ctx)
	{
		Role targetRole = RoleFromName(cmd.text, ctx.pLLM);
		return ctx.pLLM->Instigate(targetRole, MessageType::Undefined, 3);
	}

	static bool cmdImpersonate(ParsedChatCommand cmd, CmdCtx ctx)
	{
		return ctx.pLLM->Instigate(Role::User, MessageType::Dialogue, 1);
	}

	static bool cmdNarrate(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (cmd.text.empty())
			return ctx.pLLM->Instigate(Role::Narrator, MessageType::Narration, 1);
		else
			return ctx.pLLM->PushMessage(Role::Narrator, MessageType::Narration, cmd.text);
	}

	static bool cmdInstruct(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (!cmd.text.empty())
			return ctx.pLLM->Instruct(cmd.text, true, true);
		return false;
	}

	static bool cmdErase(ParsedChatCommand cmd, CmdCtx ctx)
	{
		int count = atoi(cmd.text.c_str());
		auto removedMsgs = ctx.pLLM->EraseMessages(std::max(count, 1));
		if (removedMsgs.empty())
			return false;
		return true;
	}

	static bool cmdEditMessage(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (cmd.text.size() <= 36)
			return false;

		fig::uuid subMessageId = fig::uuid::from_str(cmd.text.substr(0, 36));
		fig::string content = trim(cmd.text.substr(36));
		ctx.pLLM->EditMessage(subMessageId, content);
		return true;
	}

	static bool cmdRedoResponse(ParsedChatCommand cmd, CmdCtx ctx)
	{
		auto removedMsgs = ctx.pLLM->EraseLastResponse();
		if (removedMsgs.empty())
			return false;

		Role responder = removedMsgs.front().role;
		if (!is_bot(responder))
			responder = Role::Undefined;

		return ctx.pLLM->Instigate(responder, MessageType::Undefined, 3);
	}

	static bool cmdRollbackUserMessage(ParsedChatCommand cmd, CmdCtx ctx)
	{
		auto removedMsgs = ctx.pLLM->RollbackUserMessage();
		if (removedMsgs.empty())
			return false;

		// Copy user's message
		if (auto itUser = std::ranges::find_if(removedMsgs, [](auto&& m) { return m.role == Role::User; }); itUser != std::ranges::cend(removedMsgs))
		{
			if (auto subMessages = ChatFormatter::UnformatMessage((*itUser).content); non_empty(subMessages))
			{
				fig::string content;
				for (size_t i = 0; i < subMessages.size(); ++i)
				{
					if (i > 0)
						content += " ";

					if (subMessages[i].msgType == MessageType::Dialogue)
						content += subMessages[i].content; // as is
					else
						content += ChatFormatter::Wrap(subMessages[i].content, subMessages[i].msgType);
				}
				ctx.pTextBox->SetText(content);
			}
			else
				ctx.pTextBox->SetText((*itUser).content);
		}
		return true;
	}

	static bool cmdReset(ParsedChatCommand cmd, CmdCtx ctx)
	{
		uint32_t seed = (uint32_t)atoi(cmd.text.c_str());
		if (not ctx.pLLM or not ctx.pLLM->IsInitialized() or ctx.pLLM->ResetChat(seed))
			ctx.pChatScroll->ClearMessages();
		queue_clear(ctx.commandQueue);
		return true;
	}

	static bool cmdReseed(ParsedChatCommand cmd, CmdCtx ctx)
	{
		uint32_t seed = (uint32_t)atoi(cmd.text.c_str());
		if (seed == 0)
			seed = 0xFFFFFFFF;
		ctx.pLLM->Reseed(seed);
		return true;
	}

	static bool cmdLook(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (ctx.pStaging)
		{
			auto& context = ctx.pStaging->GetContext();
			if (!cmd.text.empty())
			{
				ctx.pLLM->PushMessage(Role::Narrator, MessageType::Narration, eval_text("{user} takes a moment to examine " + cmd.text + ".", context), { LLMTaskFlag::HiddenMessage }, 1);
				ctx.pLLM->Instruct(eval_text("Describe " + cmd.text + " from {user}'s perspective and pay attention to visual details.", context), false);
			}
			else
			{

				ctx.pLLM->PushMessage(Role::Narrator, MessageType::Narration, eval_text("{user} takes a moment to observe their surroundings.", context), { LLMTaskFlag::HiddenMessage }, 1);
				ctx.pLLM->Instruct(eval_text("Describe what {user} can clearly see, including points of interest, interactable objects, and anyone who is present.", context), false);
			}
			return ctx.pLLM->Instigate(Role::Narrator, MessageType::Narration, 1);
		}
		return false;
	}

	static bool cmdExamine(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (ctx.pStaging)
		{
			auto& context = ctx.pStaging->GetContext();
			if (!cmd.text.empty())
			{
				ctx.pLLM->PushMessage(Role::Narrator, MessageType::Narration, eval_text("{user} examines the " + cmd.text + ".", context), { LLMTaskFlag::HiddenMessage }, 1);
				ctx.pLLM->Instruct(eval_text("Respond to {user} and describe what they're able to see, if anything, of " + cmd.text + " in careful detail.", context), false);
				return ctx.pLLM->Instigate(Role::Narrator, MessageType::Narration, 1);
			}
		}
		return false;
	}

	static bool cmdGenerateEmbedding(ParsedChatCommand cmd, CmdCtx ctx)
	{
#if _DEBUG
		return ctx.pLLM->GenerateEmbedding(cmd.text);
#else
		return false;
#endif
	}

	static bool cmdNewStateVariable(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (!cmd.text.empty())
		{
			size_t pos_eq = cmd.text.find('=');
			if (pos_eq != fig::npos)
			{
				fig::string name = trim(cmd.text.substr(0, pos_eq));
				fig::string value = trim(cmd.text.substr(pos_eq + 1));
				if (ctx.pLLM->SetStateVariable(name, value, true))
				{
					ctx.pChatScroll->AddSystemMessage(std::format("{} = {}", name, value));
					return true;
				}
			}
		}
		return false;
	}

	static bool cmdSetStateVariable(ParsedChatCommand cmd, CmdCtx ctx)
	{
		if (!cmd.text.empty())
		{
			size_t pos_eq = cmd.text.find('=');
			if (pos_eq != fig::npos)
			{
				fig::string name = trim(cmd.text.substr(0, pos_eq));
				fig::string value = trim(cmd.text.substr(pos_eq + 1));
				if (ctx.pLLM->SetStateVariable(name, value, false))
				{
					ctx.pChatScroll->AddSystemMessage(std::format("{} = {}", name, value));
					return true;
				}
			}
		}
		return false;
	}

	static std::map<ChatCommand, ChatCommandFunctionInfo> functions
	{
		{ ChatCommand::UserMessage,			 	{ cmdUserMessage,			{ Requirement::GUI }					} },
		{ ChatCommand::SystemMessage,		 	{ cmdSystemMessage,			{ Requirement::LLM }					} },
		{ ChatCommand::PassTurn,			 	{ cmdPassTurn,				{ Requirement::LLM }					} },
		{ ChatCommand::InstigateDialogue,	 	{ cmdInstigateDialogue,		{ Requirement::LLM }					} },
		{ ChatCommand::InstigateAction,		 	{ cmdInstigateAction,		{ Requirement::LLM }					} },
		{ ChatCommand::Impersonate,			 	{ cmdImpersonate,			{ Requirement::LLM }					} },
		{ ChatCommand::Parrot,				 	{ cmdParrot,				{ Requirement::LLM }					} },
		{ ChatCommand::Narrate,				 	{ cmdNarrate,				{ Requirement::LLM }					} },
		{ ChatCommand::Instruct,			 	{ cmdInstruct,				{ Requirement::LLM }					} },
		{ ChatCommand::Reset,				 	{ cmdReset,					{ Requirement::GUI }					} },
		{ ChatCommand::Erase,			 		{ cmdErase,					{ Requirement::LLM, Requirement::GUI }	} },
		{ ChatCommand::EditMessage,			 	{ cmdEditMessage,			{ Requirement::LLM }					} },
		{ ChatCommand::RollbackUserMessage,	 	{ cmdRollbackUserMessage,	{ Requirement::LLM, Requirement::GUI }	} },
		{ ChatCommand::RedoResponse,		 	{ cmdRedoResponse,			{ Requirement::LLM, Requirement::GUI }	} },
		{ ChatCommand::Reseed,				 	{ cmdReseed,				{ Requirement::LLM }					} },
		{ ChatCommand::Look,				 	{ cmdLook,					{ Requirement::LLM }					} },
		{ ChatCommand::Examine,				 	{ cmdExamine,				{ Requirement::LLM }					} },
		{ ChatCommand::GenerateEmbedding,	 	{ cmdGenerateEmbedding,		{ Requirement::LLM }					} },
		{ ChatCommand::NewStateVariable,	 	{ cmdNewStateVariable,		{ Requirement::LLM }					} },
		{ ChatCommand::SetStateVariable,	 	{ cmdSetStateVariable,		{ Requirement::LLM }					} },
	};

	bool ChatCommandExecutor::Execute(ParsedChatCommand command, ChatCommandExecutor::Context context)
	{
		if (command.command == ChatCommand::Invalid)
		{
			LogLn("Invalid command");
			return false;
		}

		auto itFind = functions.find(command.command);
		if (itFind == functions.cend())
		{
			LogLn("Command not implemented");
			return false;
		}

		// Validate requirements
		auto& info = itFind->second;
		if (info.req.IsSet(Requirement::GUI) && !context.pChatFrame)
			return false; // Requires non-null pointer to GUI

		if (auto pLLM = context.pLLM.lock())
		{
			auto functionCtx = CmdCtx
			{
				.pChatScroll = context.pChatFrame->_pChatScroll,
				.pTextBox = context.pChatFrame->_pTextBox,
				.pLLM = pLLM.get(),
				.pStaging = context.pStaging,
				.commandQueue = context.pChatFrame->_commandQueue,
			};

			return info.func(command, functionCtx);
		}
		else
		{
			if (info.req.IsSet(Requirement::LLM))
				return false; // Requires non-null pointer to LLM

			auto functionCtx = CmdCtx
			{
				.pChatScroll = context.pChatFrame->_pChatScroll,
				.pTextBox = context.pChatFrame->_pTextBox,
				.pLLM = nullptr,
				.pStaging = context.pStaging,
				.commandQueue = context.pChatFrame->_commandQueue,
			};

			return info.func(command, functionCtx);
		}
		return false;
	}
}