#include <pch.h>
#include "gui/CoverCard.h"
#include "gui/TexturedBorder.h"
#include "gui/AppResources.h"
#include "gui/NineGridImage.h"
#include "gui/RoundedBorder.h"
#include "gui/GUIUtility.h"
#include "gui/MainFrame.h"

#include <cassert>

using namespace fig::io;
using namespace fig::data;

namespace fig::gui
{
	namespace Large = Constants::GUI::Cards::Full;
	namespace Small = Constants::GUI::Cards::Half;

	constexpr uint8_t FadeAlpha = 0x60;

	CoverCard::CoverCard(ControlPtr pParent, const fig::uuid& assetId, CardSize cardSize) : CardImage(pParent, nullptr, AppResources::GetTexture(Resource::MASK_CARD)),
		_assetId { assetId },
		_cardSize { cardSize }
	{
		_searchIndex = std::make_unique<SearchIndex>();

		_pHiddenBG = CreateControl<TexturedBorder>(Resource::CARD_FILL, 8);
		_pHiddenBG->SetForegroundColor(Color::CardShadow);

		SetCardSize(cardSize);
		SetHidden(false);
	}

	void CoverCard::Initialize()
	{
		if (_bInitialized)
			return;

		_bInitialized = true;

		_pLargeRoot = CreateControl<Area>();
		_pLargeRoot->SetSize(Large::Width, Large::Height);
		_pSmallRoot = CreateControl<Area>();
		_pSmallRoot->SetSize(Small::Width, Small::Height);

		// Footer (large)
		_pLargeFooter = _pLargeRoot->CreateControl<Area>();
		_pLargeFooter->SetY(Large::Height - Large::FooterHeight);
		_pLargeFooter->SetSize(Large::Width, Large::FooterHeight);

		_pLargeFooterFade = _pLargeFooter->CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_BOTTOM_FADE), fig::corners { 16, 16, 64, 16 });
		_pLargeFooterFade->SetForegroundColor(fig::color_ref(Color::Black).WithAlpha(FadeAlpha));
		_pLargeFooterFade->FillParent();
		_pLargeFooterFade->SetVisible(false);

		// Label (large)
		_pLargeLabel = _pLargeFooter->CreateControl<StaticText>("", FontFace::CardHeader, 28.0, false);
		_pLargeLabel->SetPosition(Large::InnerMargin, Large::FooterHeight - Large::InnerMargin - 68);
		_pLargeLabel->SetSize(Large::Width - (Large::InnerMargin * 2), 80);
		_pLargeLabel->SetForegroundColor(Color::White);
		_pLargeLabel->SetBackgroundColor(Color::Transparent);
		_pLargeLabel->EnableDropShadow(true);
		_pLargeLabel->EnableEllipsis(true);

		// Border (large)
		auto pSimpleBorder = _pLargeRoot->CreateControl<TexturedBorder>(AppResources::GetTexture(Resource::CARD_BORDER), 16);
		pSimpleBorder->FillParent();
		pSimpleBorder->SetForegroundColor(Color::Border);

		// Styled border (large)
		_pLargeBorder = _pLargeRoot->CreateControl<Image>(nullptr);
		_pLargeBorder->SetPosition(-Large::BorderOffset, -Large::BorderOffset);
		_pLargeBorder->SetSize(Large::Width + Large::BorderOffset * 2, Large::Height + Large::BorderOffset * 2);
		_pLargeBorder->SetVisible(false);

		// Star (large)
		_pLargeStar = _pLargeRoot->CreateControl<Image>(AppResources::GetTexture(Resource::CARD_ICON_STAR));
		_pLargeStar->SetPosition(Large::Width - _pLargeStar->GetWidth() - 8, 8);
		_pLargeStar->SetVisible(false);

		// Tags
		_tagPosition.x = Large::Tags::Margin;
		_tagPosition.y = Large::Tags::Top;
		_pTagsRoot = _pLargeFooter->CreateControl<Area>();

		// Footer (small)
		auto pSmallFooter = _pSmallRoot->CreateControl<Area>();
		pSmallFooter->SetY(Small::Height - Small::FooterHeight);
		pSmallFooter->SetSize(Small::Width, Small::FooterHeight);

		_pSmallFooterFade = pSmallFooter->CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_BOTTOM_FADE_SMALL), fig::corners { 16, 16, 40, 16 });
		_pSmallFooterFade->SetForegroundColor(fig::color_ref(Color::Black).WithAlpha(FadeAlpha));
		_pSmallFooterFade->FillParent();
		_pSmallFooterFade->SetVisible(false);

		// Label (small)
		_pSmallLabel = pSmallFooter->CreateControl<StaticText>("", FontFace::CardHeader, 24.0, false);
		_pSmallLabel->SetPosition(Small::InnerMargin, Small::FooterHeight - Small::InnerMargin - Small::TextY);
		_pSmallLabel->SetSize(Small::Width - (Small::InnerMargin * 2), 40);
		_pSmallLabel->SetForegroundColor(Color::White);
		_pSmallLabel->SetBackgroundColor(Color::Transparent);
		_pSmallLabel->EnableDropShadow(true);
		_pSmallLabel->EnableEllipsis(true);

		// Border (small)
		auto pSmallSimpleBorder = _pSmallRoot->CreateControl<TexturedBorder>(AppResources::GetTexture(Resource::CARD_BORDER), 16);
		pSmallSimpleBorder->FillParent();
		pSmallSimpleBorder->SetForegroundColor(Color::Border);

		// Styled border (small)
		_pSmallBorder = _pSmallRoot->CreateControl<Image>(nullptr);
		_pSmallBorder->SetPosition(-Small::BorderOffset, -Small::BorderOffset);
		_pSmallBorder->SetSize(Small::Width + Small::BorderOffset * 2, Small::Height + Small::BorderOffset * 2);
		_pSmallBorder->SetVisible(false);

		// Star (small)
		_pSmallStar = _pSmallRoot->CreateControl<Image>(AppResources::GetTexture(Resource::CARD_ICON_STAR_SMALL));
		_pSmallStar->SetPosition(Small::Width - _pSmallStar->GetWidth() - 6, 6);
		_pSmallStar->SetVisible(false);

		SetCardSize(_cardSize);

		SetBorder(_userSettings.borderStyle);
		ShowStar(_userSettings.HasFlag(AssetUserSettings::Flag::Favorite));

		CreatePendingTags();
		CreatePendingLabel();
		RefreshState();
	}

	void CoverCard::OnUpdate(float fElapsed)
	{
		if (_largeImageTexture.empty())
			PollFuture();

		if (!_bInitialized)
		{
			Initialize();
		}

		if (_bHasError != (bool)_pErrorIcon)
		{
			if (_bHasError)
			{
				// Create error icon
				float scale = _cardSize == CardSize::Full ? 1.0f : 0.75f;
				_pErrorIcon = CreateControl<Image>(Icon::ERROR);
				_pErrorIcon->SetSize(toI(_pErrorIcon->GetTextureSize().x * scale), toI(_pErrorIcon->GetTextureSize().y * scale));
				_pErrorIcon->SetForegroundColor(Color::Gray);
				_pErrorIcon->Center();

				CardImage::SetTexture(AppResources::GetTexture(Resource::CARD_BACKGROUND_EMPTY), false);
			}
			else
			{
				DestroyChild(_pErrorIcon);
				_pErrorIcon = nullptr;
			}
		}

		bool bHovered = (_bSelected or is_inside(GetRect(), GetMousePos())
			and !MainFrame::GetInstance().IsMenuShowing())
			and !_bHidden;

		if (bHovered != _bHovered)
		{
			_bHovered = bHovered;
			_fTargetZoom = bHovered ? 1.0f : 0.0f;
		}

		if (!flt_eq(_fHoverZoom, _fTargetZoom))
		{
			_fHoverZoom = std::clamp(_fHoverZoom + (_fTargetZoom - _fHoverZoom) * Constants::GUI::Cards::ZoomSmoothing * fElapsed, 0.0f, 1.0f);
			if (std::abs(_fTargetZoom - _fHoverZoom) < 0.065f)
				_fHoverZoom = _fTargetZoom;
			SetZoom(_fHoverZoom);
		}
	}

	void CoverCard::SetLabel(const fig::string& text) noexcept
	{
		if (!_bInitialized)
		{
			_pendingLabel = text;
			return;
		}

		// Large label
		if (_pLargeLabel)
		{
			_pLargeLabel->SetText(text);

			// Adjust font size
			if (_pLargeLabel->MeasureText(false).x <= _pLargeLabel->GetMaxWidth())
			{
				_pLargeLabel->SetFont(FontFace::CardHeader, 28.0);
				_pLargeLabel->SetY(Large::FooterHeight - Large::InnerMargin - 64 + (_bEnableTags ? 22 : 32));
			}
			else
			{
				_pLargeLabel->SetFont(FontFace::CardHeader, 24.0);
				_pLargeLabel->SetY(Large::FooterHeight - Large::InnerMargin - 60 + (_bEnableTags ? 22 : 32));
			}
		}

		// Small label
		if (_pSmallLabel)
			_pSmallLabel->SetText(text);
	}

	void CoverCard::SetChatCount(size_t count)
	{
		_chatCount = count;

		if (!_pCounterBG)
		{
			_pCounterBG = CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_TAG_BG), fig::corners { 16, 16, 13, 13 });
			if (_cardSize == CardSize::Half)
				_pCounterBG->SetPosition(6, 6);
			else
				_pCounterBG->SetPosition(Large::Tags::Margin, Large::Tags::Margin);

			_pCounterBG->SetForegroundColor(fig::color_ref(Color::Black).WithAlpha(0xA0));

			auto pCounterIcon = _pCounterBG->CreateControl<Image>(AppResources::GetTexture(Resource::CARD_ICON_CHAT_COUNTER));
			pCounterIcon->SetPosition(6, 6);
			pCounterIcon->SetForegroundColor(Color::White);
			pCounterIcon->SetBackgroundColor(Color::Transparent);

			_pChatCount = _pCounterBG->CreateControl<StaticText>("", FontFace::Default, 14.0, true);
			_pChatCount->SetPosition(27, 3);
			_pChatCount->SetForegroundColor(Color::White);
			_pChatCount->SetBackgroundColor(Color::Transparent);
		}

		if (_pChatCount)
		{
			_pChatCount->SetText(std::format("{}", count));
			auto [w, h] = _pChatCount->MeasureText();
			_pCounterBG->SetSize(std::max(w + 35, 32), 26);
		}

	}

	void CoverCard::ShowNew(bool bShow)
	{
		if (_pNewIndicator)
		{
			_pNewIndicator->SetVisible(bShow and !_bHidden);
			return;
		}
		else if (!bShow)
			return;

		_pNewIndicator = CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_TAG_BG), fig::corners { 16, 16, 13, 13 });
		if (_cardSize == CardSize::Half)
			_pNewIndicator->SetPosition(6, 6);
		else
			_pNewIndicator->SetPosition(Large::Tags::Margin, Large::Tags::Margin);

		_pNewIndicator->SetForegroundColor(Color::TagNew);

		auto pLabel = _pNewIndicator->CreateControl<StaticText>(fig::string { fig::strings::UI::New }, FontFace::Default, 14.0, true);
		pLabel->SetPosition(6, 3);
		pLabel->SetForegroundColor(Color::White);
		pLabel->SetBackgroundColor(Color::Transparent);

		auto [w, h] = pLabel->MeasureText();
		_pNewIndicator->SetSize(w + 12, 26);
		_pNewIndicator->SetVisible(!_bHidden);
	}

	void CoverCard::ShowDefault(bool bShow)
	{
		if (_pDefaultIndicator)
		{
			_pDefaultIndicator->SetVisible(bShow and !_bHidden);
			return;
		}
		else if (!bShow)
			return;

		_pDefaultIndicator = CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_TAG_BG), fig::corners { 16, 16, 13, 13 });
		if (_cardSize == CardSize::Half)
			_pDefaultIndicator->SetPosition(6, 6);
		else
			_pDefaultIndicator->SetPosition(Large::Tags::Margin, Large::Tags::Margin);

		_pDefaultIndicator->SetForegroundColor(Color::TagNew);

		auto pLabel = _pDefaultIndicator->CreateControl<StaticText>(fig::string { fig::strings::UI::Default }, FontFace::Default, 14.0, true);
		pLabel->SetPosition(6, 3);
		pLabel->SetForegroundColor(Color::White);
		pLabel->SetBackgroundColor(Color::Transparent);

		auto [w, h] = pLabel->MeasureText();
		_pDefaultIndicator->SetSize(w + 12, 26);
		_pDefaultIndicator->SetVisible(!_bHidden);
	}

	void CoverCard::ShowVoice(bool bShow)
	{
		if (_pDefaultIndicator)
		{
			_pDefaultIndicator->SetVisible(bShow and !_bHidden);
			return;
		}
		else if (!bShow)
			return;

		if (!_pVoiceBG)
		{
			_pVoiceBG = CreateControl<Image>(AppResources::GetTexture(Resource::CARD_VOICE_BG));
			_pVoiceBG->SetForegroundColor(fig::color_ref(Color::Black).WithAlpha(0xA0));

			auto pVoiceIcon = _pVoiceBG->CreateControl<Image>(AppResources::GetTexture(Resource::CARD_ICON_VOICE));
			pVoiceIcon->SetPosition(2, 2);
			pVoiceIcon->SetForegroundColor(Color::White);
			pVoiceIcon->SetBackgroundColor(Color::Transparent);
		}

		if (_cardSize == CardSize::Half)
			_pVoiceBG->SetPosition(6, 6 + 32);
		else
			_pVoiceBG->SetPosition(Large::Tags::Margin, Large::Tags::Margin + 32);
	}

	CoverCard::AddTagResult CoverCard::AddTag(const fig::string& tag, fig::color_ref color)
	{
		if (!_bInitialized or !_bEnableTags)
		{
			_pendingTags.push_back(PendingTag { tag, color });
			return CoverCard::AddTagResult::Reject;
		}

		if (tag.size() > 20)
			return AddTagResult::Reject; // Too long

		auto lower_tag = lcase(tag);
		if (_tags.contains(lower_tag))
			return AddTagResult::Reject; // Duplicate

		auto position = _tagPosition;

		if (Large::Width < position.x + Large::Tags::InnerMargin * 2 + Large::Tags::Margin + Large::Tags::MinWidth)
		{
			if (_tagRows + 1 > Large::Tags::MaxRows)
				return AddTagResult::Stop;

			_tagPosition.x = Large::Tags::Margin;
			_tagPosition.y += Large::Tags::RowHeight;
			_tagRows++;

			_pLargeFooter->SetHeight(Large::FooterHeight + Large::Tags::RowHeight * _tagRows - 1);
			_pLargeFooter->SetY(Large::Height - _pLargeFooter->GetHeight());
			_pLargeFooterFade->FillParent();
			position = _tagPosition;
		}
		else if (_tags.empty())
		{
			_pLargeFooter->SetHeight(Large::FooterHeight + Large::Tags::RowHeight);
			_pLargeFooter->SetY(Large::Height - _pLargeFooter->GetHeight());
			_pLargeFooterFade->FillParent();
		}

		auto pTagBG = _pTagsRoot->CreateControl<NineGridImage>(AppResources::GetTexture(Resource::CARD_TAG_BG), fig::corners { 16, 16, 13, 13 });
		pTagBG->SetPosition(position);
		pTagBG->SetForegroundColor(fig::color_ref(Color::Black).WithAlpha(0.7f));

		auto pLabel = _pTagsRoot->CreateControl<StaticText>(tag, FontFace::Default, 14.0, true);
		pLabel->SetPosition(position.x + Large::Tags::InnerMargin, position.y + 3);
		pLabel->EnableWordWrap(false);
		pLabel->EnableEllipsis(true);
		pLabel->SetMaxWidth(Large::Width - (position.x + Large::Tags::InnerMargin * 2 + Large::Tags::Margin));
		if (color)
			pLabel->SetForegroundColor(color);
		else
			pLabel->SetForegroundColor(Color::White);

		auto [w, h] = pLabel->MeasureText();
		pTagBG->SetSize(w + Large::Tags::InnerMargin * 2, 26);

		_tagPosition.x += pTagBG->GetWidth() + Large::Tags::Spacing;
		_tags.insert(lower_tag);
		return AddTagResult::Ok;
	}

	void CoverCard::ClearTags()
	{
		_tags.clear();
		_tagPosition.x = Large::Tags::Margin;
		_tagPosition.y = Large::Tags::Top;
		_tagRows = 1;
		if (_pTagsRoot)
			_pTagsRoot->DestroyChildren();
	}

	void CoverCard::SetBorder(CardBorderStyle style)
	{
		if (style == None)
		{
			_pLargeBorder->SetTexture(nullptr);
			_pLargeBorder->SetVisible(false);
			_pSmallBorder->SetTexture(nullptr);
			_pSmallBorder->SetVisible(false);
			return;
		}

		Resource textureType;
		switch (style)
		{
		case CardBorderStyle::Style01: textureType = Resource::CARD_BORDER_STYLE_01; break;
		case CardBorderStyle::Style02: textureType = Resource::CARD_BORDER_STYLE_02; break;
		case CardBorderStyle::Style03: textureType = Resource::CARD_BORDER_STYLE_03; break;
		case CardBorderStyle::Style04: textureType = Resource::CARD_BORDER_STYLE_04; break;
		case CardBorderStyle::Style05: textureType = Resource::CARD_BORDER_STYLE_05; break;
		case CardBorderStyle::Style06: textureType = Resource::CARD_BORDER_STYLE_06; break;
		default:
			return;
		};

		if (auto pTexture = AppResources::GetTexture(textureType))
		{
			_pLargeBorder->SetTexture(pTexture);
			_pLargeBorder->SetVisible((bool)pTexture);
			_pSmallBorder->SetTexture(pTexture);
			_pSmallBorder->SetVisible((bool)pTexture);
		}
		else
		{
			_pLargeBorder->SetTexture(nullptr);
			_pLargeBorder->SetVisible(false);
			_pSmallBorder->SetTexture(nullptr);
			_pSmallBorder->SetVisible(false);
		}
	}

	void CoverCard::SetCoverImages(fig::sdl::Surface&& full, fig::sdl::Surface&& half)
	{
		auto pRenderer = GetSDLRenderer();

		if (!full.empty())
		{
			if (auto pTexture = SDL_CreateTextureFromSurface(pRenderer, full.get()))
			{
				_largeImageTexture.reset(pTexture);
				_bHasError = false;
			}
			else
			{
				_largeImageTexture.clear();
			}
		}

		if (!half.empty())
		{
			if (auto pTexture = SDL_CreateTextureFromSurface(pRenderer, half.get()))
			{
				_smallImageTexture.reset(pTexture);
				_bHasError = false;
			}
			else
			{
				_smallImageTexture.clear();
			}
		}
	}

	void CoverCard::SetDefaultImage(fig::texture_ptr pTexture)
	{
		_pDefaultTexture = pTexture;
	}

	void CoverCard::SetPendingCoverImage(AsyncFuture&& future)
	{
		if (not future.valid())
			return;

		_pendingCover = std::move(future);
		_largeImageTexture.clear();
		_smallImageTexture.clear();
		PollFuture();
	}

	bool CoverCard::IsPending() const
	{
		return _pendingCover.valid();
	}

	void CoverCard::PollFuture()
	{
		if (not _pendingCover.valid())
			return;

		// Pair
		if (auto try_cover = GetAsyncResult<AsyncResult_CoverPair>(_pendingCover))
		{
			SetCoverImages(std::move((*try_cover).get()->first), std::move((*try_cover).get()->second));
			_bHasError = false;
			_bImageLoaded = true;
			RefreshState();
		}
		else if (try_cover.error() == AsyncLoadError::FileNotFound)
		{
			LogLn(std::format("Failed to load cover for {}: File not found", (fig::string)_assetId));
			SetCoverImages({}, {});
			_bHasError = false;
			_bImageLoaded = true;
			RefreshState();
		}
		else if (try_cover.error() != AsyncLoadError::NoError)
		{
			LogLn(std::format("Failed to load cover for {}", (fig::string)_assetId));
			_bHasError = true;
			_bImageLoaded = true;
			RefreshState();
		}
	}
	
	void CoverCard::SetSearchIndex(const SearchIndex& index) noexcept
	{
		_searchIndex = std::make_unique<SearchIndex>(index);
	}

	void CoverCard::AddSearchTerms(const fig::string& text) noexcept
	{
		_searchIndex->AddTerm(text);
	}

	void CoverCard::AddSearchTerms(std::span<const fig::string> texts) noexcept
	{
		_searchIndex->AddTerms(texts);
	}

	bool CoverCard::MatchesFlags(FilterFlags filter) const noexcept
	{
		if (filter.IsSet(FilterFlag::Hidden))
			return _userSettings.HasFlag(AssetUserSettings::Flag::Hidden);
		if (_userSettings.HasFlag(AssetUserSettings::Flag::Hidden))
			return false;

		if (filter.IsAnySet({ FilterFlag::GenderMale, FilterFlag::GenderFemale, FilterFlag::GenderOther })
			and not filter.IsSet({ FilterFlag::GenderMale, FilterFlag::GenderFemale, FilterFlag::GenderOther }))
		{
			auto [name, gender, _] = _metaData.gender.Get();
			switch (gender)
			{
			case ConventionalGender::Male:
				if (not filter.IsSet(FilterFlag::GenderMale))
					return false;
				break;
			case ConventionalGender::Female:
				if (not filter.IsSet(FilterFlag::GenderFemale))
					return false;
				break;
			case ConventionalGender::Nonbinary:
			case ConventionalGender::Hermaphrodite:
				if (not filter.IsSet(FilterFlag::GenderOther))
					return false;
				break;
			default:
				return false;
			}
		}

		if (filter.IsSet(FilterFlag::New) and not _metaData.IsNew())
			return false;
		if (filter.IsSet(FilterFlag::Starred) and not _userSettings.HasFlag(AssetUserSettings::Flag::Favorite))
			return false;
		if (filter.IsSet(FilterFlag::Chats) and _chatCount == 0)
			return false;
		if (filter.IsSet(FilterFlag::Voiced) and not _metaData.hasVoice)
			return false;
		if (not filter.IsSet(FilterFlag::SourceCreated) and not _userSettings.HasFlag(AssetUserSettings::Flag::Imported))
			return false;
		if (not filter.IsSet(FilterFlag::SourceImported) and _userSettings.HasFlag(AssetUserSettings::Flag::Imported))
			return false;

		return true;
	}

	bool CoverCard::MatchesSearch(const SearchQuery& query) const noexcept
	{
		return query.empty() or _searchIndex->Match(query);
	}

	bool CoverCard::MatchesTags(std::unordered_set<fig::string> tags) const noexcept
	{
		for (auto& tag : tags)
		{
			if (auto itFind = std::ranges::find(_metaData.tags, tag, [](auto&& t) { return lcase(t); }); itFind == std::ranges::end(_metaData.tags))
				return false;
		}
		return true;
	}

	void CoverCard::SetCardSize(CardSize cardSize)
	{
		_cardSize = cardSize;

		if (cardSize == CardSize::Half)
			SetSize(Small::Width, Small::Height);
		else
			SetSize(Large::Width, Large::Height);

		if (_pHiddenBG)
			_pHiddenBG->FillParent();

		if (!_bInitialized)
			return;

		switch (cardSize)
		{
		default:
			_fZoomExpand = toF(Constants::GUI::Cards::Full::ZoomPixels);
			break;
		case CardSize::Half:
			_fZoomExpand = toF(Constants::GUI::Cards::Half::ZoomPixels);
			break;
		}

		RefreshState();
	}

	void CoverCard::RefreshState()
	{
		auto bHidden = _bHidden or !_bImageLoaded;

		if (bHidden)
		{
			CardImage::SetTexture(nullptr);

			if (_pHiddenBG)
				_pHiddenBG->SetVisible(true);
			if (_pLargeRoot)
				_pLargeRoot->SetVisible(false);
			if (_pSmallRoot)
				_pSmallRoot->SetVisible(false);
			if (_pCounterBG)
				_pCounterBG->SetVisible(false);
			if (_pNewIndicator)
				_pNewIndicator->SetVisible(false);
			if (_pDefaultIndicator)
				_pDefaultIndicator->SetVisible(false);
			if (_pVoiceBG)
				_pVoiceBG->SetVisible(false);
		}
		else
		{
			if (_pHiddenBG)
				_pHiddenBG->SetVisible(false);
			if (_pLargeRoot)
				_pLargeRoot->SetVisible(_cardSize == CardSize::Full);
			if (_pSmallRoot)
				_pSmallRoot->SetVisible(_cardSize == CardSize::Half);

			if (_pLargeBorder)
				_pLargeBorder->SetVisible(_pLargeBorder->HasTexture());
			if (_pLargeFooterFade)
				_pLargeFooterFade->SetVisible(non_empty(_largeImageTexture));
			if (_pLargeStar)
				_pLargeStar->SetVisible(_userSettings.HasFlag(AssetUserSettings::Flag::Favorite));
			if (_pSmallBorder)
				_pSmallBorder->SetVisible(_pSmallBorder->HasTexture());
			if (_pSmallFooterFade)
				_pSmallFooterFade->SetVisible(non_empty(_smallImageTexture));
			if (_pSmallStar)
				_pSmallStar->SetVisible(_userSettings.HasFlag(AssetUserSettings::Flag::Favorite));

			if (_pCounterBG)
			{
				_pCounterBG->SetVisible(true);
				if (_cardSize == CardSize::Full)
					_pCounterBG->SetPosition(Large::Tags::Margin, Large::Tags::Margin);
				else
					_pCounterBG->SetPosition(6, 6);
			}

			if (_pNewIndicator)
			{
				_pNewIndicator->SetVisible(_metaData.IsNew());

				if (_cardSize == CardSize::Full)
					_pNewIndicator->SetPosition(Large::Tags::Margin + (_pCounterBG ? _pCounterBG->GetWidth() + 4 : 0), Large::Tags::Margin);
				else
					_pNewIndicator->SetPosition(6 + (_pCounterBG ? _pCounterBG->GetWidth() + 4 : 0), 6);
			}

			if (_pDefaultIndicator)
			{
				_pDefaultIndicator->SetVisible(_userSettings.flags.IsSet(AssetUserSettings::Flag::Default));

				if (_cardSize == CardSize::Full)
					_pDefaultIndicator->SetPosition(Large::Tags::Margin, Large::Tags::Margin);
				else
					_pDefaultIndicator->SetPosition(6, 6);
			}

			if (_pVoiceBG)
			{
				_pVoiceBG->SetVisible(_metaData.hasVoice);

				if (_cardSize == CardSize::Full)
					_pVoiceBG->SetPosition(Large::Tags::Margin, Large::Tags::Margin + 32);
				else
					_pVoiceBG->SetPosition(6, 6 + 32);
			}

			RefreshImage();
		}
	}

	void CoverCard::OnSize()
	{
		if (_pErrorIcon)
		{
			float scale = _cardSize == CardSize::Full ? 1.0f : 0.75f;
			_pErrorIcon->SetSize(toI(_pErrorIcon->GetTextureSize().x * scale), toI(_pErrorIcon->GetTextureSize().y * scale));
			_pErrorIcon->Center();
		}
		CardImage::OnSize();
	}

	void CoverCard::RefreshImage()
	{
		if (_cardSize == CardSize::Full)
		{
			if (!_largeImageTexture.empty())
				CardImage::SetTexture(_largeImageTexture.get());
			else if (!_bHasError)
				CardImage::SetTexture(_pDefaultTexture);
		}
		else
		{
			if (!_smallImageTexture.empty())
				CardImage::SetTexture(_smallImageTexture.get());
			else if (!_bHasError)
				CardImage::SetTexture(_pDefaultTexture);
		}
	}

	void CoverCard::ShowTags(bool bEnable)
	{
		if (_bEnableTags == bEnable)
			return;
		_bEnableTags = bEnable;

		if (!_bInitialized)
			return;

		_pTagsRoot->SetVisible(bEnable);
		if (_bEnableTags)
		{
			CreatePendingTags();

			auto height = Large::FooterHeight + Large::Tags::RowHeight * _tagRows;
			_pLargeFooter->SetHeight(height);
			_pLargeFooter->SetY(Large::Height - height);
			_pLargeFooterFade->FillParent();
		}
		else
		{
			_pLargeFooter->SetHeight(Large::FooterHeight);
			_pLargeFooter->SetY(Large::Height - Large::FooterHeight);
			_pLargeFooterFade->FillParent();
		}

		_pLargeLabel->SetY(Large::FooterHeight - Large::InnerMargin - 64 + (_bEnableTags ? 22 : 32));
	}

	void CoverCard::ShowStar(bool bShow)
	{
		if (_pLargeStar)
			_pLargeStar->SetVisible(bShow and !_bHidden);
		if (_pSmallStar)
			_pSmallStar->SetVisible(bShow and !_bHidden);
	}

	void CoverCard::CreatePendingTags()
	{
		if (not _pendingTags.empty() and _bInitialized and _bEnableTags)
		{
			for (auto& tag : _pendingTags)
			{
				if (AddTag(tag.tag, tag.color) == AddTagResult::Stop)
					break;
			}
			_pendingTags.clear();
		}
	}

	void CoverCard::CreatePendingLabel()
	{
		if (not _pendingLabel.empty() and _bInitialized)
		{
			SetLabel(_pendingLabel);
			_pendingLabel.clear();
		}
	}

	void CoverCard::SetHidden(bool bHidden)
	{
		_bHidden = bHidden;
		RefreshState();
	}

	void CoverCard::ResetHoverZoom()
	{
		_bHovered = false;
		_fHoverZoom = 0.0f;
		_fTargetZoom = 0.0f;
		SetZoom(0.0f);
	}

	void CoverCard::SetMetaData(const fig::io::ContentMetaData& metaData) noexcept
	{
		_metaData = metaData;
		ShowNew(metaData.IsNew());
	}

	void CoverCard::SetUserSettings(const AssetUserSettings& userSettings) noexcept
	{
		_userSettings = userSettings;
		ShowStar(userSettings.HasFlag(AssetUserSettings::Flag::Favorite));
		ShowDefault(userSettings.HasFlag(AssetUserSettings::Flag::Default));
	}

	EventResult CoverCard::OnEvent(fig::event& event)
	{
		switch (event.type)
		{
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if (event.button.button == SDL_BUTTON_RIGHT 
				and is_inside(GetRect(), toI(event.button.x), toI(event.button.y))
				and not _bHidden)
			{
				if (_fnMenuDelegate)
					_menuId = _fnMenuDelegate(*this);
				return EventResult::Handled;
			}
			break;
		}

		if (IsUserEvent(event, UserEvent::MenuOpened))
		{
			if (_menuId == event.user.code)
			{
				_bSelected = true;
				return EventResult::Continue;
			}
		}
		else if (IsUserEvent(event, UserEvent::MenuClosed))
		{
			if (_menuId == event.user.code)
			{
				_bSelected = false;
				return EventResult::Continue;
			}
		}
		else if (IsUserEvent(event, UserEvent::ScreenDeactivated))
		{
			_bSelected = false;
			ResetHoverZoom();
			return EventResult::Continue;
		}

		return EventResult::Pass;
	}
}