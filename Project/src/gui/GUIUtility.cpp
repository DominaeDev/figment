#include <pch.h>
#include <algorithm>
#include <c_resource.h>
#include <tuple>
#include <cassert>
#include <SDL3_image/SDL_image.h>

#include "gui/GUIUtility.h"
#include "gui/AppResources.h"
#include "io/FileUtility.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>

namespace fig
{
	static constexpr int32_t pixel_stride(SDL_PixelFormat format)
	{
		switch (format)
		{
		case SDL_PIXELFORMAT_RGB24:
			return 3;
		case SDL_PIXELFORMAT_RGBA32:
		case SDL_PIXELFORMAT_RGBA8888:
		case SDL_PIXELFORMAT_ARGB8888:
		case SDL_PIXELFORMAT_XRGB8888:
			return 4;
		default:
			assert(false);
			return 3;
		}
	}

	fig::sdl::Texture CreateTexture(fig::renderer_ptr pRenderer, fig::surface_ptr pSurface)
	{
		if (!pSurface)
			return {};

		auto pTexture = SDL_CreateTextureFromSurface(pRenderer, pSurface);
		return fig::sdl::Texture::from_ptr(pTexture);
	}

	fig::sdl::Texture CreateTexture(fig::renderer_ptr pRenderer, const fig::sdl::Surface& surface)
	{
		if (surface.empty())
			return {};

		auto pTexture = SDL_CreateTextureFromSurface(pRenderer, surface.get());
		return fig::sdl::Texture::from_ptr(pTexture);
	}

	std::optional<fig::sdl::Surface> LoadImageFromMemory(fig::byte_span data)
	{
		SDL_IOStream* io = SDL_IOFromConstMem(data.data(), data.size());
		if (!io)
			return std::nullopt;

		SDL_Surface* pSurface = IMG_Load_IO(io, true);
		if (!pSurface)
			return std::nullopt;

		return fig::sdl::Surface::from_ptr(pSurface);
	}

	std::optional<fig::sdl::Surface> LoadImage(fig::path filename)
	{
		try
		{
			auto pSurface = IMG_Load(filename.u8string().c_str());
			if (!pSurface)
				return std::nullopt;
			
			// Convert unsupported pixel formats
			switch (pSurface->format)
			{
			case SDL_PIXELFORMAT_RGB24:
			case SDL_PIXELFORMAT_RGBA32:
			case SDL_PIXELFORMAT_RGBA8888:
				break;
			case SDL_PIXELFORMAT_INDEX8:
			{
				if (auto pConverted = SDL_ConvertSurface(pSurface, SDL_PIXELFORMAT_RGB24))
				{
					SDL_free(pSurface);
					pSurface = pConverted;
				}
				else
					return std::nullopt;
			}
			break;
			default:
			{
				if (auto pConverted = SDL_ConvertSurface(pSurface, SDL_PIXELFORMAT_RGBA8888))
				{
					SDL_free(pSurface);
					pSurface = pConverted;
				}
				else
					return std::nullopt;
			}
			}

			return fig::make_cresource<fig::sdl::Surface>(pSurface);
		}
		catch (...)
		{
			return std::nullopt;
		}
	}

	fig::sdl::Surface LoadAndResizeImage(fig::path filename, int32_t width, int32_t height, ImageFit fit)
	{
		try
		{
			fig::sdl::Surface surface;
			surface.reset(IMG_Load(filename.u8string().c_str()));

			if (!surface)
				return {};

			return ScaleSurface(surface, width, height, fit);
		}
		catch (...)
		{
			return {};
		}
	}

