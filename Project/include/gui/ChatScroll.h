#pragma once

#include "gui/RenderTargetControl.h"
#include "chat/ChatTypes.h"
#include "chat/ChatSession.h"
#include "chat/MessagePoller.h"
#include "tts/AudioResultQueue.h"

#include <map>

namespace fig::gui
{
	class ChatMessageWidget;
	class VerticalScrollSizer;
	class VerticalGradient;

	class ChatScroll : public RenderTargetControl
	{
	public:
		ChatScroll(ControlPtr pParent);

		void SetSession(std::weak_ptr<fig::chat::ChatSession> pSession);

		void AddDummyMessage(string_cref name, fig::chat::Role role, fig::chat::MessageType msgType, string_cref message);
		void AddSystemMessage(string_cref message);

		int32_t RemoveMessages(std::span<const fig::chat::MessageId> messageIds);
		void ClearMessages();

		fig::chat::MessageId GetLastMessage() const;

	protected:
		void OnUpdate(float fElapsed) override;
		EventResult OnEvent(fig::event& event) override;
		void OnAfterLayout() override;
		void OnRenderMask(fig::renderer_ptr pRenderer, fig::sdl::Texture& texture) override;

	private:
		ChatMessageWidget* CreateMessage(const fig::uuid& characterId, fig::chat::Role role, fig::chat::MessageType msgType, string_cref message, bool bShowAvatar, bool bIsComplete);
		bool HandleMouseWheel(SDL_MouseWheelEvent event);
		void RefreshActive();

		void OnMessageEvent(const fig::chat::MessagePollerEvent& event);
		void OnAudioResult(fig::tts::TTSResult&& payload);
		void OnRightClickedMessage(fig::observer_ptr<ChatMessageWidget> pWidget);

	private:
		std::unique_ptr<VerticalGradient> _pBottomGradient;

		struct MessageEntry
		{
			fig::chat::MessageId msgId;
			fig::chat::MessageType msgType { fig::chat::MessageType::Undefined };
			fig::chat::Role role { fig::chat::Role::Undefined };
			fig::uuid characterId;
			fig::string chatId;
			fig::observer_ptr<ChatMessageWidget> pControl {};
			int32_t audioId {};
		};
		std::vector<MessageEntry> _messages {};

		// Scrolling
		fig::observer_ptr<VerticalScrollSizer> _pScrollSizer;
		float _fScrollY = 0.0f;
		float _fLastListHeight = 0.0f;
		float _fAnimatedScroll = 0.0f;

		std::weak_ptr<fig::chat::ChatSession> _pSession {};
		fig::tts::AudioResultQueue _audioResultQueue;

		fig::chat::MessagePoller::CallbackId _observerId {};
	};
}