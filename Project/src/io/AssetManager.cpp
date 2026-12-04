#include <pch.h>
#include <execution>
#include "io/AssetManager.h"
#include "user/UserManager.h"
#include "app/AppState.h"
#include "data/Character.h"
#include "data/Scenario.h"
#include "user/UserProfile.h"
#include "io/Xml.h"
#include "io/AssetFileWriter.h"
#include "io/AssetFileReader.h"
#include "io/FileUtility.h"
#include "io/CardImporter.h"
#include "gui/AppResources.h"
#include <cassert>

using namespace fig::gui;
using namespace fig::data;

namespace fig::io
{
	constexpr auto AutosaveInterval = std::chrono::seconds(120);

	AssetManager::AssetManager(const fig::user::UserProfile& profile, const fig::auth::AuthKey& authKey, int32_t worker_threads)
	{
		_profileAuthKey = authKey;
		_profileID = profile.id;
		_profilePath = profile.GetPath();

		LoadIndexDatabase();

		_workers.reserve(worker_threads);
		for (int i = 0; i < worker_threads; ++i)
			_workers.emplace_back([this](std::stop_token stop) { __Worker(stop); });

		_autosave_worker = std::jthread(std::bind_front(&AssetManager::__Autosave, this), AutosaveInterval);
	}

	AssetManager::~AssetManager()
	{
		Shutdown();
	}

	void AssetManager::Shutdown()
	{
		// Cancel all worker threads
		{	std::scoped_lock lock(_pending_mutex);
			while (!_pending.empty())
			{
				PendingRequest request = std::move(const_cast<PendingRequest&>(_pending.top()));
				_pending.pop();
//				request.promise->set_value(std::unexpected(AsyncLoadError::Canceled));
			}
		}

		for (auto& worker : _workers)
			worker.request_stop();
		_pending_cv.notify_all();
		_workers.clear();

		// Stop auto save
		_autosave_worker.request_stop();
		_autosave_cv.notify_all();
		_autosave_worker = {}; // join

		SaveModifiedAssets();
	}

	void AssetManager::SaveNow()
	{
		SaveModifiedAssets();
	}

	const Asset& AssetManager::CreateAsset(AssetTypeDefinition type, const fig::uuid& parentId, const fig::uuid& folderId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return CreateAsset_NoLock(type, parentId, folderId);
	}

