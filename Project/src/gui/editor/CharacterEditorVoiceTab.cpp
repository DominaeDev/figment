#include <pch.h>
#include "gui/editor/CharacterEditorVoiceTab.h"
#include "gui/ToggleWithLabel.h"
#include "gui/TextBox.h"
#include "gui/AppResources.h"
#include "gui/GridSizer.h"
#include "gui/ButtonWithIcon.h"
#include "gui/ButtonWithLabelAndIcon.h"
#include "data/Character.h"
#include "audio/AudioManager.h"
#include "tts/TTSBackend.h"
#include "io/ContentManager.h"
#include "io/FileUtility.h"

using namespace fig::data;
using namespace fig::tts;
using namespace fig::io;

namespace fig::gui
{
	static const fig::handle groupGender = "gender";
	static const fig::handle groupMaturity = "maturity";
	static const fig::handle groupTone = "tone";
	static const fig::handle groupFlow = "flow";
	static const fig::handle groupTemperature = "temperature";
	static const fig::handle groupPresence = "presence";

	static const std::map<fig::handle, std::pair<const fig::string_view, const fig::string_view>> voice_prompts
	{
		// Gender
		{ "gender_female",			std::pair { "female", "" } },
		{ "gender_male",			std::pair { "male", "" } },

		// Maturity
		{ "maturity_spry",			std::pair { "child, small boy", "female, infant, girl" } },
		{ "maturity_ambitious",		std::pair { "male, teenager", "female, teenager" } },
		{ "maturity_dependable",	std::pair { "male, age 28", "woman, age 28" } },
		{ "maturity_seasoned",		std::pair { "middle-aged man, age 50", "mature, middle-aged woman, age 50" } },
		{ "maturity_venerable",		std::pair { "very old man, a grandfather, gravely raspy and hoarse, geriatric, age 70", "very old woman, a grandmother, gravely raspy and hoarse, geriatric, age 70" } },

		// Tone
		{ "tone_textured",			std::pair { "A rough, raspy, hoarse, and gravelly voice", "" } },
		{ "tone_deep",				std::pair { "Deep voice, with low, husky, throaty notes.", "" } },
		{ "tone_mellow",			std::pair { "A tempered, neither masculine nor feminine, mid-range voice", "" } },
//		{ "tone_light",				std::pair { "A bright and clear, high pitched voice with distinctly feminine notes", "" } },
//		{ "tone_crisp",				std::pair { "Loud, crisp, and optimistic", "" } },
		{ "tone_light",				std::pair { "An affectionate, kind-hearted voice with light notes and a tender, melodic timbre", "" } },
		{ "tone_soft",				std::pair { "Soft like velvet, a tiny whisper, with a weak presence", "" } },

		// Flow
		{ "flow_relaxed",			std::pair { "Slow, gentle, and relaxed tempo and flow", "" } },
		{ "flow_controlled",		std::pair { "Controlled, precise, and methodical flow", "" } },
		{ "flow_balanced",			std::pair { "Regular tempo and conversational flow", "" } },
		{ "flow_monotone",			std::pair { "Monotone, extremely apathic, emotionless, very flat, extremely stoic, boring, flat intonation, android, cyborg, robot, methodical, articulate", "" } },
		{ "flow_quick",				std::pair { "Talks very fast, in a snappy, impatient pace", "" } },
		
		// Temperature
		{ "temperature_friendly",		std::pair { "Friendly, kind, and easy-going", "" } },
		{ "temperature_playful",		std::pair { "He's endearing, full of optimism and enthusiasm", "She's endearing, full of optimism and enthusiasm" } },
		{ "temperature_sensual",		std::pair { "Sensual, gentle, angelic, and serene voice", "" } },
		{ "temperature_arrogant",		std::pair { "Arrogant, concieted, brash, and overconfident", "" } },
		{ "temperature_protective",		std::pair { "A loving father, his voice is kind and patient, full of love and support", "A loving mother, her voice is kind and patient, full of love and support" } },
		{ "temperature_gloomy",			std::pair { "Depressed, gloomy and sad, his voice reflects her fragility and loneliness", "Depressed, gloomy and sad, her voice reflects her fragility and loneliness" } },
		{ "temperature_intimate",		std::pair { "Seductive, alluring, and intimately close, with notes of desire, lust, and growing arousal", "" } },
		{ "temperature_malevolent",		std::pair { "A cruel, spiteful, haughty, villainous timbre, with undertones of pure hatred, disgust, and resentment", "" } },
		
		// Presence
		{ "presence_shy",			std::pair { "His voice reflects his shy timidness and hesitant pacing", "Her voice reflects her shy timidness and hesitant pacing" } },
		{ "presence_nervous",		std::pair { "hesitant, scared, uneasy, frightened, embarrassed, stressed, nervous and scared", "" } },
		{ "presence_grounded",		std::pair { "His voice reflects a grounded, comfortable individual", "Her voice reflects a grounded, comfortable individual" } },
		{ "presence_strong",		std::pair { "His voice reflects a strong, easy-going character", "Her voice reflects a strong, easy-going character" } },
		{ "presence_commanding",	std::pair { "His voice reflects his commanding confidence and domineering character", "Her voice reflects her commanding confidence and domineering character" } },
	};