	static void StretchSurface(SDL_Surface* pSource, const fig::rect& srcRect, SDL_Surface* pTarget, const fig::rect& dstRect, ScaleMode scaleMode)
	{
		if (scaleMode == ScaleMode::Nearest)
		{
			if (not SDL_StretchSurface(pSource, &srcRect, pTarget, &dstRect, SDL_SCALEMODE_NEAREST))
				SDL_Log("Couldn't resize surface: %s", SDL_GetError());
		}
		else if (scaleMode == ScaleMode::Linear and pixel_stride(pTarget->format) == 4)
		{
			if (not SDL_StretchSurface(pSource, &srcRect, pTarget, &dstRect, SDL_SCALEMODE_LINEAR))
				SDL_Log("Couldn't resize surface: %s", SDL_GetError());
		}
		else
		{
			if (srcRect.w <= 0 || srcRect.h <= 0 || dstRect.w <= 0 || dstRect.h <= 0)
				return;

			assert(pSource->format == pTarget->format);

			auto stride = pixel_stride(pSource->format);
			auto order = SDL_PIXELORDER(pSource->format);
			auto pSourcePixels = static_cast<const uint8_t*>(pSource->pixels) + srcRect.y * pSource->pitch + srcRect.x * stride;
			auto pTargetPixels = static_cast<uint8_t*>(pTarget->pixels) + dstRect.y * pTarget->pitch + dstRect.x * stride;

			stbir_filter filter;
			if (scaleMode == ScaleMode::Box)
				filter = STBIR_FILTER_BOX;
			else if (scaleMode == ScaleMode::Mitchell)
				filter = STBIR_FILTER_MITCHELL;
			else
				filter = STBIR_FILTER_DEFAULT;

			stbir_pixel_layout layout;
			switch (order)
			{
			case SDL_PACKEDORDER_XBGR:
			case SDL_PACKEDORDER_ABGR:
				layout = (stride == 4 ? STBIR_ABGR : STBIR_BGR);
				break;
			case SDL_PACKEDORDER_BGRX:
			case SDL_PACKEDORDER_BGRA:
				layout = (stride == 4 ? STBIR_BGRA : STBIR_BGR);
				break;
			case SDL_PACKEDORDER_XRGB:
			case SDL_PACKEDORDER_ARGB:
				layout = (stride == 4 ? STBIR_ARGB : STBIR_RGB);
				break;
			case SDL_PACKEDORDER_RGBX:
			case SDL_PACKEDORDER_RGBA:
				layout = (stride == 4 ? STBIR_RGBA : STBIR_RGB);
				break;
			default:
				assert(false);
				break;
			}

			stbir_resize(
				pSourcePixels, srcRect.w, srcRect.h, pSource->pitch,
				pTargetPixels, dstRect.w, dstRect.h, pTarget->pitch,
				layout, STBIR_TYPE_UINT8, STBIR_EDGE_CLAMP, filter);
		}
	}

	fig::sdl::Surface ScaleSurface(const fig::sdl::Surface& surface, int32_t width, int32_t height, ImageFit fit, ScaleMode scaleMode)
	{
		auto pSurface = surface.get();
		if (pSurface == nullptr || width <= 0 || height <= 0)
			return {};

		fig::sdl::Surface pScaledSurface(width, height, surface->format);

		// Exceptions
		if (surface->w == width and surface->h == height)
			fit = ImageFit::None;
		if (fit == ImageFit::SquarePortrait and pSurface->w > pSurface->h) //! @todo: handle landscape aspect ratio
			fit = ImageFit::Outside;

		if (fit == ImageFit::None)
		{
			fig::rect srcRect { 0, 0, pSurface->w, pSurface->h };
			fig::rect dstRect { 0, 0, width, height };
			SDL_BlitSurface(pSurface, &srcRect, pScaledSurface.get(), &dstRect);
		}
		else if (fit == ImageFit::Stretch)
		{
			fig::rect srcRect { 0, 0, pSurface->w, pSurface->h };
			fig::rect dstRect { 0, 0, width, height };
			StretchSurface(pSurface, srcRect, pScaledSurface.get(), dstRect, scaleMode);
		}
		else if (fit == ImageFit::SquarePortrait)
		{
			constexpr float fContract = 0.05f;
			float size = std::max(toF(pSurface->w) * (1.0f - 2.0f * fContract), 128.0f);
			float offset = std::min(toF(pSurface->w) * fContract, std::max(toF(pSurface->h) - toF(pSurface->w) * fContract, 0.0f));
			fig::rect srcRect { toI(offset), toI(offset), toI(size), toI(size) };
			fig::rect dstRect { 0, 0, width, height };
			StretchSurface(pSurface, srcRect, pScaledSurface.get(), dstRect, scaleMode);
		}
		else
		{
			float srcWidth = toF(pSurface->w);
			float srcHeight = toF(pSurface->h);

			float scale;
			if (fit == ImageFit::Inside)
				scale = std::min(toF(width) / srcWidth, toF(height) / srcHeight);
			else if (fit == ImageFit::Outside || fit == ImageFit::Portrait)
				scale = std::max(toF(width) / srcWidth, toF(height) / srcHeight);
			else
				scale = 1.0f;

			float newWidth = srcWidth * scale;
			float newHeight = srcHeight * scale;
			float newX = std::roundf(-0.5f * (newWidth - width));
			float newY = std::roundf(-0.5f * (newHeight - height));
			if (fit == ImageFit::Portrait)
				newY = 0;

			fig::rect srcRect { 0, 0, pSurface->w, pSurface->h };
			fig::rect dstRect { toI(newX), toI(newY), toI(newWidth), toI(newHeight) };

			if (fit != ImageFit::Inside)
			{
				srcRect.x = std::max(toI(-newX / scale), 0);
				srcRect.y = std::max(toI(-newY / scale), 0);
				srcRect.w = std::min(srcRect.w - srcRect.x, toI(toF(width) / scale));
				srcRect.h = std::min(srcRect.h - srcRect.y, toI(toF(height) / scale));
			}

			// clip src
			fig::rect tmp;
			fig::rect fullRect { 0, 0, pSurface->w, pSurface->h };
			if (SDL_GetRectIntersection(&srcRect, &fullRect, &tmp))
				srcRect = tmp;

			// clip dst
			fig::rect fixedRect { 0, 0, width, height };
			if (SDL_GetRectIntersection(&dstRect, &fixedRect, &tmp))
				dstRect = tmp;

			StretchSurface(pSurface, srcRect, pScaledSurface.get(), dstRect, scaleMode);
		}

		return pScaledSurface;
	}

