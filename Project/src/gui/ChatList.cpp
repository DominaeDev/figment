#include <pch.h>
#include "gui/ChatList.h"
#include "gui/Area.h"
#include "app/AppState.h"
#include "gui/VerticalSizer.h"
#include "gui/ChatListItem.h"
#include "llm/ChatOrchestrator.h"

using namespace fig::io;
using namespace fig::user;

namespace fig::gui
{
	static constexpr fig::coord TopMargin = 8;
	static constexpr fig::coord Spacing = 8;
	static constexpr fig::coord BottomMargin = 120;

	static constexpr std::array<fig::string_view, 6> TimeBucketLabels {
		"Just now",
		"Earlier today",
		"Yesterday",
		"Past week",
		"Past month",
		"Older than a month",
	};

	ChatList::ChatList(ControlPtr pParent) : ScrollPanel(pParent)
	{
		_pVerticalSizer = SetSizer<VerticalSizer>();
		SetTopPadding(TopMargin);
		SetBottomPadding(BottomMargin);

		EnableClipping(true);
		EnableCulling(true);
	}

	ChatList::TimeBucket ChatList::GetTimeBucket(fig::timestamp then, fig::timestamp now) noexcept
	{
		auto minDiff = (now.to_local() - then.to_local()).minutes();
		auto monthDiff = (now.to_local() - then.to_local()).months();

		auto thenDay = std::chrono::floor<std::chrono::days>(static_cast<std::chrono::local_time<std::chrono::milliseconds>>(then));
		auto nowDay = std::chrono::floor<std::chrono::days>(static_cast<std::chrono::local_time<std::chrono::milliseconds>>(now));
		auto dayDiff = nowDay - thenDay;

		if (minDiff < 10)
			return TimeBucket::LessThan5Minutes;
		else if (dayDiff < std::chrono::days(1))
			return TimeBucket::LessThan1Day;
		else if (dayDiff < std::chrono::days(2))
			return TimeBucket::LessThan2Days;
		else if (dayDiff < std::chrono::days(7))
			return TimeBucket::LessThan1Week;
		else if (monthDiff < 1)
			return TimeBucket::LessThan1Month;
		return TimeBucket::Older;
	}

	void ChatList::ShowAllChats()
	{
		auto chats = Global::GetUserContent().GetAllChats()
			| std::ranges::to<std::vector>();
		ShowChats(chats);
	}

	void ChatList::ShowChatsWith(const fig::uuid& characterId)
	{
		auto chats = Global::GetUserContent().GetChatsWith(characterId)
			| std::ranges::to<std::vector>();
		ShowChats(chats);
	}

	void ChatList::ShowChats(const fig::io::ChatCollection& chats)
	{
		Clear();

		static auto fnGetParticipantNames = [](const fig::data::ChatInstance& chat)
		{
			std::unordered_set<fig::string> names;
			for (auto& id : chat.characterIds)
			{
				if (auto try_name = Global::GetUserContent().GetCharacterName(id))
					names.insert(lcase(*try_name));
			}
			if (auto try_user = Global::GetUserContent().GetCharacterName(chat.userId))
				names.insert(lcase(*try_user));
			return names;
		};

		auto now = fig::now();
		_items = chats
			| std::views::transform([&](auto&& pair) {
				auto& chatInstance = pair.first;
				auto& chatLog = pair.second[0];
				return Item {
					.chatInstanceId = chatInstance.assetId,
					.chatLogId = chatLog.assetId,
					.createdAt = chatLog.createdAt,
					.updatedAt = chatLog.updatedAt,
					.participants = fnGetParticipantNames(chatInstance.instance.get()),
					.timeBucket = GetTimeBucket(chatLog.updatedAt, now),
				};
			})
			| std::ranges::to<std::vector>();

		for (auto& item : _items)
		{
			auto pListItem = CreateControl<ChatListItem>(item.chatInstanceId, item.chatLogId);
			pListItem->SetDelegate([this](ChatListItem& item, ChatListItemEvent event) { OnItemEvent(item, event); });
			item.pListItem = pListItem;
		}

		Reorder();
	}

