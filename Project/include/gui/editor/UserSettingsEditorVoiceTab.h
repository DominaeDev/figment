#pragma once

#include "gui/editor/EditorTab.h"
#include "gui/editor/UserSettingsEditorArgs.h"

namespace fig::gui
{
	class UserSettingsEditorVoiceTab : public EditorTab<UserSettingsEditorArgs>
	{
	public:
		UserSettingsEditorVoiceTab(ControlPtr pParent);

	protected:
		bool OnInit(UserSettingsEditorArgs args) override;

	protected:
		void Refresh();
		void OnActivateTab() override;
		void OnClose() noexcept override;

	private:
		fig::observer_ptr<DropList> _pTTSBackend;
		fig::observer_ptr<DropList> _pTTSVoiceModel;
		fig::observer_ptr<DropList> _pTTSDesignModel;
		fig::observer_ptr<Slider> _pVolumeSlider;
		fig::observer_ptr<CheckBox> _pEnabledToggle;
		fig::observer_ptr<CheckBox> _pWarmUpToggle;
		fig::observer_ptr<CheckBox> _pSplitToggle;

		fig::uuid _lastBackendId;
		fig::uuid _lastSpeechModelId;
		fig::uuid _lastDesignModelId;
	};
}