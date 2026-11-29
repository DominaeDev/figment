#include <pch.h>
#include "llm/ChatOrchestrator.h"
#include "llm/LLMBackend.h"
#include "llm/LLMInstance.h"
#include "tts/TTSBackend.h"
#include "io/ContentManager.h"
#include "data/ChatInstance.h"
#include "data/ChatLog.h"
#include "chat/PromptScaffold.h"
#include "chat/ChatSession.h"
#include "chat/ChatStaging.h"

using namespace fig::gui;
using namespace fig::chat;
using namespace fig::data;
using namespace fig::io;

namespace fig::llm
{
	static void PreloadTTS(const fig::uuid& characterId)
	{
		Global::GetTTSBackend().UnloadDesignModels(); // jic
		if (Global::GetUserSettings().GetBool(UserSetting::TTS::Warmup))
		{
			auto _discarded = Global::GetTTSBackend().Speak(characterId, ".");
		}
	}

	ChatError ChatOrchestrator::StartNewCharacterChat(fig::uuid characterId)
	{
		if (not Global::IsSignedIn())
			return ChatError::InvalidState;

		if (not Global::GetLLMBackend().IsInitialized())
		{
			if (InitializeBackend())
			{
				_pendingAction = PendingAction {
					.type = PendingAction::Type::StartChat,
					.assetId = characterId,
				};
				return ChatError::Pending;
			}
			return ChatError::InvalidState;
		}

		if (auto character = Global::GetUserContent().Get<Character>(characterId))
		{
			PreloadTTS(characterId);

			PromptScaffold scaffold;
			if (!Success(scaffold.LoadFromXml(fig::path(Constants::Paths::PromptScaffold))))
				return ChatError::NotFound;

			Scenario scenario;
			fig::uuid scenarioId;
			if (auto try_scenario = Global::GetUserContent().GetCharacterScenario(characterId))
			{
				scenario = (*try_scenario).instance;
				scenarioId = (*try_scenario).assetId;
			}
			else
			{
				if (!Success(scenario.LoadFromXml(fig::path(Constants::Paths::DefaultScenario))))
					return ChatError::NotFound;
			}

			World world {};
			fig::uuid worldId {};
			if (auto try_world = Global::GetUserContent().GetDefaultWorld())
			{
				world = (*try_world).instance;
				worldId = (*try_world).assetId;
			}

			ChatStaging staging(scenario, scenarioId, world, worldId, scaffold, Constants::LLM::DefaultChatOptions);

			if (!staging.AddCharacter(Role::Bot1, characterId, *character))
				return ChatError::NotFound;

			if (auto try_user = Global::GetUserContent().GetDefaultUserPersona())
				staging.AddCharacter(Role::User, (*try_user).assetId, (*try_user).instance);
			else
				staging.AddCharacter(Role::User, {}, UserPersona::CreateDefaultUser());

			return InitSession({}, {}, staging);
		}
		return ChatError::NotFound;
	}
	
	ChatError ChatOrchestrator::ResumeChat(fig::uuid chatLogId)
	{
		if (not Global::IsSignedIn())
			return ChatError::InvalidState;

		if (not Global::GetLLMBackend().IsInitialized())
		{
			if (InitializeBackend())
			{
				_pendingAction = PendingAction {
					.type = PendingAction::Type::ResumeChat,
					.assetId = chatLogId,
				};
				return ChatError::Pending;
			}
			return ChatError::InvalidState;
		}

		fig::uuid chatInstanceId {};
		if (auto try_chat = Global::GetUserContent().GetAssets().FindAsset(chatLogId, AssetType::Chat, ChatAssetType::Log))
			chatInstanceId = (*try_chat).parent_id;
		else
			return ChatError::NotFound;

		if (auto try_chat = Global::GetUserContent().Get<ChatInstance>(chatInstanceId))
		{
			auto& chatInstance = *try_chat;
			auto& primaryCharacterId = chatInstance.characterIds[0];

			PreloadTTS(primaryCharacterId);

			PromptScaffold scaffold;
			if (!Success(scaffold.LoadFromXml(fig::path(Constants::Paths::PromptScaffold))))
				return ChatError::NotFound;

			Scenario scenario;
			fig::uuid scenarioId;
			if (auto try_scenario = Global::GetUserContent().Get<Scenario>(chatInstance.scenarioId))
			{
				scenario = (*try_scenario);
				scenarioId = chatInstance.scenarioId;
			}
			else
			{
				if (!Success(scenario.LoadFromXml(fig::path(Constants::Paths::DefaultScenario))))
					return ChatError::NotFound;
			}

			World world {};
			fig::uuid worldId {};
			if (auto try_world = Global::GetUserContent().Get<World>(chatInstance.worldId))
			{
				world = (*try_world);
				worldId = chatInstance.worldId;
			}
			else if (auto try_world = Global::GetUserContent().GetDefaultWorld())
			{
				world = (*try_world).instance;
				worldId = (*try_world).assetId;
			}

			ChatStaging staging(scenario, scenarioId, world, worldId, scaffold, Constants::LLM::DefaultChatOptions);

			// Add characters
			for (size_t i = 0uz; i < chatInstance.characterIds.size() and i < MaxBots(); ++i)
			{
				auto& characterId = chatInstance.characterIds[i];
				if (auto character = Global::GetUserContent().Get<Character>(characterId))
				{
					if (!staging.AddCharacter(bot_from_index(i), characterId, character.value()))
						return ChatError::NotFound;
				}
				else 
					return ChatError::NotFound;
			}

			// Add user
			if (auto try_user = Global::GetUserContent().Get<UserPersona>(chatInstance.userId))
				staging.AddCharacter(Role::User, chatInstance.userId, *try_user);
			else if (auto try_user = Global::GetUserContent().GetDefaultUserPersona())
				staging.AddCharacter(Role::User, (*try_user).assetId, (*try_user).instance);
			else
				staging.AddCharacter(Role::User, {}, UserPersona::CreateDefaultUser());

			return InitSession(chatInstanceId, chatLogId, staging);
		}

		return ChatError::NotFound;
	}

