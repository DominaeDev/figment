#pragma once

#include "Figment.h"
#include "gui/GUITypes.h"
#include "chat/ChatTypes.h"
#include "chat/ChatOptions.h"
#include "llm/ContextSize.h"

namespace fig::Constants
{
	namespace Application
	{
		constexpr fig::const_string CompanyName = "DominaeDev";
		constexpr fig::const_string ApplicationName = "Figment";
	}

	namespace Debug
	{
		constexpr fig::const_string TestCharacterId = "3f2b321f-1190-439c-8c63-24d444a9674c";
	}

	namespace GUI
	{
		constexpr fig::coord WindowDefaultWidth = 1320;
		constexpr fig::coord WindowDefaultHeight = 900;
		constexpr fig::coord WindowMinWidth = 800;
		constexpr fig::coord WindowMinHeight = 600;

		constexpr double DefaultFontSize = 16.0;
		constexpr double ChatBoxFontSize = 18.5;
		constexpr double TextBoxFontSize = 16.0;
		constexpr double StatusBarFontSize = 14.5;
		constexpr double CharacterNameFontSize = 12.0;
		constexpr double ChatMessageFontSize = 16.0;
		constexpr fig::coord ChatScrollWidth = 720;
		constexpr fig::coord ChatTextBoxWidth = 680;
		
		constexpr float MouseScrollSpeed = 140.0f;
		constexpr float MouseScrollSmoothing = 14.0f;
		
		namespace Cards
		{
			constexpr fig::coord SpacingX = 16;
			constexpr fig::coord SpacingY = 20;
			constexpr float ZoomSmoothing = 10.0f;
			constexpr float ZoomVerticalShift = 0.5f;

			namespace Full
			{
				constexpr fig::coord Width = 320;		// 356
				constexpr fig::coord Height = 412;		// 459 (460)
				constexpr fig::coord ZoomPixels = 18;
				constexpr fig::coord BorderOffset = 16;
				constexpr fig::coord TextY = 32;

				constexpr fig::coord InnerMargin = 12;
				constexpr fig::coord FooterHeight = 80;

				namespace Tags
				{
					constexpr fig::coord Margin = 10;
					constexpr fig::coord Spacing = 6;
					constexpr fig::coord InnerMargin = 8;
					constexpr fig::coord MinWidth = 36;
					constexpr fig::coord RowHeight = 32;
					constexpr fig::coord Top = 70;
					constexpr fig::coord MaxRows = 2;
				}
			}

			namespace Half
			{
				constexpr fig::coord Width = 240;
				constexpr fig::coord Height = 309;
				constexpr fig::coord ZoomPixels = 16;
				constexpr fig::coord BorderOffset = 12;

				constexpr fig::coord InnerMargin = 12;
				constexpr fig::coord TextY = 28;
				constexpr fig::coord FooterHeight = 60;
			}
		}

		constexpr fig::coord CardWidth = Cards::Full::Width;
		constexpr fig::coord CardHeight = Cards::Full::Height;
		constexpr fig::coord HalfCardWidth = Cards::Half::Width;
		constexpr fig::coord HalfCardHeight = Cards::Half::Height;

		namespace SidePanel
		{
			constexpr fig::coord HeaderHeight = 48;
			constexpr fig::coord FooterHeight = 80;
			constexpr fig::coord Width = 260;
		}

		namespace InfoPanel
		{
			constexpr fig::coord DefaultWidth = 340;

			template <size_t N>
			consteval std::array<fig::coord, N> GetWidths()
			{
				constexpr fig::coord Min = 260;
				constexpr fig::coord Step = 20;

				std::array<fig::coord, N> values {};
				for (size_t i = 0uz; i < N; ++i)
					values[i] = Min + toI(i) * Step;
				return values;
			}
			constexpr auto Widths = GetWidths<32>();
			constexpr fig::coord DefaultImageSize = 600;
		}

		namespace ChatList
		{
			constexpr fig::coord Width = 760;
		}

		namespace Chat
		{
			constexpr float ImageZoomFactor = 1.1f;
		}

		namespace EditorTab
		{
			constexpr fig::coord MaxWidth = 0;
		}

		namespace CharacterEditor
		{
			constexpr fig::coord PortraitWidth = 240;
			constexpr fig::coord PortraitHeight = 309;
			constexpr fig::coord BackgroundWidth = 240;
			constexpr fig::coord BackgroundHeight = 150;
			
			constexpr size_t MaxPortraits = 25;
			constexpr size_t MaxBackgrounds = 25;
		}
	}

	namespace Chat
	{
		constexpr int DefaultNarratorCooldown = 5;

		namespace Names
		{
			constexpr fig::const_string System = "system";
			constexpr fig::const_string Narrator = "Narrator";
			constexpr fig::const_string Director = "Director";
			constexpr fig::const_string Unknown = "Unknown";
			constexpr fig::const_string User = "You";
		}

		constexpr fig::coord SmallPortraitWidth = 56;
		constexpr fig::coord SmallPortraitHeight = 56;
		constexpr std::array<fig::const_string, 23> ReservedCharacterIDs { "user", "char", "current", "director", "narrator", "system", "char1", "char2", "char3", "char4", "char5", "char6", "char7", "char8", "char", "bot1", "bot2", "bot3", "bot4", "bot5", "bot6", "bot7", "bot8"};
	}

