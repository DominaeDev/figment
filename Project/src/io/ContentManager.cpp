#include <pch.h>
#include "app/AppState.h"
#include "io/ContentManager.h"
#include "io/AssetManager.h"
#include "gui/AppResources.h"
#include "data/ChatInstance.h"
#include "data/VoiceSettings.h"
#include "chat/ChatStaging.h"

using namespace fig::user;
using namespace fig::data;
using namespace fig::gui;

namespace fig::io
{
	UserContentManager::UserContentManager(const fig::user::UserProfile& profile, const fig::auth::AuthKey& authKey)
	{
		_pAssetMngr = std::make_unique<AssetManager>(profile, authKey);

		// Init caches
		InitCache<fig::data::Character, "Character">();
		InitCache<fig::data::Scenario, "Scenario">();
		InitCache<fig::data::World, "World">();
		InitCache<fig::data::UserPersona, "UserPersona">();
		InitCache<fig::data::ChatInstance, "ChatInstance">();
		InitCache<fig::data::ChatLog, "ChatLog">();
		InitCache<fig::sdl::Surface, "Image">();
		InitCache<fig::data::VoiceSettings, "VoiceSetting">();

		DetectBrokenAssets();
		Preload();
		RefreshChatCounts();
	}

	void UserContentManager::Preload()
	{
		DEBUG_MEASURE_BEGIN("UserContentManager::Preload");
		GetCache<fig::data::Character>().Preload();
		GetCache<fig::data::ChatInstance>().Preload();
		GetCache<fig::data::ChatLog>().Preload();
		DEBUG_MEASURE_END();
	}