	bool ChatOrchestrator::LeaveChat()
	{
		_pendingAction = {};

		if (HasActiveSession())
		{
			_pActiveSession.reset();
			_chatInstanceId = {};
			_chatLogId = {};
			return true;
		}
		return false;
	}

	fig::optional_cref<fig::chat::ChatStaging> ChatOrchestrator::GetActiveStage() const noexcept
	{
		if (_pActiveSession)
			return _pActiveSession->GetStaging();
		return fig::nullref;
	}

	ChatError ChatOrchestrator::InitSession(fig::uuid chatInstanceId, fig::uuid chatLogId, const fig::chat::ChatStaging& staging)
	{
		ChatOptions options = Constants::LLM::DefaultChatOptions; 

		// Create instance
		if (chatInstanceId.empty())
		{
			auto [instance, log] = Global::GetUserContent().CreateChat(staging);
			chatInstanceId = instance;
			chatLogId = log;
		}
		else
		{
			options.flags.Unset(ChatOptions::Flag::GreetUser); // Don't greet
		}

		auto pLLM = Global::GetLLMInstance();
		if (pLLM->IsInitialized())
		{
			// Shutdown backend
			pLLM->Shutdown();
			LeaveChat();
		}

		// Initialize backend
		_pActiveSession = std::make_shared<fig::chat::ChatSession>();
		_pActiveSession->Initialize(staging, Constants::LLM::DefaultChatOptions, chatInstanceId, chatLogId);
		_chatInstanceId = chatInstanceId;
		_chatLogId = chatLogId;

		LLMChatArguments llmArgs {
			.wpSession = _pActiveSession,
			.options = options,
		};
		pLLM->Initialize(llmArgs);

		PushEvent(UserEvent::ChatSessionStarted);
		return ChatError::NoError;
	}

	EventResult ChatOrchestrator::ProcessEvent(fig::event& event)
	{
		if (IsUserEvent(event, UserEvent::LLMChatUnloaded))
		{
			LeaveChat();
		}
		else if (IsUserEvent(event, UserEvent::LLMModelUnloaded))
		{
			LeaveChat();
			Global::SetLLMInstance(nullptr);
		}
		else if (IsUserEvent(event, UserEvent::LLMModelLoaded))
		{
			if (_pendingAction.type == PendingAction::Type::StartChat)
			{
				StartNewCharacterChat(_pendingAction.assetId);
				_pendingAction = {};
			}
			else if (_pendingAction.type == PendingAction::Type::ResumeChat)
			{
				ResumeChat(_pendingAction.assetId);
				_pendingAction = {};
			}
		}
		return EventResult::Pass;
	}

	bool ChatOrchestrator::InitializeBackend()
	{
		auto& backend = Global::GetLLMBackend();

		if (not (backend.IsInitialized() or backend.IsInitializing()))
		{
			// Read model settings
			fig::data::ModelSettings modelSettings {};
			if (auto try_model_settings = Global::GetUserContent().GetActiveModelSettings())
				modelSettings = try_model_settings.value();
			else
			{
				if constexpr (Debugging)
				{
					fig::data::ModelSettings modelSettings;
					if (Success(modelSettings.LoadFromXml(fig::path { "./import/model_settings.xml" })))
					{
						fig::bytes buffer;
						modelSettings.SaveToXml(buffer);
						Global::GetUserContent().GetAssets().CreateAsset(fig::io::AssetType::ModelSettings, buffer);
						LogLn("No model settings. Created!");
						
						return InitializeBackend(); // Try again
					}
				}
				else
				{
					LogLn("No model settings.");
					PushEvent(UserEvent::LLMModelLoadFailure);
				}
				return false;
			}

			return backend.Initialize(modelSettings,
				[this](int percent) {
					PushEvent(UserEvent::LLMModelLoadingProgress, percent);
				},
				[this, &backend](bool bSuccess) {
					if (bSuccess)
					{
						Global::SetLLMInstance(backend.CreateInstance()); //! @hmm
					}
				});
		}
		return false;
	}

	bool ChatOrchestrator::ShutdownBackend()
	{
		auto& backend = Global::GetLLMBackend();
		if (backend.IsInitialized())
		{
			backend.Shutdown();
			return true;
		}
		return false;
	}
}