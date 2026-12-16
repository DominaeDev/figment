#pragma once

#include "gui/GUITypes.h"
#include "io/Asset.h"

namespace fig
{
	inline constexpr fig::rect expand_rect(const fig::rect& rect, int pixels)
	{
		return fig::rect { rect.x - pixels, rect.y - pixels, rect.w + pixels * 2, rect.h + pixels * 2 };
	}

	inline constexpr fig::rectf expand_rect(const fig::rectf& rect, float pixels)
	{
		return fig::rectf { rect.x - pixels, rect.y - pixels, rect.w + pixels * 2.0f, rect.h + pixels * 2.0f };
	}

	inline constexpr fig::rect to_rect(const fig::rectf& rect)
	{
		return fig::rect {
			(int32_t)rect.x,
			(int32_t)rect.y,
			(int32_t)rect.w,
			(int32_t)rect.h
		};
	}

	inline constexpr fig::rectf to_rectf(const fig::rect& rect)
	{
		return fig::rectf {
			(float)rect.x,
			(float)rect.y,
			(float)rect.w,
			(float)rect.h
		};
	}

	inline constexpr bool is_inside(const fig::rect& rect, int x, int y, int expand = 0)
	{
		return x >= rect.x - expand and x < rect.x + rect.w + expand
			and y >= rect.y - expand and y < rect.y + rect.h + expand;
	}

	inline constexpr bool is_inside(const fig::rectf& rect, float x, float y, float expand = 0.0f)
	{
		return x >= rect.x - expand and x < rect.x + rect.w + expand
			and y >= rect.y - expand and y < rect.y + rect.h + expand;
	}

	inline constexpr bool is_inside(const fig::rect& rect, const fig::point& p, int expand = 0)
	{
		return p.x >= rect.x - expand and p.x < rect.x + rect.w + expand
			and p.y >= rect.y - expand and p.y < rect.y + rect.h + expand;
	}

	inline constexpr bool is_inside(const fig::rectf& rect, const fig::pointf& p, float expand = 0.0f)
	{
		return p.x >= rect.x - expand and p.x < rect.x + rect.w + expand
			and p.y >= rect.y - expand and p.y < rect.y + rect.h + expand;
	}

	inline bool is_near(const fig::point& p0, const fig::point& p1, int32_t expand = 8)
	{
		return std::abs(p0.x - p1.x) <= expand and std::abs(p0.y - p1.y) <= expand;
	}

	inline bool is_near(const fig::pointf& p0, const fig::pointf& p1, float expand = 8.0f)
	{
		return std::abs(p0.x - p1.x) <= expand and std::abs(p0.y - p1.y) <= expand;
	}

	inline constexpr SDL_PixelFormat to_sdl_format(ImageFormat format)
	{
		switch (format)
		{
		case ImageFormat::RGB24:
			return SDL_PIXELFORMAT_RGB24;
		case ImageFormat::RGBA32:
			return SDL_PIXELFORMAT_RGBA8888;
		default:
			return SDL_PIXELFORMAT_UNKNOWN;
		}
	}

	enum class ImageFit {
		None,
		Stretch,
		Inside,
		Outside,
		Portrait,
		SquarePortrait,
	};

	enum class ImageAlignment : uint8_t
	{
		Center = 0,
		NorthWest,
		North,
		NorthEast,
		West,
		East,
		SouthWest,
		South,
		SouthEast,
	};

	std::optional<fig::sdl::Surface> LoadImage(fig::path filename);
	std::optional<fig::sdl::Surface> LoadImageFromMemory(fig::byte_span data);
	fig::sdl::Surface LoadAndResizeImage(fig::path filename, int32_t width, int32_t height, ImageFit fit = ImageFit::None);
	enum class ScaleMode { Nearest, Linear, Box, Mitchell };
	fig::sdl::Surface ScaleSurface(const fig::sdl::Surface& surface, int32_t width, int32_t height, ImageFit fit = ImageFit::None, ScaleMode scaleMode = ScaleMode::Linear);
	fig::sdl::Surface CreateCoverImage(const fig::sdl::Surface& surface, bool bAlpha);
	fig::sdl::Surface CreateSquarePortrait(const fig::sdl::Surface& surface);
	fig::sdl::Surface CreateProfileImage(const fig::sdl::Surface& surface);
	fig::sdl::Surface CreateThumbnail(const fig::sdl::Surface& surface, int32_t width, int32_t height);
	fig::sdl::Texture CreateTexture(fig::renderer_ptr pRenderer, fig::surface_ptr pSurface);
	fig::sdl::Texture CreateTexture(fig::renderer_ptr pRenderer, const fig::sdl::Surface& surface);
	fig::sdl::Surface CreateSurfaceFromBytes(int16_t width, int16_t height, ImageFormat format, fig::byte_span data);
	fig::sdl::Surface CreateSurfaceFromTexture(fig::renderer_ptr pRenderer, fig::texture_ptr pTexture);
	fig::sdl::Surface CreateSurfaceFromTexture(fig::renderer_ptr pRenderer, fig::texture_ptr pTexture, int32_t width, int32_t height, ImageFit fit = ImageFit::None, ScaleMode scaleMode = ScaleMode::Linear);
	
	fig::rect ScaleToFit(const fig::rect& srcRect, const fig::rect& dstRect, ImageFit fit);
	fig::rect AlignRect(const fig::rect& srcRect, const fig::rect& dstRect, ImageAlignment alignment);
	fig::rectf AlignRect(const fig::rectf& srcRect, const fig::rectf& dstRect, ImageAlignment alignment);

	bool MaskCorners(fig::sdl::Surface& surface, MaskType style);
	void AlphaToMask(fig::path filename);

	fig::string TruncateTextByWidth(fig::font& font, fig::string_view text, int32_t maxWidth);
	fig::point MeasureText(fig::font& font, fig::string_view text);

	inline bool IsShiftDown()
	{
		auto mod = SDL_GetModState();
		return (mod & SDL_KMOD_SHIFT) != 0 and (mod & SDL_KMOD_CTRL) == 0 and (mod & SDL_KMOD_ALT) == 0;
	}

}
