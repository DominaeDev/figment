#include <pch.h>
#include "gui/LoadModelWidget.h"
#include "gui/ImageWithMask.h"
#include "gui/AppResources.h"
#include "gui/ButtonWithIcon.h"
#include "gui/PlayButton.h"
#include "gui/MainFrame.h"
#include "gui/CustomRenderers.h"
#include "app/AppState.h"
#include "llm/LLMBackend.h"
#include "llm/LLMInstance.h"
#include "llm/ChatOrchestrator.h"

namespace fig::gui
{
	constexpr int32_t ProgressBarHeight = 5;

	LoadModelWidget::LoadModelWidget(ControlPtr pParent) noexcept : Panel(pParent)
	{
		SetForegroundColor(Color::SidePanelForeground);

		_pProgressBar = CreateControl<Panel>();
		_pProgressBar->SetBackgroundRenderer<SolidFillRenderer>(Color::ProgressBarFill);

		_pLoadButton = CreateControl<PlayButton>();
		_pLoadButton->SetDelegate(std::bind(&LoadModelWidget::OnButtonPressed, this));

		_pLabel = CreateControl<StaticText>(fig::strings::LoadModelWidget::NotReady, FontFace::Default, 14.0, false);
		_pLabel->SetHeight(20);
		_pLabel->EnableEllipsis(true);

		_pSettingsButton = CreateControl<ButtonWithIcon>(Icon::SETTINGS, false);
		_pSettingsButton->SetTheme(ButtonThemes::SidePanel);
		_pSettingsButton->SetSize(36, 36);
		_pSettingsButton->CenterVertically();

		SetBorderRenderer<LineBorderRenderer>(Color::Border,  Direction::North);

		if (Global::IsLLMInitialized())
		{
			_pLabel->SetText(fig::strings::LoadModelWidget::ModelLoaded);
			_pLoadButton->SetIconState(PlayButton::IconState::Stop);
		} 
		else if (Global::IsLLMInitializing())
		{
			_pLabel->SetText(fig::strings::LoadModelWidget::ModelLoading);
			_pLoadButton->SetIconState(PlayButton::IconState::Spinner);
		}

	}

	void LoadModelWidget::OnSize()
	{
		if (_pLoadButton)
		{
			_pLoadButton->SetX(14);
			_pLoadButton->CenterVertically();
		}

		if (_pLabel)
		{
			_pLabel->SetX(66);
			_pLabel->CenterVertically();
			_pLabel->SetWidth(GetWidth() - _pLabel->GetX() - 34);
		}

		if (_pSettingsButton)
		{
			_pSettingsButton->SetX(GetWidth() - _pSettingsButton->GetWidth() - 4);
			_pSettingsButton->CenterVertically();
		}

		SetProgress(_fProgress);
	}

	void LoadModelWidget::Reset()
	{
		_pLabel->Reset();
	}

	EventResult LoadModelWidget::OnEvent(fig::event& event)
	{
		if (IsUserEvent(event, UserEvent::LLMModelLoading))
		{
			_pLabel->SetText(fig::strings::LoadModelWidget::ModelLoading);
			_pLoadButton->SetIconState(PlayButton::IconState::Spinner);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMModelLoadingProgress))
		{
			_pLabel->SetText(std::format("{} {}%", fig::strings::LoadModelWidget::ModelLoading, event.user.code));
			_pLoadButton->SetIconState(PlayButton::IconState::Spinner);
			SetProgress(toF(event.user.code) / 100.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMModelLoaded))
		{
			_pLabel->SetText(fig::strings::LoadModelWidget::ModelLoaded);
			_pLoadButton->SetIconState(PlayButton::IconState::Stop);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMModelUnloaded)
			or IsUserEvent(event, UserEvent::LLMModelLoadFailure))
		{
			_pLoadButton->SetIconState(PlayButton::IconState::Play);
			_pLabel->SetText(fig::strings::LoadModelWidget::NotReady);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMContextUnloaded)
			or IsUserEvent(event, UserEvent::LLMChatUnloaded))
		{
			_pLoadButton->SetIconState(PlayButton::IconState::Play);
			_pLabel->SetText(fig::strings::LoadModelWidget::ChatUnloaded);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMContextInitializationFailure)
			or IsUserEvent(event, UserEvent::LLMChatInitializationFailure))
		{
			_pLoadButton->SetIconState(PlayButton::IconState::Play);
			_pLabel->SetText(fig::strings::LoadModelWidget::ModelError);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMChatInitializing))
		{
			_pLabel->SetText(fig::strings::LoadModelWidget::ChatInitializing);
			_pLoadButton->SetIconState(PlayButton::IconState::Spinner);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::LLMChatInitialized))
		{
			_pLabel->SetText("Ready");
			_pLoadButton->SetIconState(PlayButton::IconState::Stop);
			SetProgress(0.0f);
			return EventResult::Continue;
		}
		return EventResult::Pass;
	}

	void LoadModelWidget::SetProgress(float fProgress)
	{
		_fProgress = fProgress;
		_pProgressBar->SetSize(toI(toF(GetWidth()) * fProgress), ProgressBarHeight);
		_pProgressBar->SetY(GetHeight() - _pProgressBar->GetHeight());
		_pProgressBar->SetVisible(fProgress > 0.0f);
	}

	void LoadModelWidget::OnButtonPressed()
	{
		auto& backend = Global::GetLLMBackend();

		if (backend.IsUnloaded())
		{
			MainFrame::GetInstance().InitializeModel();
		}
		else if (backend.GetReadyState() >= fig::llm::ReadyState::ModelLoaded)
		{
			if (auto pLLM = backend.GetInstance().lock())
			{
				if (not pLLM->IsInitialized())
					return; // Initializing
			}
			backend.Shutdown();
		} 

	}
}