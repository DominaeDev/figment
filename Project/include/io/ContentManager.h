#pragma once

#include "data/ContentMetaData.h"
#include "io/AssetUserSettings.h"
#include "data/ModelSettings.h"
#include "io/AssetCache.h"
#include "io/XmlData.h"

namespace fig::data
{
	struct ChatInstance;
	class ChatLog;
	struct VoiceSettings;
	class Scenario;
	class World;
}

namespace fig::chat
{
	class ChatStaging;
}

namespace fig::io
{
	class AssetManager;

	template <typename T>
	concept IsXmlContent = requires (const T& v, fig::bytes& data)
	{
		{ v.SaveToXml(data) } -> std::same_as<void>;
	};

	template <typename T>
	struct UserContent
	{
		std::reference_wrapper<const T> instance;
		fig::uuid assetId;
		fig::timestamp createdAt;
		fig::timestamp updatedAt;
	};
	using ChatCollection = std::vector<std::pair<UserContent<fig::data::ChatInstance>, std::vector<UserContent<fig::data::ChatLog>>>>;

	struct FolderDescriptor
	{
		fig::uuid id;
		fig::uuid parentId;
		fig::string name;
		AssetFolderType folderType;
		fig::timestamp createdAt;
		fig::timestamp updatedAt;
	};

	class UserContentManager
	{
	public:
		UserContentManager(const fig::user::UserProfile& profile, const fig::auth::AuthKey& authKey);

		size_t ImportCharactersInDirectory(const fig::path& directory, size_t max_count = 0uz);
		fig::expected_ref<Asset, FileError> ImportCharacter(const fig::path& filename, const fig::uuid& folderId = {});
		fig::expected_ref<Asset, FileError> ImportScenario(const fig::path& filename);

		bool UpdateAsset(const fig::uuid& assetId, IsXmlContent auto const& assetData)
		{
			fig::bytes data;
			assetData.SaveToXml(data);
			if (data.empty())
				return false;
			return UpdateAsset(assetId, std::move(data));
		}
		bool UpdateAsset(const fig::uuid& assetId, fig::bytes&& data);

		bool LoadXmlAsset(const fig::uuid& assetId, IsXmlContent auto& assetData)
		{
			if (auto try_asset = _pAssetMngr->LoadAsset(assetId))
				return assetData.LoadFromXml((*try_asset).data) == FileError::NoError;
			return false;
		}

		bool DeleteAsset(const fig::uuid& assetId);
		size_t DeleteAssets(std::span<fig::uuid> assetIds);
		size_t DeleteCharacter(const fig::uuid& assetId);
		bool DuplicateAsset(const fig::uuid& assetId);

		fig::cref_vector<Asset> GetCharacters() const noexcept;
		fig::cref_vector<Asset> GetScenarios() const noexcept;
		fig::cref_vector<Asset> GetWorlds() const noexcept;
		ChatCollection GetAllChats() noexcept;
		ChatCollection GetChatsWith(const fig::uuid& characterId) noexcept;
		size_t GetChatCount(const fig::uuid& assetId);

		std::optional<fig::data::ModelSettings> GetActiveModelSettings() const noexcept;
		std::optional<fig::string> GetCharacterName(const fig::uuid& characterId) const;
		fig::optional_ref<ContentMetaData> GetMetaData(const fig::uuid& assetId) noexcept;
		AssetUserSettings GetUserSettings(const fig::uuid& assetId) const noexcept;
		
		fig::optional_cref<Asset> GetLargePortraitForCharacter(const fig::uuid& characterId, size_t index = 0uz) const;
		fig::expected_ref<fig::sdl::Texture, FileError> GetSmallPortraitForCharacter(const fig::uuid& characterId, fig::texture_ptr pMask, fig::renderer_ptr pRenderer) noexcept;
		fig::optional_cref<Asset> FindLastChatLogWith(const fig::uuid& characterId) const;
		fig::optional_cref<fig::data::VoiceSettings> GetVoiceForCharacter(const fig::uuid& characterId) noexcept;
		fig::optional_cref<Asset> GetBackgroundForCharacter(const fig::uuid& characterId, size_t index = 0uz) const;
		std::optional<UserContent<fig::data::Scenario>> GetCharacterScenario(const fig::uuid& characterId);
		std::optional<UserContent<fig::data::World>> GetDefaultWorld();
		std::optional<UserContent<fig::data::UserPersona>> GetDefaultUserPersona();
		std::optional<std::pair<AssetRef, AssetRef>> GetChat(const fig::uuid& chatInstanceId) const; // <instance, log>

		bool MarkImported(const fig::uuid& assetId, bool value = true);
		bool MarkFavorite(const fig::uuid& assetId, bool value = true);
		bool MarkHidden(const fig::uuid& assetId, bool value = true);
		bool MarkDefault(const fig::uuid& assetId, bool value = true);
		bool SetBorder(const fig::uuid& assetId, CardBorderStyle borderStyle);

		AssetManager& GetAssets();
		std::expected<fig::timestamp, FileError> GetCreatedAt(const fig::uuid& assetId) const noexcept;
		std::expected<fig::timestamp, FileError> GetUpdatedAt(const fig::uuid& assetId) const noexcept;

