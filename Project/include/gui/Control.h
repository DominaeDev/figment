#pragma once

#include "gui/Events.h"
#include "gui/GUITypes.h"
#include "gui/CustomRenderer.h"
#include "gui/LayoutElement.h"
#include "gui/TabControlGroup.h"

namespace fig::gui
{
	class Control : public LayoutElement
	{
	public:
		Control(ControlPtr pParent);
		Control(ControlPtr pParent, Window* pHostWindow, Frame* pHostFrame);
		virtual ~Control() = default;

		virtual void Render(fig::renderer_ptr pRenderer);

		fig::color_ref GetForegroundColor() const;
		fig::color_ref GetBackgroundColor() const;
		inline bool GetClipping() const { return _bClipping; }
		virtual void SetForegroundColor(fig::color_ref color) { _foregroundColor = color; }
		virtual void SetBackgroundColor(fig::color_ref color) { _backgroundColor = color; }
		inline void EnableClipping(bool bEnable) noexcept { _bClipping = bEnable; }
		inline void EnableCulling(bool bEnable) noexcept { _bCulling = bEnable; }

		bool GetVisible() const noexcept { return _bVisible; }
		void SetVisible(bool bVisible) noexcept;
		bool GetEnabled() const noexcept { return _bEnabled; }
		void SetEnabled(bool bEnabled) noexcept;

		virtual EventResult ProcessEvent(fig::event& event);

		void SetBackgroundRenderer(CustomRenderer* pCustom);
		void SetBorderRenderer(CustomRenderer* pCustom);
		fig::observer_ptr<CustomRenderer> GetBackgroundRenderer() { return _pBGRenderer.get(); }
		fig::observer_ptr<CustomRenderer> GetBorderRenderer() { return _pBorderRenderer.get(); }

		template <typename T, typename... Args>
			requires std::derived_from<T, CustomRenderer>
		fig::observer_ptr<T> SetBackgroundRenderer(Args&&... args)
		{
			_pBGRenderer = std::make_unique<T>(std::forward<Args>(args)...);
			return fig::observer_ptr<T>((T*)_pBGRenderer.get());
		}

		template <typename T, typename... Args>
			requires std::derived_from<T, CustomRenderer>
		fig::observer_ptr<T> SetBorderRenderer(Args&&... args)
		{
			_pBorderRenderer = std::make_unique<T>(std::forward<Args>(args)...);
			return fig::observer_ptr<T>((T*)_pBorderRenderer.get());
		}

		void ClearBackgroundRenderer();
		void ClearBorderRenderer();

		void SetMargins(fig::coord left, fig::coord top, fig::coord right, fig::coord bottom);
		void SetMargins(fig::rect rect);
		fig::rect GetClientRect() const noexcept;
		inline void SetMarginLeft(fig::coord margin) noexcept { _marginLeft = margin; }
		inline void SetMarginTop(fig::coord margin) noexcept { _marginTop = margin; }
		inline void SetMarginRight(fig::coord margin) noexcept { _marginRight = margin; }
		inline void SetMarginBottom(fig::coord margin) noexcept { _marginBottom = margin; }
		inline fig::coord GetMarginLeft() const noexcept { return _marginLeft; }
		inline fig::coord GetMarginTop() const noexcept { return _marginTop; }
		inline fig::coord GetMarginRight() const noexcept { return _marginRight; }
		inline fig::coord GetMarginBottom() const noexcept { return _marginBottom; }

		fig::observer_ptr<TabControlGroup> CreateTabGroup();
		fig::observer_ptr<TabControlGroup> GetTabGroup() { return _pTabGroup.get(); }
		fig::observer_ptr<const TabControlGroup> GetTabGroup() const { return _pTabGroup.get(); }
		bool HasTabGroup() const noexcept { return _pTabGroup != nullptr; }
		void AddTabControl(fig::observer_ptr<ITabControl> pControl);

		CustomRenderer& CreateBorder() noexcept;

	protected:
		virtual void OnRender(fig::renderer_ptr pRenderer);
		virtual void OnPostRender() {};
		virtual void OnVisibility(bool bVisible) {};
		virtual void OnEnabled(bool bEnabled) {};
		virtual void OnParent();
		void OnRemovedChild(ControlPtr pChild) override;
		virtual EventResult OnEvent(fig::event& event) { return EventResult::Pass; }

		void DrawBackground(fig::renderer_ptr pRenderer);
		void DrawBorder(fig::renderer_ptr pRenderer);
		inline fig::coord GetMarginHorizontal() const noexcept { return _marginLeft + _marginRight; }
		inline fig::coord GetMarginVertical() const noexcept { return _marginTop + _marginBottom; }

		fig::window_ptr GetSDLWindow();
		fig::renderer_ptr GetSDLRenderer();
		fig::renderer_ptr GetSDLRenderer() const;
		fig::text_engine_ptr GetSDLTextEngine();
		fig::observer_ptr<Frame> GetOwnerFrame();
		fig::hwnd GetWindowID() const;
		fig::point GetMousePos() const noexcept;
		
		Menu& CreateMenu() noexcept;

		enum class DialogBoxType { Ok, OkCancel, YesNo, ConfirmCancel, };
		void ShowDialogBox(fig::string_view message, DialogBoxType type, std::function<void(bool)> fnDelegate = nullptr);
		DialogBox& CreateDialogBox(fig::string_view message, DialogBoxType type, std::function<void(bool)> fnDelegate = nullptr);
		TextInputDialogBox& ShowTextInputDialogBox(fig::string_view message, std::function<void(fig::string_view)> fnDelegate);
		TextInputDialogBox& ShowTextInputDialogBox(fig::string_view message, fig::string_view placeholder, std::function<void(fig::string_view)> fnDelegate);
		
		bool CaptureMouse() noexcept;
		bool HasCapture() const noexcept;
		bool ReleaseCapture() noexcept;

	protected:
		fig::color_ref _foregroundColor {};
		fig::color_ref _backgroundColor {};
		bool _bClipping = false;
		bool _bCulling = false;
		bool _bVisible = true;
		bool _bEnabled = true;

		// Theming
		std::unique_ptr<CustomRenderer> _pBGRenderer;
		std::unique_ptr<CustomRenderer> _pBorderRenderer;
	
		// Margin
		fig::coord _marginLeft = 0;
		fig::coord _marginTop = 0;
		fig::coord _marginRight = 0;
		fig::coord _marginBottom = 0;

		std::unique_ptr<TabControlGroup> _pTabGroup;

	private:
		struct ControlRenderContext
		{
			fig::window_ptr pWindow {};
			fig::renderer_ptr pRenderer {};
			fig::text_engine_ptr pTextEngine {};
			fig::observer_ptr<class Frame> pFrame {};
			fig::hwnd hwnd {};
		};
		std::shared_ptr<ControlRenderContext> _renderContext {};
		std::shared_ptr<ControlRenderContext> GetRenderContext();
	};
}