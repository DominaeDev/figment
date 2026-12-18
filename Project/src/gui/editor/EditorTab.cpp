#include <pch.h>
#include "gui/editor/EditorTab.h"
#include "gui/TextBox.h"
#include "gui/HorizontalLine.h"
#include "gui/CheckBox.h"

namespace fig::gui
{
	fig::observer_ptr<StaticText> EditorTabBase::CreateHeader(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		auto pLabel = pParent->CreateControl<StaticText>(fig::string { text }, FontFace::Default, 18.5, false);
		pParent->GetSizer()->Add(pLabel, 0, SizerFlag::Expand | SizerFlag::Top, 8);
		pSizer->AddSpacer(6);
		return pLabel;
	}

	fig::observer_ptr<StaticText> EditorTabBase::CreateLabel(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		auto pLabel = pParent->CreateControl<StaticText>(fig::string { text }, FontFace::Default, 14.0, false);
		pLabel->EnableWordWrap(true);
		pLabel->SetForegroundColor(Color::SidePanelForeground);
		pSizer->AddSpacer(8);
		pSizer->Add(pLabel, 0, SizerFlag::Expand | SizerFlag::Left, 4);
		pSizer->AddSpacer(3);
		return pLabel;
	}

	fig::observer_ptr<StaticText> EditorTabBase::CreateBoldLabel(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		auto pLabel = pParent->CreateControl<StaticText>(fig::string { text }, FontFace::Bold, 14.0, false);
		pLabel->SetForegroundColor(Color::SidePanelForeground);
		pSizer->AddSpacer(8);
		pSizer->Add(pLabel, 0, SizerFlag::Expand | SizerFlag::Left, 4);
		pSizer->AddSpacer(3);
		return pLabel;
	}

	fig::observer_ptr<StaticText> EditorTabBase::CreateHint(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		auto pLabel = pParent->CreateControl<StaticText>("", FontFace::Italic, 14.0, true);
		pLabel->EnableWordWrap(true);
		pLabel->SetTextWrapWidth(620);
		pLabel->SetMaxWidth(620);
		pLabel->SetForegroundColor(Color::HintText);
		pLabel->SetTextAndResize(fig::string { text });
		pSizer->AddSpacer(2);
		pSizer->Add(pLabel, 0, SizerFlag::Expand | SizerFlag::Left, 2);
		pSizer->AddSpacer(3);
		return pLabel;
	}

	template <>
	fig::observer_ptr<TextBox> EditorTabBase::CreateTextBox<fig::string>(ControlPtr pParent, SizerPtr pSizer, ValueBinding<fig::string> binding, int32_t rows)
	{
		auto pTextBox = pParent->CreateControl<TextBox>(FontFace::Default, rows == 1 ? Constants::GUI::TextBoxFontSize : 14.5, rows > 1 ? TextInput::Mode::Multiline : TextInput::Mode::Single );

		pTextBox->SetTextWrapWidth(620);
		pTextBox->SetMaxWidth(620);
		pTextBox->SetWidth(620);
		pTextBox->SetText(binding.AsString());
		pTextBox->SetFixedRows(rows);
		pTextBox->SetTextChangedDelegate([this, binding](fig::string_view text) mutable { binding.Set(fig::string { text }); SetDirty(); });
		pSizer->Add(pTextBox, 0, SizerFlag::Expand, 0);
		return pTextBox;
	}

	template <>
	fig::observer_ptr<TextBox> EditorTabBase::CreateTextBox<int32_t>(ControlPtr pParent, SizerPtr pSizer, ValueBinding<int32_t> binding, int32_t rows)
	{
		auto pTextBox = pParent->CreateControl<TextBox>(FontFace::Default, rows == 1 ? Constants::GUI::TextBoxFontSize : 14.5, rows > 1 ? TextInput::Mode::Multiline : TextInput::Mode::Single );

		pTextBox->SetTextWrapWidth(620);
		pTextBox->SetMaxWidth(620);
		pTextBox->SetWidth(620);
		pTextBox->SetText(binding.AsString());
		pTextBox->SetFixedRows(rows);
		pTextBox->SetTextChangedDelegate([this, binding](fig::string_view text) mutable { binding.Set(text); SetDirty(); });
		pSizer->Add(pTextBox, 0, SizerFlag::Expand, 0);
		return pTextBox;
	}

	fig::observer_ptr<TextBox> EditorTabBase::CreateTextBox(ControlPtr pParent, SizerPtr pSizer)
	{
		auto pTextBox = pParent->CreateControl<TextBox>(FontFace::Default, Constants::GUI::TextBoxFontSize);
		pTextBox->SetTextChangedDelegate([this](fig::string_view text) { SetDirty(); });
		pSizer->Add(pTextBox, 0, SizerFlag::Expand, 0);
		return pTextBox;
	}

	fig::observer_ptr<TextBox> EditorTabBase::CreateTextBox(ControlPtr pParent, SizerPtr pSizer, std::function<void(fig::string_view)> fnDelegate)
	{
		auto pTextBox = pParent->CreateControl<TextBox>(FontFace::Default, Constants::GUI::TextBoxFontSize);
		pTextBox->SetTextChangedDelegate([this, fnDelegate](fig::string_view text) {
			if (fnDelegate)
				fnDelegate(text);
			SetDirty();
		});
		pSizer->Add(pTextBox, 0, SizerFlag::Expand, 0);
		return pTextBox;
	}

	fig::observer_ptr<HorizontalLine> EditorTabBase::CreateHorizontalLine(ControlPtr pParent, SizerPtr pSizer)
	{
		auto pLine = CreateControl<HorizontalLine>();
		pLine->SetHeight(1);
		pSizer->AddSpacer(12);
		pSizer->Add(pLine, 0, SizerFlag::Expand);
		pSizer->AddSpacer(8);
		return pLine;
	}

	fig::observer_ptr<CheckBox> EditorTabBase::CreateToggle(ControlPtr pParent, SizerPtr pSizer, fig::string_view label, ValueBinding<bool> binding)
	{
		auto pControl = pParent->CreateControl<CheckBox>(label);
		pControl->SetValue(binding.Get(), true);
		pControl->SetDelegate([this, binding](bool bOn) mutable {
			binding.Set(bOn);
			SetDirty();
		});
		pSizer->Add(pControl, 0, SizerFlag::Expand, 0);
		return pControl;
	}

	fig::observer_ptr<CheckBox> EditorTabBase::CreateToggle(ControlPtr pParent, SizerPtr pSizer, fig::string_view label, std::function<void(bool)> fnDelegate)
	{
		auto pControl = pParent->CreateControl<CheckBox>(label);
		pControl->SetDelegate(fnDelegate);
		pSizer->Add(pControl, 0, SizerFlag::Expand, 0);
		return pControl;
	}

	void EditorTabBase::OnAfterLayout()
	{
		ResizeToFit(false, true);
	}

	void EditorTabBase::SetDirty() noexcept
	{
		if (_fnChanged)
			_fnChanged();
	}
}