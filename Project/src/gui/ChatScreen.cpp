#include <pch.h>
#include "gui/ChatScreen.h"

#include "gui/MainFrame.h"
#include "gui/GUICommon.h"
#include "gui/CustomRenderers.h"
#include "gui/ChatScroll.h"
#include "gui/ChatMessageWidget.h"
#include "gui/StatusBar.h"
#include "gui/AppResources.h"
#include "gui/VariableList.h"
#include "gui/InfoPanel.h"
#include "gui/ChatBackground.h"
#include "gui/ButtonWithIcon.h"
#include "gui/Slider.h"
#include "gui/BehindChat.h"
#include "gui/BackgroundSettingsPopOver.h"
#include "gui/VoiceSettingsPopOver.h"
#include "app/AppState.h"
#include "chat/ChatSession.h"
#include "chat/ChatCommands.h"
#include "chat/ChatCommandExecutor.h"
#include "chat/ChatFormatter.h"
#include "user/UserManager.h"
#include "io/AssetManager.h"
#include "io/Serialization.h"
#include "io/FileUtility.h"
#include "data/ChatInstance.h"
#include "llm/LLMBackend.h"
#include "llm/LLMInstance.h"
#include "llm/LLMUtility.h"
#include "llm/ChatOrchestrator.h"
#include "text/TextEvaluator.h"
#include "audio/AudioManager.h"

using namespace fig::llm;
using namespace fig::data;
using namespace fig::chat;
using namespace fig::io;

namespace fig::gui
{
	ChatScreen::ChatScreen(Frame* pParent) : Screen(pParent)
	{
		_pBackground = CreateControl<ChatBackground>();
		_pMainArea = CreateControl<Area>();

		auto pCenterArea = _pMainArea->CreateControl<Area>();
		pCenterArea->SetSize(Constants::GUI::ChatScrollWidth, -1);
		auto pCenterSizer = pCenterArea->SetSizer<VerticalSizer>();

		_pBehindChat = pCenterArea->CreateControl<BehindChat>();
		_pBehindChat->SetWidth(Constants::GUI::ChatScrollWidth + 200);
		_pBehindChat->SetAlpha(0.0f);

		_pInfoPanel = CreateControl<InfoPanel>();
		_pChatScroll = pCenterArea->CreateControl<ChatScroll>();

		_pTextBox = pCenterArea->CreateControl<TextInput>(FontFace::Default, Constants::GUI::ChatBoxFontSize, TextInput::Mode::Chat);
		_pTextBox->SetBackgroundColor(Color::Debug);
		_pTextBox->SetSize(Constants::GUI::ChatTextBoxWidth, 88);
		_pTextBox->SetMargins(8, 4, 4, 6);
		_pTextBox->EnableAutoSize(true);
		_pTextBox->SetMinRows(2);
		_pTextBox->SetMaxRows(8);

		_pBackgroundButton = _pMainArea->CreateControl<ButtonWithIcon>(Icon::CHAT_BACKGROUND);
		_pBackgroundButton->SetTheme(ButtonThemes::OverlayButton);
		_pBackgroundButton->SetDelegate([this] { ShowBackgroundSettings(); });

		_pVoiceButton = _pMainArea->CreateControl<ButtonWithIcon>(Icon::CHAT_VOICE);
		_pVoiceButton->SetTheme(ButtonThemes::OverlayButton);
		_pVoiceButton->SetDelegate([this] { ShowVoiceSettings(); });

		pCenterSizer->Add(_pChatScroll, -1, SizerFlag::Fill | SizerFlag::Bottom, 8);
		pCenterSizer->Add(_pTextBox, 0, SizerFlag::AlignBottom | SizerFlag::AlignCenterHorizontal);

		auto mainSizer = SetSizer<HorizontalSizer>();
		mainSizer->Add(_pMainArea, -1, SizerFlag::Fill);
		mainSizer->Add(_pInfoPanel, 0, SizerFlag::Expand);

		auto bgSizer = _pMainArea->SetSizer<HorizontalSizer>();
		bgSizer->AddStretchSpacer();
		bgSizer->Add(pCenterArea, 0, SizerFlag::Fill | SizerFlag::Bottom, 24);
		bgSizer->AddStretchSpacer();

		_pTextBox->SetEnterPressedDelegate([this](fig::string_view text) {
			if (auto command = ChatCommands::Parse(fig::string { text }); command.command != ChatCommand::Invalid)
			{
				_pTextBox->Clear();
				EnqueueCommand(command);
			}
			else
				_pTextBox->Clear();
		});

		auto pTextBoxBG = _pTextBox->SetBackgroundRenderer<TexturedBorderRenderer>(Resource::TEXTBOX_BG);
		pTextBoxBG->SetColor(Color::TextBoxBackground);
		pTextBoxBG->SetCornerScale(0.5f);
		pTextBoxBG->SetExtend(7.0f);

		auto pTextBoxBorder = _pTextBox->SetBorderRenderer<TexturedBorderRenderer>(Resource::TEXTBOX_BORDER);
		pTextBoxBorder->SetCornerScale(0.5f);
		pTextBoxBorder->SetExtend(7.0f);
		pTextBoxBorder->SetColor(Color::Border);

		if constexpr (Disabled)
		{
			_pVariableList = CreateControl<VariableList>();
			_pVariableList->SetPosition(10, 10);
			_pVariableList->SetVisible(false);

			std::map<fig::string, fig::string> test;
			test["Location"] = "Nice beach";
			test["Mood"] = "Terrible weather";
			_pVariableList->SetVariables(test);
		}
		
		InvalidateLayout();
	}

