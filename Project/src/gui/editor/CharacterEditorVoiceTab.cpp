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
		{ "tone_textured",			std::pair { "A raspy, gritty, gravely, hoarse voice", "Her voice is gravely, raspy, and grating, harsh and unrefined." } },
		{ "tone_deep",				std::pair { "A baritone, deep voice, with low, husky, throaty notes", "" } },
		{ "tone_mellow",			std::pair { "A tender male with an androgynous mid-tone voice", "A woman with a slightly deep, androgynous mid-tone voice" } },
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
		{ "temperature_playful",		std::pair { "Endearing, playful, full of optimism and enthusiasm, eager to have some fun", "" } },
		{ "temperature_sensual",		std::pair { "Sensual, gentle, angelic, and serene voice", "" } },
		{ "temperature_arrogant",		std::pair { "Arrogant, concieted, brash, and overconfident", "" } },
		{ "temperature_protective",		std::pair { "A loving father, his voice is kind and patient, full of love and support", "A loving mother, her voice is kind and patient, full of love and support" } },
		{ "temperature_gloomy",			std::pair { "Depressed, gloomy and sad, his voice reflects her fragility and loneliness", "Depressed, gloomy and sad, her voice reflects her fragility and loneliness" } },
		{ "temperature_intimate",		std::pair { "Seductive, alluring, and intimately close, with notes of desire, lust, and growing arousal", "" } },
		{ "temperature_malevolent",		std::pair { "A cruel, spiteful, haughty, villainous timbre, with undertones of pure hatred, disgust, and resentment", "" } },
		
		// Presence
		{ "presence_shy",			std::pair { "His voice reflects his shy timidness and hesitant pacing", "Her voice reflects her shy timidness and hesitant pacing" } },
		{ "presence_nervous",		std::pair { "hesitant, scared, uneasy, frightened, embarrassed, stressed, nervous and scared", "" } },
		{ "presence_grounded",		std::pair { "extroverted, sociable and cordial, projecting a strong confidence", "" } },
		{ "presence_strong",		std::pair { "A voice with a strong presence, giving a sense of strength and security", "" } },
		{ "presence_commanding",	std::pair { "An intimidating and commanding presence, the dominant and powerful voice of a military officer, superior in every aspect", "" } },
	};

	static constexpr fig::point kToggleSize { 106, 29 };

	static constexpr fig::const_string ExamplePhrase = "Hello there! I'm {}, and this is my voice. Do you like it? If you do, click \"Apply.\"";

	CharacterEditorVoiceTab::CharacterEditorVoiceTab(ControlPtr pParent) : EditorTab(pParent)
	{
		SetMaxWidth(1280);
		_audioResultQueue.SetDelegate([this](auto&& r) { OnAudioResult(std::move(r)); });
	}

	fig::observer_ptr<Sizer> CharacterEditorVoiceTab::CreateGroup(ControlPtr pParent, SizerPtr pSizer, fig::string_view text)
	{
		CreateLabel(pParent, pSizer, text);
		auto pGridSizer = new GridSizer(kToggleSize.x, kToggleSize.y, 8, 6);
		pGridSizer->SetMaxColumns(5);
		pSizer->Add(pGridSizer);
		pSizer->AddSpacer(4);
		return pGridSizer;
	}

	bool CharacterEditorVoiceTab::OnInit(CharacterEditorArgs args)
	{
		if (not (bool)args.pCharacter or args.assetId.empty())
			return false;

		_characterId = args.assetId;
		_characterName = args.pCharacter->GetFullName();

		auto pSizer = SetSizer<VerticalSizer>();
		
		// From reference

		CreateHeader(this, pSizer, "Voice from reference");

		_pLoadReferenceButton = CreateControl<ButtonWithLabel>("Load reference");
		_pLoadReferenceButton->SetDelegate([this] { LoadReference(); });

		_pPlayReferenceButton = CreateControl<ButtonWithLabelAndIcon>("Listen", Icon::PLAY);
		_pPlayReferenceButton->SetDelegate([this] { PlayStopReference(); });
		_pPlayReferenceButton->SetSize(120, 35);

		auto pButtonSizer3 = new HorizontalSizer();
		pButtonSizer3->Add(_pLoadReferenceButton, 0);
		pButtonSizer3->Add(_pPlayReferenceButton, 0, SizerFlag::Left, 12);
		pSizer->Add(pButtonSizer3, 0, SizerFlag::FixedSize, 35);
		pSizer->AddSpacer(4);

		CreateLabel(this, pSizer, "Transcript");
		_pTranscript = CreateControl<TextBox>();
		_pTranscript->SetMaxWidth(620);
		_pTranscript->SetTextChangedDelegate([this](auto&&) { 
			if (non_empty(_voiceFromReference.audioData))
				_bChanged = true; 
			RefreshButtons();
		});
		pSizer->Add(_pTranscript, 0, SizerFlag::Expand);
		CreateHint(this, pSizer, "For best results, use a clean voice sample between 5-10 seconds in length and transcribe it exactly as it is spoken.");

		pSizer->AddSpacer(8);

		_pGeneratePreviewButton = CreateControl<ButtonWithLabel>("Generate sample");
		_pGeneratePreviewButton->SetDelegate([this] { GeneratePreview(); });

		_pApplyReferenceButton = CreateControl<ButtonWithLabel>("Apply");
		_pApplyReferenceButton->SetDelegate([this] { ApplyReference(); });
		_pApplyReferenceButton->SetSize(100, 35);

		_pPreviewStatusText = CreateControl<StaticText>();

		auto pButtonSizer4 = new HorizontalSizer();
		pButtonSizer4->Add(_pGeneratePreviewButton, 0);
		pButtonSizer4->Add(_pApplyReferenceButton, 0, SizerFlag::Left, 12);
		pSizer->Add(pButtonSizer4, 0, SizerFlag::FixedSize, 35);
		
		pSizer->Add(_pPreviewStatusText, 0, SizerFlag::Top, 8);

		CreateHorizontalLine(this, pSizer);

		// From parameters

		CreateHeader(this, pSizer, "Voice from parameters");
		auto pDesignerSizer = new VerticalSizer();

		// Gender
		auto pGenderSizer = CreateGroup(this, pDesignerSizer, "Gender");
		auto pMale = CreateToggle(pGenderSizer, groupGender, "gender_male", "Male", true);
		auto pFemale = CreateToggle(pGenderSizer, groupGender, "gender_female", "Female", true);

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
		CreateToggle(pToneSizer, groupTone, "tone_mellow", "Mid-range");
		CreateToggle(pToneSizer, groupTone, "tone_light", "Light");
		CreateToggle(pToneSizer, groupTone, "tone_soft", "Soft");
//		CreateToggle(pToneSizer, groupTone, "tone_cute", "Sweet");
		CreateToggle(pToneSizer, groupTone, "tone_textured", "Textured");
//		CreateToggle(pToneSizer, groupTone, "tone_crisp", "Crisp");
		
		// Presence
		auto pPresenceSizer = CreateGroup(this, pDesignerSizer, "Presence");
		CreateToggle(pPresenceSizer, groupPresence, "presence_shy", "Shy");
		CreateToggle(pPresenceSizer, groupPresence, "presence_nervous", "Nervous");
		CreateToggle(pPresenceSizer, groupPresence, "presence_grounded", "Confident");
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
		CreateLabel(this, pDesignerSizer, "Custom prompt");
		_pCustomPrompt = CreateControl<TextBox>();
		_pCustomPrompt->SetMaxWidth(620);
		pDesignerSizer->Add(_pCustomPrompt, 0, SizerFlag::Expand);

		// Buttons
		_pGenerateFromPromptButton = CreateControl<ButtonWithLabel>("Generate voice");
		_pGenerateFromPromptButton->SetHeight(35);
		_pGenerateFromPromptButton->SetDelegate([this] { GenerateVoice(); });
		
		_pPlayFromPromptButton = CreateControl<ButtonWithLabelAndIcon>("Listen", Icon::PLAY);
		_pPlayFromPromptButton->SetSize(120, 35);
		_pPlayFromPromptButton->SetDelegate([this] { PlayStopGenerated(); });

		_pGenerateStatusText = CreateControl<StaticText>();

		_pApplyGeneratedButton = CreateControl<ButtonWithLabel>("Apply");
		_pApplyGeneratedButton->SetDelegate([this] { ApplyGenerated(); });
		_pApplyGeneratedButton->SetSize(100, 35);
		
		auto pButtonSizer = new HorizontalSizer();
		pButtonSizer->Add(_pGenerateFromPromptButton, 0);
		pButtonSizer->Add(_pPlayFromPromptButton, 0, SizerFlag::Left, 12);
		pButtonSizer->Add(_pApplyGeneratedButton, 0, SizerFlag::Left, 12);

		pDesignerSizer->AddSpacer(24);
		pDesignerSizer->Add(pButtonSizer, 0, SizerFlag::FixedSize, 35);
		pDesignerSizer->Add(_pGenerateStatusText, 0, SizerFlag::Top, 6);

		pSizer->Add(pDesignerSizer, 0, SizerFlag::Expand);

		pMale->SetOn(args.pCharacter->gender.IsConventional(ConventionalGender::Male));
		pFemale->SetOn(not args.pCharacter->gender.IsConventional(ConventionalGender::Male));


		CreateHorizontalLine(this, pSizer);

		// Delete

		CreateHeader(this, pSizer, "Clear voice");
		_pDeleteVoiceButton = CreateControl<ButtonWithLabel>("Clear");
		_pDeleteVoiceButton->SetDelegate([this] { DeleteVoice(); });
		_pDeleteVoiceButton->SetSize(160, 35);
		pSizer->Add(_pDeleteVoiceButton, 0);

		if (auto try_voice = Global::GetUserContent().GetVoiceForCharacter(_characterId))
		{
			auto& voice = *try_voice;
			if (voice.voicePrint.source == VoicePrint::Source::Generated)
			{
				_voiceFromPrompt = voice.voicePrint;

				// Toggles
				for (auto& key : voice.voicePrint.keys)
				{
					for (auto& group : _toggleGroups | std::views::values)
					{
						if (auto itFind = group.find(key); itFind != group.end())
						{
							(*itFind).second->SetOn(true, true);
							break;
						}
					}
				}

				// Custom prompt
				if (size_t pos_prompt = voice.voicePrint.generationPrompt.find(';'); pos_prompt != fig::npos)
				{
					_pCustomPrompt->SetText(trim(voice.voicePrint.generationPrompt.substr(pos_prompt + 1)));
				}

			}
			else
			{
				_voiceFromReference = voice.voicePrint;
				_pTranscript->SetText(voice.voicePrint.referenceText);
			}
		}

		_voiceToSave = {};
		_bChanged = false;

		return true;
	}

	void CharacterEditorVoiceTab::OnActivateTab()
	{
		RefreshButtons();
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

		auto prompt = prompts
			| std::views::join_with(std::string_view { ". " })
			| std::ranges::to<std::string>();
		
		if (auto customPrompt = _pCustomPrompt->GetText(); not empty_or_whitespace(customPrompt))
		{
			prompt.append("; ");
			prompt.append(customPrompt);
		}
		return prompt;
	}

	void CharacterEditorVoiceTab::GenerateVoice() noexcept
	{
		if (_bIsGenerating)
			return;

		fig::string phrase = std::format(ExamplePhrase, _characterName);
		bool isServerRunning = Global::GetTTSBackend().GetStatus() >= TTSStatus::ServerStarted;

		uint32_t seed = GetRandomNumber<uint32_t>();

		fig::uuid modelId = Global::GetUserSettings().GetUUID(fig::io::UserSetting::TTS::DesignModel);

		auto prompt = GetPrompt();
		if (auto result = Global::GetTTSBackend().Design(phrase, prompt, seed))
		{
			_voiceFromPrompt = VoicePrint {
				.source = VoicePrint::Source::Generated,
				.modelId = modelId,
				.generationPrompt = prompt,
				.referenceText = phrase,
				.language = "en",
				.keys = _selectedKeys 
					| std::views::transform([](auto&& key) { return (fig::string)key; })
					| std::ranges::to<std::vector>(),
				.seed = seed,
			};

			_bIsGenerating = true;
			_audioResultQueue.Add(std::move(result).value());
			SetStatusMessage(isServerRunning ? fig::strings::TTS::Generating : fig::strings::TTS::ServerInitializing);
			Global::GetAudioManager().StopAllSounds();
			RefreshButtons();
		}
		else
		{
			SetStatusMessage(fig::strings::TTS::ServerUnavailable);
		}
	}

	void CharacterEditorVoiceTab::OnUpdate(float fElapsed)
	{
		_audioResultQueue.Update();

		int32_t clipId;
		if (bool isPlaying = Global::GetAudioManager().IsPlaying(clipId); isPlaying != _bIsPlaying)
		{
			_bIsPlaying = isPlaying;

			if (isPlaying)
			{
				if (clipId == _generatedClipId)
					_pPlayFromPromptButton->SetIcon(Icon::STOP);
				else if (clipId == _referenceClipId)
					_pPlayReferenceButton->SetIcon(Icon::STOP);
			}
			else
			{
				_pPlayFromPromptButton->SetIcon(Icon::PLAY);
				_pPlayReferenceButton->SetIcon(Icon::PLAY);
			}

			if (isPlaying)
				SetStatusMessage(fig::strings::TTS::PlayingSound);
			else if (_pGenerateStatusText->GetText() == fig::strings::TTS::PlayingSound)
				SetStatusMessage("");
		}
	}

	void CharacterEditorVoiceTab::PlayStopGenerated() noexcept
	{
		if (_bIsPlaying)
		{
			Global::GetAudioManager().StopAllSounds();
		}
		else if (not _voiceFromPrompt.audioData.empty())
		{
			// Play
			Global::GetAudioManager().StopAllSounds();
			_generatedClipId = Global::GetAudioManager().EnqueueSound(_voiceFromPrompt.audioData.AsBytes());
		}
	}

	void CharacterEditorVoiceTab::PlayStopReference() noexcept
	{
		if (_bIsPlaying)
		{
			Global::GetAudioManager().StopAllSounds();
		}
		else if (not _voiceFromReference.audioData.empty())
		{
			// Play
			Global::GetAudioManager().StopAllSounds();
			_referenceClipId = Global::GetAudioManager().EnqueueSound(_voiceFromReference.audioData.AsBytes());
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
		if (_pGenerateStatusText)
			_pGenerateStatusText->SetText(message);
	}

	void CharacterEditorVoiceTab::OnAudioResult(TTSResult&& payload)
	{
		_bIsGenerating = false;
		if (payload.has_value())
		{
			if ((*payload).task == TTSTaskType::Preview)
			{
				Global::GetAudioManager().StopAllSounds();
				_referenceClipId = Global::GetAudioManager().EnqueueSound(payload->audioData.AsBytes());
			}
			else if ((*payload).task == TTSTaskType::Design)
			{
				_bChanged = true;
				Global::GetAudioManager().StopAllSounds();
				_generatedClipId = Global::GetAudioManager().EnqueueSound(payload->audioData.AsBytes());
				_voiceFromPrompt.audioData = std::move(payload->audioData);
			}

			SetStatusMessage("");
		}
		else 
		{
			SetStatusMessage(fig::strings::TTS::ErrorOccurred);
		}

		RefreshButtons();
	}

	EditorTabBase::SaveResult CharacterEditorVoiceTab::OnSave() noexcept
	{
		if (_bDelete)
		{
			_bDelete = false;

			// Delete existing voice
			if (auto try_voice = Global::GetUserContent().GetAssets().FindAssetOfType(make_asset_type(AssetType::Audio, AudioAssetType::VoiceSettings), _characterId))
			{
				Global::GetUserContent().DeleteAsset((*try_voice).id);
			}
		}
		else if (non_empty(_voiceToSave.audioData))
		{
			VoiceSettings voiceSettings;
			voiceSettings.name = std::format("{}'s voice", _characterName);
			voiceSettings.voicePrint = std::move(_voiceToSave);
			_voiceToSave = {};

			auto voiceSettingsId = Global::GetUserContent().CreateVoiceReference(_characterId, voiceSettings);
			if (voiceSettingsId.empty())
				return std::unexpected(std::runtime_error("Failed to write voice data."));
		}
		return {};
	}

	void CharacterEditorVoiceTab::LoadReference()
	{
		ShowOpenFileDialog(GetSDLWindow(), OpenFileDialogType::Audio, [this](fig::path filename) {
			if (auto data = ReadFile(filename); data.has_value() and non_empty(*data))
			{
				// Check format
				SDL_AudioSpec spec;
				uint32_t audioLength;
				if (Global::GetAudioManager().ValidateAudioData(*data, spec, audioLength))
				{
					_voiceFromReference = VoicePrint {
						.source = VoicePrint::Source::Reference,
						.language = "en",
						.seed = 0,
						.audioData = AudioData::FromBytes(std::move(*data)),
					};
					Global::GetAudioManager().StopAllSounds();
					_referenceClipId = Global::GetAudioManager().EnqueueSound(_voiceFromReference.audioData.AsBytes());
					_bChanged = true;
					RefreshButtons();
				}
			}
		});
	}

	void CharacterEditorVoiceTab::GeneratePreview()
	{
		if (_bIsGenerating)
			return;

		auto referenceText = _pTranscript->GetText();

		if (_voiceFromReference.audioData.empty() or referenceText.empty())
			return;
		
		bool isServerRunning = Global::GetTTSBackend().GetStatus() >= TTSStatus::ServerStarted;
		fig::string phrase = std::format(ExamplePhrase, _characterName);

		uint32_t seed = GetRandomNumber<uint32_t>();

		if (auto result = Global::GetTTSBackend().GenerateVoicePreview(_voiceFromReference.audioData, referenceText, phrase))
		{
			_bIsGenerating = true;
			_audioResultQueue.Add(std::move(result).value());
			
			SetStatusMessage(isServerRunning ? fig::strings::TTS::Generating : fig::strings::TTS::ServerInitializing);
			Global::GetAudioManager().StopAllSounds();
			RefreshButtons();
		}
	}

	void CharacterEditorVoiceTab::RefreshButtons()
	{
		// From reference
		_pGeneratePreviewButton->SetEnabled(non_empty(_voiceFromReference.audioData) 
			and not empty_or_whitespace(_pTranscript->GetText()) 
			and Global::GetTTSBackend().IsAvailable(fig::tts::TTSTaskType::Speech) 
			and not _bIsGenerating);
		_pPlayReferenceButton->SetEnabled(non_empty(_voiceFromReference.audioData));
		_pApplyReferenceButton->SetEnabled(non_empty(_voiceFromReference.audioData) 
			and not empty_or_whitespace(_pTranscript->GetText())
			and _bChanged);
		
		_pGenerateFromPromptButton->SetEnabled(Global::GetTTSBackend().IsAvailable(fig::tts::TTSTaskType::Design) 
			and not _bIsGenerating);
		_pPlayFromPromptButton->SetEnabled(non_empty(_voiceFromPrompt.audioData));
		_pApplyGeneratedButton->SetEnabled(non_empty(_voiceFromPrompt.audioData) 
			and _bChanged);

		_pDeleteVoiceButton->SetEnabled(not _bDelete
			and (non_empty(_voiceFromPrompt.audioData) 
				or non_empty(_voiceFromReference.audioData) 
				or non_empty(_voiceToSave.audioData)));
	}

	void CharacterEditorVoiceTab::ApplyGenerated()
	{
		_voiceToSave = _voiceFromPrompt;
		_bChanged = false;
		_bDelete = false;
		RefreshButtons();
		SetDirty();
	}

	void CharacterEditorVoiceTab::ApplyReference()
	{
		_voiceToSave = _voiceFromReference;
		_voiceToSave.referenceText = _pTranscript->GetText();
		_bChanged = false;
		_bDelete = false;
		RefreshButtons();
		SetDirty();
	}

	void CharacterEditorVoiceTab::DeleteVoice()
	{
		_bDelete = true;
		_voiceFromPrompt = {};
		_voiceFromReference = {};
		_voiceToSave = {};
		_bChanged = false;
		RefreshButtons();
		SetDirty();
	}
}