	const Asset& AssetManager::CreateAsset(AssetTypeDefinition type, fig::bytes&& data, const fig::uuid& parentId, const fig::uuid& folderId, bool bChecksum) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return CreateAsset_NoLock(type, std::move(data), parentId, folderId, bChecksum);
	}

	const Asset& AssetManager::CreateAsset(AssetTypeDefinition type, fig::byte_span data, const fig::uuid& parentId, const fig::uuid& folderId, bool bChecksum) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return CreateAsset_NoLock(type, data, parentId, folderId, bChecksum);
	}

	const Asset& AssetManager::CreateBitmapAsset(ImageAssetType subtype, const fig::sdl::Surface& surface, const fig::uuid& parentId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		return CreateBitmapAsset_NoLock(subtype, surface, parentId);
	}

	const Asset& AssetManager::CreateTemporaryAsset(AssetTypeDefinition type, const fig::uuid& parentId, const fig::uuid& folderId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		auto& asset = CreateAsset_NoLock(type, parentId, folderId);
		asset.sync_state.file_sync = AssetSyncState::Status::Temporary;
		asset.sync_state.db_sync = AssetSyncState::Status::Temporary;
		return asset;
	}

	const Asset& AssetManager::CreateTemporaryAsset(AssetTypeDefinition type, fig::byte_span data, const fig::uuid& parentId, const fig::uuid& folderId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		auto& asset = CreateAsset_NoLock(type, data, parentId, folderId, false);
		asset.sync_state.file_sync = AssetSyncState::Status::Temporary;
		asset.sync_state.db_sync = AssetSyncState::Status::Temporary;
		return asset;
	}

	bool AssetManager::UpdateAsset(const fig::uuid& assetId, fig::bytes&& data, bool bChecksum) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return UpdateAsset_NoLock(assetId, std::move(data), bChecksum);
	}

	bool AssetManager::UpdateAsset(const fig::uuid& assetId, fig::byte_span data, bool bChecksum) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return UpdateAsset_NoLock(assetId, data, bChecksum);
	}

	std::expected<size_t, FileError> AssetManager::DuplicateAsset(const fig::uuid& assetId)
	{
		std::scoped_lock lock { _assetsMutex };

		std::unordered_map<fig::uuid, fig::uuid> mappedCopies;
		if (auto result = DuplicateAsset_NoLock(assetId, {}, mappedCopies))
		{
			if constexpr (Debugging)
			{
				for (auto& pair : mappedCopies)
					LogLn(std::format("Duplicated asset {} -> {}", (fig::string)pair.first, (fig::string)pair.second));
			}
			return (*result).size();
		}
		else
			return std::unexpected(result.error());
	}

	Asset& AssetManager::CreateAsset_NoLock(AssetTypeDefinition type, const fig::uuid& parentId, const fig::uuid& folderId) noexcept
	{
		fig::uuid id = GenerateUUID();
		auto& asset = _assets[id] = Asset {};
		asset.id = id;
		asset.parent_id = parentId;
		asset.folder_id = folderId;
		asset.type = type;
		asset.sync_state.file_sync = AssetSyncState::Status::Modified;
		asset.sync_state.db_sync = AssetSyncState::Status::Modified;
		asset.sync_state.has_meta = true;

		auto now = fig::now();
		asset.SetMeta(MetaTag::CreatedAt, now);
		asset.SetMeta(MetaTag::UpdatedAt, now);
		return asset;
	}

	Asset& AssetManager::CreateAsset_NoLock(AssetTypeDefinition type, fig::bytes&& data, const fig::uuid& parentId, const fig::uuid& folderId, bool bChecksum) noexcept
	{
		fig::uuid id = GenerateUUID();
		auto& asset = _assets[id] = Asset {};
		asset.id = id;
		asset.parent_id = parentId;
		asset.folder_id = folderId;
		asset.type = type;
		asset.data = std::move(data); // Move data
		asset.sync_state.file_sync = AssetSyncState::Status::Modified;
		asset.sync_state.db_sync = AssetSyncState::Status::Modified;
		asset.sync_state.has_meta = true;
		asset.sync_state.has_data = not asset.data.empty();
		auto now = fig::now();
		asset.SetMeta(MetaTag::CreatedAt, now);
		asset.SetMeta(MetaTag::UpdatedAt, now);

		if (bChecksum)
			asset.CalculateChecksum();
		return asset;
	}

	Asset& AssetManager::CreateAsset_NoLock(AssetTypeDefinition type, fig::byte_span data, const fig::uuid& parentId, const fig::uuid& folderId, bool bChecksum) noexcept
	{
		fig::uuid id = GenerateUUID();
		auto& asset = _assets[id] = Asset {};
		asset.id = id;
		asset.parent_id = parentId;
		asset.folder_id = folderId;
		asset.type = type;
		asset.sync_state.file_sync = AssetSyncState::Status::Modified;
		asset.sync_state.db_sync = AssetSyncState::Status::Modified;
		asset.sync_state.has_meta = true;
		asset.sync_state.has_data = not data.empty();

		auto now = fig::now();
		asset.SetMeta(MetaTag::CreatedAt, now);
		asset.SetMeta(MetaTag::UpdatedAt, now);

		// Copy data
		asset.data.resize(data.size());
		std::memcpy(asset.data.data(), data.data(), data.size());

		if (bChecksum)
			asset.CalculateChecksum();
		return asset;
	}

	Asset& AssetManager::CreateBitmapAsset_NoLock(ImageAssetType subtype, const fig::sdl::Surface& surface, const fig::uuid& parentId) noexcept
	{
		auto& asset = CreateAsset_NoLock(make_asset_type(AssetType::Image, subtype, DataFormat::ImageUncompressed), parentId, {});
		if (!surface.get())
			return asset; // Error

		asset.sync_state.has_meta = true;
		asset.sync_state.has_data = true;

		auto pSurface = surface.get();
		int32_t stride = pSurface->pitch / pSurface->w;
		assert(stride == 3 or stride == 4);

		ImageFormat format;
		switch (stride)
		{
		case 3:
			format = ImageFormat::RGB24;
			break;
		case 4:
			format = ImageFormat::RGBA32;
			break;
		default:
			format = ImageFormat::Undefined;
		}

		asset.SetMeta(MetaTag::ImageWidth, static_cast<uint16_t>(pSurface->w));
		asset.SetMeta(MetaTag::ImageHeight, static_cast<uint16_t>(pSurface->h));
		asset.SetMeta(MetaTag::ImageFormat, static_cast<uint8_t>(format));

		if (SDL_LockSurface(pSurface))
		{
			size_t data_length = toUZ(pSurface->h * pSurface->pitch);

			// Copy pixel data
			asset.data.resize(data_length);
			std::memcpy(asset.data.data(), (fig::byte*)pSurface->pixels, data_length);
			SDL_UnlockSurface(pSurface);
		}
		asset.CalculateChecksum();
		return asset;
	}

	bool AssetManager::UpdateAsset_NoLock(const fig::uuid& assetId, fig::bytes&& data, bool bChecksum) noexcept
	{
		if (auto itFind = _assets.find(assetId); itFind != _assets.end())
		{
			auto& asset = itFind->second;

			asset.sync_state.file_sync = AssetSyncState::Status::Modified;
			asset.sync_state.db_sync = AssetSyncState::Status::Modified;
			asset.sync_state.has_data = not data.empty();
			asset.data = std::move(data); // Move data
			asset.sync_state.error = AssetSyncState::Error::NoError;

			asset.SetMeta(MetaTag::UpdatedAt, fig::now());

			if (bChecksum)
				asset.CalculateChecksum();
			else
				asset.EraseMeta(MetaTag::Checksum);
			return true;
		}
		return false;
	}

	bool AssetManager::UpdateAsset_NoLock(const fig::uuid& assetId, fig::byte_span data, bool bChecksum) noexcept
	{
		if (auto itFind = _assets.find(assetId); itFind != _assets.end())
		{
			auto& asset = itFind->second;
			// Copy data
			asset.data.resize(data.size());
			std::memcpy(asset.data.data(), data.data(), data.size());

			asset.sync_state.file_sync = AssetSyncState::Status::Modified;
			asset.sync_state.db_sync = AssetSyncState::Status::Modified;
			asset.sync_state.has_data = not data.empty();
			asset.sync_state.error = AssetSyncState::Error::NoError;

			asset.SetMeta(MetaTag::UpdatedAt, fig::now());

			if (bChecksum)
				asset.CalculateChecksum();
			else
				asset.EraseMeta(MetaTag::Checksum);
			return true;
		}
		return false;
	}

	std::expected<fig::cref_vector<Asset>, FileError> AssetManager::DuplicateAsset_NoLock(const fig::uuid& assetId, const fig::uuid& parentId, std::unordered_map<fig::uuid, fig::uuid>& mappedCopies) noexcept
	{
		fig::cref_vector<Asset> createdAssets;
		if (auto itFind = _assets.find(assetId); itFind != std::end(_assets))
		{
			auto& asset = itFind->second;

			// Create duplicate of this
			auto& data = asset.data;
			if (not asset.HasData())
			{
				if (auto error = LoadAsset_NoLock(asset); not error)
				{
					// Load error
					return std::unexpected(error.error());
				}
			}

			auto& copy = CreateAsset_NoLock(asset.type, data, parentId, asset.folder_id, false);
			createdAssets.push_back(copy);
			mappedCopies[asset.id] = copy.id;

			// Free loaded data
			ReleaseAssetData_NoLock(asset);

			// Clone meta data
			copy.CloneMeta(asset);
			auto now = fig::now();
			copy.SetMeta(MetaTag::CreatedAt, now);
			copy.SetMeta(MetaTag::UpdatedAt, now);
			if (auto userSettings = asset.GetUserSettingsJson(); non_empty(userSettings))
			{
				copy.LoadUserSettingsFromJson(userSettings);
				copy.GetUserSettings().borderStyle = {};
				copy.GetUserSettings().flags.Unset({ AssetUserSettings::Flag::Default, AssetUserSettings::Flag::Favorite });
				copy.InvalidateUserSettings();
			}

			// Duplicate children
			for (auto& kvp : _assets | std::views::filter([id = asset.id](auto&& kvp) { return kvp.second.parent_id == id; }))
			{
				auto& child = kvp.second;
				if (auto result = DuplicateAsset_NoLock(child.id, copy.id, mappedCopies))
					createdAssets.append_range(*result);
				else
				{
					// Roll back
					auto removeIds = createdAssets | std::views::transform([](auto&& a) { return a.get().id; }) | std::ranges::to<std::vector>();
					DeleteAssets_NoLock(removeIds);
					return std::unexpected(result.error());
				}
			}
		}

		// Re-map references
		if (parentId.empty())
		{
			for (auto& assetRef : createdAssets)
			{
				const_cast<Asset&>(assetRef.get()).RemapMetaReferences(mappedCopies); // Not as naughty as it may appear
			}
		}

		return createdAssets;
	}

	fig::cref_vector<Asset> AssetManager::GetAllAssets() const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		return _assets
			| std::views::values
			| std::views::transform([](auto&& a) { return std::cref(a); })
			| std::ranges::to<std::vector>();
	}

	fig::optional_cref<Asset> AssetManager::FindAsset(const fig::uuid& id) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		return FindAsset_NoLock(id);
	}

	fig::optional_cref<Asset> AssetManager::FindAsset(const fig::uuid& id, AssetTypeDefinition assetType) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		return FindAsset_NoLock(id, assetType);
	}

	fig::optional_cref<Asset> AssetManager::FindAssetOfType(AssetTypeDefinition type, const fig::uuid& parentId) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		bool with_parent = !parentId.empty();

		auto itFind = std::find_if(_assets.begin(), _assets.end(),
			[&parentId, type, with_parent](auto& kvp) {
				return (not with_parent or kvp.second.parent_id == parentId)
					and kvp.second.type.IsOfType(type.GetType(), type.subtype);
			});

		if (itFind != _assets.cend())
			return make_optional_cref(itFind->second);
		return fig::nullref;
	}

	fig::cref_vector<Asset> AssetManager::FindAssetsOfType(AssetTypeDefinition type, const fig::uuid& parentId) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		bool with_parent = !parentId.empty();

		return _assets
			| std::views::filter([type, with_parent, &parentId](auto&& kvp) { return (kvp.second).type.IsOfType(type) and (not with_parent or kvp.second.parent_id == parentId); })
			| std::views::transform([](auto&& kvp) { return std::cref(kvp.second); })
			| std::ranges::to<std::vector>();
	}

	fig::optional_cref<Asset> AssetManager::FindAsset_NoLock(const fig::uuid& id) const noexcept
	{
		auto itFind = _assets.find(id);
		if (itFind != _assets.cend())
			return make_optional_cref(itFind->second);
		return fig::nullref;
	}

	fig::optional_cref<Asset> AssetManager::FindAsset_NoLock(const fig::uuid& id, AssetTypeDefinition assetType) const noexcept
	{
		auto itFind = _assets.find(id);
		if (itFind != _assets.cend() and (itFind->second).type.IsOfType(assetType, false))
			return make_optional_cref(itFind->second);
		return fig::nullref;
	}

	fig::cref_vector<Asset> AssetManager::FindChildrenOf(const fig::uuid& parentId) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		fig::cref_vector<Asset> children;
		for (auto& kvp : _assets)
		{
			if (kvp.second.parent_id == parentId)
				children.push_back(std::cref(kvp.second));
		}
		return children;
	}

	bool AssetManager::HasChildren(const fig::uuid& assetId) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		for (auto& kvp : _assets)
		{
			if (kvp.second.parent_id == assetId)
				return true;
		}
		return false;
	}

	constexpr int MaxAssetDepth = 8;

	int32_t AssetManager::GetAssetDepth_NoLock(const fig::uuid& id, std::unordered_map<fig::uuid, int32_t>& depthCache, int32_t depth) const noexcept
	{
		if (depth >= MaxAssetDepth)
		{
			Log("Asset parent chain exceeded max depth, possible cycle");
			return 0;
		}
		if (auto it = depthCache.find(id); it != depthCache.end())
			return it->second;
		auto it = _assets.find(id);
		if (it == _assets.end() or it->second.parent_id.empty())
			return depthCache[id] = 0;
		return depthCache[id] = 1 + GetAssetDepth_NoLock(it->second.parent_id, depthCache, depth + 1);
	}

	int32_t AssetManager::GetFolderDepth_NoLock(const fig::uuid& id, std::unordered_map<fig::uuid, int32_t>& depthCache, int32_t depth) const noexcept
	{
		if (depth >= 64)
		{
			Log("Folder parent chain exceeded max depth, possible cycle");
			return 0;
		}
		if (auto it = depthCache.find(id); it != depthCache.end())
			return it->second;
		auto it = _folders.find(id);
		if (it == _folders.end() or it->second.parent_id.empty())
			return depthCache[id] = 0;
		return depthCache[id] = 1 + GetFolderDepth_NoLock(it->second.parent_id, depthCache, depth + 1);
	}

	bool AssetManager::SaveModifiedAssets()
	{
		std::scoped_lock lock { _assetsMutex };
		
		bool bSaved = false;

		// Write files
		for (auto& kvp : _assets)
		{
			auto& asset = kvp.second;
			if (asset.sync_state.ShouldWriteToDisk())
			{
				assert(asset.sync_state.has_data and not asset.data.empty());
				WriteAssetToDisk(asset);
				bSaved = true;
			}
		}

		// Write folders
		auto changedFolders = _folders
			| std::views::filter([](auto& kvp) { return kvp.second.sync_state.ShouldWriteToDatabase(); })
			| std::views::transform([](auto& kvp) { return std::ref(kvp.second); })
			| std::ranges::to<std::vector>();
		
		if (not changedFolders.empty())
		{
			// Sort by ancestry
			std::unordered_map<fig::uuid, int> depthCache;
			std::ranges::stable_sort(changedFolders, [&](auto& a, auto& b) {
				return GetFolderDepth_NoLock(a.get().id, depthCache) < GetFolderDepth_NoLock(b.get().id, depthCache);
			});

			auto& db = GetDatabase();
			if (auto result = db.UpsertFolders(changedFolders))
			{
				for (auto& folderRef : changedFolders)
					folderRef.get().sync_state.db_sync = AssetSyncState::Status::Synchronized;

				LogLn(std::format("Wrote {} folder(s) to index database", result.value()));
			}
			else
			{
				LogLn("Error occurred when updating index database");
			}
		}

		// Write to index database
		auto changedAssets = _assets
			| std::views::filter([](auto& kvp) { return kvp.second.sync_state.ShouldWriteToDatabase(); })
			| std::views::transform([](auto& kvp) { return std::ref(kvp.second); })
			| std::ranges::to<std::vector>();

		if (not changedAssets.empty())
		{
			// Sort by ancestry
			std::unordered_map<fig::uuid, int> depthCache;
			std::ranges::stable_sort(changedAssets, [&](auto& a, auto& b) {
				return GetAssetDepth_NoLock(a.get().id, depthCache) < GetAssetDepth_NoLock(b.get().id, depthCache);
			});

			if constexpr (Debugging)
			{
				// Validate parents
				for (auto& asset : changedAssets)
				{
					if (auto& parentId = asset.get().parent_id; non_empty(parentId))
					{
						if (not _assets.contains(parentId))
						{
							LogLn(std::format("Orphaned asset detected: {} [{}]", (fig::string)asset.get().id, (fig::string)parentId));
							assert(false && "Orphaned asset");
						}
					}
				}
			}


			auto& db = GetDatabase();
			if (auto result = db.UpsertAssets(changedAssets))
			{
				for (auto& assetRef : changedAssets)
					assetRef.get().sync_state.db_sync = AssetSyncState::Status::Synchronized;

				LogLn(std::format("Wrote {} asset(s) to index database", result.value()));
			}
			else
			{
				LogLn("Error occurred when updating index database");
				assert(false && "Error occurred when updating index database");
			}
		}

		// Flush data in RAM
		size_t freed = 0uz;
		for (auto& kvp : _assets)
			freed += ReleaseAssetData_NoLock(kvp.second);
		if (freed > 0uz)
			LogLn(std::format("Freed {} bytes of memory.", freed));

		return bSaved;
	}

	size_t AssetManager::ReleaseAssetData_NoLock(Asset& asset) noexcept
	{
		if (asset.sync_state.has_data and asset.sync_state.file_sync == AssetSyncState::Status::Synchronized)
		{
			size_t size = asset.data.size();
			asset.data.clear();
			asset.sync_state.has_data = false;
			asset.sync_state.file_sync = AssetSyncState::Status::Indeterminate;
			return size;
		}
		return 0uz;
	}

	bool AssetManager::WriteAssetToDisk(Asset& asset)
	{
		auto file = asset.ToFile();
		AssetFileWriter writer(_profilePath, _profileAuthKey);
		if (auto error = writer.WriteFile(file); error == FileError::NoError)
		{
			asset.sync_state.file_sync = AssetSyncState::Status::Synchronized;
			LogLn(std::format("Wrote {} to disk ({} bytes)", (fig::string)asset.id, file.data_length));
			return true;
		}
		return false;
	}

	size_t AssetManager::LoadIndexDatabase() noexcept
	{
		DEBUG_MEASURE_BEGIN("Load index database");
		auto& db = GetDatabase();

		// Fetch folders
		if (auto folders = db.FetchFolders(); folders.has_value())
		{
			std::scoped_lock lock { _assetsMutex };
			_folders = std::move(folders.value());

			for (auto& kvp : _folders)
			{
				if (auto decrypted = kvp.second.encrypted_name.Decrypt(_profileAuthKey))
					kvp.second.decrypted_name = decrypted.value();
			}
		}

		// Fetch assets
		if (auto assets = db.FetchAssets(); assets.has_value())
		{
			std::scoped_lock lock { _assetsMutex };
			_assets = std::move(assets.value());
		}
		DEBUG_MEASURE_END();
		return _assets.size();
	}

	bool AssetManager::LoadMetaData(AssetType assetType) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		// Read meta data of all asset files (in parallel)
		DEBUG_MEASURE_BEGIN(std::format("Load meta data (0x{:02X})", (int32_t)assetType));
		std::vector<Asset*> meta_assets = _assets
			| std::views::filter([assetType](auto& kvp) { return kvp.second.IsOfType(assetType); })
			| std::views::values
			| std::views::transform([](auto&& a) { return &a; })
			| std::ranges::to<std::vector>();

		std::for_each(std::execution::par_unseq,
			meta_assets.begin(), meta_assets.end(),
			[&](Asset* pAsset) {
				auto discard = LoadAssetMeta_NoLock(*pAsset);
			});
		DEBUG_MEASURE_END();

		// Purge missing assets from index
		auto missingAssets = _assets
			| std::views::filter([](auto& kvp) { return kvp.second.sync_state.error == AssetSyncState::Error::Missing; })
			| std::views::keys
			| std::ranges::to<std::vector>();

		if (not missingAssets.empty())
		{
			DEBUG_MEASURE_BEGIN("Remove missing assets");
			for (auto& id : missingAssets)
			{
				_assets.erase(id);
				_pAssetDB->DeleteAsset(id);
				LogLn(std::format("Removed missing asset {}", (fig::string)id));
			}
			DEBUG_MEASURE_END();
		}
		return true;
	}

	bool AssetManager::LoadAssetData() noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		DEBUG_MEASURE_BEGIN("LoadAssets (Full)");
		std::vector<Asset*> assets = _assets
			| std::views::filter([](auto& kvp) { 
				return kvp.second.type.IsOfType(AssetType::Character) 
					|| kvp.second.type.IsOfType(AssetType::Scenario) 
					|| kvp.second.type.IsOfType(AssetType::Chat, ChatAssetType::Instance); })
			| std::views::values
			| std::views::transform([](auto&& a) { return &a; })
			| std::ranges::to<std::vector>();

		std::for_each(std::execution::par_unseq,
			assets.begin(), assets.end(),
			[&](Asset* pAsset) {
			auto discard = LoadAsset_NoLock(*pAsset);
		});
		DEBUG_MEASURE_END();
		return true;
	}

	void AssetManager::LoadAssetData(const std::vector<fig::uuid>& assetIds) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		std::vector<Asset*> assets = assetIds
			| std::views::transform([&](auto&& id) { return &_assets.at(id); })
			| std::ranges::to<std::vector>();

		std::for_each(std::execution::par_unseq,
			assets.begin(), assets.end(),
			[&](Asset* pAsset) {
			auto discard = LoadAsset_NoLock(*pAsset);
		});
	}

	void AssetManager::LoadAssetData(const fig::ref_vector<Asset>& assets) noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		std::for_each(std::execution::par_unseq,
			assets.cbegin(), assets.cend(),
			[&](auto&& asset) {
			auto discard = LoadAsset_NoLock(asset.get());
		});
	}

	FileError AssetManager::LoadAsset(const Asset& asset) noexcept
	{
		if (const auto result = LoadAsset(asset.id); result.has_value())
			return FileError::NoError;
		else
			return result.error();
	}

	fig::expected_cref<Asset, FileError> AssetManager::LoadAsset(const fig::uuid& id) noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		auto itFind = _assets.find(id);
		if (itFind == _assets.cend())
			return std::unexpected(FileError::NotFound);

		Asset& asset = itFind->second;
		if (asset.sync_state.has_data)
			return asset;

		return LoadAsset_NoLock(asset);
	}

	fig::expected_ref<Asset, FileError> AssetManager::LoadAsset_NoLock(Asset& asset) noexcept
	{
		if (asset.sync_state.has_data)
			return asset;

		if (asset.sync_state.error != AssetSyncState::Error::NoError)
			return std::unexpected(FileError::ReadError);

		AssetFileReader reader(_profilePath, _profileAuthKey);
		if (auto file = reader.ReadFile(asset.GetFileName()))
		{
			if (file.value().data.empty())
			{
				asset.sync_state.error = AssetSyncState::Error::Invalid;
				return std::unexpected(FileError::ReadError);
			}

			asset.FromFile(std::move(file.value()));
			asset.sync_state.file_sync = AssetSyncState::Status::Synchronized;
			asset.sync_state.has_meta = true;
			asset.sync_state.has_data = not asset.data.empty();
			return asset;
		}
		else if (file.error() == FileError::NotFound)
		{
			asset.sync_state.error = AssetSyncState::Error::Missing;
			return std::unexpected(FileError::NotFound);
		}
		else
		{
			asset.sync_state.error = AssetSyncState::Error::Invalid;
			return std::unexpected(FileError::ReadError);
		}
	}

	fig::expected_ref<Asset, FileError> AssetManager::LoadAssetMeta_NoLock(Asset& asset) noexcept
	{
		if (asset.sync_state.has_meta)
			return asset;

		if (asset.sync_state.error != AssetSyncState::Error::NoError)
			return std::unexpected(FileError::ReadError);

		AssetFileReader reader(_profilePath, _profileAuthKey);
		if (auto file = reader.ReadFile(asset.GetFileName(), false))
		{
			asset.FromFile(std::move(file.value()));
			asset.sync_state.file_sync = AssetSyncState::Status::Synchronized;
			asset.sync_state.has_meta = true;
			asset.sync_state.has_data = false;
			return asset;
		}
		else if (file.error() == FileError::NotFound)
		{
			asset.sync_state.error = AssetSyncState::Error::Missing;
			return std::unexpected(FileError::ReadError);
		}
		else
		{
			asset.sync_state.error = AssetSyncState::Error::Invalid;
			return std::unexpected(FileError::ReadError);
		}
	}

	std::expected<std::pair<Character, Scenario>, FileError> AssetManager::LoadCharacterData(fig::path filename, CharacterDataFormat format)
	{
		switch (format)
		{
			case CharacterDataFormat::Default:
			{
				Character character;
				if (auto error = character.LoadFromXml(filename); error == FileError::NoError)
					return std::pair<Character, Scenario> { character, {} };
				else
					return std::unexpected(error);
			}
			case CharacterDataFormat::TavernV2:
				if (auto import = CardImporter::Import(filename))
					return import.value();
				else
					return std::unexpected(import.error());
			default:
				return std::unexpected(FileError::UnrecognizedFormat);
		}
		return std::unexpected(FileError::UnrecognizedFormat);
	}

	bool AssetManager::DeleteAsset(fig::uuid assetId) noexcept
	{
		return DeleteAssets(make_span(assetId)) != 0uz;
	}

	size_t AssetManager::DeleteAssets(std::span<fig::uuid> assetIds) noexcept
	{
		if (assetIds.empty())
			return 0uz;
		else
		{
			std::scoped_lock lock { _assetsMutex };
			return DeleteAssets_NoLock(assetIds);
		}
	}

	size_t AssetManager::DeleteAssets_NoLock(std::span<fig::uuid> assetIds) noexcept
	{
		// Include children
		std::unordered_set<fig::uuid> assetsInHierarchy;
		assetsInHierarchy.insert_range(assetIds);
		for (auto& assetId : assetIds)
			assetsInHierarchy.insert_range(GetAssetHierarchy_NoLock(assetId));

		auto removeAssetIds = assetsInHierarchy | std::ranges::to<std::vector>();

		// Sort by ancestry
		std::unordered_map<fig::uuid, int> depthCache;
		std::ranges::stable_sort(removeAssetIds, [&](auto& a, auto& b) {
			return GetAssetDepth_NoLock(a, depthCache) < GetAssetDepth_NoLock(b, depthCache);
		});

		// Remove from database
		auto& db = GetDatabase();
		size_t db_deletions = 0;
		if (auto result = db.DeleteAssets(removeAssetIds))
			db_deletions = result.value();

		// Delete files
		size_t file_deletions = DeleteAssetFiles_NoLock(removeAssetIds);

		// Remove from memory
		size_t num_deletions = 0uz;
		for (auto& assetId : removeAssetIds)
			num_deletions += _assets.erase(assetId);

		LogLn(std::format("Deleted {} asset(s) ({} database entries and {} files)", num_deletions, db_deletions, file_deletions));
		return num_deletions;
	}

	size_t AssetManager::DeleteAssetFiles_NoLock(std::span<fig::uuid> assetIds) noexcept
	{
		size_t count = 0uz;
		for (auto& assetId : assetIds)
		{
			fig::path path = _profilePath / filename_from_uuid(assetId);
			if (std::filesystem::exists(path) and std::filesystem::is_regular_file(path))
			{
				std::error_code err;
				if (std::filesystem::remove(path, err))
					count++;
			}
		}
		return count;
	}

	size_t AssetManager::DiscardTemporaryAssets() noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		return erase_if(_assets, [](auto&& kvp) { return kvp.second.sync_state.file_sync == AssetSyncState::Status::Temporary; });
	}

	fig::optional_cref<AssetFolder> AssetManager::CreateFolder(fig::string_view name, AssetFolderType folderType, const fig::uuid& parentId)
	{
		if (empty_or_whitespace(name) or folderType == AssetFolderType::Undefined)
			return fig::nullref;

		if (parentId.empty() or _folders.find(parentId) != _folders.cend())
		{
			std::scoped_lock lock { _assetsMutex };
			return CreateFolder_NoLock(name, folderType, parentId);
		}
		return fig::nullref;
	}

	bool AssetManager::RenameFolder(const fig::uuid& folderId, const fig::string_view newName)
	{
		if (not empty_or_whitespace(newName))
		{
			std::scoped_lock lock { _assetsMutex };
			return RenameFolder_NoLock(folderId, newName);
		}
		return false;
	}

	bool AssetManager::DeleteFolder(fig::uuid folderId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		return DeleteFolder_NoLock(folderId);
	}

	fig::cref_vector<AssetFolder> AssetManager::GetFolders() const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		auto folders = _folders
			| std::views::values
			| std::views::transform([](auto&& a) { return std::cref(a); })
			| std::ranges::to<std::vector>();

		std::unordered_map<fig::uuid, int> depthCache;
		std::ranges::stable_sort(folders, [&](auto& a, auto& b) {
			return GetFolderDepth_NoLock(a.get().id, depthCache) < GetFolderDepth_NoLock(b.get().id, depthCache);
		});
		return folders;
	}

	bool AssetManager::FolderExists(const fig::uuid& folderId) const noexcept
	{
		return folderId.empty() or _folders.contains(folderId);
	}

	bool AssetManager::MoveAssetToFolder(const fig::uuid& assetId, const fig::uuid& folderId)
	{
		std::scoped_lock lock { _assetsMutex };
		return MoveAssetToFolder_NoLock(assetId, folderId);
	}

	bool AssetManager::ReleaseAssetData(const fig::uuid& assetId) noexcept
	{
		std::scoped_lock lock { _assetsMutex };
		if (auto it = _assets.find(assetId); it != _assets.end())
			return ReleaseAssetData_NoLock(it->second) > 0uz;
		return false;
	}

	std::unordered_set<fig::uuid> AssetManager::GetAssetHierarchy_NoLock(const fig::uuid& assetID) const noexcept
	{
		std::unordered_set<fig::uuid> assetIDs;
		std::unordered_set<fig::uuid> openList;

		// Find all related assets
		openList.insert(assetID);

		while (not openList.empty())
		{
			fig::uuid id = *openList.begin();
			openList.erase(id);
			if (auto it = _assets.find(id); it == _assets.end())
				continue;

			assetIDs.insert(id);

			// Scan children
			openList.insert_range(_assets
				| std::views::filter([&id](auto const& kvp) { return kvp.second.parent_id == id; })
				| std::views::transform([](auto const& kvp) -> fig::uuid { return kvp.second.id; }));
		}

		return assetIDs;
	}

	fig::ref_vector<Asset> AssetManager::ImportCharactersInDirectory(const fig::path& directory, CharacterDataFormat format, size_t max_count)
	{
		std::vector<fig::path> files;
		for (const auto& entry : std::filesystem::directory_iterator(directory))
			files.push_back(entry.path());

		if (max_count > 0)
			files.resize(std::min(files.size(), max_count));

		fig::ref_vector<Asset> imported;
		imported.reserve(files.size());

		for (auto& filename : files)
		{
			if (auto import = ImportCharacter(filename, format))
				imported.push_back(std::ref(import.value()));
			SaveModifiedAssets(); // Save after each one
		}

		return imported;
	}

	fig::expected_ref<Asset, FileError> AssetManager::ImportCharacter(const fig::path& filename, CharacterDataFormat format, const fig::uuid& folderId)
	{
		std::scoped_lock lock { _assetsMutex };
		return ImportCharacter_NoLock(filename, format, folderId);
	}

	fig::expected_ref<Asset, FileError> AssetManager::ImportCharacter_NoLock(const fig::path& filename, CharacterDataFormat format, const fig::uuid& folderId)
	{
		if (auto try_character = LoadCharacterData(filename, format))
		{
			auto& character = (*try_character).first;
			auto& scenario = (*try_character).second;

			// Create character asset
			fig::bytes characterData;
			character.SaveToXml(characterData);
			auto& characterAsset = CreateAsset_NoLock(make_asset_type(AssetType::Character, DataFormat::TextXml), characterData, {}, folderId, false);

			// Create scenario asset
			if (not scenario.empty())
			{
				fig::bytes scenarioData;
				scenario.SaveToXml(scenarioData);
				CreateAsset_NoLock(make_asset_type(AssetType::Scenario, DataFormat::TextXml), scenarioData, characterAsset.id, {}, false);
			}

			// Load portrait image(s)
			if (auto file = fig::io::ReadFile(filename))
			{
				// Create asset
				auto& portraitAsset = CreateAsset_NoLock(make_asset_type(AssetType::Image, ImageAssetType::LargePortrait, DataFormat::ImagePng), std::move(file.value()), characterAsset.id, {}, true);

				if (auto try_image = LoadImage(filename))
				{
					// Create cover
					if (auto coverImage = CreateCoverImage(*try_image, false))
					{
						auto& coverAsset = CreateBitmapAsset_NoLock(ImageAssetType::CoverImage, coverImage, characterAsset.id);
						coverAsset.SetMeta(MetaTag::ReferenceToOriginal, portraitAsset.id);
					}

					// Create square portrait
					if (auto squarePortraitImage = CreateSquarePortrait(*try_image))
					{
						auto& squarePortraitAsset = CreateBitmapAsset_NoLock(ImageAssetType::SmallPortrait, squarePortraitImage, characterAsset.id);
						squarePortraitAsset.SetMeta(MetaTag::ReferenceToOriginal, portraitAsset.id);
					}

					// Create thumbnail
					if (auto thumbnailImage = CreateThumbnail(*try_image, Constants::Data::PortraitThumbnailWidth, Constants::Data::PortraitThumbnailHeight))
					{
						auto& thumbnailAsset = CreateBitmapAsset_NoLock(ImageAssetType::Thumbnail, thumbnailImage, portraitAsset.id);
						thumbnailAsset.SetMeta(MetaTag::ReferenceToOriginal, portraitAsset.id);
					}
				}
			}

			LogLn(std::format("Imported {}", filename.filename().u8string().c_str()));
			return characterAsset;
		}
		else
			return std::unexpected(try_character.error());
	}

	fig::expected_ref<Asset, FileError> AssetManager::ImportScenario(const fig::path& filename)
	{
		std::scoped_lock lock { _assetsMutex };
		return ImportScenario_NoLock(filename);
	}

	fig::expected_ref<Asset, FileError> AssetManager::ImportScenario_NoLock(const fig::path& filename)
	{
		Scenario scenario;
		if (auto error = scenario.LoadFromXml(filename); error != FileError::NoError)
			return std::unexpected(error);

		// Create asset
		fig::bytes scenarioData;
		scenario.SaveToXml(scenarioData);
		auto& scenarioAsset = CreateAsset_NoLock(make_asset_type(AssetType::Scenario, DataFormat::TextXml), scenarioData, {}, {}, false);

		LogLn(std::format("Imported {}", filename.filename().u8string().c_str()));
		return scenarioAsset;
	}

	fig::optional_cref<AssetFolder> AssetManager::CreateFolder_NoLock(fig::string_view name, AssetFolderType folderType, const fig::uuid& parentId)
	{
		if (auto itFind = std::ranges::find_if(_folders, [name, folderType, parentId](auto&& kvp) {
			return kvp.second.parent_id == parentId
				and kvp.second.folderType == folderType
				and kvp.second.decrypted_name == name;
			}); itFind != std::ranges::cend(_folders))
		{
			return itFind->second; // Folder already exists
		}

		fig::uuid id = GenerateUUID();
		auto now = fig::now();
		auto& folder = _folders[id] = AssetFolder {};
		folder.id = id;
		folder.decrypted_name = name;
		folder.encrypted_name = fig::auth::EncryptedString(name, _profileAuthKey);
		folder.parent_id = parentId;
		folder.folderType = folderType;
		folder.createdAt = now;
		folder.updatedAt = now;

		auto& db = GetDatabase();
		if (db.CreateFolder(folder) == DatabaseError::NoError)
		{
			folder.sync_state.db_sync = AssetSyncState::Status::Synchronized;
			return folder;
		}

		return fig::nullref;
	}

	bool AssetManager::RenameFolder_NoLock(const fig::uuid& folderId, const fig::string_view newName)
	{
		if (auto itFind = _folders.find(folderId); itFind != _folders.cend())
		{
			auto& folder = itFind->second;
			if (folder.decrypted_name == newName)
				return false; // No change

			folder.decrypted_name = newName;
			folder.encrypted_name = fig::auth::EncryptedString(newName, _profileAuthKey);
			folder.sync_state.db_sync = AssetSyncState::Status::Modified;
			folder.updatedAt = fig::now();
			return true;
		}
		return false;
	}

	bool AssetManager::DeleteFolder_NoLock(const fig::uuid& folderId) noexcept
	{
		fig::uuid parentFolderId = {};
		if (auto itFind = _folders.find(folderId); itFind != _folders.cend())
			parentFolderId = itFind->second.parent_id;
		else
			return false; // Invalid folder id

		// Remove from database
		auto& db = GetDatabase();
		if (db.DeleteFolder(folderId) != DatabaseError::NoError)
			return false;

		// Remove from memory
		auto folderIds = FindAllSubfolders_NoLock(folderId);
		size_t num_deletions = 0uz;
		for (auto& folderId : folderIds)
			num_deletions += _folders.erase(folderId);

		// Update affected assets
		for (auto& asset : _assets | std::views::values)
		{
			if (folderIds.contains(asset.folder_id))
			{
				asset.folder_id = parentFolderId;
				asset.sync_state.db_sync = AssetSyncState::Status::Modified;
			}
		}

		LogLn(std::format("Deleted folder, including {} subfolder(s)", num_deletions - 1));
		return true;
	}

	bool AssetManager::MoveAssetToFolder_NoLock(const fig::uuid& assetId, const fig::uuid& folderId)
	{
		if (auto itFind = _assets.find(assetId); itFind != _assets.cend())
		{
			auto& asset = itFind->second;
			if (not folderId.empty() and _folders.find(folderId) == _folders.cend())
				return false; // Invalid folder

			asset.folder_id = folderId;
			asset.sync_state.db_sync = AssetSyncState::Status::Modified;
			return true;
		}
		return false;
	}

	fig::uuid AssetManager::GenerateUUID() const noexcept
	{
		auto uuid = _CreateUUID();
		while (_assets.contains(uuid))
			uuid = _CreateUUID();
		return uuid;
	}

	IndexDatabase& AssetManager::GetDatabase() noexcept
	{
		if (!_pAssetDB)
			_pAssetDB = std::make_unique<IndexDatabase>(_profilePath / fig::path(std::format("{}.{}", Constants::Paths::AssetIndexFileName, Constants::Paths::AssetIndexFileExt)));
		return *_pAssetDB.get();
	}

	static bool CreateSurface(const Asset& cover, fig::sdl::Surface& out_surface)
	{
		// Create SDL surface
		int32_t width = cover.GetMeta<uint16_t>(MetaTag::ImageWidth).value_or(Constants::GUI::CardWidth);
		int32_t height = cover.GetMeta<uint16_t>(MetaTag::ImageHeight).value_or(Constants::GUI::CardHeight);
		ImageFormat format = static_cast<ImageFormat>(cover.GetMeta<uint8_t>(MetaTag::ImageFormat).value_or(0));

		try
		{
			fig::surface_ptr pSurface = SDL_CreateSurface(width, height, to_sdl_format(format));
			if (!pSurface)
				return false;

			if (pSurface->pitch * pSurface->h != cover.data.size())
				return {}; // Invalid data length

			if (SDL_LockSurface(pSurface))
			{
				std::memcpy(pSurface->pixels, cover.data.data(), cover.data.size());
				SDL_UnlockSurface(pSurface);

				out_surface.reset(pSurface);
				return true;
			}
		}
		catch (...)
		{
		}
		return false;
	}

	AsyncLoadError AssetManager::__LoadImageTask(const fig::uuid& assetId, AsyncResult& outResult) noexcept
	{
		if (auto findImage = FindAsset(assetId); findImage.has_value() and (*findImage).IsOfType(AssetType::Image))
		{
			auto& imageAsset = findImage.value();
			if (auto result = LoadAsset(imageAsset); result == FileError::NoError)
			{
				if (imageAsset.type.IsFormat(DataFormat::ImageUncompressed))
				{
					fig::sdl::Surface surface {};
					if (CreateSurface(imageAsset, surface))
					{
						outResult = std::make_shared<AsyncResultVariant>(
							std::in_place_type<AsyncResult_Image>,
							std::move(surface));
						return AsyncLoadError::NoError;
					}
				}
				else if (auto image = LoadImageFromMemory(imageAsset.data))
				{
					outResult = std::make_shared<AsyncResultVariant>(
						std::in_place_type<AsyncResult_Image>,
						std::move(image.value()));
					return AsyncLoadError::NoError;
				}
				else
				{
					return AsyncLoadError::LoadError;
				}
			}
			else if (result == FileError::NotFound)
				return AsyncLoadError::FileNotFound;
			else
				return AsyncLoadError::LoadError;
		}

		return AsyncLoadError::FileNotFound;
	}

	AsyncLoadError AssetManager::__LoadCharacterImageTask(const fig::uuid& characterAssetID, ImageAssetType imageType, AsyncResult& outResult) noexcept
	{
		if (auto findImage = FindAssetOfType(make_asset_type(AssetType::Image, imageType), characterAssetID))
		{
			auto& imageAsset = findImage.value();
			if (auto result = LoadAsset(imageAsset); result == FileError::NoError)
			{
				if (auto image = LoadImageFromMemory(imageAsset.data))
				{
					outResult = std::make_shared<AsyncResultVariant>(
						std::in_place_type<AsyncResult_Image>,
						std::move(image.value()));
					return AsyncLoadError::NoError;
				}
			}
			else if (result == FileError::NotFound)
				return AsyncLoadError::FileNotFound;
			else
				return AsyncLoadError::LoadError;
		}

		return AsyncLoadError::FileNotFound;
	}

	AsyncLoadError AssetManager::__LoadCoverImageTask(const fig::uuid& characterAssetID, AsyncResult& outResult) noexcept
	{
		fig::sdl::Surface fullSurface {};
		fig::sdl::Surface halfSurface {};

		if (auto findCover = FindAssetOfType(make_asset_type(AssetType::Image, ImageAssetType::CoverImage), characterAssetID))
		{
			auto& cover = findCover.value();
			auto result = LoadAsset(cover);
			if (result == FileError::NotFound)
				return AsyncLoadError::FileNotFound;
			else if (result != FileError::NoError)
				return AsyncLoadError::LoadError;

			CreateSurface(cover, fullSurface);
		}

		if (fullSurface.empty())
			return AsyncLoadError::FileNotFound;

		// Half-version
		int32_t expandX = Constants::GUI::Cards::Half::ZoomPixels * 2;
		int32_t expandY = toI(std::ceilf(toF(Constants::GUI::Cards::Half::ZoomPixels * 2) * toF(Constants::GUI::HalfCardHeight) / toF(Constants::GUI::HalfCardWidth)));
		halfSurface = ScaleSurface(fullSurface, Constants::GUI::HalfCardWidth + expandX, Constants::GUI::HalfCardHeight + expandY, ImageFit::Stretch, ScaleMode::Linear);
		
		outResult = std::make_shared<AsyncResultVariant>(
			std::in_place_type<AsyncResult_CoverPair>,
			AsyncResult_CoverPair {
				std::move(fullSurface),
				std::move(halfSurface),
			});

		return AsyncLoadError::NoError;
	}

	void AssetManager::__Worker(std::stop_token stop)
	{
		PendingRequest request;
		while (not stop.stop_requested())
		{
			// Block until next task
			{
				std::unique_lock lock(_pending_mutex);
				_pending_cv.wait(lock, [&] {
					return !_pending.empty() || stop.stop_requested();
				});
				if (stop.stop_requested())
					break; // Stop

				request = std::move(const_cast<PendingRequest&>(_pending.top()));
				_pending.pop();
			}

			AsyncResult result;
			if (not IsAsyncRequestAlive(request))
			{
				__YieldAsyncResult(request.assetId, std::unexpected(AsyncLoadError::Canceled));
				continue;
			}

			if constexpr (Disabled) // Simulate slow loading
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}

			// Do work
			AsyncLoadError error;
			switch (request.task)
			{
				case AsyncTask::LoadImage:
					error = __LoadImageTask(request.assetId, result);
					break;
				case AsyncTask::LoadCoverImage:
					error = __LoadCoverImageTask(request.assetId, result);
					break;
				case AsyncTask::LoadPortrait:
					error = __LoadCharacterImageTask(request.assetId, ImageAssetType::LargePortrait, result);
					break;
				default:
					error = AsyncLoadError::LoadError;
					break;
			}

			if (not IsAsyncRequestAlive(request))
			{
				// Canceled
				__YieldAsyncResult(request.assetId, std::unexpected(AsyncLoadError::Canceled));
				continue;
			}

			if (error == AsyncLoadError::NoError)
				__YieldAsyncResult(request.assetId, result);
			else
				__YieldAsyncResult(request.assetId, std::unexpected(error));
		}
	}

	void AssetManager::__YieldAsyncResult(const fig::uuid& assetId, std::expected<AsyncResult, AsyncLoadError> result)
	{
		std::vector<AsyncPromise> waiters;
		{
			std::scoped_lock lock(_active_mutex);
			if (auto it = _active_promises.find(assetId); it != _active_promises.end())
			{
				waiters = std::move(it->second);
				_active_promises.erase(it);
			}
		}

		for (size_t i = 0; i < waiters.size(); ++i)
		{
			if (result.has_value())
				waiters[i].set_value(result.value());
			else
				waiters[i].set_value(std::unexpected(result.error()));
		}
	}

	[[nodiscard]] AsyncLoad AssetManager::LoadAssetAsync(const fig::uuid& assetId, AsyncTask task, int32_t priority)
	{
		const uint64_t id = _next_id.fetch_add(1, std::memory_order_relaxed);

		// Create the promise
		AsyncPromise promise {};
		auto future = promise.get_future();

		{	// Store promise
			std::scoped_lock lock(_active_mutex);
			_active_promises[assetId].emplace_back(std::move(promise));
		}

		{	// Enqueue request
			std::scoped_lock lock(_pending_mutex);
			_pending.push(PendingRequest {
				.id = id,
				.assetId = assetId,
				.priority = priority,
				.task = task,
			});
		}
		_pending_cv.notify_one();

		return AsyncLoad {
			.id = id,
			.assetId = assetId,
			.task = task,
			.future = std::move(future),
		};
	}

	void AssetManager::CancelAsync(const fig::uuid& assetId)
	{
		__YieldAsyncResult(assetId, std::unexpected(AsyncLoadError::Canceled));
	}

	void AssetManager::CancelAllAsync()
	{
		std::scoped_lock lock(_pending_mutex, _active_mutex);
		while (!_pending.empty())
			_pending.pop();
		_active_promises.clear();
		_pending_cv.notify_all();
	}

	bool AssetManager::IsAsyncRequestAlive(const PendingRequest& request) const
	{
		std::scoped_lock lock(_active_mutex);
		auto it = _active_promises.find(request.assetId);
		return it != _active_promises.cend();
	}

	void AssetManager::ModifyAsset_Void(const fig::uuid& assetId, std::function<void(Asset&)> fn)
	{
		std::scoped_lock lock { _assetsMutex };
		if (auto itFind = _assets.find(assetId); itFind != _assets.cend())
			fn(itFind->second);
	}

	void AssetManager::ModifyAsset_Void(const Asset& asset, std::function<void(Asset&)> fn)
	{
		std::scoped_lock lock { _assetsMutex };
		fn(const_cast<Asset&>(asset));
	}

	bool AssetManager::ModifyAsset_Bool(const fig::uuid& assetId, std::function<bool(Asset&)> fn)
	{
		std::scoped_lock lock { _assetsMutex };
		if (auto itFind = _assets.find(assetId); itFind != _assets.cend())
			return fn(itFind->second);
		return false;
	}

	bool AssetManager::ModifyAsset_Bool(const Asset& asset, std::function<bool(Asset&)> fn)
	{
		std::scoped_lock lock { _assetsMutex };
		return fn(const_cast<Asset&>(asset));
	}

	void AssetManager::ModifyAssets(const std::vector<fig::uuid> assetIds, ModifyAssetsDelegate fn)
	{
		std::scoped_lock lock { _assetsMutex };
		fig::ref_vector<Asset> assets;
		assets.reserve(assetIds.size());
		for (auto& assetId : assetIds)
		{
			if (auto itFind = _assets.find(assetId); itFind != _assets.cend())
				assets.push_back(std::ref(itFind->second));
		}
		fn(assets);
	}

	void AssetManager::__Autosave(std::stop_token stopToken, std::chrono::seconds interval)
	{
		std::mutex wait_mutex;
		std::unique_lock wait_lock(wait_mutex);
		while (not stopToken.stop_requested())
		{
			_autosave_cv.wait_for(wait_lock, stopToken, interval, [] { return false; });
			if (not stopToken.stop_requested())
			{
				if (SaveModifiedAssets())
					LogLn("Auto-saved");
			}
		}
	}

	std::set<fig::uuid> AssetManager::FindAssociatedAssets(const fig::uuid& assetId) const noexcept
	{
		std::scoped_lock lock { _assetsMutex };

		std::set<fig::uuid> result;
		std::set<fig::uuid> openList;

		openList.insert(assetId);

		if (auto try_asset = FindAsset_NoLock(assetId))
		{
			auto& asset = *try_asset;

			if (asset.type.IsOfType(AssetType::Chat, ChatAssetType::Log))
			{
				if (auto try_parent = FindAsset_NoLock(asset.parent_id))
				{
					auto& parent = *try_parent;
					// References (in parent)
					for (uint8_t idx = static_cast<uint8_t>(MetaTag::ReferenceToCharacter); idx < static_cast<uint8_t>(MetaTag::ReferenceToUser); ++idx)
					{
						if (auto ref = parent.GetMeta<fig::uuid>(static_cast<MetaTag>(idx)))
							openList.insert(*ref);
					}
					if (auto ref = parent.GetMeta<fig::uuid>(MetaTag::ReferenceToUser))
						openList.insert(*ref);
					if (auto ref = parent.GetMeta<fig::uuid>(MetaTag::ReferenceToScenario))
						openList.insert(*ref);
					if (auto ref = parent.GetMeta<fig::uuid>(MetaTag::ReferenceToWorld))
						openList.insert(*ref);
				}
			}

			// References
			for (uint8_t idx = static_cast<uint8_t>(MetaTag::ReferenceToCharacter); idx < static_cast<uint8_t>(MetaTag::ReferenceToUser); ++idx)
			{
				if (auto ref = asset.GetMeta<fig::uuid>(static_cast<MetaTag>(idx)))
					openList.insert(*ref);
			}
			if (auto ref = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToUser))
				openList.insert(*ref);
			if (auto ref = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToScenario))
				openList.insert(*ref);
			if (auto ref = asset.GetMeta<fig::uuid>(MetaTag::ReferenceToWorld))
				openList.insert(*ref);
		}

		while (not openList.empty())
		{
			fig::uuid id = *openList.begin();
			openList.erase(id);
			if (id.empty())
				continue;
			if (auto it = _assets.find(id); it == _assets.end())
				continue;

			result.insert(id);

			// Scan children
			openList.insert_range(_assets
				| std::views::filter([&id](auto const& kvp) { return kvp.second.parent_id == id; })
				| std::views::transform([](auto const& kvp) -> fig::uuid { return kvp.second.id; }));
		}

		return result;
	}

	std::set<fig::uuid> AssetManager::FindAllSubfolders_NoLock(const fig::uuid& folderId) const noexcept
	{
		std::set<fig::uuid> result;
		std::set<fig::uuid> openList;

		openList.insert(folderId);

		while (not openList.empty())
		{
			fig::uuid id = *openList.begin();
			openList.erase(id);
			if (id.empty())
				continue;

			result.insert(id);

			// Add children
			openList.insert_range(_folders
				| std::views::filter([&id](auto const& kvp) { return kvp.second.parent_id == id; })
				| std::views::transform([](auto const& kvp) -> fig::uuid { return kvp.second.id; }));
		}

		return result;
	}
}