	void AlphaToMask(fig::path filename)
	{
		auto pMask = IMG_Load(filename.u8string().c_str());
		if (not (bool)pMask)
			return;

		if (SDL_LockSurface(pMask))
		{
			auto pixels = pMask->pixels;
			fig::bytes data(pMask->w * pMask->h);
			for (size_t i = 0; i < toUZ(pMask->w * pMask->h); ++i)
				data.data()[i] = ((std::byte*)pixels)[i * (pixel_stride(pMask->format))];
			fig::io::WriteFile("./mask.bin", data);
			SDL_UnlockSurface(pMask);
		}
	}

	bool MaskCorners(fig::sdl::Surface& surface, MaskType mask)
	{
		auto pImage = surface.get();
		if (pImage == nullptr || pImage->w <= 0 || pImage->h <= 0)
			return false;

		// Load mask
		auto pMask = AppResources::GetMask(mask);
		if (!pMask)
			return false;

		// Convert to RGBA
		if (pImage->format != SDL_PIXELFORMAT_RGBA8888)
		{
			if (auto newSurface = SDL_ConvertSurface(pImage, SDL_PIXELFORMAT_RGBA8888))
			{
				surface.reset(newSurface);
				pImage = newSurface;
			}
		}

		const uint8_t* mask_pixels = pMask->pixels.data();
		size_t mask_width = pMask->width;
		size_t mask_pitch = mask_width;
		size_t corner_size = mask_width / 2;

		if (SDL_LockSurface(pImage))
		{
			auto pixels = (uint8_t*)pImage->pixels;
			auto stride = pixel_stride(pImage->format);
			
			const std::tuple<size_t, size_t, size_t, size_t> offsets[4] {
				/* Top left */		{ 0, 0, 0, 0 },
				/* Top right  */	{ corner_size, 0, pImage->w - corner_size, 0 },
				/* Bottom left */	{ 0, corner_size, 0, pImage->h - corner_size },
				/* Bottom right */	{ corner_size, corner_size, pImage->w - corner_size, pImage->h - corner_size },
			};

			for (auto& offset : offsets)
			{
				std::pair<size_t, size_t> msk_offset { std::get<0>(offset), std::get<1>(offset) };
				std::pair<size_t, size_t> img_offset { std::get<2>(offset), std::get<3>(offset) };
				
				for (int32_t y = 0; y < corner_size; ++y)
				{
					size_t msk_row = (y + msk_offset.second) * mask_pitch;
					size_t img_row = (y + img_offset.second) * pImage->pitch;
					for (size_t x = 0; x < corner_size; ++x)
					{
						auto& p = pixels[img_row + ((x + img_offset.first) * stride) + 0];
						auto& m = mask_pixels[msk_row + (x + msk_offset.first)];

						p = (uint8_t)((uint16_t)p * m / 255);
					}
				}
			}
			SDL_UnlockSurface(pImage);
		}

		return true;
	}

