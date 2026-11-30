#include <pch.h>
#include "gui/InfoPanel.h"
#include "gui/AppResources.h"
#include "gui/LineBorderRenderer.h"
#include "gui/KeyboardMods.h"
#include "gui/ImageWithMask.h"
#include "gui/ResizeableImageViewport.h"
#include "gui/ResizeHandle.h"
#include "gui/TexturedBorderRenderer.h"
#include "gui/ButtonWithIcon.h"
#include "gui/CharacterDetailsPanel.h"
#include "gui/PortraitImageCarousel.h"
#include "chat/ChatSession.h"
#include "io/ContentManager.h"

using namespace fig::chat;
using namespace fig::data;
using namespace fig::io;

namespace fig::gui
{
	InfoPanel::InfoPanel(ControlPtr pParent) : Panel(pParent)
	{
		SetWidth(Constants::GUI::InfoPanel::DefaultWidth);
		SetBackgroundColor(Color::SidePanelBackground);

		_pExpandedRoot = CreateControl<Area>();
		_pCollapsedRoot = CreateControl<Area>();

		auto pGradient = _pExpandedRoot->CreateControl<HorizontalGradient>(fig::color_ref(Color::SidePanelGradient).WithAlpha(0.8f), fig::color_ref(Color::SidePanelGradient).WithAlpha(0.0f));
		_pGradient = pGradient;

		_pCollapseButton = _pCollapsedRoot->CreateControl<ButtonWithIcon>(Icon::EXPAND_ARROW_LEFT, false);
		_pCollapseButton->SetSize(36, 36);
		_pCollapseButton->SetX(3);
		_pCollapseButton->SetY((Constants::GUI::SidePanel::HeaderHeight - _pCollapseButton->GetHeight()) / 2);
		_pCollapseButton->SetDelegate([this]() { _bExpanded ? Collapse() : Expand(); });

		_pViewport = _pExpandedRoot->CreateControl<ResizeableImageViewport>();
		_pViewport->SetResizedDelegate([](fig::coord size) { Global::GetUserSettings().SetInt(UserSetting::Interface::Chat::ImageSize, size); });
		_pViewport->SetHeight(Constants::GUI::InfoPanel::DefaultImageSize);

		_pImageCarousel = _pViewport->CreateControl<PortraitImageCarousel>(50, 64);
		_pImageCarousel->SetSize(_pViewport->GetWidth(), 100);
		_pImageCarousel->SetDelegate([this](fig::uuid assetId) { SetImage(assetId); });

		_pCharacterDetails = _pExpandedRoot->CreateControl<CharacterDetailsPanel>();
		
		_pBottomPanel = _pExpandedRoot->CreateControl<Panel>();
		_pBottomPanel->SetBorderRenderer<LineBorderRenderer>(Color::Border, Direction::North);
		_pBottomPanel->SetHeight(180);

		auto pMainSizer = _pExpandedRoot->SetSizer<VerticalSizer>();
		pMainSizer->Add(_pViewport, -1, SizerFlag::Expand | SizerFlag::Greedy | SizerFlag::All, 6);
		pMainSizer->Add(_pCharacterDetails, -1, SizerFlag::Fill | SizerFlag::Right | SizerFlag::Left | SizerFlag::Bottom, 6);
		pMainSizer->Add(_pBottomPanel, 0, SizerFlag::Expand);

		_pResizeHandle = CreateControl<ResizeHandle>(Direction::West);
		_pResizeHandle->SetDelegate([this](fig::coord size) { Resize(size); });
		_pResizeHandle->SetClickDelegate([this]() { _bExpanded ? Collapse() : Expand(); });

		_bExpanded = false;
		Expand();
	}

	EventResult InfoPanel::OnEvent(fig::event& event)
	{
		if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)
		{
			SDL_KeyboardEvent& keyEvent = event.key;
			KeyboardMods mods { event };

			if (keyEvent.down and not keyEvent.repeat)
			{
				if (keyEvent.key == SDLK_RIGHT and mods.Alt)
				{
					_bExpanded ? Collapse() : Expand();
					return EventResult::Handled;
				}
			}
		}
		
		if (IsUserEvent(event, UserEvent::ScreenActivated))
		{
			if (Global::IsSignedIn())
			{
				Global::GetUserSettings().GetBool(UserSetting::Interface::Chat::InfoPanelCollapsed) ? Collapse() : Expand();

				if (_bExpanded)
				{
					auto size = Global::GetUserSettings().GetInt(UserSetting::Interface::Chat::InfoPanelWidth, Constants::GUI::InfoPanel::DefaultWidth);
					fig::coord closestWidth = *std::ranges::min_element(Constants::GUI::InfoPanel::Widths, {}, [size](fig::coord width) { return std::abs(width - size); });
					SetWidth(closestWidth);
					EventResult::Continue;
				}

				if (_pViewport)
					_pViewport->SetHeight(Global::GetUserSettings().GetInt(UserSetting::Interface::Chat::ImageSize));
			}
		}