	void ChatScreen::SetSession(std::shared_ptr<fig::chat::ChatSession> pSession)
	{
		if (auto pSession = Global::GetChatOrchestrator().GetActiveSession())
		{
			_pChatScroll->SetSession(pSession);
			_pInfoPanel->SetSession(pSession);
			_pBackground->SetSession(pSession);
			_pBehindChat->SetVisible(true);
			_pBehindChat->SetAlpha(0.3f);
			
			_chatLogId = Global::GetChatOrchestrator().GetActiveChatIds().second;
		}
		else
		{
			_pChatScroll->SetSession({});
			_pInfoPanel->SetSession({});
			_pBackground->SetSession({});
			_chatLogId = {};
		}
	}

	void ChatScreen::OnUpdate(float fElapsed)
	{
#if ENABLE_AUTO_CHAT
		if (_bAutoChat) 
			AutoChat();
#endif
	}

	void ChatScreen::OnRender(fig::renderer_ptr pRenderer)
	{
		DrawBackground(pRenderer);
	}
	
	void ChatScreen::SetStatusBar(fig::string_view message)
	{
		MainFrame::GetInstance().SetStatusBar(toStr(message));
	}

	bool ChatScreen::OnCommand(ParsedChatCommand cmd)
	{
		fig::observer_ptr<const fig::chat::ChatStaging> pStaging {};
		if (auto staging = Global::GetChatOrchestrator().GetActiveStaging())
			pStaging = &(*staging);

		return ChatCommandExecutor::Execute(cmd,
			ChatCommandExecutor::Context {
				.pLLM = Global::GetLLMInstance(),
				.pStaging = pStaging,
				.pChatFrame = this,
			});
	}

#if ENABLE_AUTO_CHAT
	void ChatScreen::AutoChat()
	{
		auto& backend = Global::GetLLMBackend();
		static std::mt19937 rng {};
		static std::uniform_int_distribution<int> dist(0, 99);
		if (!backend.IsInitialized())
		{
			if (!backend.IsInitializing())
				MainFrame::GetInstance().InitializeModel();
			return;
		}

		if (auto pLLM = Global::GetLLMInstance().lock())
		{
			if (not pLLM->IsReadyAndAvailable())
				return;

			if (_autoScript.empty())
			{
				if (auto script = fig::io::ReadTextFile("resources/auto_script.txt"))
				{
					if (auto pSession = pLLM->GetSession().lock())
					{
						fig::string text = eval_text(script.value(), pSession->GetContext());
						_autoScript = split(text, '\n');
					}
				}
				_autoScriptIndex = 0;
				rng.seed(Constants::LLM::DebugSeed);
			}

			if (_autoScript.empty())
			{
				_bAutoChat = false;
				return;
			}

			if (_bStartedChat)
				return; // Wait for greeting

			string command;
			int roll = dist(rng);
			if (roll < 5)
				command = "/erase";
			else if (roll < 10)
				command = "/redo";
			else if (roll < 15)
				command = "/instruct They think for a moment.";
			else
			{
				command = _autoScript[_autoScriptIndex];
				_autoScriptIndex = ++_autoScriptIndex % _autoScript.size();
			}

			LogLn(std::format(">> Auto: {}", command));
			EnqueueCommand(ChatCommands::Parse(command));
		}
	}
#endif