	namespace DefaultModelSettings
	{
		constexpr int32_t ContextSize = static_cast<int32_t>(fig::llm::ContextSize::_8K);
		constexpr float ContextWindowKeepRatio = 0.75f;

		constexpr int32_t GPULayers = 99;
		constexpr int32_t MaxResponseLength = 256;
		constexpr int32_t MicroBatchSize = 512;
		constexpr int32_t MaxSequences = 4;
		constexpr bool UseMLock = true;
		constexpr bool UseMMap = true;
	}

	namespace Paths
	{
		constexpr fig::const_string AppSettings = "settings.ini";
		constexpr fig::const_string UserSettings = "user-settings.ini";
		constexpr fig::const_string ProfilesFolder = "profiles";
		constexpr fig::const_string ProfilesFileName = "profiles";
		constexpr fig::const_string ProfilesFileExt = "";
		constexpr fig::const_string AssetIndexFileName = "index";
		constexpr fig::const_string AssetIndexFileExt = "";
		constexpr fig::const_string RecoveryFileName = "recovery";
		constexpr fig::const_string RecoveryFileExt = "";
		constexpr fig::const_string ProfileImageFileName = "image";
		constexpr fig::const_string ProfileImageFileExt = "";
		constexpr fig::const_string AssetFileExt = "";

		constexpr fig::const_string Macros = "resources/prompting/macros.xml";
		constexpr fig::const_string PromptScaffold = "resources/prompting/chat.scaffold";
		constexpr fig::const_string DefaultScenario = "resources/prompting/default_scenario.xml";
		constexpr fig::const_string PackagesFileName = "resources/packages/packages.xml";
		
		constexpr fig::const_string PackagesFolder = "packages";
		constexpr fig::const_string PackagesStateFileName = "installed";
		constexpr fig::const_string PackagesStateFileExt = "";
		
		constexpr fig::const_string TemporaryFolder = "temp";
		
		namespace Filters
		{
			constexpr SDL_DialogFileFilter AllFiles[] {
				{ "All files", "*" },
			};
			constexpr SDL_DialogFileFilter CharacterFiles[] {
				{ "Character card v2 (.png)", "png" },
			};
			constexpr SDL_DialogFileFilter ImageFiles[] {
				{ "Image files", "bmp;gif;jpg;jpeg;jfif;png;webp" },
				{ "BMP files", "bmp" },
				{ "GIF files", "gif" },
				{ "JPEG files", "jpg;jpeg;jfif" },
				{ "PNG files", "png" },
				{ "WEBP files", "webp" },
			};
			constexpr SDL_DialogFileFilter AudioFiles[] {
				{ "Audio files", "wav" },
			};
		}
	}

	
	namespace LLM
	{
		constexpr uint32_t RandomSeed = 0xFFFFFFFF;
		constexpr uint32_t DebugSeed = 0xA1B2C3D4;

		constexpr fig::chat::ChatOptions DefaultChatOptions {
			.flags {
				fig::chat::ChatOptions::Flag::GreetUser,
				fig::chat::ChatOptions::Flag::Uncensored,
				fig::chat::ChatOptions::Flag::LimitMessages,
		//		fig::chat::ChatOptions::Flag::RandomizeMessageCount,
		//		fig::chat::ChatOptions::Flag::StateVariables,
		//		fig::chat::ChatOptions::Flag::ReportStateChanges,
		//		fig::chat::ChatOptions::Flag::Embeddings,
				},
			.groupChatMode = fig::chat::ChatOptions::GroupChatMode::SwapSequences,
		};
	}

	namespace Embedding
	{
		constexpr fig::const_string EmbeddingSaveLocation = ".\\embeddings\\";
		constexpr int32_t ContextSize = 384;
		constexpr int32_t Depth = 1;
		constexpr bool SplitSentences = true;
		constexpr fig::const_string DocumentPrefix	= "";
		constexpr fig::const_string QueryPrefix		= "";
//		constexpr fig::const_string DocumentPrefix	= "search_document: ";
//		constexpr fig::const_string QueryPrefix		= "search_query: ";
//		constexpr fig::const_string DocumentPrefix	= "Represent the statement: ";
//		constexpr fig::const_string QueryPrefix		= "Represent the statement: ";
	}

	namespace CharacterAttributes
	{
		inline const fig::handle Persona = "persona";
		inline const fig::handle Personality = "personality";
		inline const fig::handle Background = "background";
		inline const fig::handle Appearance = "appearance";
		inline const fig::handle Age = "age";
		inline const fig::handle Gender = "gender";
	}

	namespace Data
	{
		constexpr int32_t SmallPortraitWidth = 128;
		constexpr int32_t SmallPortraitHeight = 128;
		constexpr int32_t PortraitThumbnailWidth = 100;
		constexpr int32_t PortraitThumbnailHeight = 128;
		constexpr int32_t LandscapeThumbnailWidth = 128;
		constexpr int32_t LandscapeThumbnailHeight = 100;
		constexpr int32_t ProfileImageWidth = 256;
		constexpr int32_t ProfileImageHeight = 256;
	}

	namespace TTS
	{
		constexpr int32_t ServerPort = 8080;
		constexpr float DefaultDialogueDelay = 0.250f;

		constexpr fig::const_string ExamplePhrase = "Hello there! I'm {}, and this is my voice. Do you like it? Or would you prefer something else?";

	}
}
