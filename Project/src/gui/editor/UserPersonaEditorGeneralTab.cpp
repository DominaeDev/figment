#include <pch.h>
#include "gui/editor/UserPersonaEditorGeneralTab.h"
#include "gui/editor/CharacterAttributeWidget.h"
#include "gui/editor/CharacterSmallPortraitWidget.h"
#include "gui/TextBox.h"
#include "gui/ButtonWithLabel.h"
#include "gui/HorizontalLine.h"
#include "gui/Menu.h"
#include "gui/GridSizer.h"
#include "gui/AppResources.h"
#include "gui/TexturedBorderRenderer.h"
#include "gui/NonOwningImageWithMask.h"
#include "gui/DefaultTextStyleProvider.h"
#include "data/Character.h"
#include "io/ContentManager.h"
#include "io/FileUtility.h"

using namespace fig::data;
using namespace fig::io;

namespace fig::gui
{
	size_t UserPersonaEditorGeneralTab::_nextAttributeIndex {};
	static constexpr size_t kMaxTraitCount = 10uz;
	static constexpr fig::point kTraitToggleSize { 129, 35 };

	UserPersonaEditorGeneralTab::UserPersonaEditorGeneralTab(ControlPtr pParent) : EditorTab(pParent)
	{
		SetMaxWidth(1280);

		_attributesInfo.LoadFromXml(fig::path { "resources/editor/attributes.xml"});
	}

	bool UserPersonaEditorGeneralTab::OnInit(CharacterEditorArgs args)
	{
		if (not (bool)args.pCharacter)
			return false;

		_pCharacter = args.pCharacter;
		_characterId = args.assetId;

		auto pSizer = SetSizer<VerticalSizer>();

		CreateHeader(this, pSizer, "Chat icon");
		InitSmallPortrait(pSizer);
		CreateHorizontalLine(this, pSizer);

		CreateHeader(this, pSizer, "General information");

		// Name(s)
		auto pNameSizer = new HorizontalSizer();
		auto pNameColumn1 = new VerticalSizer();
		auto pNameColumn2 = new VerticalSizer();
		pNameSizer->Add(pNameColumn1, 0, SizerFlag::FixedSize, 320);
		pNameSizer->Add(pNameColumn2, -1);
		CreateLabel(this, pNameColumn1, "First name");
		CreateTextBox(this, pNameColumn1, ValueBinding<fig::string>(&_pCharacter->name.first))
			->SetMaxWidth(300);

		CreateLabel(this, pNameColumn2, "Last name");
		CreateTextBox(this, pNameColumn2, ValueBinding<fig::string>(&_pCharacter->name.last))
			->SetMaxWidth(300);
		pSizer->Add(pNameSizer, 0, SizerFlag::FixedSize, 63);

		// Nickname / Age
		auto pNickSizer = new HorizontalSizer();
		auto pNickColumn1 = new VerticalSizer();
		auto pNickColumn2 = new VerticalSizer();
		pNickSizer->Add(pNickColumn1, 0, SizerFlag::FixedSize, 320);
		pNickSizer->Add(pNickColumn2, -1);

		CreateLabel(this, pNickColumn1, "Nickname / Alias");
		CreateTextBox(this, pNickColumn1, ValueBinding<fig::string>(&_pCharacter->name.nickname))
			->SetMaxWidth(300);

		CreateLabel(this, pNickColumn2, "Age");
		_pAge = CreateTextBox(this, pNickColumn2);
		_pAge->SetText(_pCharacter->GetAttribute("age").value_or(""));
		_pAge->SetMaxWidth(120);

		pSizer->Add(pNickSizer, 0, SizerFlag::FixedSize, 63);

		// Gender / Pronouns
		auto pGenderSizer = new HorizontalSizer();
		auto pGenderColumn1 = new VerticalSizer();
		auto pGenderColumn2 = new VerticalSizer();
		pGenderSizer->Add(pGenderColumn1, 0, SizerFlag::FixedSize, 320);
		pGenderSizer->Add(pGenderColumn2, -1);

		std::vector<fig::string> genders { "Male", "Female", "Non-binary" };
		std::vector<fig::string> pronouns { "Auto", "He/Him", "She/Her", "They/Them", "It/It" };
		CreateLabel(this, pGenderColumn1, "Gender");
		CreateComboBox(this, pGenderColumn1, genders, ValueBinding<Gender>(&_pCharacter->gender))
			->SetMaxWidth(300);

		CreateLabel(this, pGenderColumn2, "Pronouns");
		CreateDropList(this, pGenderColumn2, pronouns, ValueBinding<Pronouns>(&_pCharacter->pronouns))
			->SetMaxWidth(180);

		pSizer->Add(pGenderSizer, 0, SizerFlag::FixedSize, 63);

		// Brief
		CreateLabel(this, pSizer, "Brief");
		auto pDescription = CreateTextBox(this, pSizer, ValueBinding<fig::string>(&_pCharacter->brief), 4);
		pDescription->SetMaxWidth(620);
		pDescription->EnableAutoSize(true);
		pDescription->SetMinRows(2);
		pDescription->SetMaxRows(8);
		pDescription->SetPlaceholder("{name}'s favorite pastime is counting all the ways {their} day could go wrong." );
		pDescription->SetStyleProvider<DefaultTextStyleProvider>();

		CreateHorizontalLine(this, pSizer);

		// Attributes
		CreateHeader(this, pSizer, "Attributes");

		_pAttributeSizer = new VerticalSizer();
		pSizer->Add(_pAttributeSizer.get(), 0, SizerFlag::Expand | SizerFlag::Bottom, 8);

		for (auto& attribute : _pCharacter->GetAttributes())
		{
			if (attribute.id == Constants::CharacterAttributes::Age
				or attribute.id == Constants::CharacterAttributes::Gender)
				continue; // Skip

			AddAttribute(attribute);
		}

		pSizer->AddSpacer(6);

		auto pAddAttributeButton = CreateControl<ButtonWithLabel>("Add attribute");
		pAddAttributeButton->SetHeight(35);
		pAddAttributeButton->SetDelegate([this] { ShowAttributesMenu(); });
		pSizer->Add(pAddAttributeButton, 0);
		return true;
	}

