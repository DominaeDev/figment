#pragma once

#include "gui/CardListScreen.h"

namespace fig::gui
{
	class CharacterScreen : public CardListScreen<fig::data::Character>
	{
	public:
		CharacterScreen(Frame* pParent);

	protected:
		EventResult OnEvent(fig::event& event) override;

		void ShowSortingMenu() noexcept override;
		void ShowFilteringMenu() noexcept override;

		std::pair<FilterFlags, bool> GetFiltering() const noexcept override;

		std::vector<fig::string> GetTopTags(size_t count);

		FilterFlags _filter;
		std::unordered_set<fig::string> _filterTags {};
	};

	template <>
	constexpr ScreenType ScreenTypeOf<CharacterScreen> = ScreenType::Home;

}
