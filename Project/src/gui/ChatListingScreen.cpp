#include <pch.h>
#include "gui/AppResources.h"
#include "gui/ChatListingScreen.h"
#include "gui/ChatList.h"
#include "gui/SearchBox.h"
#include "gui/Menu.h"
#include "gui/TexturedBorderRenderer.h"
#include "gui/ButtonWithIcon.h"
#include "app/AppState.h"
#include "user/UserManager.h"

using namespace fig::io;

namespace fig::gui
{
	constexpr ChatFilterFlags DefaultChatFilterFlags {};

	ChatListingScreen::ChatListingScreen(Frame* pParent) : Screen(pParent),
		_filter { DefaultChatFilterFlags }
	{
		auto pTopBar = CreateControl<Panel>();
		pTopBar->SetHeight(Constants::GUI::SidePanel::HeaderHeight);

		auto _pHeader = pTopBar->CreateControl<StaticText>("Chats", FontFace::Italic, 24, false);
		_pHeader->SetHeight(Constants::GUI::SidePanel::HeaderHeight);
		_pHeader->SetAlignment(TextAlignment::LeftCenter);

		_pSortingButton = pTopBar->CreateControl<ButtonWithIcon>(Icon::SORTING, false);
		_pSortingButton->SetTheme(ButtonThemes::TopBar);
		_pSortingButton->SetDelegate([this]() { ShowSortingMenu(); });

		_pFilteringButton = pTopBar->CreateControl<ButtonWithIcon>(Icon::FILTERING, true);
		_pFilteringButton->SetTheme(ButtonThemes::TopBar);
		_pFilteringButton->SetDelegate([this]() { ShowFilteringMenu(); });

		auto _pFilterTextBox = pTopBar->CreateControl<SearchBox>();
		_pFilterTextBox->SetPosition(0, 0);
		_pFilterTextBox->SetSize(192, 30);
		_pFilterTextBox->SetMaxWidth(192);
		_pFilterTextBox->SetTextChangedDelegate([this](fig::string_view s) {
			OnSearchFilter(s);
		});

		auto pTopSizer = pTopBar->SetSizer<HorizontalSizer>();
		pTopSizer->Add(_pHeader, 0, SizerFlag::AlignCenterVertical | SizerFlag::Left, 18);
		pTopSizer->AddStretchSpacer();
		pTopSizer->Add(_pSortingButton, 0, SizerFlag::AlignCenterVertical | SizerFlag::Right, 2);
		pTopSizer->Add(_pFilteringButton, 0, SizerFlag::AlignCenterVertical | SizerFlag::Right, 8);
		pTopSizer->Add(_pFilterTextBox, 0, SizerFlag::AlignCenterVertical | SizerFlag::Right, 8);

		_pChatList = CreateControl<ChatList>();

		auto mainSizer = SetSizer<VerticalSizer>();
		mainSizer->Add(pTopBar, 0, SizerFlag::Expand);
		mainSizer->Add(_pChatList, -1, SizerFlag::Fill | SizerFlag::Left, 12);

		InvalidateLayout();
	}

	void ChatListingScreen::OnUpdate(float fElapsed)
	{
		if (_fSearchTimer > 0.0f)
		{
			if ((_fSearchTimer -= fElapsed) <= 0.0f)
				_pChatList->SetSearchQuery(_search_text);
		}
	}

	void ChatListingScreen::ShowAllChats(bool bHidden)
	{
		if (not Global::IsSignedIn())
			return;

		_filteredCharacterName.clear();

		bHidden ? _filter.Set(ChatFilterFlag::Hidden) : _filter.Unset(ChatFilterFlag::Hidden);

		_pChatList->ShowAllChats();
		RefreshFilterButton();
	}

	void ChatListingScreen::ShowChatsWith(const fig::uuid& characterId, bool bAllowHidden)
	{
		if (not Global::IsSignedIn())
			return;

		_filteredCharacterName = Global::GetUserContent().GetCharacterName(characterId).value_or("Unknown");

		if (not bAllowHidden)
			_filter.Unset(ChatFilterFlag::Hidden);

		_pChatList->ShowChatsWith(characterId);
		RefreshFilterButton();
	}

