#include <pch.h>
#include "gui/GUICommon.h"
#include "gui/ChatScroll.h"
#include "gui/ChatMessageWidget.h"
#include "gui/GUIUtility.h"
#include "gui/Menu.h"
#include "app/AppState.h"
#include "chat/ChatSession.h"
#include "llm/LLMInstance.h"
#include "llm/LLMUtility.h"
#include "data/Character.h"
#include "audio/AudioManager.h"
#include "user/UserSettings.h"
#include "tts/TTSBackend.h"

using namespace fig::llm;
using namespace fig::chat;

static constexpr float kAnimatedScrollSpeed = 15.0f;
static constexpr fig::coord kGradientHeight = 36;

namespace fig::gui
{
	ChatScroll::ChatScroll(ControlPtr pParent) : RenderTargetControl(pParent)
	{
		_pScrollSizer = SetSizer<VerticalScrollSizer>();
		_pScrollSizer->SetBottomMargin(50);
		_pScrollSizer->SetSpacing(12);

		_pBottomGradient = std::make_unique<VerticalGradient>(nullptr, Color::White, fig::color_ref(Color::White).WithAlpha(0.0f));
		_pBottomGradient->SetTexture(nullptr);
		EnableClipping(true);
		EnableCulling(true);

		_audioResultQueue.SetDelegate([this](auto&& r) { OnAudioResult(std::move(r)); });
	}

	void ChatScroll::SetSession(std::weak_ptr<fig::chat::ChatSession> wpSession)
	{ 
		_pSession = wpSession;

		// Register callback
		if (auto pSession = wpSession.lock())
		{
			pSession->GetPoller()->UnregisterObserver(_observerId);
			_observerId = pSession->GetPoller()->RegisterObserver(std::bind_front(&ChatScroll::OnMessageEvent, this));

			ClearMessages();

			// Add messages
			if (auto pLogger = pSession->GetLogger())
			{
				for (auto& message : pLogger->GetLog().GetMessages()
					| std::views::filter([](auto&& m) { return not empty_or_whitespace(m.content); }))
				{
					bool bShowAvatar = message.subTurn <= 0 and (is_bot(message.role) or is_user(message.role));
					auto pMessage = CreateMessage(message.speakerId, message.role, message.msgType, message.content, bShowAvatar, true);
					pMessage->SetName(pSession->GetNameOf(message.role));
					_messages.push_back(MessageEntry {
						.msgId { message.responseId, message.subMessageId },
						.msgType = message.msgType,
						.role = message.role,
						.chatId = pSession->GetIdentifierOf(message.role),
						.pControl = pMessage,
					});
				}
			}
			RefreshActive();
		}
	}

	void ChatScroll::AddDummyMessage(string_cref name, Role role, MessageType msgType, string_cref message)
	{
		ChatMessageWidget* pMessage = CreateMessage({}, role, msgType, message, is_bot(role) or is_user(role), true);
		pMessage->SetName(name);
		_messages.push_back(MessageEntry {
			.msgId {},
			.msgType = msgType,
			.role = role,
			.chatId = "dummy",
			.pControl = pMessage,
		});
	}

	void ChatScroll::AddSystemMessage(string_cref message)
	{
		ChatMessageWidget* pMessage = CreateMessage({}, Role::System, MessageType::SystemMessage, message, false, true);
		pMessage->SetActive(false);
		pMessage->SetColors(Color::MessageBackgroundNavy, Color::MessageForegroundNavy, Color::MessageBorderNavy);
		_messages.push_back(MessageEntry {
			.msgId {},
			.msgType = MessageType::SystemMessage,
			.role = Role::System,
			.chatId = "dummy",
			.pControl = pMessage,
		});
	}