	void UserPersonaEditorGeneralTab::ShowAttributesMenu()
	{
		auto usedAttributeIds = _items
			| std::views::transform([](auto&& i) { return i.attribute.id; })
			| std::ranges::to<std::unordered_set>();

		auto& menu = CreateMenu();
		menu.AddItem("New attribute")
			.SetDelegate([this]() { AddAttribute(); SetDirty(); });

		if (not _attributesInfo.groups.empty())
		{
			menu.AddSeparator();

			for (auto& group : _attributesInfo.groups)
			{
				auto& groupItem = menu.AddItem(group.name);

				for (auto& attribute : group.attributes)
				{
					auto& attributeItem = groupItem.AddItem(attribute.name);
					attributeItem.SetDelegate([this, attribute]() { AddAttribute(attribute); SetDirty(); });
					attributeItem.SetEnabled(not usedAttributeIds.contains(attribute.id));

					if (attribute.bBreak)
						groupItem.AddSeparator();
				}
			}
		}

		menu.Show();
	}

	fig::observer_ptr<CharacterAttributeWidget> UserPersonaEditorGeneralTab::AppendAttributeControl(CharacterAttribute& attribute, size_t index, const fig::string_list& options, fig::string_view placeholder)
	{
		auto pAttribute = CreateControl<CharacterAttributeWidget>(attribute.name, attribute.value, attribute.type, options, placeholder);
		pAttribute->SetButtonDelegate([this, index] { OnAttributeSettingsMenu(index); });
		pAttribute->SetEditNameDelegate([this, index](auto&& name) { OnRenamedAttribute(index, name); });
		pAttribute->SetMoveDelegate([this, index](auto&& dir) { OnMoveAttribute(index, dir, IsShiftDown()); });
		pAttribute->SetValueChangedDelegate([this] (auto&& _) { SetDirty(); });
		pAttribute->EnableRename(true);
		_pAttributeSizer->Add(pAttribute, 0, SizerFlag::Expand | SizerFlag::Bottom, 8);
		
		AddTabControl(pAttribute);

		return pAttribute;
	}