	fig::sdl::Surface CreateCoverImage(const fig::sdl::Surface& surface, bool bAlpha) 
	{
		if (surface.empty())
			return {};

		int32_t expandX = Constants::GUI::Cards::Full::ZoomPixels * 2;
		int32_t expandY = toI(std::ceilf(toF(Constants::GUI::Cards::Full::ZoomPixels * 2) * toF(Constants::GUI::CardHeight) / toF(Constants::GUI::CardWidth)));
		int32_t coverWidth = Constants::GUI::CardWidth + expandX;
		int32_t coverHeight = Constants::GUI::CardHeight + expandY;

		auto pSurface = SDL_CreateSurface(coverWidth, coverHeight, SDL_PIXELFORMAT_RGB24);
		if (not (bool)pSurface)
			return {};
		
		fig::sdl::Surface cover {};
		cover.reset(pSurface);

		// Draw background
		auto pBGImage = AppResources::GetImage(Resource::CARD_BACKGROUND_DEFAULT);
		SDL_BlitSurfaceScaled(pBGImage, NULL, pSurface, NULL, SDL_SCALEMODE_LINEAR);

		auto pScaledImage = ScaleSurface(surface, coverWidth, coverHeight, ImageFit::Portrait, ScaleMode::Box);
		SDL_BlitSurface(pScaledImage.get(), NULL, pSurface, NULL);

		if (bAlpha)
		{
			if (pSurface->format != SDL_PIXELFORMAT_RGBA8888)
			{
				if (auto newSurface = SDL_ConvertSurface(pSurface, SDL_PIXELFORMAT_RGBA8888)) // Add alpha channel
				{
					SDL_DestroySurface(pSurface);
					cover.reset(newSurface);
				}
			}
		}

		return cover;
	}

	fig::sdl::Surface CreateSquarePortrait(const fig::sdl::Surface& surface)
	{
		auto pSurface = SDL_CreateSurface(Constants::Data::SmallPortraitWidth, Constants::Data::SmallPortraitHeight, SDL_PIXELFORMAT_RGB24);
		if (not (bool)pSurface)
			return {};

		// Draw background
		auto pBGImage = AppResources::GetImage(Resource::SQUARE_BACKGROUND_DEFAULT);
		SDL_BlitSurface(pBGImage, NULL, pSurface, NULL);

		auto pScaledImage = ScaleSurface(surface, pSurface->w, pSurface->w, ImageFit::SquarePortrait, ScaleMode::Mitchell);
		SDL_BlitSurface(pScaledImage.get(), NULL, pSurface, NULL);
		return fig::sdl::Surface::from_ptr(pSurface);
	}

	fig::sdl::Surface CreateThumbnail(const fig::sdl::Surface& surface, int32_t width, int32_t height)
	{
		auto pSurface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGB24);
		if (not (bool)pSurface)
			return {};

		// Fill black
		SDL_FillSurfaceRect(pSurface, NULL, SDL_MapRGB(SDL_GetPixelFormatDetails(pSurface->format), NULL, 0xFF, 0xFF, 0xFF));

