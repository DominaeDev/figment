#pragma once

#include "CardImage.h"
#include "io/AsyncIO.h"
#include "util/SearchIndex.h"
#include "data/ContentMetaData.h"
#include "gui/FilterFlags.h"

namespace fig::gui
{
	enum class CardSize
	{
		Full,
		Half,
	};

	using CardMenuDelegate = std::function<uint32_t(class CoverCard&)>;

	class TexturedBorder;
	class NineGridImage;
	class CoverCard;

	class CoverCard : public CardImage
	{
	public:
		CoverCard(ControlPtr pParent, const fig::uuid& assetId, CardSize cardSize = CardSize::Full);
		void Initialize();

		void SetBorder(fig::io::CardBorderStyle style);
		void SetCardSize(CardSize cardSize);
		void ShowTags(bool bEnable);
		void ShowStar(bool bShow);
		void SetHidden(bool bHidden);
		bool IsHidden() const noexcept { return _bHidden; }
		void SetPendingCoverImage(fig::io::AsyncFuture&& future);
		bool IsPending() const;
		
		bool MatchesFlags(FilterFlags filter) const noexcept;
		bool MatchesSearch(const SearchQuery& query) const noexcept;
		bool MatchesTags(std::unordered_set<fig::string> tags) const noexcept;

		const fig::uuid& GetAssetId() const { return _assetId; }
		inline const fig::io::ContentMetaData& GetMetaData() const noexcept { return _metaData; };
		fig::timestamp GetUpdatedAt() const noexcept { return _updatedAt; }
		size_t GetChatCount() const noexcept { return _chatCount; }
		
		void SetDelegate(CardMenuDelegate fnDelegate) { _fnMenuDelegate = fnDelegate; }
		void ResetHoverZoom();

		const fig::io::AssetUserSettings& GetUserSettings() const noexcept { return _userSettings; }
		fig::io::AssetUserSettings& GetUserSettings() noexcept { return _userSettings; }

		fig::string_view GetName() const noexcept { return _name; }
		fig::string_list GetMetaTags() const noexcept { return _metaData.tags; }

	protected:
		void OnUpdate(float fElapsed) override;
		void OnSize() override;
		EventResult OnEvent(fig::event& event) override;

		void SetCoverImages(fig::sdl::Surface&& fullCover, fig::sdl::Surface&& halfCover);
		void SetDefaultImage(fig::texture_ptr pTexture);
		void RefreshState();

		void SetLabel(const fig::string& text) noexcept;
		void SetChatCount(size_t count);
		void ShowNew(bool bShow);
		void ShowDefault(bool bShow);
		void ShowVoice(bool bShow);
		
		enum class AddTagResult { Ok, Reject, Stop };
		void ClearTags();
		AddTagResult AddTag(const fig::string& tag, fig::color_ref color = {});
		
		void SetSearchIndex(const SearchIndex& index) noexcept;
		void AddSearchTerms(const fig::string& text) noexcept;
		void AddSearchTerms(std::span<const fig::string> texts) noexcept;

		void SetMetaData(const fig::io::ContentMetaData& metaData) noexcept;
		void SetUserSettings(const fig::io::AssetUserSettings& userSettings) noexcept;

	private:
		void RefreshImage();
		void PollFuture();
		void CreatePendingTags();
		void CreatePendingLabel();
		
	protected:
		fig::uuid _assetId;
		fig::string _name;
		bool _bSelected {};
		bool _bInitialized {};
		bool _bImageLoaded {};
		bool _bHidden {};
		bool _bHasError {};

		fig::io::ContentMetaData _metaData {};
		fig::io::AssetUserSettings _userSettings {};
		fig::timestamp _updatedAt {};
		size_t _chatCount {};
		bool _bHovered = false;
		float _fHoverZoom = 0.0f;
		float _fTargetZoom = 0.0f;

		CardMenuDelegate _fnMenuDelegate {};
		int32_t _menuId { -1 };

	private:
		fig::observer_ptr<TexturedBorder> _pHiddenBG;

		CardSize _cardSize {};
		fig::observer_ptr<Control> _pCounterBG;
		fig::observer_ptr<StaticText> _pChatCount;
		fig::observer_ptr<Control> _pNewIndicator;
		fig::observer_ptr<Control> _pDefaultIndicator;

		fig::observer_ptr<Control> _pLargeRoot;
		fig::observer_ptr<Control> _pLargeFooter;
		fig::observer_ptr<Control> _pLargeFooterFade;
		fig::observer_ptr<Image> _pLargeBorder;
		fig::observer_ptr<StaticText> _pLargeLabel;
		fig::observer_ptr<Image> _pLargeStar;
		fig::observer_ptr<Control> _pTagsRoot;

		fig::observer_ptr<Control> _pSmallRoot;
		fig::observer_ptr<Control> _pSmallFooterFade;
		fig::observer_ptr<Image> _pSmallBorder;
		fig::observer_ptr<StaticText> _pSmallLabel;
		fig::observer_ptr<Image> _pSmallStar;
		
		fig::observer_ptr<Control> _pVoiceBG;

		fig::point _tagPosition {};
		int32_t _tagRows { 1 };

		fig::sdl::Texture _largeImageTexture {};
		fig::sdl::Texture _smallImageTexture {};
		fig::texture_ptr _pDefaultTexture {};
		fig::io::AsyncFuture _pendingCover {};

		fig::observer_ptr<Image> _pErrorIcon;

		std::unique_ptr<SearchIndex> _searchIndex;
		std::unordered_set<fig::string> _tags {};
		bool _bEnableTags = true;

		struct PendingTag
		{
			fig::string tag;
			fig::color_ref color;
		};
		fig::string _pendingLabel {};
		std::vector<PendingTag> _pendingTags {};
	};
}