	fig::observer_ptr<CharacterAttributeWidget> UserPersonaEditorGeneralTab::AddAttribute(const CharacterAttributeInfo& info)
	{
		auto item = AttributeItem {
			.index = _nextAttributeIndex++,
			.attribute = CharacterAttribute {
				.id = info.id,
				.name = info.name,
				.value = info.value,
				.type = info.type,
				.visibility = info.visibility,
				.flags = info.flags,
				.nsfw = info.bNsfw,
			},
		};
	
		item.pControl = AppendAttributeControl(item.attribute, item.index, info.options, info.placeholder);
		item.pControl->SetFocus(true);
		_items.push_back(std::move(item));
		return item.pControl;
	}

	fig::observer_ptr<CharacterAttributeWidget> UserPersonaEditorGeneralTab::AddAttribute(const CharacterAttribute& attribute)
	{
		auto item = AttributeItem {
			.index = _nextAttributeIndex++,
			.attribute = attribute,
		};
		
		// Is known attribute?
		fig::string_list options;
		fig::string_view placeholder;

		for (auto& group : _attributesInfo.groups)
		{
			for (auto& info : group.attributes)
			{
				if (info.id == item.attribute.id and item.attribute.type == CharacterAttribute::ValueType::Options)
				{
					options = info.options;
					placeholder = info.placeholder;
					break;
				}
			}
		}

		item.pControl = AppendAttributeControl(item.attribute, item.index, options, placeholder);
		_items.push_back(std::move(item));
		return item.pControl;
	}

	fig::observer_ptr<CharacterAttributeWidget> UserPersonaEditorGeneralTab::AddAttribute()
	{
		auto item = AttributeItem {
			.index = _nextAttributeIndex++,
			.attribute = CharacterAttribute {
				.name = "New attribute",
			},
		};

		item.pControl = AppendAttributeControl(item.attribute, item.index, {}, {});
		item.pControl->BeginEditName();
		_items.push_back(std::move(item));
		return item.pControl;
	}

