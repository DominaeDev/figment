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
		
		void Generate() noexcept;
		void PlayStop() noexcept;
		void LoadAudioFile();
		void Preview();

		void SetStatusMessage(fig::string_view message);
		void OnAudioResult(fig::tts::TTSResult&& payload);

	private:
		fig::uuid _characterId {};
		fig::string _characterName {};

		fig::observer_ptr<class ButtonWithLabel> _pGenerateButton;
		fig::observer_ptr<class ButtonWithIcon> _pPlayButton;

		fig::observer_ptr<class ButtonWithLabel> _pLoadFileButton;
		fig::observer_ptr<class TextInput> _pTranscript;
		fig::observer_ptr<class ButtonWithLabel> _pPreviewButton;

		fig::observer_ptr<class TextInput> _pCustomPrompt;
		fig::observer_ptr<class StaticText> _pStatusText;

		using ToggleGroup = std::map<fig::handle, fig::observer_ptr<class ToggleWithLabel>>;
		std::map<fig::handle, ToggleGroup> _toggleGroups;

		std::unordered_set<fig::handle> _selectedKeys;

		fig::tts::AudioResultQueue _audioResultQueue {};
		fig::tts::VoicePrint _voicePrint;
		fig::tts::AudioData _loadedAudioData;

		bool _bIsPlaying = false;
		bool _bChanged = false;

	};
}