	ChatMessageWidget* ChatScroll::CreateMessage(const fig::uuid& characterId, Role role, MessageType msgType, string_cref message, bool bShowAvatar, bool bIsComplete)
	{
		if (msgType == MessageType::Narration)
			role = Role::Narrator;
		else if (msgType == MessageType::SystemMessage)
			role = Role::System;

		auto itLast = std::find_if(_messages.crbegin(), _messages.crend(), [](const MessageEntry& entry) {
			return entry.pControl != nullptr;
		});

		if (auto pSession = _pSession.lock())
		{
			auto& session = *pSession;

			Role lastRole = Role::Undefined;
			fig::uuid lastId {};
			if (itLast != _messages.crend())
			{
				if ((*itLast).msgType == MessageType::Narration)
					lastRole = Role::Narrator;
				else
				{
					lastRole = (*itLast).role;
					lastId = (*itLast).characterId;
				}
			}
			bool bShowName = bShowAvatar;

			fig::string name = session.GetNameOf(role);
			if (role == Role::System)
			{
				bShowName = true;
				name = "System message";
			}

			if (msgType == MessageType::Narration)
			{
				name = session.GetNameOf(Role::Narrator);
				bShowName = true;
				bShowAvatar = false;
			}
			else if (auto try_character = session.GetStaging().GetCharacterById(characterId))
				name = (*try_character).name.GetFullName();
			else
				name = "Unknown";

			auto pMessage = CreateControl<ChatMessageWidget>(role, characterId, bShowName ? name : "", msgType, bShowAvatar);
			pMessage->SetY(-1000); // Move off-screen
			pMessage->SetMessage(message, bIsComplete);
			pMessage->SetColors(session.GetColorsOf(role));
			pMessage->SetRightClickDelegate([this, pThis = pMessage] { OnRightClickedMessage(pThis); });
			GetSizer()->Add(pMessage, 0, SizerFlag::Expand);

			return pMessage;
		}
		else
		{
			auto pMessage = CreateControl<ChatMessageWidget>(role, characterId, "", msgType, bShowAvatar);
			pMessage->SetY(-1000); // Move off-screen
			pMessage->SetMessage(message, bIsComplete);
			pMessage->SetColors(color_triple { Color::MessageBackgroundDefault, Color::MessageForegroundDefault, Color::MessageBorderDefault });
			pMessage->SetRightClickDelegate([this, pThis = pMessage] { OnRightClickedMessage(pThis); });
			GetSizer()->Add(pMessage, 0, SizerFlag::Expand);
			return pMessage;
		}
	}

	int32_t ChatScroll::RemoveMessages(std::span<const MessageId> messageIds)
	{
		int32_t removed = 0;

		auto fnDestroyMessage = [this](std::vector<MessageEntry>::iterator itWhere) {
			MessageEntry& entry = *itWhere;

			// Destroy control
			if (entry.pControl)
			{
				GetSizer()->Remove(entry.pControl);
				RemoveChild(entry.pControl);
				delete entry.pControl;
				entry.pControl = nullptr;
			}

			Global::GetAudioManager().StopSound(entry.audioId);
			_messages.erase(itWhere);
		};

		for (auto& msgId : messageIds)
		{
			for (;;)
			{
				if (auto itFind = std::ranges::find_if(_messages, [subMessageId = msgId.subMessageId](auto&& m) { return m.msgId.subMessageId == subMessageId; }); itFind != std::ranges::end(_messages))
				{
					fnDestroyMessage(itFind);
					++removed;
					continue;
				}
				break;
			}
		}

		InvalidateLayout();
		return removed;
	}

	void ChatScroll::ClearMessages()
	{
		for (auto& entry : _messages)
		{
			RemoveChild(entry.pControl);
			delete entry.pControl;
			entry.pControl = nullptr;
		}
		_messages.clear();
		_fScrollY = 0.0f;
		_fAnimatedScroll = 0.0f;
		GetSizer()->Clear();
	}

	fig::chat::MessageId ChatScroll::GetLastMessage() const
	{
		if (_messages.empty())
			return {};
		auto& message = _messages[_messages.size() - 1];
		return message.msgId;
	}

	void ChatScroll::OnUpdate(float fElapsed)
	{
		_audioResultQueue.Update();

		if (_fAnimatedScroll > 0.0f)
		{
			_fAnimatedScroll -= _fAnimatedScroll * fElapsed * kAnimatedScrollSpeed;
			if (_fAnimatedScroll < 1.0f)
				_fAnimatedScroll = 0.0f;
			_pScrollSizer->SetOffset(toI(_fScrollY + _fAnimatedScroll));
		}
	}