	bool ChatScreen::OnKeyboardEvent(KeyboardEvent& event)
	{
		if (event.pressed)
		{
#if ENABLE_AUTO_CHAT
			if (event.key == SDLK_F5 && event.modifiers.None)
			{
				_bAutoChat = !_bAutoChat;
				return true;
			}
#endif
		}
		else // Release
		{
		}

		// LLM shortcuts
		if (auto pLLM = Global::GetLLMInstance().lock())
		{
			if (event.pressed)
			{
				switch (event.key)
				{
				case SDLK_F9:
					if (event.modifiers.None)
					{
						auto messageId = _pChatScroll->GetLastMessage();
						if (!pLLM->Continue(messageId.responseId, true))
							pLLM->Instigate(Role::Undefined, MessageType::Undefined); // Can't continue: Pass
						return true;
					}
					break;
				case SDLK_F10:
					if (event.modifiers.None)
					{
						pLLM->Halt();
						queue_clear(_commandQueue);
#if ENABLE_AUTO_CHAT
						_bAutoChat = false;
#endif		
						return true;
					}
					break;
#if _DEBUG
				case SDLK_F11:
					if (event.modifiers.None)
					{
						if (pLLM->IsInitialized())
							pLLM->DumpContext();
						return true;
					}
					break;
#endif
				case SDLK_TAB:
					if (event.modifiers.None)
					{
						if (pLLM->IsInitialized() and _pVariableList)
						{
							_pVariableList->SetVariables(pLLM->GetStateVariables());
							_pVariableList->SetVisible(!_pVariableList->IsEmpty());
						}
						return true;
					}
					break;
				}
			}
		}
		return false;
	}

	void ChatScreen::EnqueueCommand(ParsedChatCommand cmd)
	{
		if (auto pLLM = Global::GetLLMInstance().lock())
		{
			if (pLLM && pLLM->IsGenerating())
			{
				if (_commandQueue.size() < 3)
					_commandQueue.push(cmd);
			}
			else
				OnCommand(cmd);
		}
		else
		{
			if (_commandQueue.size() < 3)
				_commandQueue.push(cmd);

			// Typing into an unloaded chat -> resume it.
			if (not Global::GetChatOrchestrator().IsBusy())
				Global::GetChatOrchestrator().ResumeChat(_chatLogId);
		}
	}

	void ChatScreen::NextQueuedCommand()
	{
		while (!_commandQueue.empty())
		{
			ParsedChatCommand command = _commandQueue.front();
			_commandQueue.pop();

			if (OnCommand(command))
				break;
		}
	}