	static constexpr fig::point kToggleSize { 129, 35 };

	CharacterEditorVoiceTab::CharacterEditorVoiceTab(ControlPtr pParent) : EditorTab(pParent)
	{
		SetMaxWidth(1280);
		_audioResultQueue.SetDelegate([this](auto&& r) { OnAudioResult(std::move(r)); });
	}

	fig::observer_ptr<Sizer> CharacterEditorVoiceTab::CreateGroup(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		CreateBoldLabel(pParent, pSizer, text);
		auto pGridSizer = new GridSizer(kToggleSize.x, kToggleSize.y, 8, 6);
		pGridSizer->SetMaxColumns(5);
		pSizer->Add(pGridSizer);
		return pGridSizer;
	}

	bool CharacterEditorVoiceTab::OnInit(CharacterEditorArgs args)
	{
		if (not (bool)args.pCharacter or args.assetId.empty())
			return false;

		_characterId = args.assetId;
		_characterName = args.pCharacter->GetFullName();

		auto pSizer = SetSizer<VerticalSizer>();
		auto pDesignerSizer = new VerticalSizer();

		CreateHeader(this, pSizer, "Voice designer");

		// Gender
		auto pGenderSizer = CreateGroup(this, pDesignerSizer, "Pitch");
		auto pMale = CreateToggle(pGenderSizer, groupGender, "gender_male", "Masculine", true);
		auto pFemale = CreateToggle(pGenderSizer, groupGender, "gender_female", "Feminine", true);

		// Maturity
		auto pMaturitySizer = CreateGroup(this, pDesignerSizer, "Maturity");
		CreateToggle(pMaturitySizer, groupMaturity, "maturity_spry", "Spry");
		CreateToggle(pMaturitySizer, groupMaturity, "maturity_ambitious", "Ambitious");
		CreateToggle(pMaturitySizer, groupMaturity, "maturity_dependable", "Dependable");
		CreateToggle(pMaturitySizer, groupMaturity, "maturity_seasoned", "Seasoned");
		CreateToggle(pMaturitySizer, groupMaturity, "maturity_venerable", "Venerable");

		// Tone
		auto pToneSizer = CreateGroup(this, pDesignerSizer, "Tone");
		CreateToggle(pToneSizer, groupTone, "tone_deep", "Deep");
		CreateToggle(pToneSizer, groupTone, "tone_mellow", "Mellow");
		CreateToggle(pToneSizer, groupTone, "tone_light", "Bright");
		CreateToggle(pToneSizer, groupTone, "tone_soft", "Soft");
//		CreateToggle(pToneSizer, groupTone, "tone_cute", "Sweet");
		CreateToggle(pToneSizer, groupTone, "tone_textured", "Textured");
//		CreateToggle(pToneSizer, groupTone, "tone_crisp", "Crisp");
		
		// Presence
		auto pPresenceSizer = CreateGroup(this, pDesignerSizer, "Presence");
		CreateToggle(pPresenceSizer, groupPresence, "presence_shy", "Shy");
		CreateToggle(pPresenceSizer, groupPresence, "presence_nervous", "Nervous");
		CreateToggle(pPresenceSizer, groupPresence, "presence_grounded", "Grounded");
		CreateToggle(pPresenceSizer, groupPresence, "presence_strong", "Strong");
		CreateToggle(pPresenceSizer, groupPresence, "presence_commanding", "Commanding");

		// Flow
		auto pFlowSizer = CreateGroup(this, pDesignerSizer, "Flow");
		CreateToggle(pFlowSizer, groupFlow, "flow_relaxed", "Relaxed");
		CreateToggle(pFlowSizer, groupFlow, "flow_balanced", "Balanced");
		CreateToggle(pFlowSizer, groupFlow, "flow_controlled", "Controlled");
		CreateToggle(pFlowSizer, groupFlow, "flow_monotone", "Flat");
		CreateToggle(pFlowSizer, groupFlow, "flow_quick", "Quick");

		// Temperature
		auto pTemperatureSizer = CreateGroup(this, pDesignerSizer, "Temperature");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_friendly", "Friendly");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_playful", "Playful");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_protective", "Protective");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_sensual", "Sensual");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_intimate", "Passionate");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_gloomy", "Gloomy");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_arrogant", "Arrogant");
		CreateToggle(pTemperatureSizer, groupTemperature, "temperature_malevolent", "Malevolent");

		// Custom
		CreateBoldLabel(this, pDesignerSizer, "Custom prompt");
		_pCustomPrompt = CreateControl<TextBox>();
		_pCustomPrompt->SetMaxWidth(532);
		pDesignerSizer->Add(_pCustomPrompt, 0, SizerFlag::Expand);

		// Buttons
		_pGenerateButton = CreateControl<ButtonWithLabel>("Generate voice");
		_pGenerateButton->SetHeight(35);
		_pGenerateButton->SetDelegate([this] { Generate(); });
		
		_pPlayButton = CreateControl<ButtonWithIcon>(Icon::PLAY, true);
		_pPlayButton->SetSize(35, 35);
		_pPlayButton->SetDelegate([this] { PlayStop(); });
		_pPlayButton->SetEnabled(false);

		_pStatusText = CreateControl<StaticText>("");

		auto pButtonSizer = new HorizontalSizer();
		pButtonSizer->Add(_pGenerateButton, 0);
		pButtonSizer->Add(_pPlayButton, 0, SizerFlag::Left, 12);
		pButtonSizer->Add(_pStatusText, -1, SizerFlag::Left | SizerFlag::AlignCenterVertical, 12);

		pDesignerSizer->AddSpacer(24);
		pDesignerSizer->Add(pButtonSizer, 0, SizerFlag::FixedSize, 35);

		pSizer->Add(pDesignerSizer, 0, SizerFlag::Expand);

		pMale->SetOn(args.pCharacter->gender.IsConventional(ConventionalGender::Male));
		pFemale->SetOn(not args.pCharacter->gender.IsConventional(ConventionalGender::Male));

		// Load (existing) voice
		if (auto try_voice = Global::GetUserContent().GetVoiceForCharacter(_characterId))
		{
			_voicePrint = (*try_voice).voicePrint;
			_pPlayButton->SetEnabled(true);
		}

		pSizer->AddSpacer(100);

		CreateHorizontalLine(this, pSizer);

		CreateHeader(this, pSizer, "From audio file");

		_pLoadFileButton = CreateControl<ButtonWithLabel>("Load file");
		_pLoadFileButton->SetDelegate([this] {
			LoadAudioFile();
		});
		pSizer->Add(_pLoadFileButton, 0);

		CreateLabel(this, pSizer, "Transcript");
		_pTranscript = CreateControl<TextBox>();
		_pTranscript->SetMaxWidth(532);
		pSizer->Add(_pTranscript, 0, SizerFlag::Expand);

		_pPreviewButton = CreateControl<ButtonWithLabel>("Preview");
		_pPreviewButton->SetDelegate([this] { Preview(); });
		pSizer->Add(_pPreviewButton, 0);
		return true;
	}

	void CharacterEditorVoiceTab::OnClose() noexcept
	{
		Global::GetAudioManager().StopAllSounds();
		Global::GetTTSBackend().UnloadDesignModels();
	}

	fig::observer_ptr<ToggleWithLabel> CharacterEditorVoiceTab::CreateToggle(SizerPtr pSizer, fig::handle toggleGroup, fig::handle toggleKey, fig::string_view label, bool bRadio)
	{
		auto pToggle = CreateControl<ToggleWithLabel>(label, 14.5, bRadio ? ToggleBehavior::Radio : ToggleBehavior::Default);
		pToggle->SetDelegate([this, toggleGroup, toggleKey](bool bOn) { 
			OnToggle(toggleGroup, toggleKey, bOn);
		});
		pToggle->SetSize(kToggleSize.x, kToggleSize.y);
		pSizer->Add(pToggle, 0, SizerFlag::Right, 8);
		_toggleGroups[toggleGroup][toggleKey] = pToggle;
		return pToggle;
	}

	void CharacterEditorVoiceTab::OnToggle(fig::handle group, fig::handle key, bool bOn)
	{
		auto& toggleGroup = _toggleGroups[group];
		if (bOn) // Untoggle others in group
		{
			_selectedKeys.insert(key);
			for (auto& kvp : toggleGroup)
			{
				if (kvp.first != key)
				{
					kvp.second->SetOn(false, true);
					_selectedKeys.erase(kvp.first);
				}
			}
		}
		else
		{
			_selectedKeys.erase(key);
		}
	}

	fig::string CharacterEditorVoiceTab::GetPrompt() const noexcept
	{
		std::vector<fig::string> prompts;

		bool bHasMaturity = false;
		for (auto& key : _toggleGroups.at(groupMaturity) | std::views::keys)
		{
			if (_selectedKeys.contains(key))
			{
				bHasMaturity = true;
				break;
			}
		}

		if (not bHasMaturity)
		{
			if (_selectedKeys.contains("gender_male"))
				prompts.push_back(fig::string { voice_prompts.at("gender_male").first });
			else if (_selectedKeys.contains("gender_female"))
				prompts.push_back(fig::string { voice_prompts.at("gender_female").first });
		}

		if (auto customPrompt = _pCustomPrompt->GetText(); not empty_or_whitespace(customPrompt))
			prompts.push_back(fig::string { customPrompt });

		static const std::array<fig::handle, 5> groupOrder {
			groupMaturity, groupTone, groupTemperature, groupFlow, groupPresence,
		};
		bool bIsMale = _selectedKeys.contains("gender_male");

		for (auto& groupKey : groupOrder)
		{
			for (auto& key : _toggleGroups.at(groupKey) | std::views::keys)
			{
				if (_selectedKeys.contains(key))
				{
					auto& prompt = (bIsMale or voice_prompts.at(key).second.empty()) ? voice_prompts.at(key).first : voice_prompts.at(key).second;
					if (not prompt.empty())
						prompts.push_back(fig::string { prompt });
				}
			}
		}

		return prompts
			| std::views::join_with(std::string_view { ". " })
			| std::ranges::to<std::string>();
	}

	void CharacterEditorVoiceTab::Generate() noexcept
	{
		fig::string phrase = std::format(Constants::TTS::ExamplePhrase, _characterName);
		bool isServerRunning = Global::GetTTSBackend().GetStatus() >= TTSStatus::ServerStarted;

		uint32_t seed = GetRandomNumber<uint32_t>();

		auto prompt = GetPrompt();
		if (auto result = Global::GetTTSBackend().Design(phrase, prompt, seed))
		{
			_voicePrint = {
				.generationPrompt = prompt,
				.referenceText = phrase,
				.language = "en",
				.keys = _selectedKeys 
					| std::views::transform([](auto&& key) { return (fig::string)key; })
					| std::ranges::to<std::vector>(),
				.seed = seed,
			};

			_audioResultQueue.Add(std::move(result).value());
			_pGenerateButton->SetEnabled(false);
			_pPlayButton->SetEnabled(false);

			SetStatusMessage(isServerRunning ? fig::strings::TTS::Generating : fig::strings::TTS::ServerInitializing);
			Global::GetAudioManager().StopAllSounds();
		}
		else
		{
			SetStatusMessage(fig::strings::TTS::ServerUnavailable);
		}
	}

	void CharacterEditorVoiceTab::OnUpdate(float fElapsed)
	{
		_audioResultQueue.Update();

		if (bool isPlaying = Global::GetAudioManager().IsPlaying(); isPlaying != _bIsPlaying)
		{
			_bIsPlaying = isPlaying;
			_pPlayButton->SetIcon(isPlaying ? Icon::STOP : Icon::PLAY);

			if (isPlaying)
				SetStatusMessage(fig::strings::TTS::PlayingSound);
			else if (_pStatusText->GetText() == fig::strings::TTS::PlayingSound)
				SetStatusMessage("");
		}

		if (not _pGenerateButton->GetEnabled() and _audioResultQueue.IsEmpty())
		{
			_pGenerateButton->SetEnabled(true);
			_pPlayButton->SetEnabled(true);
		}
	}

	void CharacterEditorVoiceTab::PlayStop() noexcept
	{
		if (_bIsPlaying)
		{
			Global::GetAudioManager().StopAllSounds();
		}
		else if (not _voicePrint.audioData.empty())
		{
			// Play
			Global::GetAudioManager().StopAllSounds();
			Global::GetAudioManager().EnqueueSound(_voicePrint.audioData.AsBytes());
		}
	}

	EventResult CharacterEditorVoiceTab::OnEvent(fig::event& event)
	{
		if (IsUserEvent(event, UserEvent::TTSServerLoadingModel))
		{
			SetStatusMessage(fig::strings::TTS::LoadingModel);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::TTSServerGenerating))
		{
			SetStatusMessage(fig::strings::TTS::Generating);
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::TTSServerError))
		{
			SetStatusMessage(fig::strings::TTS::ErrorOccurred);
			_audioResultQueue.Clear();
			return EventResult::Continue;
		}
		else if (IsUserEvent(event, UserEvent::TTSServerShutdown))
		{
			SetStatusMessage(fig::strings::TTS::ServerUnavailable);
			_audioResultQueue.Clear();
			return EventResult::Continue;
		}
		return EventResult::Pass;
	}

	void CharacterEditorVoiceTab::SetStatusMessage(fig::string_view message)
	{
		_pStatusText->SetText(message);
	}

	void CharacterEditorVoiceTab::OnAudioResult(TTSResult&& payload)
	{
		if (payload.has_value())
		{
			if ((*payload).task == TTSTaskType::Preview)
			{
				Global::GetAudioManager().StopAllSounds();
				Global::GetAudioManager().EnqueueSound(payload->audioData.AsBytes());
			}
			else
			{
				Global::GetAudioManager().StopAllSounds();
				Global::GetAudioManager().EnqueueSound(payload->audioData.AsBytes());
				_voicePrint.audioData = std::move(payload->audioData);
			}

			SetStatusMessage("");
			_pPlayButton->SetEnabled(true);
			_bChanged = true;
		}
		else 
		{
			SetStatusMessage(fig::strings::TTS::ErrorOccurred);
		}
	}

	EditorTabBase::SaveResult CharacterEditorVoiceTab::OnSave() noexcept
	{
		if (not _bChanged or _voicePrint.audioData.empty() or _voicePrint.referenceText.empty())
			return {};

		VoiceSettings voiceSettings;
		voiceSettings.name = std::format("{}'s voice", _characterName);
		voiceSettings.voicePrint = _voicePrint;

		auto voiceSettingsId = Global::GetUserContent().CreateVoiceReference(_characterId, voiceSettings);
		if (voiceSettingsId.empty())
			return std::unexpected(std::runtime_error("Failed to write voice data."));

		_bChanged = false;
		return {};
	}

	void CharacterEditorVoiceTab::LoadAudioFile()
	{
		ShowOpenFileDialog(GetSDLWindow(), OpenFileDialogType::Audio, [this](fig::path filename) {
			if (auto data = ReadFile(filename); data.has_value() and non_empty(*data))
			{
				// Check format
				SDL_AudioSpec spec;
				uint32_t audioLength;
				if (Global::GetAudioManager().ValidateAudioData(*data, spec, audioLength))
				{
					_loadedAudioData = AudioData::FromBytes(std::move(*data));

					Global::GetAudioManager().StopAllSounds();
					Global::GetAudioManager().EnqueueSound(_loadedAudioData.AsBytes());
				}
			}
		});
	}

	void CharacterEditorVoiceTab::Preview()
	{
		auto referenceText = _pTranscript->GetText();

		if (_loadedAudioData.empty() or referenceText.empty())
			return;
		
		bool isServerRunning = Global::GetTTSBackend().GetStatus() >= TTSStatus::ServerStarted;
		fig::string phrase = std::format(Constants::TTS::ExamplePhrase, _characterName);

		uint32_t seed = GetRandomNumber<uint32_t>();

		if (auto result = Global::GetTTSBackend().GenerateVoicePreview(_loadedAudioData, referenceText, phrase))
		{
			_voicePrint = {
				.referenceText = fig::string { referenceText },
				.language = "en",
				.seed = seed,
				.audioData = _loadedAudioData,
			};

			_audioResultQueue.Add(std::move(result).value());
			_pGenerateButton->SetEnabled(false);
			_pPlayButton->SetEnabled(false);

			SetStatusMessage(isServerRunning ? fig::strings::TTS::Generating : fig::strings::TTS::ServerInitializing);
			Global::GetAudioManager().StopAllSounds();
		}
	}
}