	EventResult ChatScroll::OnEvent(fig::event& event)
	{
		if (event.type == SDL_EVENT_MOUSE_WHEEL)
		{
			return HandleMouseWheel(event.wheel) ? EventResult::Handled : EventResult::Pass;
		}

		else if (IsUserEvent(event, UserEvent::LLMChatUnloaded))
		{
			RefreshActive();
			return EventResult::Continue;
		}
		return EventResult::Pass;
	}

	bool ChatScroll::HandleMouseWheel(SDL_MouseWheelEvent event)
	{
		auto& rect = GetRect();
		fig::point pt = { toI(event.mouse_x), toI(event.mouse_y) };
		if (!SDL_PointInRect(&pt, &rect))
			return false;

		_fScrollY = std::max(_fScrollY + toF(event.integer_y) * Constants::GUI::MouseScrollSpeed, 0.0f);
		_pScrollSizer->SetOffset(toI(_fScrollY + _fAnimatedScroll));
		return true;
	}

	void ChatScroll::OnAfterLayout()
	{
		float listHeight = _pScrollSizer->GetListHeight();
		if (listHeight > _fLastListHeight) // Near bottom
		{
			// Animate scroll
			_fAnimatedScroll += (listHeight - _fLastListHeight);
			_pScrollSizer->SetOffset(toI(_fAnimatedScroll));
		}
		_fLastListHeight = listHeight;

		_pBottomGradient->SetPosition(0, GetHeight() - kGradientHeight);
		_pBottomGradient->SetSize(GetWidth(), kGradientHeight);
	}

	void ChatScroll::RefreshActive()
	{
		std::set<MessageId> activeMessages;
		if (auto pLLM = Global::GetLLMInstance().lock())
		{
			// Check which messages are present in the context
			activeMessages = pLLM->GetActiveMessages();
		}

		for (auto& message : _messages)
		{
			if (!message.pControl)
				continue;

			bool bActive = message.msgId.empty()
				or std::ranges::find_if(activeMessages, [id = message.msgId.subMessageId](auto&& a) { return a.subMessageId == id; }) != std::ranges::end(activeMessages);
			message.pControl->SetActive(bActive);
		}
	}