		template <typename T>
		fig::optional_cref<T> Get(const fig::uuid& assetId) noexcept
		{
			return GetCache<T>().Get(assetId);
		}

		fig::expected_cref<fig::sdl::Texture, FileError> GetTexture(const fig::uuid& assetId, fig::renderer_ptr pRenderer) noexcept;

		template <typename T>
		void InvalidateCache(const fig::uuid& assetId) noexcept
		{
			GetCache<T>().Erase(assetId);
		}

		void InvalidateAsset(const fig::uuid& assetId) noexcept
		{
			InvalidateMeta(assetId);
			InvalidateCache(assetId);
		}

		void InvalidateCache(const fig::uuid& assetId) noexcept;

		void InvalidateMeta(const fig::uuid& assetId) noexcept
		{
			_metaData.erase(assetId);
			_chatCounts.erase(assetId);
		}

		void InvalidateChatCount(const fig::uuid& assetId);

		template <typename T>
		requires std::copyable<T>
		void Cache(const fig::uuid& assetId, const T& value)
		{
			GetCache<T>().Insert(assetId, value);
		}

		template <typename T>
		void Cache(const fig::uuid& assetId, T&& value)
		{
			GetCache<T>().Insert(assetId, std::move(value));
		}

		std::pair<fig::uuid, fig::uuid> CreateChat(const fig::chat::ChatStaging& staging);
		fig::uuid CreateVoiceReference(const fig::uuid& characterId, const fig::data::VoiceSettings& voiceSettings);
		fig::optional_cref<Asset> ReplaceSmallPortrait(const fig::uuid& characterId, const fig::sdl::Surface& image);
		fig::optional_cref<Asset> ReplaceCoverImage(const fig::uuid& parentId, const fig::uuid& imageAssetId);
		
		fig::uuid CreateLargePortrait(const fig::uuid& characterId, DataFormat format, fig::byte_span imageData);
		fig::uuid CreateBackground(const fig::uuid& characterId, DataFormat format, fig::byte_span imageData);
		fig::uuid CreateCharacterStory(const fig::uuid& characterId);
		
		void AssignOrder(const std::vector<fig::uuid>& assetIds);

		std::optional<FolderDescriptor> GetFolder(const fig::uuid& folderId) noexcept;
		[[nodiscard]] std::vector<FolderDescriptor> GetFolders(AssetFolderType folderType = AssetFolderType::Undefined) noexcept;
		[[nodiscard]] std::vector<FolderDescriptor> GetSubFolders(const fig::uuid& folderId, AssetFolderType folderType = AssetFolderType::Undefined) noexcept;
		bool MoveAssetToFolder(const fig::uuid& assetId, const fig::uuid& folderId);
		std::optional<FolderDescriptor> CreateFolder(fig::string_view name, AssetFolderType folderType, const fig::uuid& parentFolderId = {}) noexcept;
		bool RenameFolder(const fig::uuid& folderId, fig::string_view newName) noexcept;
		bool DeleteFolder(const fig::uuid& folderId) noexcept;
		void InvalidateFolders() noexcept;

	protected:
		void Preload();
		void DetectBrokenAssets();

		template <typename T>
		AssetCacheBase<T>& GetCache()
		{
			auto& entry = _caches[AssetTypeOf<T>];
			return static_cast<AssetCacheBase<T>&>(*entry);
		}

		template <typename T>
		const AssetCacheBase<T>& GetCache() const
		{
			auto& entry = _caches.at(AssetTypeOf<T>);
			return static_cast<const AssetCacheBase<T>&>(*entry);
		}

		template <typename T, fixed_string LOG>
		void InitCache() noexcept
		{
			_caches[AssetTypeOf<T>] = std::make_unique<AssetCache<T, LOG>>(_pAssetMngr.get());
		}

		fig::cref_vector<Asset> GetChatInstances(bool bLoad) const noexcept;
		ChatCollection CompileChatCollection(const fig::cref_vector<Asset>& assets) noexcept;

		fig::observer_ptr<fig::sdl::Texture> GetCachedTexture(fig::renderer_ptr pRenderer, const fig::uuid& assetId, fig::texture_ptr pMask = nullptr);
		void RefreshChatCounts();

		void RefreshFolders();

	private:
		std::unique_ptr<fig::io::AssetManager> _pAssetMngr;
		std::unordered_map<AssetTypeDefinition, std::unique_ptr<IAssetCache>> _caches;
		std::map<fig::uuid, ContentMetaData> _metaData;
		std::map<fig::uuid, size_t> _chatCounts;
		std::map<fig::uuid, FolderDescriptor> _folders;
		bool _bInvalidatedFolders { true };
		
		std::map<fig::renderer_ptr, std::map<fig::uuid, std::map<fig::texture_ptr, fig::sdl::Texture>>> _cachedTextures; // <renderer, <assetId, <mask (static), texture>>>

		template <AssetUserSettings::Flag E>
		bool MarkFlag(const fig::uuid& assetId, bool value);
	};
}