	fig::observer_ptr<Control> ChatList::CreateHeader(fig::string_view text)
	{
		auto pPanel = CreateControl<Area>();
		pPanel->SetMaxWidth(Constants::GUI::ChatList::Width);
		pPanel->SetHeight(40);

		auto pLabel = pPanel->CreateControl<StaticText>("", FontFace::Italic, 18.0);
		pLabel->SetTextAndResize(text);
		pLabel->CenterVertically();
		_labels.push_back(pPanel);
		return pPanel;
	}

	void ChatList::Clear()
	{
		DestroyChildren();
		ResetScroll();
		_items.clear();
		_labels.clear();
	}

	void ChatList::OnScroll()
	{
		PushEvent(UserEvent::Scrolling);
	}

	fig::coord ChatList::GetExtent() const
	{
		if (_children.empty())
			return 0;

		fig::coord maxY = 0;
		for (auto& item : _items)
		{
			if (item.pListItem->IsLayoutEnabled())
				maxY = std::max(maxY, item.pListItem->GetBottom());
		}
		return maxY;
	}

	void ChatList::SetFilter(const fig::string& search_string) noexcept
	{
		_filterString = search_string;

		Reorder();
		ResetScroll();
	}

	void ChatList::Sort(SortBy sortBy, OrderBy orderBy)
	{
		auto fnCompare = [](const fig::timestamp& a, const fig::timestamp& b) -> int {
			return a < b ? -1 : (a > b ? 1 : 0);
		};
		auto fnCompareCount = [](uint32_t a, uint32_t b) -> int {
			return a < b ? -1 : (a > b ? 1 : 0);
		};

		std::ranges::stable_sort(_items, [&](const Item& a, const Item& b) -> bool {
			int cmp = 0;
			switch (sortBy)
			{
				case SortBy::CreatedAt:
					cmp = fnCompare(a.createdAt, b.createdAt);
					break;
				case SortBy::UpdatedAt:
					cmp = fnCompare(a.updatedAt, b.updatedAt);
					break;
			}
			if (orderBy == OrderBy::Descending)
				cmp *= -1;
			return cmp < 0;
		});
	}

	bool ChatList::Item::FindParticipant(const SearchQuery& query) noexcept
	{
		for (auto& word : query.terms)
		{
			auto it = std::ranges::lower_bound(participants, word);
			if (it == participants.end() or not it->starts_with(word))
				return false;
		}
		return true;
	}

	void ChatList::Filter(ChatFilterFlags filterBy, const fig::string& search_string)
	{
		SearchQuery query { search_string };

		for (auto& item : _items)
		{
			if (!item.pListItem)
			{
				item.filtered = false;
				continue;
			}
			item.filtered = not item.pListItem->MatchesFlags(filterBy)
				or not (item.FindParticipant(query) or item.pListItem->MatchesSearch(query));
		}
	}