	void UserPersonaEditorGeneralTab::OnAttributeSettingsMenu(size_t attributeIndex)
	{
		AttributeItem* pItem = nullptr;
		size_t index {};
		if (auto itFind = std::ranges::find(_items, attributeIndex, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			pItem = &(*itFind);
			index = std::distance(_items.begin(), itFind);
		}
		else
			return;

		auto pAttribute = &pItem->attribute;

		auto& menu = CreateMenu();
		auto& typeMenu = menu.AddItem("Value type");
		typeMenu.AddCheckItem("Text (single line)", pAttribute->type == CharacterAttribute::ValueType::ShortText)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeValueType(attributeIndex, CharacterAttribute::ValueType::ShortText); });
		typeMenu.AddCheckItem("Text (multiple lines)", pAttribute->type == CharacterAttribute::ValueType::LongText)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeValueType(attributeIndex, CharacterAttribute::ValueType::LongText); });
		typeMenu.AddCheckItem("Number", pAttribute->type == CharacterAttribute::ValueType::Number)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeValueType(attributeIndex, CharacterAttribute::ValueType::Number); });
		typeMenu.AddCheckItem("List (comma-separated)", pAttribute->type == CharacterAttribute::ValueType::CommaList)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeValueType(attributeIndex, CharacterAttribute::ValueType::CommaList); });
		typeMenu.AddCheckItem("List (plus-separated)", pAttribute->type == CharacterAttribute::ValueType::PlusList)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeValueType(attributeIndex, CharacterAttribute::ValueType::PlusList); });

		auto& visibilityMenu = menu.AddItem("Visibility");
		visibilityMenu.AddCheckItem("Public", pAttribute->visibility == CharacterAttribute::Visibility::Public)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeVisibility(attributeIndex, CharacterAttribute::Visibility::Public); });
		visibilityMenu.AddCheckItem("Private", pAttribute->visibility == CharacterAttribute::Visibility::Private)
			.SetDelegate([this, attributeIndex] { OnChangedAttributeVisibility(attributeIndex, CharacterAttribute::Visibility::Private); });

		auto& priorityMenu = menu.AddItem("Priority");
		priorityMenu.AddCheckItem("Trivial", pAttribute->flags.IsSet(CharacterAttribute::HintFlag::Trivial))
			.SetDelegate([this, attributeIndex, pAttribute] {
				auto flags = pAttribute->flags;
				flags.Flip(CharacterAttribute::HintFlag::Trivial); 
				flags.Unset(CharacterAttribute::HintFlag::Important);
				OnChangedAttributeFlags(attributeIndex, flags);
			});
		priorityMenu.AddCheckItem("Important", pAttribute->flags.IsSet(CharacterAttribute::HintFlag::Important))
			.SetDelegate([this, attributeIndex, pAttribute] {
				auto flags = pAttribute->flags;
				flags.Flip(CharacterAttribute::HintFlag::Important); 
				flags.Unset(CharacterAttribute::HintFlag::Trivial);
				OnChangedAttributeFlags(attributeIndex, flags);
			});

		auto& explicitMenu = menu.AddItem("Explicit");
		explicitMenu.AddCheckItem("Yes", pAttribute->nsfw)
			.SetDelegate([this, attributeIndex] {
				OnChangedAttributeExplicit(attributeIndex, true);
			});
		explicitMenu.AddCheckItem("No", not pAttribute->nsfw)
			.SetDelegate([this, attributeIndex] {
				OnChangedAttributeExplicit(attributeIndex, false);
			});

		menu.AddSeparator();
		menu.AddItem("Copy")
			.SetDelegate([this, attributeIndex] { OnCopyAttribute(attributeIndex); });
		menu.AddItem("Paste")
			.SetEnabled(SDL_HasClipboardText())
			.SetDelegate([this, attributeIndex] { OnPasteAttribute(attributeIndex); });
		menu.AddItem("Rename\u2026", Icon::EDIT)
			.SetDelegate([this, attributeIndex] { RenameAttribute(attributeIndex); });
		auto& moveMenu = menu.AddItem("Move");
		if (_items.size() > 1uz)
		{
			moveMenu.AddItem("Move to top")
				.SetEnabled(index > 0uz)
				.SetDelegate([this, attributeIndex] { OnMoveAttribute(attributeIndex, -1, true); });
			moveMenu.AddItem("Move up")
				.SetEnabled(index > 0uz)
				.SetDelegate([this, attributeIndex] { OnMoveAttribute(attributeIndex, -1, false); });
			moveMenu.AddItem("Move down")
				.SetEnabled(index + 1uz < _items.size())
				.SetDelegate([this, attributeIndex] { OnMoveAttribute(attributeIndex, 1, false); });
			moveMenu.AddItem("Move to bottom")
				.SetEnabled(index + 1uz < _items.size())
				.SetDelegate([this, attributeIndex] { OnMoveAttribute(attributeIndex, 1, true); });
		}
		else
		{
			moveMenu.SetEnabled(false);
		}

		menu.AddSeparator();
		menu.AddItem("Remove", Icon::DELETE)
			.SetDelegate([this, attributeIndex] { OnRemoveAttribute(attributeIndex); });

		menu.Show();
	}

	void UserPersonaEditorGeneralTab::RenameAttribute(size_t index)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.pControl->BeginEditName();
		}
	}

	void UserPersonaEditorGeneralTab::OnRenamedAttribute(size_t index, fig::string_view name)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.attribute.name = name;
			item.attribute.id = fig::handle { name };
			item.pControl->SetFocus(true);
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::OnRemoveAttribute(size_t index)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			_pAttributeSizer->Remove(item.pControl);
			DestroyChild(item.pControl);
			_items.erase(itFind);
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::OnCopyAttribute(size_t index)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			SDL_SetClipboardText(item.pControl->GetValue().data());
		}
	}

	void UserPersonaEditorGeneralTab::OnPasteAttribute(size_t index)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			fig::string content = SDL_GetClipboardText();
			if (not content.empty())
			{
				item.pControl->SetValue(content);
				SetDirty();
			}
		}
	}

	void UserPersonaEditorGeneralTab::OnMoveAttribute(size_t attributeIndex, int32_t dir, bool bMaxDistance)
	{
		if (auto itFind = std::ranges::find(_items, attributeIndex, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			size_t index = std::distance(std::ranges::begin(_items), itFind);
			if (dir < 0 and bMaxDistance) // Move to top
			{
				if (index == 0uz)
					return;
				AttributeItem item = *itFind;
				_items.erase(itFind);
				_items.insert(_items.cbegin(), item);
			}
			else if (dir < 0) // Move up
			{
				if (index == 0uz)
					return;
				std::swap(_items[index - 1], _items[index]);
			}
			if (dir > 0 and bMaxDistance) // Move to bottom
			{
				if (index + 1 >= _items.size())
					return;
				
				AttributeItem item = *itFind;
				_items.erase(itFind);
				_items.insert(_items.cbegin() + _items.size(), item);
			}
			else if (dir > 0) // Move down
			{
				if (index + 1 >= _items.size())
					return;
				std::swap(_items[index], _items[index + 1]);
			}
			
			_pAttributeSizer->RemoveAll();
			for (auto& item : _items)
			{
				_pAttributeSizer->Add(item.pControl, 0, SizerFlag::Expand | SizerFlag::Bottom, 8);

				if (_pTabGroup)
				{
					_pTabGroup->RemoveControl(item.pControl);
					_pTabGroup->AddControl(item.pControl);
				}
			}
			InvalidateLayout();
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::OnChangedAttributeValueType(size_t index, CharacterAttribute::ValueType valueType)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.attribute.type = valueType;
			item.pControl->ChangeValueType(item.attribute.type);
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::OnChangedAttributeVisibility(size_t index, CharacterAttribute::Visibility visibility)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.attribute.visibility = visibility;
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::OnChangedAttributeFlags(size_t index, CharacterAttribute::HintFlags flags)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.attribute.flags = flags;
			SetDirty();
		}
	}
	
	void UserPersonaEditorGeneralTab::OnChangedAttributeExplicit(size_t index, bool value)
	{
		if (auto itFind = std::ranges::find(_items, index, [](auto&& a) { return a.index; }); itFind != std::ranges::cend(_items))
		{
			auto& item = *itFind;
			item.attribute.nsfw = value;
			SetDirty();
		}
	}

	void UserPersonaEditorGeneralTab::InitSmallPortrait(SizerPtr pSizer)
	{
		auto imageAssets = Global::GetUserContent().GetAssets().FindAssetsOfType(make_asset_type(AssetType::Image, ImageAssetType::SmallPortrait), _characterId);
		std::ranges::sort(imageAssets, std::ranges::less(), [](auto&& a) { return a.get().GetOrder(); });

		_pSmallPortrait = CreateControl<CharacterSmallPortraitWidget>();
		_pSmallPortrait->SetRightClickDelegate([this]() { OnClickedSmallPortrait(); });
		_pSmallPortrait->SetDoubleClickDelegate([this] { LoadProfileImage(); });

		_pSmallPortraitPreview = CreateControl<NonOwningImageWithMask>(nullptr, AppResources::GetTexture(Resource::MASK_SMALL_PORTRAIT_56PX));
		_pSmallPortraitPreview->SetSize(Constants::Chat::SmallPortraitWidth, Constants::Chat::SmallPortraitHeight);
		_pSmallPortraitPreview->SetBorderRenderer<TexturedBorderRenderer>(Resource::ROUNDED_BORDER_6PX, 8)
			->SetColor(Color::Border);

		auto pHSizer = new HorizontalSizer();
		pHSizer->Add(_pSmallPortrait, 0);
		pHSizer->Add(_pSmallPortraitPreview, -1, SizerFlag::AlignBottom | SizerFlag::Left, 12);
		_pSizer->Add(pHSizer, 0, SizerFlag::FixedSize, Constants::Data::SmallPortraitHeight);

		if (not imageAssets.empty())
			_pSmallPortrait->SetImage(imageAssets[0].get().id);
	}

	void UserPersonaEditorGeneralTab::OnClickedSmallPortrait()
	{
		auto& menu = CreateMenu();
		menu.AddItem("Load image\u2026")
			.SetDelegate([this] { LoadProfileImage(); });
		menu.AddSeparator();
		menu.AddItem("Revert")
			.SetDelegate([this] { RevertSmallPortrait(); })
			.SetEnabled(_bModifiedSmallPortrait);
		menu.AddItem("Remove")
			.SetDelegate([this] { RemoveSmallPortrait(); })
			.SetEnabled(_pSmallPortrait->HasImage());
		
		menu.Show();
	}

	void UserPersonaEditorGeneralTab::OnUpdate(float)
	{
		if (not _pSmallPortraitPreview->HasTexture())
			RefreshSmallPortraitPreview();
		if (_bEditingSmallPortrait)
			_pSmallPortraitPreview->SetDirty();
	}

	void UserPersonaEditorGeneralTab::LoadProfileImage()
	{
		ShowOpenFileDialog(GetSDLWindow(), OpenFileDialogType::Images, [this](auto&& path)
		{
			auto data = fig::io::ReadFile(path).value_or({});
			if (auto try_surface = LoadImageFromMemory(data); try_surface.has_value() and not data.empty())
			{
				_pSmallPortrait->SetImage(*try_surface);
				RefreshSmallPortraitPreview();
				_bEditingSmallPortrait = true;
				_bModifiedSmallPortrait = true;
				SetDirty();
			}
		});
	}

	void UserPersonaEditorGeneralTab::RevertSmallPortrait()
	{
		auto imageAssets = Global::GetUserContent().GetAssets().FindAssetsOfType(make_asset_type(AssetType::Image, ImageAssetType::SmallPortrait), _characterId);
		std::ranges::sort(imageAssets, std::ranges::less(), [](auto&& a) { return a.get().GetOrder(); });

		if (not imageAssets.empty())
		{
			_pSmallPortrait->SetImage(imageAssets[0].get().id);
			RefreshSmallPortraitPreview();
			_bEditingSmallPortrait = false;
			SetDirty();
		}
		else
			RemoveSmallPortrait();
		_bModifiedSmallPortrait = false;
	}

	void UserPersonaEditorGeneralTab::RemoveSmallPortrait()
	{
		_pSmallPortrait->Clear();
		RefreshSmallPortraitPreview();
		_bModifiedSmallPortrait = true;
		SetDirty();
	}
	
	void UserPersonaEditorGeneralTab::RefreshSmallPortraitPreview()
	{
		_pSmallPortraitPreview->SetTexture(_pSmallPortrait->GetTargetTexture(), AppResources::GetTexture(Resource::MASK_SMALL_PORTRAIT_56PX));
	}

	EditorTabBase::SaveResult UserPersonaEditorGeneralTab::OnSave() noexcept
	{
		// Ensure unique ids
		std::map<fig::handle, std::vector<CharacterAttribute*>> attributesById;
		for (auto& item : _items)
		{
			auto& attribute = item.attribute;
			if (attribute.id.empty())
				attribute.id = fig::handle { attribute.name };
			
			attributesById[attribute.id].push_back(&attribute);
		}

		for (auto& kvp : attributesById)
		{
			if (kvp.second.size() > 1)
			{
				auto prefix = (fig::string)kvp.first;
				auto& attributes = kvp.second;
				for (size_t i = 1uz; i < attributes.size(); ++i)
					attributes[i]->id = fig::handle { std::format("{}{}", prefix, i + 1) };
			}
		}

		// Write attributes
		_pCharacter->ClearAttributes();
		
		// Write gender/age
		if (auto gender = _pCharacter->gender.GetLabel(); non_empty(gender))
			_pCharacter->SetAttribute(Constants::CharacterAttributes::Gender, "Gender", gender);
		if (auto age = _pAge->GetText(); non_empty(age))
			_pCharacter->SetAttribute(Constants::CharacterAttributes::Age, "Age", age);

		for (auto& item : _items)
		{
			auto& attribute = item.attribute;
			fig::string_view value = item.pControl->GetValue();

			_pCharacter->SetAttribute(attribute.id, attribute.name, value, attribute.type, attribute.visibility, attribute.flags);
		}

		// Update small portrait
		if (_bModifiedSmallPortrait)
		{
			_bModifiedSmallPortrait = false;

			if (_pSmallPortrait->HasImage())
			{
				auto smallPortrait = _pSmallPortrait->GetImage();
				if (not smallPortrait.empty()
					and smallPortrait.get()->w == Constants::Data::SmallPortraitWidth
					and smallPortrait.get()->h == Constants::Data::SmallPortraitHeight)
				{
					Global::GetUserContent().ReplaceSmallPortrait(_characterId, smallPortrait);
				}
				_pSmallPortrait->SetImage(smallPortrait);
			}
			else
			{
				// Remove portrait
				Global::GetUserContent().ReplaceSmallPortrait(_characterId, {});
			}
		}

		return {};
	}
}