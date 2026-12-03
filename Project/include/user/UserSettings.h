#pragma once

#include "io/SettingsCollection.h"

namespace fig::gui
{
	enum class ColorTheme;
}

namespace fig::io
{
	namespace UserSetting
	{
		namespace Interface
		{
			constexpr fig::io::SettingKey Theme					{ "Interface", "Theme" };
			constexpr fig::io::SettingKey SidePanelCollapsed	{ "Interface", "SidePanel.Collapsed" };

			namespace CharacterList
			{
				constexpr fig::io::SettingKey SmallCards		{ "Interface", "Characters.SmallCards" };
				constexpr fig::io::SettingKey ShowTags			{ "Interface", "Characters.ShowTags" };
				constexpr fig::io::SettingKey Sorting			{ "Interface", "Characters.Sorting" };
				constexpr fig::io::SettingKey Ordering			{ "Interface", "Characters.Ordering" };
				constexpr fig::io::SettingKey Filtering			{ "Interface", "Characters.Filter" };
			}

			namespace ScenarioList
			{
				constexpr fig::io::SettingKey Sorting			{ "Interface", "Scenarios.Sorting" };
				constexpr fig::io::SettingKey Ordering			{ "Interface", "Scenarios.Ordering" };
				constexpr fig::io::SettingKey Filtering			{ "Interface", "Scenarios.Filter" };
			}

			namespace WorldList
			{
				constexpr fig::io::SettingKey Sorting			{ "Interface", "Worlds.Sorting" };
				constexpr fig::io::SettingKey Ordering			{ "Interface", "Worlds.Ordering" };
				constexpr fig::io::SettingKey Filtering			{ "Interface", "Worlds.Filter" };
			}

			namespace ChatList
			{
				constexpr fig::io::SettingKey Sorting			{ "Interface", "Chats.Sorting" };
				constexpr fig::io::SettingKey Ordering			{ "Interface", "Chats.Ordering" };
				constexpr fig::io::SettingKey Filtering			{ "Interface", "Chats.Filter" };
			}

			namespace Chat
			{
				constexpr fig::io::SettingKey InfoPanelWidth		{ "Interface", "Chat.InfoPanel.Width" };
				constexpr fig::io::SettingKey InfoPanelCollapsed	{ "Interface", "Chat.InfoPanel.Collapsed" };
				constexpr fig::io::SettingKey ImageSize				{ "Interface", "Chat.InfoPanel.ImageSize" };
			}

			namespace UserPersonaList
			{
				constexpr fig::io::SettingKey Sorting				{ "Interface", "UserPersonas.Sorting" };
				constexpr fig::io::SettingKey Ordering				{ "Interface", "UserPersonas.Ordering" };
				constexpr fig::io::SettingKey Filtering				{ "Interface", "UserPersonas.Filter" };
			}
		}

		namespace TTS
		{
			constexpr fig::io::SettingKey Enabled			{ "TTS", "Enabled" };
			constexpr fig::io::SettingKey Warmup			{ "TTS", "Warmup" };
			constexpr fig::io::SettingKey Split				{ "TTS", "Split" };
			constexpr fig::io::SettingKey Volume			{ "TTS", "Volume" };
			constexpr fig::io::SettingKey Backend			{ "TTS", "Backend" };
			constexpr fig::io::SettingKey SpeechModel		{ "TTS", "Model.Speech" };
			constexpr fig::io::SettingKey DesignModel		{ "TTS", "Model.Design" };
		}
		
		namespace Settings
		{
			constexpr fig::io::SettingKey TimeFormat			{ "Settings", "TimeFormat" };
			constexpr fig::io::SettingKey DateFormat			{ "Settings", "DateFormat" };
			constexpr fig::io::SettingKey ModelPreset			{ "Settings", "ModelPreset" };
			constexpr fig::io::SettingKey LoadModelOnStartup	{ "Settings", "LoadModelOnStartup" };
		}
	}

	enum class SortBy
	{
		Name = 0,
		CreatedAt,
		UpdatedAt,
		LastUsedAt,
		ChatCount,

		Count,
		Default = UpdatedAt,
	};

	enum class OrderBy
	{
		Ascending = 0,
		Descending,
		
		Count,
		Default = Descending,
	};
	
	class UserSettings : public SettingsCollection
	{
	public:
		UserSettings() : SettingsCollection()
		{
		}

		explicit UserSettings(const fig::path& path) noexcept : SettingsCollection(path)
		{
			Init();
		}

		void Init() noexcept override;
		FileError Load() noexcept override;
		FileError Save() const noexcept override;

		void SetColorTheme(fig::gui::ColorTheme theme);
		fig::gui::ColorTheme GetColorTheme() const;

		DateFormat GetDateFormat() const;
		TimeFormat GetTimeFormat() const;
	
	protected:
		void OnSetDefaults() override;
	};
}