		return EventResult::Pass;
	}

	void InfoPanel::Expand() noexcept
	{
		if (_bExpanded)
			return;
		_bExpanded = true;

		if (Global::IsSignedIn())
		{
			Global::GetUserSettings().SetBool(UserSetting::Interface::Chat::InfoPanelCollapsed, false);
			auto size = Global::GetUserSettings().GetInt(UserSetting::Interface::Chat::InfoPanelWidth, Constants::GUI::InfoPanel::DefaultWidth);
			fig::coord closestWidth = *std::ranges::min_element(Constants::GUI::InfoPanel::Widths, {}, [size](fig::coord width) { return std::abs(width - size); });
			SetWidth(closestWidth);
		}
		else
			SetWidth(Constants::GUI::InfoPanel::DefaultWidth);

		SetBackgroundColor(Color::SidePanelBackground);

		_pExpandedRoot->Cull(false);
		_pCollapsedRoot->Cull(true);

		auto pTopSizer = SetSizer<VerticalSizer>();
		pTopSizer->Add(_pExpandedRoot, -1, SizerFlag::Expand | SizerFlag::Fill);

		PushEvent(UserEvent::SidePanelResized);
	}

	void InfoPanel::Collapse() noexcept
	{
		if (not _bExpanded)
			return;
		_bExpanded = false;

		if (Global::IsSignedIn())
			Global::GetUserSettings().SetBool(UserSetting::Interface::Chat::InfoPanelCollapsed, true);

		SetWidth(42);
		SetBackgroundColor(Color::AppBackground);

		_pExpandedRoot->Cull(true);
		_pCollapsedRoot->Cull(false);

		auto pTopSizer = SetSizer<VerticalSizer>();
		pTopSizer->Add(_pCollapsedRoot, -1, SizerFlag::Expand | SizerFlag::Fill);

		PushEvent(UserEvent::SidePanelResized);
	}

	void InfoPanel::SetImage(const fig::uuid& assetId)
	{
		if (auto try_image = Global::GetUserContent().GetTexture(assetId, GetSDLRenderer()))
		{
			_pViewport->SetTexture((*try_image).get());
		}
	}

	void InfoPanel::ClearImage() noexcept
	{
		_pViewport->SetTexture(nullptr);
		_pImageCarousel->Clear();
	}

	void InfoPanel::OnSize()
	{
		if (_pResizeHandle)
			_pResizeHandle->FillParent();
	}

	void InfoPanel::Resize(fig::coord size) noexcept
	{
		if (_bExpanded and size < 80)
			Collapse();
		else if (not _bExpanded and size > 200)
			Expand();
		
		if (_bExpanded)
		{
			fig::coord closestWidth = *std::ranges::min_element(Constants::GUI::InfoPanel::Widths, {}, [size](fig::coord width) { return std::abs(width - size); });

			if (GetWidth() != closestWidth)
			{
				SetWidth(closestWidth);
				Global::GetUserSettings().SetInt(UserSetting::Interface::Chat::InfoPanelWidth, closestWidth);
				PushEvent(UserEvent::SidePanelResized);
			}
		}
	}

	void InfoPanel::OnAfterLayout()
	{
		constexpr fig::coord kGradientSize = 8;
		if (_pGradient)
			_pGradient->SetSize(kGradientSize, GetHeight());

		if (_pImageCarousel)
		{
			_pImageCarousel->SetWidth(_pViewport->GetWidth());
			_pImageCarousel->SetHeight(std::max(_pViewport->GetHeight() / 2, 100));
			_pImageCarousel->SetY(_pViewport->GetHeight() - _pImageCarousel->GetHeight());
			_pImageCarousel->ShutUp();
		}

	}

	void InfoPanel::SetSession(std::weak_ptr<fig::chat::ChatSession> wpSession)
	{
		if (auto pSession = wpSession.lock())
		{
			auto botId = pSession->GetCharacterIdOf(Role::Bot1);
			SetCharacter(botId);
		}
		else
		{
			ClearImage();
			_pCharacterDetails->Clear();
		}
	}

	void InfoPanel::SetCharacter(const fig::uuid& characterId)
	{
		if (auto try_portrait = Global::GetUserContent().GetLargePortraitForCharacter(characterId))
			SetImage((*try_portrait).id);
		else
			ClearImage();

		if (auto try_character = Global::GetUserContent().Get<Character>(characterId))
		{
			_pCharacterDetails->SetCharacter(*try_character);
			_pImageCarousel->LoadCharacterPortraits(characterId);
		}
	}

	void InfoPanel::OnUpdate(float fElapsed)
	{
		if (_pViewport and _pViewport->IsTransforming())
		{
			if (_pImageCarousel)
				_pImageCarousel->ShutUp();
		}
	}
}