	std::optional<ModelSettings> UserContentManager::GetActiveModelSettings() const noexcept
	{
		fig::uuid activePresetId = Global::GetUserSettings().GetUUID(UserSetting::Settings::ModelPreset);
		fig::optional_cref<Asset> settingsAsset;

		if (not activePresetId.empty())
			settingsAsset = _pAssetMngr->FindAsset(activePresetId, make_asset_type(AssetType::ModelSettings));

		if (not settingsAsset.has_value())
		{
			// Find first
			auto model_settings = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::ModelSettings))
				| std::ranges::to<std::vector>();
			if (model_settings.size() > 0)
				settingsAsset = _pAssetMngr->FindAsset(model_settings.front().get().id);
		}

		if (settingsAsset.has_value())
		{
			if (auto try_load = _pAssetMngr->LoadAsset((*settingsAsset).id))
			{
				auto& modelSettingsAsset = *try_load;

				fig::data::ModelSettings settings {};
				if (Success(settings.LoadFromXml(modelSettingsAsset.data)))
					return settings;
			}
		}
		return std::nullopt;
	}

	fig::optional_ref<ContentMetaData> UserContentManager::GetMetaData(const fig::uuid& assetId) noexcept
	{
		if (auto itFind = _metaData.find(assetId); itFind != _metaData.cend())
			return make_optional_ref(itFind->second);

		if (auto tryAsset = _pAssetMngr->FindAsset(assetId))
		{
			auto& asset = tryAsset.value();

			ContentMetaData meta;
			meta.assetType = asset.type;
			meta.parentId = asset.parent_id;
			meta.createdAt = asset.GetCreatedAt();
			meta.updatedAt = asset.GetUpdatedAt();
			meta.lastUsedAt = asset.GetUpdatedAt();

			if (asset.type.IsOfType(AssetType::Character))
			{
				if (auto try_character = Get<Character>(assetId))
				{
					meta.name = (*try_character).GetSpokenName();
					meta.gender = (*try_character).gender;
					meta.tags = (*try_character).GetTags();
				}

				// Last used => last chat
				if (auto lastChat = FindLastChatLogWith(asset.id))
					meta.lastUsedAt = std::max(meta.lastUsedAt, lastChat.value().GetUpdatedAt());
				else
					meta.lastUsedAt = meta.createdAt;

				meta.hasVoice = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Audio, AudioAssetType::VoiceSettings), assetId).has_value();
			}
			else if (asset.type.IsOfType(AssetType::UserPersona))
			{
				if (auto try_character = Get<UserPersona>(assetId))
				{
					meta.name = (*try_character).GetSpokenName();
					meta.gender = (*try_character).gender;
				}

				// Last used => last chat
				if (auto lastChat = FindLastChatLogWith(asset.id))
					meta.lastUsedAt = std::max(meta.lastUsedAt, lastChat.value().GetUpdatedAt());
				else
					meta.lastUsedAt = meta.createdAt;
			}

			_metaData[assetId] = meta;
			return make_optional_ref(_metaData.at(assetId));
		}

		return fig::nullref;
	}

	AssetUserSettings UserContentManager::GetUserSettings(const fig::uuid& assetId) const noexcept
	{
		if (auto tryAsset = _pAssetMngr->FindAsset(assetId))
			return (*tryAsset).GetUserSettings().value_or({});
		return {};
	}

	template <AssetUserSettings::Flag E>
	bool UserContentManager::MarkFlag(const fig::uuid& assetId, bool value)
	{
		if (auto tryAsset = _pAssetMngr->FindAsset(assetId))
		{
			_pAssetMngr->ModifyAsset(*tryAsset, [&](Asset& asset) {
				auto& settings = asset.GetUserSettings();
				value ? settings.flags.Set(E) : settings.flags.Unset(E);
				asset.InvalidateUserSettings();
			});
			return true;
		}
		return false;
	}

	bool UserContentManager::MarkImported(const fig::uuid& assetId, bool value)
	{
		return MarkFlag<AssetUserSettings::Flag::Imported>(assetId, value);
	}

	bool UserContentManager::MarkFavorite(const fig::uuid& assetId, bool value)
	{
		return MarkFlag<AssetUserSettings::Flag::Favorite>(assetId, value);
	}

	bool UserContentManager::MarkHidden(const fig::uuid& assetId, bool value)
	{
		return MarkFlag<AssetUserSettings::Flag::Hidden>(assetId, value);
	}

	bool UserContentManager::MarkDefault(const fig::uuid& assetId, bool value)
	{
		if (value)
		{
			AssetTypeDefinition assetType;
			if (auto tryAsset = _pAssetMngr->FindAsset(assetId))
			{
				assetType.type = (*tryAsset).type.type;
				assetType.subtype = (*tryAsset).type.subtype;
			}
			else
				return false;

			// Untag all
			auto assetsOfType = _pAssetMngr->FindAssetsOfType(assetType);
			for (auto& assetRef : assetsOfType)
			{
				auto& asset = assetRef.get();
				if (asset.id == assetId)
					continue;
				if (auto settings = asset.GetUserSettings(); settings.has_value() and (*settings).HasFlag(AssetUserSettings::Flag::Default))
					MarkFlag<AssetUserSettings::Flag::Default>(asset.id, false);
			}
		}

		return MarkFlag<AssetUserSettings::Flag::Default>(assetId, value);
	}

	bool UserContentManager::SetBorder(const fig::uuid& assetId, CardBorderStyle borderStyle)
	{
		if (auto tryAsset = _pAssetMngr->FindAsset(assetId))
		{
			_pAssetMngr->ModifyAsset(*tryAsset, [&](auto& asset) {
				auto& settings = asset.GetUserSettings();
				settings.borderStyle = borderStyle;
				asset.InvalidateUserSettings();
			});
		}
		return false;
	}

	size_t UserContentManager::ImportCharactersInDirectory(const fig::path& directory, size_t max_count)
	{
		auto imported = _pAssetMngr->ImportCharactersInDirectory(directory, AssetManager::CharacterDataFormat::TavernV2, max_count);
		for (auto& import : imported)
		{
			auto& asset = import.get();
			MarkImported(asset.id);
		}
		return imported.size();
	}

	fig::expected_ref<Asset, FileError> UserContentManager::ImportCharacter(const fig::path& filename, const fig::uuid& folderId)
	{
		if (auto imported = _pAssetMngr->ImportCharacter(filename, AssetManager::CharacterDataFormat::TavernV2, folderId))
		{
			auto& asset = *imported;
			MarkImported(asset.id);
			return asset;
		}
		else
			return unexpected(imported.error());
	}

	fig::expected_ref<Asset, FileError> UserContentManager::ImportScenario(const fig::path& filename)
	{
		if (auto imported = _pAssetMngr->ImportScenario(filename))
		{
			auto& asset = *imported;
			MarkImported(asset.id);
			return asset;
		}
		else
			return unexpected(imported.error());
	}

	AssetManager& UserContentManager::GetAssets()
	{
		return *_pAssetMngr;
	}

	fig::observer_ptr<fig::sdl::Texture> UserContentManager::GetCachedTexture(fig::renderer_ptr pRenderer, const fig::uuid& assetId, fig::texture_ptr pMask)
	{
		if (auto itRenderer = _cachedTextures.find(pRenderer); itRenderer != _cachedTextures.cend())
		{
			if (auto itAsset = (*itRenderer).second.find(assetId); itAsset != (*itRenderer).second.cend())
			{
				if (auto itMask = (*itAsset).second.find(pMask); itMask != (*itAsset).second.cend())
					return &itMask->second;
			}
		}
		return nullptr;
	}

	fig::optional_cref<Asset> UserContentManager::GetLargePortraitForCharacter(const fig::uuid& characterId, size_t index) const
	{
		auto portraits = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Image, ImageAssetType::LargePortrait), characterId);
		if (not portraits.empty())
		{
			std::ranges::sort(portraits, std::ranges::less(), [](auto&& b) { return b.get().GetOrder(); });
			return portraits[std::min(index, portraits.size() - 1uz)].get();
		}
		return fig::nullref;
	}

	fig::expected_ref<fig::sdl::Texture, FileError> UserContentManager::GetSmallPortraitForCharacter(const fig::uuid& characterId, fig::texture_ptr pMask, fig::renderer_ptr pRenderer) noexcept
	{
		static const fig::uuid DefaultPortraitId = fig::uuid::from_str("3167bb10-4f2f-41c8-b6cf-cc469a7bf9f9");

		fig::uuid portraitAssetId {};

		auto portraits = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Image, ImageAssetType::SmallPortrait), characterId);
		if (not portraits.empty())
		{
			std::ranges::sort(portraits, std::ranges::less(), [](auto&& b) { return b.get().GetOrder(); });
			portraitAssetId = portraits.front().get().id;

		}
		else
		{
			portraitAssetId = DefaultPortraitId;
		}
		
		if (auto cached = GetCachedTexture(pRenderer, portraitAssetId, pMask))
			return *cached;

		fig::sdl::Texture texture {};
		if (auto try_surface = Get<fig::sdl::Surface>(portraitAssetId))
		{
			if (auto pTexture = SDL_CreateTextureFromSurface(pRenderer, (*try_surface).get()))
				texture = fig::sdl::Texture::from_ptr(pTexture);
			else
				return std::unexpected(FileError::ReadError);
		}
		else
		{
			auto surface = CreateSurfaceFromTexture(pRenderer, AppResources::GetTexture(Resource::PROFILE_DEFAULT_IMAGE),
				Constants::Chat::SmallPortraitWidth, Constants::Chat::SmallPortraitHeight, ImageFit::Stretch);

			if (auto pTexture = SDL_CreateTextureFromSurface(pRenderer, surface.get()))
				texture = fig::sdl::Texture::from_ptr(pTexture);
			else
				return std::unexpected(FileError::ReadError);
		}

		if (pMask)
		{
			auto priorRenderTarget = SDL_GetRenderTarget(pRenderer);

			// Bake mask into texture
			fig::texture_ptr pTarget = SDL_CreateTexture(pRenderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, texture.get()->w, texture.get()->h);
			SDL_SetRenderTarget(pRenderer, pTarget);
			SDL_SetRenderDrawColor(pRenderer, 0, 0, 0, 0);
			SDL_RenderClear(pRenderer);
			SDL_SetTextureBlendMode(pMask, SDL_BLENDMODE_NONE);
			SDL_RenderTexture(pRenderer, pMask, NULL, NULL);

			SDL_BlendMode multiplyAlpha = SDL_ComposeCustomBlendMode(
				SDL_BLENDFACTOR_DST_ALPHA,
				SDL_BLENDFACTOR_ZERO,
				SDL_BLENDOPERATION_ADD,
				SDL_BLENDFACTOR_ZERO,
				SDL_BLENDFACTOR_ONE,
				SDL_BLENDOPERATION_ADD
			);

			SDL_SetTextureBlendMode(texture.get(), multiplyAlpha);
			SDL_RenderTexture(pRenderer, texture.get(), NULL, NULL);
			SDL_SetRenderTarget(pRenderer, priorRenderTarget);
			SDL_SetTextureBlendMode(pTarget, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
			texture.reset(pTarget);
		}

		auto& cache = _cachedTextures[pRenderer][portraitAssetId];
		cache[pMask] = std::move(texture);
		return cache[pMask];
	}

	fig::optional_cref<Asset> UserContentManager::GetBackgroundForCharacter(const fig::uuid& characterId, size_t index) const
	{
		auto backgrounds = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Image, ImageAssetType::Background), characterId);
		if (not backgrounds.empty())
		{
			std::ranges::sort(backgrounds, std::ranges::less(), [](auto&& b) { return b.get().GetOrder(); });
			return backgrounds[std::min(index, backgrounds.size() - 1uz)].get();
		}
		return fig::nullref;
	}

	std::optional<UserContent<fig::data::Scenario>> UserContentManager::GetCharacterScenario(const fig::uuid& characterId)
	{
		if (auto try_scenario = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Scenario), characterId))
		{
			if (auto scenario = Get<fig::data::Scenario>((*try_scenario).id))
			{
				return UserContent<Scenario> {
					.instance = std::cref(*scenario),
					.assetId = (*try_scenario).id,
					.createdAt = (*try_scenario).GetCreatedAt(),
					.updatedAt = (*try_scenario).GetUpdatedAt(),
				};
			}
		}
		return std::nullopt;
	}

	std::optional<UserContent<fig::data::World>> UserContentManager::GetDefaultWorld()
	{
		auto assets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::World));
		for (auto& assetRef : assets)
		{
			auto& asset = assetRef.get();
			if (auto settings = asset.GetUserSettings(); settings.has_value() and (*settings).HasFlag(AssetUserSettings::Flag::Default))
			{
				if (auto world = Get<fig::data::World>(asset.id))
				{
					return UserContent<World> {
						.instance = std::cref(*world),
						.assetId = asset.id,
						.createdAt = asset.GetCreatedAt(),
						.updatedAt = asset.GetUpdatedAt(),
					};
				}
			}
		}
		return std::nullopt;
	}


	std::optional<UserContent<fig::data::UserPersona>> UserContentManager::GetDefaultUserPersona()
	{
		auto assets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::UserPersona));
		for (auto& assetRef : assets)
		{
			auto& asset = assetRef.get();
			if (auto settings = asset.GetUserSettings(); settings.has_value() and (*settings).HasFlag(AssetUserSettings::Flag::Default))
			{
				if (auto userPersona = Get<fig::data::UserPersona>(asset.id))
				{
					return UserContent<UserPersona> {
						.instance = std::cref(*userPersona),
						.assetId = asset.id,
						.createdAt = asset.GetCreatedAt(),
						.updatedAt = asset.GetUpdatedAt(),
					};
				}
			}
		}
		return std::nullopt;
	}

	std::optional<std::pair<AssetRef, AssetRef>> UserContentManager::GetChat(const fig::uuid& chatInstanceId) const
	{
		if (auto try_instance = _pAssetMngr->FindAsset(chatInstanceId, make_asset_type(AssetType::Chat, ChatAssetType::Instance)))
		{
			if (auto try_log = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Chat, ChatAssetType::Log), (*try_instance).id))
				return std::pair { *try_instance, *try_log };
		}
		return std::nullopt;
	}

	fig::expected_cref<fig::sdl::Texture, FileError> UserContentManager::GetTexture(const fig::uuid& assetId, fig::renderer_ptr pRenderer) noexcept
	{
		if (auto cached = GetCachedTexture(pRenderer, assetId))
			return *cached;
		
		if (auto find_asset = _pAssetMngr->FindAsset(assetId, make_asset_type(AssetType::Image)))
		{
			auto& asset = *find_asset;
			if (auto try_surface = GetCache<fig::sdl::Surface>().Get(asset.id))
			{
				auto& surface = try_surface.value();

				if (auto pTexture = SDL_CreateTextureFromSurface(pRenderer, surface.get()))
				{
					fig::sdl::Texture texture = fig::sdl::Texture::from_ptr(pTexture);

					auto& cache = _cachedTextures[pRenderer][assetId];
					cache[nullptr] = std::move(texture);
					return cache[nullptr];
				}
			}
		}

		return unexpected(FileError::NotFound);
	}

	std::pair<fig::uuid, fig::uuid> UserContentManager::CreateChat(const fig::chat::ChatStaging& staging)
	{
		ChatInstance chatInstance;
		chatInstance.characterIds = staging.GetCharacterIds();
		chatInstance.userId = staging.GetUserId().value_or({});
		chatInstance.scenarioId = staging.GetScenarioId();
		chatInstance.options = Constants::LLM::DefaultChatOptions; //! @todo

		fig::bytes data;
		chatInstance.SaveToXml(data);
		auto& chatInstanceAsset = _pAssetMngr->CreateAsset(make_asset_type(AssetType::Chat, ChatAssetType::Instance, DataFormat::TextXml), data);

		_pAssetMngr->ModifyAsset(chatInstanceAsset, [&chatInstance](Asset& asset) {
			for (size_t idx = 0; idx < chatInstance.characterIds.size() && idx < 8uz; ++idx)
			{
				auto& id = chatInstance.characterIds[idx];
				if (not id.empty())
					asset.SetMeta(static_cast<fig::io::MetaTag>(static_cast<uint8_t>(fig::io::MetaTag::ReferenceToCharacter) + static_cast<uint8_t>(idx)), id);
			}
			if (not chatInstance.userId.empty())
				asset.SetMeta(fig::io::MetaTag::ReferenceToUser, chatInstance.userId);
			if (not chatInstance.scenarioId.empty())
				asset.SetMeta(fig::io::MetaTag::ReferenceToScenario, chatInstance.scenarioId);
			if (not chatInstance.worldId.empty())
				asset.SetMeta(fig::io::MetaTag::ReferenceToWorld, chatInstance.worldId);
		});

		auto& chatLogAsset = _pAssetMngr->CreateAsset(make_asset_type(AssetType::Chat, ChatAssetType::Log, DataFormat::TextXml), chatInstanceAsset.id);
		
		InvalidateChatCount(chatInstanceAsset.id);
		GetCache<ChatInstance>().Insert(chatInstanceAsset.id, chatInstance);

		return { chatInstanceAsset.id, chatLogAsset.id };
	}

	void UserContentManager::InvalidateCache(const fig::uuid& assetId) noexcept
	{
		for (auto& kvp : _caches)
		{
			if (kvp.second->Erase(assetId))
				return;
		}

		for (auto& cache : _cachedTextures)
		{
			auto& map = cache.second;
			for (auto& kvp : map)
				map.erase(assetId);
		}
	}

	void UserContentManager::RefreshChatCounts()
	{
		_chatCounts.clear();

		auto fnInc = [&](const fig::uuid& assetId) {
			if (auto it = _chatCounts.find(assetId); it != _chatCounts.end())
				++(it->second);
			else
				_chatCounts[assetId] = 1uz;
		};

		// Zero counts
		auto characterAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Character));
		for (auto& assetRef : characterAssets)
			_chatCounts[assetRef.get().id] = 0uz;

		auto chatAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance));
		for (auto assetRef : chatAssets)
		{
			auto& asset = assetRef.get();
			if (asset.IsHidden())
				continue; // Don't count archived chats

			for (uint8_t idx = static_cast<uint8_t>(MetaTag::ReferenceToCharacter); idx < static_cast<uint8_t>(MetaTag::ReferenceToUser); ++idx)
			{
				if (auto refId = asset.GetMeta<fig::uuid>(static_cast<MetaTag>(idx)))
					fnInc(*refId);
			}
			if (auto refId = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToUser))
				fnInc(*refId);
			if (auto refId = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToScenario))
				fnInc(*refId);
			if (auto refId = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToWorld))
				fnInc(*refId);
		}

		_chatCounts.erase(fig::uuid {});
	}


	size_t UserContentManager::GetChatCount(const fig::uuid& assetId)
	{
		if (auto itFind = _chatCounts.find(assetId); itFind != _chatCounts.cend())
			return itFind->second;

		auto chatAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance));
		size_t count = 0uz;

		for (auto assetRef : chatAssets)
		{
			auto& chat = assetRef.get();
			if (chat.HasReferenceTo(assetId) and not chat.IsHidden())
				++count;
		}
		
		_chatCounts[assetId] = count;
		return count;
	}

	fig::cref_vector<Asset> UserContentManager::GetChatInstances(bool bLoad) const noexcept
	{
		auto chatInstanceAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance))
			| std::ranges::to<std::vector>();

		auto chatInstanceIds = chatInstanceAssets
			| std::views::transform([](auto&& a) { return a.get().id; })
			| std::ranges::to<std::unordered_set>();

		auto chatLogAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Log))
			| std::views::filter([&](auto&& a) { return chatInstanceIds.contains(a.get().parent_id); })
			| std::ranges::to<std::vector>();

		if (bLoad)
		{
			// Load instances
			std::vector<fig::uuid> instanceIds = chatInstanceAssets
				| std::views::filter([](auto& a) { return !a.get().HasData(); })
				| std::views::transform([](auto& a) { return a.get().id; })
				| std::ranges::to<std::vector>();
			_pAssetMngr->LoadAssetData(instanceIds);

			// Load logs
			std::vector<fig::uuid> logIds = chatLogAssets
				| std::views::filter([](auto& a) { return !a.get().HasData(); })
				| std::views::transform([](auto& a) { return a.get().id; })
				| std::ranges::to<std::vector>();
			_pAssetMngr->LoadAssetData(logIds);
		}

		return chatInstanceAssets;
	}

	ChatCollection UserContentManager::GetAllChats() noexcept
	{
		auto chatInstanceAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance))
			| std::ranges::to<std::vector>();

		return CompileChatCollection(chatInstanceAssets);
	}

	ChatCollection UserContentManager::GetChatsWith(const fig::uuid& characterId) noexcept
	{
		auto chatInstanceAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance))
			| std::views::filter([&characterId](auto&& a) { return a.get().HasReferenceTo(characterId); })
			| std::ranges::to<std::vector>();

		return CompileChatCollection(chatInstanceAssets);
	}

	ChatCollection UserContentManager::CompileChatCollection(const fig::cref_vector<Asset>& assets) noexcept
	{
		auto chatInstanceIds = assets
			| std::views::transform([](auto&& a) { return a.get().id; })
			| std::ranges::to<std::unordered_set>();

		auto chatLogAssets = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Log))
			| std::views::filter([&](auto&& a) { return chatInstanceIds.contains(a.get().parent_id); })
			| std::ranges::to<std::vector>();

		ChatCollection chats;
		for (auto chatInstanceAssetRef : assets)
		{
			auto& chatInstanceAsset = chatInstanceAssetRef.get();
			if (auto try_instance = Get<ChatInstance>(chatInstanceAsset.id))
			{
				std::vector<UserContent<ChatLog>> logs;

				for (auto& chatLogAssetRef : chatLogAssets)
				{
					auto& chatLogAsset = chatLogAssetRef.get();
					if (chatLogAsset.parent_id != chatInstanceAsset.id)
						continue;

					if (auto try_log = Get<ChatLog>(chatLogAsset.id))
					{
						logs.push_back(UserContent<ChatLog> {
							.instance = std::cref(try_log.value()),
							.assetId = chatLogAsset.id,
							.createdAt = chatLogAsset.GetCreatedAt(),
							.updatedAt = chatLogAsset.GetUpdatedAt(),
						});
					}
				}

				if (not logs.empty())
				{
					std::ranges::sort(logs, std::ranges::greater(), [](auto& log) { return log.updatedAt; });

					chats.push_back({ 
						UserContent<ChatInstance> {
							.instance = std::cref(try_instance.value()),
							.assetId = chatInstanceAsset.id,
							.createdAt = chatInstanceAsset.GetCreatedAt(),
							.updatedAt = chatInstanceAsset.GetUpdatedAt(),
						}, 
						std::move(logs)
					});
				}
			}
		}
		return chats;
	}

	std::optional<fig::string> UserContentManager::GetCharacterName(const fig::uuid& characterId) const
	{
		if (auto try_character = GetCache<Character>().TryGet(characterId))
			return (*try_character).GetSpokenName();
		if (auto try_user = GetCache<UserPersona>().TryGet(characterId))
			return (*try_user).GetSpokenName();
		return std::nullopt;
	}

	fig::optional_cref<Asset> UserContentManager::FindLastChatLogWith(const fig::uuid& characterId) const
	{
		auto chatInstanceIds = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance))
			| std::views::filter([&](auto& a) { return a.get().HasReferenceTo(characterId) and not a.get().IsHidden(); })
			| std::views::transform([](auto& a) { return a.get().id; })
			| std::ranges::to<std::unordered_set>();

		auto chatLogs = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Log))
			| std::views::filter([&](auto& a) { return chatInstanceIds.contains(a.get().parent_id); })
			| std::views::transform([](auto& a) { return std::cref(a); })
			| std::ranges::to<std::vector>();

		if (not chatLogs.empty())
		{
			std::ranges::sort(chatLogs, std::ranges::greater(), [](auto& a) { return a.get().GetUpdatedAt(); });
			return chatLogs[0].get();
		}
		return nullref;
	}

	bool UserContentManager::DeleteAsset(const fig::uuid& assetId)
	{
		if (assetId.empty())
			return false;

		// Invalidate associated meta data
		auto associatedAssets = _pAssetMngr->FindAssociatedAssets(assetId);
		for (auto& id : associatedAssets)
			InvalidateMeta(id);
		InvalidateAsset(assetId);

		if (not _pAssetMngr->DeleteAsset(assetId))
			return false;
		return true;
	}

	size_t UserContentManager::DeleteAssets(std::span<fig::uuid> assetIds)
	{
		for (auto& assetId : assetIds)
		{
			auto associatedAssets = _pAssetMngr->FindAssociatedAssets(assetId);
			for (auto& id : associatedAssets)
				InvalidateMeta(id);
			InvalidateAsset(assetId);
		}

		return _pAssetMngr->DeleteAssets(assetIds);
	}

	size_t UserContentManager::DeleteCharacter(const fig::uuid& characterId)
	{
		std::vector<fig::uuid> removeAssetIds;
		if (auto characterAsset = _pAssetMngr->FindAsset(characterId, AssetType::Character))
		{
			removeAssetIds.push_back(characterId);
			
			// Find chats with character scenario
			if (auto scenarioAsset = _pAssetMngr->FindAssetOfType(AssetType::Scenario, characterId))
			{
				auto chats = _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Chat, ChatAssetType::Instance));
				for (auto chatRef : chats)
				{
					auto& chat = chatRef.get();
					if (auto chatInstance = Get<ChatInstance>(chat.id); chatInstance.has_value() and (*chatInstance).scenarioId == (*scenarioAsset).id)
						removeAssetIds.push_back(chat.id);
				}
			}
		}
		
		return DeleteAssets(removeAssetIds);
	}

	bool UserContentManager::DuplicateAsset(const fig::uuid& assetId)
	{
		if (auto count = _pAssetMngr->DuplicateAsset(assetId); count.has_value() and (*count))
			return true;
		return false;
	}

	fig::cref_vector<Asset> UserContentManager::GetCharacters() const noexcept
	{ 
		return _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Character));
	}

	fig::cref_vector<Asset> UserContentManager::GetScenarios() const noexcept
	{ 
		return _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::Scenario))
			| std::views::filter([](auto&& s) { return s.get().parent_id.empty(); })
			| std::ranges::to<std::vector>();
	}

	fig::cref_vector<Asset> UserContentManager::GetWorlds() const noexcept
	{ 
		return _pAssetMngr->FindAssetsOfType(make_asset_type(AssetType::World));
	}

	fig::uuid UserContentManager::CreateVoiceReference(const fig::uuid& characterId, const fig::data::VoiceSettings& voiceSettings)
	{
		if (auto character = _pAssetMngr->FindAsset(characterId, make_asset_type(AssetType::Character)); not character.has_value())
			return {}; // Not found

		if (voiceSettings.voicePrint.audioData.empty())
			return {}; // No data

		// Delete existing voice
		if (auto existingVoice = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Audio, AudioAssetType::VoiceSettings), characterId))
			DeleteAsset(existingVoice.value().id);

		fig::bytes voiceSettingsData;
		voiceSettings.SaveToXml(voiceSettingsData);
		auto& voiceSettingsAsset = _pAssetMngr->CreateAsset(make_asset_type(AssetType::Audio, AudioAssetType::VoiceSettings, DataFormat::TextXml), voiceSettingsData, characterId);

		return voiceSettingsAsset.id;
	}

	fig::optional_cref<VoiceSettings> UserContentManager::GetVoiceForCharacter(const fig::uuid& characterId) noexcept
	{
		if (auto try_asset = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Audio, AudioAssetType::VoiceSettings), characterId))
		{
			return Get<fig::data::VoiceSettings>((*try_asset).id);
		}
		return std::nullopt;
	}

	bool UserContentManager::UpdateAsset(const fig::uuid& assetId, fig::bytes&& data)
	{
		if (_pAssetMngr->UpdateAsset(assetId, data))
		{
			InvalidateAsset(assetId);
			return true;
		}
		return false;
	}

	fig::optional_cref<Asset> UserContentManager::ReplaceCoverImage(const fig::uuid& parentId, const fig::uuid& imageAssetId)
	{
		if (auto originalAsset = _pAssetMngr->FindAsset(imageAssetId, make_asset_type(AssetType::Image)))
		{
			// Find prior cover asset
			fig::uuid previousCoverId;
			if (auto try_cover = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Image, ImageAssetType::CoverImage), parentId))
				previousCoverId = (*try_cover).id;

			if (auto try_surface = Get<fig::sdl::Surface>(imageAssetId))
			{
				if (auto cover = CreateCoverImage(*try_surface, false); not cover.empty())
				{
					// Create new cover asset
					auto& coverAsset = _pAssetMngr->CreateBitmapAsset(ImageAssetType::CoverImage, cover, parentId);

					_pAssetMngr->ModifyAsset(coverAsset, [&imageAssetId](auto&& asset) {
						asset.SetMeta(MetaTag::ReferenceToOriginal, imageAssetId);
					});

					// Delete previous cover asset
					if (not previousCoverId.empty())
						DeleteAsset(previousCoverId);
					
					return coverAsset;
				}
			}
		}

		// Not found
		return std::nullopt;
	}

	fig::optional_cref<Asset> UserContentManager::ReplaceSmallPortrait(const fig::uuid& characterId, const fig::sdl::Surface& image)
	{
		// Find prior small portrait
		fig::uuid previousSmallPortrait;
		if (auto try_cover = _pAssetMngr->FindAssetOfType(make_asset_type(AssetType::Image, ImageAssetType::SmallPortrait), characterId))
			previousSmallPortrait = (*try_cover).id;

		// Delete previous asset
		if (not previousSmallPortrait.empty())
			DeleteAsset(previousSmallPortrait);

		if (not image.empty())
		{
			// Create new small portrait asset
			return _pAssetMngr->CreateBitmapAsset(ImageAssetType::SmallPortrait, image, characterId);
		}
		return std::nullopt;
	}

	fig::uuid UserContentManager::CreateLargePortrait(const fig::uuid& characterId, DataFormat format, fig::byte_span imageData)
	{
		auto& asset = _pAssetMngr->CreateAsset(make_asset_type(AssetType::Image, ImageAssetType::LargePortrait, format), imageData, characterId);
		
		// Create thumbnail
		if (auto image = LoadImageFromMemory(imageData))
		{
			if (auto thumbnailImage = CreateThumbnail(image.value(), Constants::Data::PortraitThumbnailWidth, Constants::Data::PortraitThumbnailHeight))
				_pAssetMngr->CreateBitmapAsset(ImageAssetType::Thumbnail, thumbnailImage, asset.id);
		}
		return asset.id;
	}

	fig::uuid UserContentManager::CreateBackground(const fig::uuid& characterId, DataFormat format, fig::byte_span imageData)
	{
		auto& asset = _pAssetMngr->CreateAsset(make_asset_type(AssetType::Image, ImageAssetType::Background, format), imageData, characterId);
		
		// Create thumbnail
		if (auto image = LoadImageFromMemory(imageData))
		{
			if (auto thumbnailImage = CreateThumbnail(image.value(), Constants::Data::LandscapeThumbnailWidth, Constants::Data::LandscapeThumbnailHeight))
				_pAssetMngr->CreateBitmapAsset(ImageAssetType::Thumbnail, thumbnailImage, asset.id);
		}
		return asset.id;
	}

	fig::uuid UserContentManager::CreateCharacterStory(const fig::uuid& characterId)
	{
		// Create new scenario
		auto scenario = fig::data::Scenario {};
		scenario.roles.push_back(fig::data::Scenario::RoleSlot {
			.label = "Character",
			.flags = { fig::data::Scenario::RoleSlot::Flag::Required },
		});
		scenario.roles.push_back(fig::data::Scenario::RoleSlot {
			.label = "User",
			.flags = { fig::data::Scenario::RoleSlot::Flag::Required, fig::data::Scenario::RoleSlot::Flag::User },
		});
		
		if (auto try_character = Global::GetUserContent().Get<fig::data::Character>(characterId))
		{
			auto& character = *try_character;
			scenario.roles[0].label = character.GetSpokenName();
			scenario.creator = character.creator;
			scenario.version = character.version;
		}
		else
			return {}; // Error

		fig::bytes data;
		scenario.SaveToXml(data);

		auto& asset = Global::GetUserContent().GetAssets().CreateTemporaryAsset(make_asset_type(AssetType::Scenario), data, characterId);
		return asset.id;
	}

	void UserContentManager::AssignOrder(const std::vector<fig::uuid>& assetIds)
	{
		_pAssetMngr->ModifyAssets(assetIds, [](const fig::ref_vector<Asset>& assets) {
			int32_t i = 0;
			for (auto& asset : assets)
			{
				asset.get().GetUserSettings().order = i++;
				asset.get().InvalidateUserSettings();
			}
		});
	}

	std::optional<FolderDescriptor> UserContentManager::GetFolder(const fig::uuid& folderId) noexcept
	{
		RefreshFolders();
		
		if (auto itFind = _folders.find(folderId); itFind != _folders.cend())
			return itFind->second;
		return std::nullopt;
	}

	std::vector<FolderDescriptor> UserContentManager::GetFolders(AssetFolderType folderType) noexcept
	{
		RefreshFolders();

		return _folders
			| std::views::values
			| std::views::filter([folderType](auto&& f) {
				if (folderType != AssetFolderType::Undefined)
					return f.folderType == folderType;
				return f.folderType != AssetFolderType::Undefined;
			})
			| std::ranges::to<std::vector>();
	}

	std::vector<FolderDescriptor> UserContentManager::GetSubFolders(const fig::uuid& folderId, AssetFolderType folderType) noexcept
	{
		RefreshFolders();

		auto subfolders = _folders
			| std::views::values
			| std::views::filter([folderId, folderType](auto&& f) { 
				if (folderType != AssetFolderType::Undefined and f.folderType != folderType)
					return false;
				return f.parentId == folderId;
			})
			| std::ranges::to<std::vector>();

		std::ranges::sort(subfolders, std::ranges::less(), [](auto&& f) { return f.name; });
		return subfolders;
	}

	bool UserContentManager::MoveAssetToFolder(const fig::uuid& assetId, const fig::uuid& folderId)
	{
		return _pAssetMngr->MoveAssetToFolder(assetId, folderId);
	}

	std::optional<FolderDescriptor> UserContentManager::CreateFolder(fig::string_view name, AssetFolderType folderType, const fig::uuid& parentFolderId) noexcept
	{
		name = trim(name);
		if (empty_or_whitespace(name))
			return std::nullopt;

		if (auto folder = _pAssetMngr->CreateFolder(name, folderType, parentFolderId))
		{
			InvalidateFolders();

			return FolderDescriptor {
				.id = (*folder).id,
				.parentId = (*folder).parent_id,
				.name = (*folder).decrypted_name,
				.folderType = (*folder).folderType,
				.createdAt = (*folder).createdAt,
				.updatedAt = (*folder).updatedAt,
			};
		}
		return std::nullopt;
	}

	bool UserContentManager::RenameFolder(const fig::uuid& folderId, fig::string_view newName) noexcept
	{
		if (_pAssetMngr->RenameFolder(folderId, newName))
		{
			InvalidateFolders();
			return true;
		}
		return false;
	}

	bool UserContentManager::DeleteFolder(const fig::uuid& folderId) noexcept
	{
		if (_pAssetMngr->DeleteFolder(folderId))
		{
			InvalidateFolders();
			return true;
		}
		return false;
	}

	void UserContentManager::InvalidateFolders() noexcept
	{
		_bInvalidatedFolders = true;
	}

	void UserContentManager::DetectBrokenAssets()
	{
		if constexpr (Debugging)
		{
			std::unordered_set<fig::uuid> removeAssetIds;
			auto assets = _pAssetMngr->GetAllAssets();

			// Remove orphans (there should be none)
			auto assetIds = assets
				| std::views::transform([](auto&& ref) { return ref.get().id; })
				| std::ranges::to<std::unordered_set>();

			for (auto& assetRef : assets)
			{
				auto& asset = assetRef.get();
				if (asset.parent_id.empty())
					continue;

				if (not assetIds.contains(asset.parent_id))
					removeAssetIds.insert(asset.id);
			}

			// Removed empty chat instances (there should be none)
			auto validChatIds = assets
				| std::views::filter([](auto&& ref) { return ref.get().type.IsOfType(AssetType::Chat, ChatAssetType::Log); })
				| std::views::transform([](auto&& ref) { return ref.get().parent_id; })
				| std::ranges::to<std::unordered_set>();

			auto brokenChatInstanceIds = assets
				| std::views::filter([validChatIds](auto&& ref) {
				auto& a = ref.get();
				return a.type.IsOfType(AssetType::Chat, ChatAssetType::Instance)
					and not validChatIds.contains(a.id);
				})
				| std::views::transform([](auto&& ref) { return ref.get().id; })
				| std::ranges::to<std::vector>();

			removeAssetIds.insert_range(brokenChatInstanceIds);

			// Remove invalid scenarios (there should be none)
			auto invalidScenarioIds = assets
				| std::views::filter([this](auto&& ref) { return ref.get().type.IsOfType(AssetType::Scenario) and not Get<fig::data::Scenario>(ref.get().id).has_value(); })
				| std::views::transform([](auto&& ref) { return ref.get().id; })
				| std::ranges::to<std::unordered_set>();

			removeAssetIds.insert_range(invalidScenarioIds);

			auto removeList = removeAssetIds | std::ranges::to<std::vector>();
			if (auto removed = _pAssetMngr->DeleteAssets(removeList))
			{
				LogLn(std::format("Removed {} broken assets.", removed));
			}
		}
	}

	void UserContentManager::RefreshFolders()
	{
		if (_bInvalidatedFolders)
		{
			_folders.clear();
			for (auto& f : _pAssetMngr->GetFolders())
			{
				auto& folder = f.get();
				_folders[folder.id] = FolderDescriptor {
					.id = folder.id,
					.parentId = folder.parent_id,
					.name = folder.decrypted_name,
					.folderType = folder.folderType,
					.createdAt = folder.createdAt,
					.updatedAt = folder.updatedAt,
				};
			}
			_bInvalidatedFolders = false;
		}
	}

	std::expected<fig::timestamp, FileError> UserContentManager::GetCreatedAt(const fig::uuid& assetId) const noexcept
	{
		if (auto try_asset = _pAssetMngr->FindAsset(assetId))
			return (*try_asset).GetCreatedAt();
		return std::unexpected(FileError::NotFound);
	}

	std::expected<fig::timestamp, FileError> UserContentManager::GetUpdatedAt(const fig::uuid& assetId) const noexcept
	{
		if (auto try_asset = _pAssetMngr->FindAsset(assetId))
			return (*try_asset).GetUpdatedAt();
		return std::unexpected(FileError::NotFound);
	}

	void UserContentManager::InvalidateChatCount(const fig::uuid& assetId)
	{
		auto associatedAssets = _pAssetMngr->FindAssociatedAssets(assetId);
		for (auto& id : associatedAssets)
			_chatCounts.erase(id);
	}
}