#pragma once

#include "gui/editor/EditorTab.h"
#include "gui/editor/CharacterEditorArgs.h"
#include "tts/VoicePrint.h"
#include "tts/AudioResultQueue.h"

namespace fig::gui
{
	class CharacterEditorVoiceTab : public EditorTab<CharacterEditorArgs>
	{
	public:
		CharacterEditorVoiceTab(ControlPtr pParent);

		SaveResult OnSave() noexcept override;
		void OnClose() noexcept override;

	protected:
		bool OnInit(CharacterEditorArgs args) override;
		void OnUpdate(float fElapsed);
		EventResult OnEvent(fig::event& event) override;
		void OnToggle(fig::handle group, fig::handle key, bool bOn);

		fig::observer_ptr<Sizer> CreateGroup(ControlPtr pParent, SizerPtr pSizer, fig::string_view text);

	private:
		fig::observer_ptr<class ToggleWithLabel> CreateToggle(SizerPtr pSizer, fig::handle toggleGroup, fig::handle toggleKey, fig::string_view label, bool bRadio = false);
		fig::string GetPrompt() const noexcept;
		
		void PlayStopGenerated() noexcept;
		void PlayStopReference() noexcept;
		void LoadReference();
		void GenerateVoice() noexcept;
		void GeneratePreview();
		void RefreshButtons();

		void ApplyGenerated();
		void ApplyReference();
		void DeleteVoice();

		void SetStatusMessage(fig::string_view message);
		void OnAudioResult(fig::tts::TTSResult&& payload);
		void OnActivateTab() override;

	private:
		fig::uuid _characterId {};
		fig::string _characterName {};

		// From reference
		fig::observer_ptr<class ButtonWithLabel> _pLoadReferenceButton;
		fig::observer_ptr<class ButtonWithLabelAndIcon> _pPlayReferenceButton;
		fig::observer_ptr<class ButtonWithLabel> _pGeneratePreviewButton;
		fig::observer_ptr<class ButtonWithLabel> _pApplyReferenceButton;
		fig::observer_ptr<class TextInput> _pTranscript;
		fig::observer_ptr<class StaticText> _pPreviewStatusText;
		fig::tts::VoicePrint _voiceFromReference;
		int32_t _referenceClipId {};

		// From prompt
		fig::observer_ptr<class TextInput> _pCustomPrompt;
		fig::observer_ptr<class ButtonWithLabel> _pGenerateFromPromptButton;
		fig::observer_ptr<class ButtonWithLabelAndIcon> _pPlayFromPromptButton;
		fig::observer_ptr<class ButtonWithLabel> _pApplyGeneratedButton;
		fig::observer_ptr<class StaticText> _pGenerateStatusText;
		fig::tts::VoicePrint _voiceFromPrompt;
		int32_t _generatedClipId {};

		fig::observer_ptr<class ButtonWithLabel> _pDeleteVoiceButton;
		fig::tts::VoicePrint _voiceToSave;

		using ToggleGroup = std::map<fig::handle, fig::observer_ptr<class ToggleWithLabel>>;
		std::unordered_set<fig::handle> _selectedKeys;
		std::map<fig::handle, ToggleGroup> _toggleGroups;

		fig::tts::AudioResultQueue _audioResultQueue {};

		bool _bIsGenerating = false;
		bool _bIsPlaying = false;
		bool _bChanged = false;
		bool _bDelete = false;

	};
}