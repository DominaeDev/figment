#pragma once

#include "chat/ChatStaging.h"
#include "chat/ChatLogger.h"

namespace fig::chat
{
	class MessagePoller;

	class ChatSession
	{
	public:
		ChatSession();
		ChatSession(const ChatSession&) = delete;
		ChatSession(ChatSession&&) = default;
		~ChatSession();

		void Initialize(const ChatStaging& staging, ChatOptions options, fig::uuid chatInstanceId, fig::uuid chatLogId);
		void Save();
		void Shutdown();

		inline const ChatStaging& GetStaging() const noexcept { return _staging; }
		inline ChatStaging& GetStaging() noexcept { return _staging; }

		fig::uuid GetCharacterIdOf(Role role) const;
		fig::string GetIdentifierOf(Role role) const;
		fig::string GetNameOf(Role role) const;
		fig::string GetNameGrammar(bool useCharacterIds, bool bIncludeUser) const;
		fig::gui::color_triple GetColorsOf(Role role) const;

		inline const Context& GetContext() const noexcept { return _context; }

		void Update(float fElapsed) noexcept;

		fig::optional_ref<MessagePoller> GetPoller() noexcept;
		fig::optional_cref<ChatLogger> GetLogger() const;
		std::optional<Message> GetMessageById(const fig::uuid& subMessageId) const noexcept;
		std::vector<Message> GetRecentMessages(size_t maxMessages = 100uz) const noexcept;
		const ChatOptions& GetOptions() const noexcept { return _options; }

	protected:
		bool _bInitialized { false };
		ChatStaging _staging {};
		ChatOptions _options {};
		Context _context {};
		std::unique_ptr<MessagePoller> _pMessagePoller {};
		std::unique_ptr<ChatLogger> _pLogger {};
	};
}