#include <pch.h>
#include "gui/CharacterDetailsPanel.h"
#include "gui/TexturedBorderRenderer.h"
#include "gui/AppResources.h"

namespace fig::gui
{
	constexpr fig::coord Margin = 6;

	CharacterDetailsPanel::CharacterDetailsPanel(ControlPtr pParent) : ScrollPanel(pParent)
	{
		_pHeader = CreateControl<StaticText>("", FontFace::Default, 18.5, false);
		_pHeader->EnableEllipsis(true);

		_pDescription = CreateControl<StaticText>("", FontFace::Default, 14.0, true);
		_pDescription->EnableWordWrap(true);

		auto pTopSizer = SetSizer<VerticalSizer>();
		pTopSizer->AddSpacer(2);
		pTopSizer->Add(_pHeader, 0, SizerFlag::Expand | SizerFlag::Right | SizerFlag::Left, Margin);
		pTopSizer->AddSpacer(4);
		pTopSizer->Add(_pDescription, 0, SizerFlag::Expand | SizerFlag::Right | SizerFlag::Left, Margin);

		auto pBorder = SetBorderRenderer<TexturedBorderRenderer>(Resource::ROUNDED_BORDER_6PX, 8);
		pBorder->SetColor(Color::Border);

		EnableClipping(true);
		EnableCulling(true);

		if constexpr (Debugging)
		{
			_pHeader->SetText("Character name");
			_pDescription->SetText(
				"Consequatur vel blanditiis et rem. Repellendus quas optio autem et aliquam dolorum pariatur esse. Ex est eius fuga. Alias non officia qui officiis ducimus. Aut placeat sint nam reprehenderit temporibus sunt quae consectetur. Qui et voluptas eum neque pariatur et.\n"
				"\n"
				"Non saepe odit beatae non odit aut qui. Iusto et vero dolores ut voluptatibus voluptatem non. Ratione optio eveniet aspernatur architecto id incidunt voluptas.\n"
				"\n"
				"Provident dolorem saepe quod qui exercitationem consequatur voluptate non. Optio labore consequatur ipsa. A expedita dicta sunt enim quae. Quia omnis magni eius rem est et sed eligendi.");
		}

	}

	void CharacterDetailsPanel::SetCharacter(const fig::data::Character& character)
	{
		_pHeader->SetText(character.GetSpokenName());
		_pDescription->SetText(truncate(strip_emoji(character.GetAboutDescription()), 1024));
	}

	void CharacterDetailsPanel::Clear()
	{
		_pHeader->SetText("");
		_pDescription->SetText("");
	}

	fig::coord CharacterDetailsPanel::GetExtent() const
	{
		if (_children.empty())
			return 0;

		auto& bottomItem = _children.back();
		return bottomItem->GetY() + bottomItem->GetHeight();
	}

	void CharacterDetailsPanel::OnSize()
	{
		_pDescription->SetTextWrapWidth(_pDescription->GetWidth());
	}


}