		auto pScaledImage = ScaleSurface(surface, pSurface->w, pSurface->h, width > height ? ImageFit::Outside : ImageFit::Portrait, ScaleMode::Mitchell);
		SDL_BlitSurface(pScaledImage.get(), NULL, pSurface, NULL);
		return fig::sdl::Surface::from_ptr(pSurface);
	}

	fig::sdl::Surface CreateProfileImage(const fig::sdl::Surface& surface)
	{
		if (not surface.empty())
		{
			auto width = Constants::Data::ProfileImageWidth;
			auto height = Constants::Data::ProfileImageHeight;

			if (auto pSurface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGB24))
			{
				if (surface->w == width and surface->h == height)
				{
					fig::rect srcRect { 0, 0, surface->w, surface->h };
					fig::rect dstRect { 0, 0, width, height };
					SDL_BlitSurface(surface.get(), &srcRect, pSurface, &dstRect);
				}
				else
				{
					fig::rect srcRect { 0, 0, surface->w, surface->h };
					fig::rect dstRect { 0, 0, width, height };
					SDL_StretchSurface(surface.get(), &srcRect, pSurface, &dstRect, SDL_SCALEMODE_LINEAR);
				}
				return fig::sdl::Surface::from_ptr(pSurface);
			}
		}
		return {};
	}

	fig::sdl::Surface CreateSurfaceFromBytes(int16_t width, int16_t height, ImageFormat format, fig::byte_span data)
	{
		if (width <= 0 || height <= 0 || format == ImageFormat::Undefined)
			return {};

		int depth;
		switch (format)
		{
			case ImageFormat::RGB24: depth = 3; break;
			case ImageFormat::RGBA32: depth = 4; break;
			default:
				return {}; // Error
		}

		if (toUZ(width * height * depth) != data.size())
			return {}; // Invalid data length

		try
		{
			// Create SDL surface
			fig::surface_ptr pSurface = SDL_CreateSurface(width, height, to_sdl_format(format));
			if (!pSurface)
				return {};

			// Write pixel data
			if (SDL_LockSurface(pSurface))
			{
				std::memcpy(pSurface->pixels, data.data(), data.size());
				SDL_UnlockSurface(pSurface);

				return std::move(fig::sdl::Surface::from_ptr(pSurface));
			}
		}
		catch (...)
		{
		}
		return {};
	}

	fig::sdl::Surface CreateSurfaceFromTexture(fig::renderer_ptr pRenderer, fig::texture_ptr pTexture)
	{
		SDL_Texture* pPrevTarget = SDL_GetRenderTarget(pRenderer);
		SDL_SetRenderTarget(pRenderer, pTexture);
		SDL_Surface* pSurface = SDL_RenderReadPixels(pRenderer, NULL);
		if (pSurface->format != SDL_PIXELFORMAT_RGBA8888)
		{
			if (auto pConverted = SDL_ConvertSurface(pSurface, SDL_PIXELFORMAT_RGBA8888))
			{
				SDL_free(pSurface);
				pSurface = pConverted;
			}
		}
		SDL_SetRenderTarget(pRenderer, pPrevTarget);
		return fig::make_cresource<fig::sdl::Surface>(pSurface);
	}

	fig::sdl::Surface CreateSurfaceFromTexture(fig::renderer_ptr pRenderer, fig::texture_ptr pTexture, int32_t width, int32_t height, ImageFit fit, ScaleMode scaleMode)
	{
		SDL_Texture* pTargetTexture = SDL_CreateTexture(pRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, pTexture->w, pTexture->h);
		SDL_Texture* pPreviousTarget = SDL_GetRenderTarget(pRenderer);

		SDL_BlendMode previousBlendMode = SDL_BLENDMODE_BLEND;
		SDL_GetTextureBlendMode(pTexture, &previousBlendMode);
		SDL_SetTextureBlendMode(pTexture, SDL_BLENDMODE_NONE);

		SDL_Surface* pSurface = nullptr;
		if (pTargetTexture and SDL_SetRenderTarget(pRenderer, pTargetTexture))
		{
			SDL_RenderTexture(pRenderer, pTexture, nullptr, nullptr);
			pSurface = SDL_RenderReadPixels(pRenderer, nullptr);
		}

		SDL_SetRenderTarget(pRenderer, pPreviousTarget);
		SDL_SetTextureBlendMode(pTexture, previousBlendMode);
		SDL_DestroyTexture(pTargetTexture);

		auto surface = fig::make_cresource<fig::sdl::Surface>(pSurface);
		return ScaleSurface(surface, width, height, fit, scaleMode);
	}

	fig::string TruncateTextByWidth(fig::font& font, fig::string_view text, int32_t maxWidth)
	{
		if (maxWidth == 0 or text.empty())
			return fig::string { text };

		auto with_ellipsis = [](fig::string_view text, size_t utf8_length) -> fig::string {
			const char* pText = &text[0];
			for (size_t i = 1; i < utf8_length; ++i)
				SDL_StepUTF8(&pText, NULL);

			return fig::string { text.substr(0, ptrdiff_t(pText) - ptrdiff_t(&text[0])) } + "\u2026";
		};

		int32_t w, h;
		if (TTF_GetStringSize(&font, text.data(), 0, &w, &h) and w <= maxWidth)
			return fig::string { text };

		fig::string testString;
		testString.reserve(text.length());
		size_t pos = 1;
		for (; pos < text.length(); pos += 6)
		{
			testString = with_ellipsis(text, pos);
			if (TTF_GetStringSize(&font, testString.c_str(), 0, &w, &h) and w > maxWidth)
				break;
		}

		--pos;
		for (; pos > 0; --pos)
		{
			testString = with_ellipsis(text, pos);
			if (TTF_GetStringSize(&font, testString.c_str(), 0, &w, &h) and w <= maxWidth)
				return testString;
		}
		return fig::string { text };
	}

	fig::point MeasureText(fig::font& font, fig::string_view text)
	{
		int w, h;
		if (TTF_GetStringSize(&font, text.data(), text.length(), &w, &h))
			return fig::point { w, h };
		return {};
	}

	fig::rect ScaleToFit(const fig::rect& srcRect, const fig::rect& dstRect, ImageFit fit)
	{
		if (srcRect.w == 0 or srcRect.h == 0)
			return dstRect;

		switch (fit)
		{
		default:
		case ImageFit::None:
			return fig::rect {
				dstRect.x,
				dstRect.y,
				srcRect.w,
				srcRect.h,
			};

		case ImageFit::Stretch:
			return dstRect;

		case ImageFit::Inside:
		{
			float fScale = std::min(static_cast<float>(dstRect.w) / srcRect.w, static_cast<float>(dstRect.h) / srcRect.h);
			int32_t width = static_cast<int32_t>(srcRect.w * fScale);
			int32_t height = static_cast<int32_t>(srcRect.h * fScale);
			return fig::rect {
				dstRect.x + (dstRect.w - width) / 2,
				dstRect.y + (dstRect.h - height) / 2,
				width,
				height,
			};
		}
		case ImageFit::Outside:
		{
			float fScale = std::max(static_cast<float>(dstRect.w) / srcRect.w, static_cast<float>(dstRect.h) / srcRect.h);
			int32_t width = static_cast<int32_t>(srcRect.w * fScale);
			int32_t height = static_cast<int32_t>(srcRect.h * fScale);
			return fig::rect {
				dstRect.x + (dstRect.w - width) / 2,
				dstRect.y + (dstRect.h - height) / 2,
				width,
				height,
			};
		}
		case ImageFit::Portrait:
		{
			float fScale = std::max(static_cast<float>(dstRect.w) / srcRect.w, static_cast<float>(dstRect.h) / srcRect.h);
			int32_t width = static_cast<int32_t>(srcRect.w * fScale);
			int32_t height = static_cast<int32_t>(srcRect.h * fScale);
			return fig::rect {
				dstRect.x + (dstRect.w - width) / 2,
				dstRect.y,
				width,
				height,
			};
		}
		case ImageFit::SquarePortrait:
		{
			float fScale = std::min(std::max(static_cast<float>(dstRect.w) / static_cast<float>(srcRect.w), static_cast<float>(dstRect.h) / static_cast<float>(srcRect.h)), 1.0f) * 1.10f;
			int32_t width = static_cast<int32_t>(static_cast<float>(srcRect.w) * fScale);
			int32_t height = static_cast<int32_t>(static_cast<float>(srcRect.h) * fScale);
			return fig::rect {
				dstRect.x + (dstRect.w - width) / 2, // Centered
				dstRect.y + (dstRect.h * 2 - height) / 4, // Upper half
				width,
				height,
			};
		}
		} // switch
	}

	fig::rect AlignRect(const fig::rect& srcRect, const fig::rect& dstRect, ImageAlignment alignment)
	{
		fig::rect alignedRect = srcRect;
		switch (alignment)
		{
		case ImageAlignment::Center:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) / 2;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) / 2;
			break;
		case ImageAlignment::NorthWest:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::North:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) / 2;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::NorthEast:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::West:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) / 2;
			break;
		case ImageAlignment::East:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) / 2;
			break;
		case ImageAlignment::SouthWest:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		case ImageAlignment::South:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) / 2;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		case ImageAlignment::SouthEast:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		}
		return alignedRect;
	}

	fig::rectf AlignRect(const fig::rectf& srcRect, const fig::rectf& dstRect, ImageAlignment alignment)
	{
		fig::rectf alignedRect = srcRect;
		switch (alignment)
		{
		case ImageAlignment::Center:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) * 0.5f;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) * 0.5f;
			break;
		case ImageAlignment::NorthWest:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::North:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) * 0.5f;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::NorthEast:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y;
			break;
		case ImageAlignment::West:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) * 0.5f;
			break;
		case ImageAlignment::East:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y + (dstRect.h - srcRect.h) * 0.5f;
			break;
		case ImageAlignment::SouthWest:
			alignedRect.x = dstRect.x;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		case ImageAlignment::South:
			alignedRect.x = dstRect.x + (dstRect.w - srcRect.w) * 0.5f;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		case ImageAlignment::SouthEast:
			alignedRect.x = dstRect.x + dstRect.w - srcRect.w;
			alignedRect.y = dstRect.y + dstRect.h - srcRect.h;
			break;
		}
		return alignedRect;
	}
}