	void ChatList::Reorder()
	{
		// Filter
		auto filterBy = Global::GetUserSettings().GetFlags<ChatFilterFlags>(UserSetting::Interface::ChatList::Filtering, DefaultChatFilterFlags, ChatFilterFlagMapping);
		Filter(filterBy, _filterString);

		// Sort
		auto sortBy = Global::GetUserSettings().GetEnum<SortBy>(UserSetting::Interface::ChatList::Sorting, SortBy::LastUsedAt);
		auto orderBy = Global::GetUserSettings().GetEnum<OrderBy>(UserSetting::Interface::ChatList::Ordering, OrderBy::Default);
		Sort(sortBy, orderBy);

		auto chatsByTime = _items
			| std::views::filter([](auto& it) { return not it.filtered; })
			| std::views::transform([](auto& it) { return &it; })
			| std::ranges::to<std::vector>()
			| fig::group_by([](auto it) { return it->timeBucket; });

		_pVerticalSizer->RemoveAll();

		// Destroy labels
		for (auto& pLabel : _labels)
			DestroyChild(pLabel);
		_labels.clear();

		for (auto& item : _items)
		{
			item.pListItem->SetVisible(false);
			item.pListItem->EnableLayout(false);
			item.pListItem->SetEnabled(false);
		}

		int32_t numItems = 0;

		for (auto& kvp : chatsByTime)
		{
			auto bucket = kvp.first;
			auto& items = kvp.second;

			if (numItems++ > 0)
				_pVerticalSizer->AddSpacer(Spacing);

			// Header
			auto pHeader = CreateHeader(TimeBucketLabels[static_cast<size_t>(bucket)]);
			_pVerticalSizer->Add(pHeader, 0, SizerFlag::AlignCenterHorizontal | SizerFlag::Expand | SizerFlag::Right, 18);

			// Chats
			for (size_t i = 0uz; i < items.size(); i++)
			{
				auto& item = *items[i];
				auto& pListItem = item.pListItem;

				if (i > 0)
					_pVerticalSizer->AddSpacer(Spacing);

				if (item.timeBucket <= TimeBucket::LessThan1Day)
					pListItem->SetTime(item.updatedAt.get_time_string());
				else if (item.timeBucket < TimeBucket::LessThan1Week)
					pListItem->SetTime(std::format("{}, {}", item.updatedAt.weekday(), item.updatedAt.get_time_string()));
				else
					pListItem->SetTime(item.updatedAt.get_date_string());
				
				pListItem->SetVisible(true);
				pListItem->EnableLayout(true);
				pListItem->SetEnabled(true);
				_pVerticalSizer->Add(pListItem, 0, SizerFlag::AlignCenterHorizontal | SizerFlag::Expand | SizerFlag::Right, 18);
			}
		}

		if (numItems == 0)
		{
			auto pHeader = CreateHeader("No chats");
			_pVerticalSizer->Add(pHeader, 0, SizerFlag::AlignCenterHorizontal | SizerFlag::Expand | SizerFlag::Right, 18);
		}

		InvalidateLayout();
	}

	void ChatList::OnItemEvent(ChatListItem& item, ChatListItemEvent event)
	{
		Item* pItem = nullptr;
		size_t index {};
		if (auto itFind = std::ranges::find(_items, &item, [](auto&& i) { return i.pListItem.get(); }); itFind != std::ranges::cend(_items))
		{
			pItem = &(*itFind);
			index = std::distance(_items.begin(), itFind);
		}
		else
			return;

		switch (event)
		{
		case ChatListItemEvent::Refresh:
			Reorder();
			break;
		case ChatListItemEvent::Delete:
			DeleteChat(*pItem);
			break;
		case ChatListItemEvent::DeleteArchive:
			DeleteArchivedChats();
			break;
		}
	}

	void ChatList::DeleteChat(Item& item)
	{
		if (non_empty(item.chatLogId) and item.chatLogId == Global::GetChatOrchestrator().GetActiveChatIds().second)
		{
			ShowDialogBox("Cannot delete an active chat.", DialogBoxType::Ok);
			return;
		}

		if (Global::GetUserContent().DeleteAsset(item.chatInstanceId))
		{
			auto pListItem = item.pListItem;
			if (fig::erase_if(_items, [id = item.chatInstanceId](auto&& i) { 
				return i.chatInstanceId == id;
			}))
			{
				DestroyChild(pListItem);
				Reorder();
			}
		}
	}

	void ChatList::DeleteArchivedChats()
	{
		auto archivedChats = Global::GetUserContent().GetAssets().FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance))
			| std::views::filter([](auto&& a) { return a.get().IsHidden(); })
			| std::views::transform([](auto&& a) { return a.get().id; })
			| std::ranges::to<std::vector>();

		if (Global::GetUserContent().DeleteAssets(archivedChats) != 0uz)
		{
			for (int32_t i = toI(_items.size()) - 1; i >= 0; --i)
			{
				auto& item = _items[i];
				if (std::ranges::contains(archivedChats, item.chatInstanceId))
				{
					DestroyChild(item.pListItem);
					_items.erase(_items.cbegin() + toUZ(i));
				}
			}

			Reorder();
		}
	}
}