	EventResult ChatScreen::OnEvent(fig::event& event)
	{
		if (IsUserEvent(event, UserEvent::LLMChatInitialized))
		{
			SetSession(Global::GetChatOrchestrator().GetActiveSession());

			if (auto pLLM = Global::GetLLMInstance().lock())
			{
				if (_pVariableList)
				{
					_pVariableList->SetVariables(pLLM->GetStateVariables());
					_pVariableList->SetVisible(true);
				}
			}

			NextQueuedCommand();
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMChatUnloaded)
			or IsUserEvent(event, UserEvent::LLMChatInitializationFailure))
		{
			queue_clear(_commandQueue);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMModelUnloaded))
		{
			if (_pVariableList)
				_pVariableList->SetVisible(false);
			queue_clear(_commandQueue);
			#if ENABLE_AUTO_CHAT
			_bAutoChat = false;
			#endif
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMGenerationComplete))
		{
			if (auto pLLM = Global::GetLLMInstance().lock())
			{
				if (_pVariableList)
					_pVariableList->SetVariables(pLLM->GetStateVariables());
			}
			NextQueuedCommand();
		}
		else if (IsUserEvent(event, UserEvent::ScreenActivated))
		{
			_pTextBox->SetFocus(true);
		}
		else if (IsUserEvent(event, UserEvent::MenuClosed))
		{
			if (_popOverId == event.user.code)
			{
				ShowOverlayButtons(true);
			}
		}
		else if (IsUserEvent(event, UserEvent::ChatSessionEnded))
		{
			Global::GetAudioManager().StopAllSounds();
		}
		else if (IsUserEvent(event, UserEvent::EditMessage))
		{
			if (auto messageId = GetEventUUID(event); non_empty(messageId))
			{
				EditChatMessage(messageId);
			}
		}

		return Screen::OnEvent(event);
	}

	void ChatScreen::OnAfterLayout()
	{
		if (_pBehindChat)
		{
			_pBehindChat->SetHeight(GetHeight());
			_pBehindChat->CenterHorizontally();
		}

		if (_pBackgroundButton)
			_pBackgroundButton->SetX(_pBackgroundButton->GetParent()->GetWidth() - _pBackgroundButton->GetWidth() - 4);
		if (_pVoiceButton)
			_pVoiceButton->SetX(_pVoiceButton->GetParent()->GetWidth() - _pVoiceButton->GetWidth() - 46);
	}

	void ChatScreen::ShowBackgroundSettings()
	{
		if (auto pSession = Global::GetChatOrchestrator().GetActiveSession())
		{
			ShowOverlayButtons(false);
			auto pPopOver = new BackgroundSettingsPopOver(GetOwnerFrame(), pSession.get(), _pBackground, _pBehindChat);
			_popOverId = pPopOver->Show(fig::point { _pInfoPanel->GetAbsoluteX() - pPopOver->GetWidth() - 4, 4 });
		}
	}

	void ChatScreen::ShowVoiceSettings()
	{
		ShowOverlayButtons(false);

		auto pPopOver = new VoiceSettingsPopOver(GetOwnerFrame());
		_popOverId = pPopOver->Show(fig::point { _pInfoPanel->GetAbsoluteX() - pPopOver->GetWidth() - 4, 4 });
	}

	void ChatScreen::ShowOverlayButtons(bool bShow)
	{
		_pBackgroundButton->SetVisible(bShow);
		_pVoiceButton->SetVisible(bShow);
	}

	void ChatScreen::OnSize()
	{
		if (_pBackground)
		{
			_pBackground->SetAbsolutePosition(0, 0);
			_pBackground->SetSize(GetOwnerFrame()->GetSize());
			_pBackground->SetBoundingRect(_pMainArea->GetRect());
		}
	}

	void ChatScreen::EditChatMessage(const fig::uuid& messageId)
	{
		if (auto pSession = Global::GetChatOrchestrator().GetActiveSession())
		{
			if (auto message = pSession->GetMessageById(messageId))
			{
				_pTextBox->SetText(std::format("/edit {} {}", (fig::string)(*message).id.subMessageId, (*message).content));
			}
		}
	}
}