	void ChatScroll::OnMessageEvent(const MessagePollerEvent& event)
	{
		if (event.type == MessagePollerEvent::Type::NewMessage or event.type == MessagePollerEvent::Type::ModifiedMessage)
		{
			auto& piece = event.msgPiece;

			// Ignore empty messages
			if (empty_or_whitespace(event.content) && piece.endOfMessage)
				return;

			bool bShowAvatar = piece.subMessageIndex <= 0 and (is_bot(piece.role) or is_user(piece.role));

			if (auto pSession = _pSession.lock())
			{
				auto messages = _messages | std::views::reverse;
				if (auto itMsg = std::ranges::find(messages, piece.id.subMessageId, [](auto&& m) { return m.msgId.subMessageId; }); itMsg != std::ranges::end(messages))
				{
					// Append piece
					MessageEntry& entry = *itMsg;

					if (entry.pControl)
					{
						// Update bubble
						entry.pControl->SetMessage(event.content, piece.endOfMessage);
					}
					else if (!empty_or_whitespace(event.content))
					{
						// New bubble
						auto characterId = pSession->GetCharacterIdOf(piece.role);
						entry.pControl = CreateMessage(characterId, piece.role, piece.msgType, event.content, bShowAvatar, piece.endOfMessage);
						entry.role = piece.role;
						entry.msgType = piece.msgType;
					}
				}
				else
				{
					auto characterId = pSession->GetCharacterIdOf(piece.role);
					auto identifier = pSession->GetIdentifierOf(piece.role);
					fig::string text = trim(event.content);
					if (text.empty() || (text.length() == 1 && (text[0] == '"' || text[0] == '*' || text[0] == '['))) // Empty or scaffolding
					{
						_messages.emplace_back(MessageEntry {
							.msgId = piece.id,
							.msgType = piece.msgType,
							.role = piece.role,
							.characterId = characterId,
							.chatId = identifier,
							.pControl = nullptr,
						});
					}
					else
					{
						// Create new message to hold the piece
						ChatMessageWidget* pMessage = CreateMessage(characterId, piece.role, piece.msgType, event.content, bShowAvatar, piece.endOfMessage);
						_messages.emplace_back(MessageEntry {
							.msgId = piece.id,
							.msgType = piece.msgType,
							.role = piece.role,
							.characterId = characterId,
							.chatId = identifier,
							.pControl = pMessage,
						});
					}
				}

				if (piece.endOfMessage)
				{
					// Enqueue TTS
					if (piece.msgType == MessageType::Dialogue and piece.allowTTS and is_bot(piece.role)
						and Global::GetUserSettings().GetBool(fig::io::UserSetting::TTS::Enabled))
					{
						auto characterId = pSession->GetCharacterIdOf(piece.role);
						if (auto results = Global::GetTTSBackend().Speak(characterId, event.content, piece.id.subMessageId))
						{
							for (auto& result : results.value())
								_audioResultQueue.Add(std::move(result));
						}
					}

					RefreshActive();
				}
			}
		}
		else if (event.type == MessagePollerEvent::Type::EditedMessage)
		{
			auto& piece = event.msgPiece;

			auto messages = _messages | std::views::reverse;
			if (auto itMsg = std::ranges::find(messages, piece.id.subMessageId, [](auto&& m) { return m.msgId.subMessageId; }); itMsg != std::ranges::end(messages))
			{
				MessageEntry& entry = *itMsg;
				if (entry.pControl)
				{
					// Update bubble
					entry.pControl->SetMessage(event.content, true);
				}
			}
		}
		else if (event.type == MessagePollerEvent::Type::RemovedMessage)
		{
			RemoveMessages(fig::make_span(event.msgId));
		}
		else if (event.type == MessagePollerEvent::Type::PostUpdate)
		{
			// Save
			if (auto pSession = _pSession.lock())
			{
				pSession->Save();
			}
		}
	}

	void ChatScroll::OnRenderMask(fig::renderer_ptr pRenderer, fig::sdl::Texture& texture)
	{
		SDL_BlendMode blendMode;
		SDL_GetRenderDrawBlendMode(pRenderer, &blendMode);

		SDL_BlendMode writeAlpha = SDL_ComposeCustomBlendMode(
			SDL_BLENDFACTOR_ZERO, 
			SDL_BLENDFACTOR_SRC_ALPHA, 
			SDL_BLENDOPERATION_ADD,
			SDL_BLENDFACTOR_DST_ALPHA, 
			SDL_BLENDFACTOR_ZERO, 
			SDL_BLENDOPERATION_ADD);
		
		SDL_SetRenderDrawBlendMode(pRenderer, writeAlpha);
		_pBottomGradient->OnRender(pRenderer);
		SDL_SetRenderDrawBlendMode(pRenderer, blendMode); //! @todo: Do this rigorously before every render instead
	}

	void ChatScroll::OnAudioResult(fig::tts::TTSResult&& payload)
	{
		if (not SDL_IsMainThread())
		{
			assert(false);
		}

		if (payload.has_value())
		{
			if (auto itFind = std::ranges::find(_messages, payload->sourceId, [](auto&& m) { return m.msgId.subMessageId; }); itFind != std::ranges::cend(_messages))
			{
				itFind->audioId = Global::GetAudioManager().EnqueueSound(payload->audioData.AsBytes());
			}
			else
				LogLn("Audio result discarded. Source message was removed.");
		}
	}

	void ChatScroll::OnRightClickedMessage(fig::observer_ptr<ChatMessageWidget> pWidget)
	{
		size_t index = find_index(_messages, pWidget, [](auto&& m) { return m.pControl; });
		if (index == fig::npos)
			return;

		auto& menu = CreateMenu();
		menu.AddItem("Edit\u2026")
			.SetDelegate([this, id = _messages[index].msgId.subMessageId] {
				PushEvent(UserEvent::EditMessage, id);
			});
		menu.Show();
	}

}