	void ChatListingScreen::ShowSortingMenu() noexcept
	{
		auto ChangeSorting = [this](SortBy sorting) {
			Global::GetUserSettings().SetEnum<SortBy>(UserSetting::Interface::ChatList::Sorting, sorting);
			_pChatList->Reorder();
		};

		auto ChangeOrdering = [this](OrderBy ordering) {
			Global::GetUserSettings().SetEnum<OrderBy>(UserSetting::Interface::ChatList::Ordering, ordering);
			_pChatList->Reorder();
		};

		auto sortBy = Global::GetUserSettings().GetEnum<SortBy>(UserSetting::Interface::ChatList::Sorting, SortBy::Default);
		auto orderBy = Global::GetUserSettings().GetEnum<OrderBy>(UserSetting::Interface::ChatList::Ordering, OrderBy::Default);

		auto& menu = CreateMenu();
		menu.AddCheckItem("Sort by creation date", sortBy == SortBy::CreatedAt)
			.SetDelegate([ChangeSorting, this] { ChangeSorting(SortBy::CreatedAt); });
		menu.AddCheckItem("Sort by modified date", sortBy == SortBy::UpdatedAt)
			.SetDelegate([ChangeSorting, this] { ChangeSorting(SortBy::UpdatedAt); });
		menu.AddSeparator();
		menu.AddCheckItem("Ascending", orderBy == OrderBy::Ascending)
			.SetDelegate([ChangeOrdering, this] { ChangeOrdering(OrderBy::Ascending); });
		menu.AddCheckItem("Descending", orderBy == OrderBy::Descending)
			.SetDelegate([ChangeOrdering, this] { ChangeOrdering(OrderBy::Descending); });
		menu.AddSeparator();
		menu.AddItem("Reset")
			.SetDelegate([this] {
				Global::GetUserSettings().SetEnum<SortBy>(UserSetting::Interface::ChatList::Sorting, SortBy::Default);
				Global::GetUserSettings().SetEnum<OrderBy>(UserSetting::Interface::ChatList::Ordering, OrderBy::Default);
				_pChatList->Reorder();
			});

		menu.Show(fig::point { _pSortingButton->GetAbsoluteX(), _pSortingButton->GetAbsoluteY() + _pSortingButton->GetHeight() });
	}

	void ChatListingScreen::ShowFilteringMenu() noexcept
	{
		auto SetFilter = [this](ChatFilterFlags filtering) {
			_filter = filtering;
			_pChatList->SetFilter(_filter);
			RefreshFilterButton();
		};

		auto ToggleFilter = [this](ChatFilterFlag flag) {
			_filter.Flip(flag);
			_pChatList->SetFilter(_filter);
			RefreshFilterButton();
		};

		bool bShowHidden = _filter.IsSet(ChatFilterFlag::Hidden);

		auto& menu = CreateMenu();

		if (not _filteredCharacterName.empty())
		{
			menu.AddCheckItem(std::format("Character: {}", _filteredCharacterName), true)
				.SetDelegate([=, this] { 
					ShowAllChats(_filter.IsSet(ChatFilterFlag::Hidden));
				});
			menu.AddSeparator();
		}

		menu.AddCheckItem("Starred", _filter.IsSet(ChatFilterFlag::Starred))
			.SetEnabled(!bShowHidden)
			.SetDelegate([=, this] {
				ToggleFilter(ChatFilterFlag::Starred);
			});
		menu.AddCheckItem("Archived", bShowHidden)
			.SetDelegate([=, this] {
				ToggleFilter(ChatFilterFlag::Hidden);
			});

		menu.AddSeparator();

		menu.AddItem("Clear filters")
			.SetDelegate([=, this] {
				ShowAllChats();
			});
		menu.Show(fig::point { _pFilteringButton->GetAbsoluteX(), _pFilteringButton->GetAbsoluteY() + _pFilteringButton->GetHeight() });
	}

	void ChatListingScreen::OnSearchFilter(fig::string_view search_text)
	{
		if (search_text.size() < 2)
		{
			_pChatList->SetSearchQuery("");
			_search_text.clear();
			_fSearchTimer = 0.0f;
		}
		else
		{
			_search_text = fig::string { search_text };
			_fSearchTimer = 0.005f;
		}
	}

	void ChatListingScreen::RefreshFilterButton()
	{
		if ((_filter != DefaultChatFilterFlags) or !_filteredCharacterName.empty())
			_pFilteringButton->SetBorderRenderer<TexturedBorderRenderer>(Resource::ROUNDED_BORDER_6PX, 8)->SetColor(Color::BorderSelected);
		else
			_pFilteringButton->ClearBorderRenderer();
	}

	EventResult ChatListingScreen::OnEvent(fig::event& event)
	{
		if (IsUserEvent(event, UserEvent::UserSettingsChanged))
		{
			_pChatList->Reorder();
			return EventResult::Continue;
		}

		return Screen::OnEvent(event);
	}

	void ChatListingScreen::OnDeactivated()
	{
		_pChatList->Clear();
	}
}