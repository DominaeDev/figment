#pragma once

#include "gui/editor/EditorTab.h"
#include "gui/editor/CharacterEditorArgs.h"
#include "data/CharacterAttributeInfo.h"
#include "data/CharacterTraitInfo.h"
#include "io/XmlData.h"

namespace fig::data
{
	class Character;
}

namespace fig::gui
{
	class TextBox;
	class ToggleWithLabel;
	class CharacterAttributeWidget;
	class CharacterSmallPortraitWidget;
	class NonOwningImageWithMask;

	class UserPersonaEditorGeneralTab : public EditorTab<CharacterEditorArgs>
	{
	public:
		UserPersonaEditorGeneralTab(ControlPtr pParent);
		
	protected:
		bool OnInit(CharacterEditorArgs args) override;
		void InitSmallPortrait(SizerPtr pSizer);
		void OnClickedSmallPortrait();
		void OnUpdate(float) override;
		SaveResult OnSave() noexcept override;

	private:
		fig::observer_ptr<CharacterAttributeWidget> AddAttribute();
		fig::observer_ptr<CharacterAttributeWidget> AddAttribute(const fig::data::CharacterAttribute& attribute);
		fig::observer_ptr<CharacterAttributeWidget> AddAttribute(const fig::data::CharacterAttributeInfo& info);
		fig::observer_ptr<CharacterAttributeWidget> AppendAttributeControl(fig::data::CharacterAttribute& attribute, size_t index, const fig::string_list& options, fig::string_view placeholder);
		void RenameAttribute(size_t index);
		void OnRenamedAttribute(size_t index, fig::string_view name);
		void OnRemoveAttribute(size_t index);
		void OnMoveAttribute(size_t index, int32_t dir, bool bMaxDistance);
		void OnCopyAttribute(size_t index);
		void OnPasteAttribute(size_t index);
		void OnChangedAttributeValueType(size_t index, fig::data::CharacterAttribute::ValueType valueType);
		void OnChangedAttributeVisibility(size_t index, fig::data::CharacterAttribute::Visibility visibility);
		void OnChangedAttributeFlags(size_t index, fig::data::CharacterAttribute::HintFlags flags);
		void OnChangedAttributeExplicit(size_t index, bool value);

		void ShowAttributesMenu();
		void OnAttributeSettingsMenu(size_t attributeIndex);
		void LoadProfileImage();

		void RevertSmallPortrait();
		void RemoveSmallPortrait();
		void RefreshSmallPortraitPreview();

		fig::data::CharacterAttributeInfoDatabase _attributesInfo;
		fig::uuid _characterId;
		fig::observer_ptr<fig::data::Character> _pCharacter {};

		// Small portrait
		fig::observer_ptr<CharacterSmallPortraitWidget> _pSmallPortrait;
		fig::observer_ptr<NonOwningImageWithMask> _pSmallPortraitPreview;
		bool _bEditingSmallPortrait {};
		bool _bModifiedSmallPortrait {};

		struct AttributeItem
		{
			size_t index;
			fig::observer_ptr<CharacterAttributeWidget> pControl;
			fig::data::CharacterAttribute attribute;
		};

		std::vector<AttributeItem> _items;
		static size_t _nextAttributeIndex;

		fig::observer_ptr<TextBox> _pAge;
		SizerPtr _pAttributeSizer {};
	};
}