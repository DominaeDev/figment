#include <pch.h>
#include "gui/Control.h"
#include "gui/Window.h"
#include "gui/Frame.h"
#include "gui/Menu.h"
#include "gui/GUIUtility.h"
#include "gui/Sizer.h"
#include "gui/CustomRenderer.h"
#include "gui/DialogBox.h"
#include "gui/TextInputDialogBox.h"
#include "gui/TexturedBorderRenderer.h"
#include "gui/AppResources.h"

namespace fig::gui
{
	Control::Control(ControlPtr pParent)
	{
		_pParent = pParent;
	}

	Control::Control(ControlPtr pParent, Window* pHostWindow, Frame* pHostFrame) : Control(pParent)
	{
		_renderContext = std::make_shared<ControlRenderContext>(ControlRenderContext {
			.pWindow = pHostWindow->GetSDLWindow().get(),
			.pRenderer = pHostWindow->GetSDLRenderer().get(),
			.pTextEngine = pHostWindow->GetSDLTextEngine().get(),
			.pFrame = pHostFrame,
			.hwnd = SDL_GetWindowID(pHostWindow->GetSDLWindow().get()),
		});
	}

	void Control::Render(fig::renderer_ptr pRenderer)
	{
		if (not _bVisible or _bCulled)
			return;

		static fig::rect* s_pClippingRect = nullptr;
		fig::rect* lastClippingRect = s_pClippingRect;
		fig::rect clippingRect;
		fig::rect cullingRect = expand_rect(GetRect(), 64);

		if (_bClipping)
		{
			fig::rect rect = GetRect();
			if (s_pClippingRect)
				SDL_GetRectIntersection(s_pClippingRect, &rect, &clippingRect);
			else
				clippingRect = rect;

			if (SDL_SetRenderClipRect(pRenderer, &clippingRect))
				s_pClippingRect = &clippingRect;
		}

		// Draw this
		OnRender(pRenderer);

		// Draw children
		for (auto& child : _children)
		{
			auto renderable = dynamic_cast<Control*>(child); //! @todo: remove this cast
			if (renderable)
			{
				if (_bCulling)
				{
					auto childRect = renderable->GetRect();
					bool bVisible = SDL_HasRectIntersection(&cullingRect, &childRect);
					if (child->IsCulled() == bVisible)
						child->Cull(!bVisible);
				}

				renderable->Render(pRenderer);
			}
		}

		if (_bClipping)
		{
			s_pClippingRect = lastClippingRect;
			SDL_SetRenderClipRect(pRenderer, s_pClippingRect);
		}

		DrawBorder(pRenderer);
		OnPostRender();
	}

	void Control::AddTabControl(fig::observer_ptr<ITabControl> pControl)
	{
		if (not HasTabGroup())
			CreateTabGroup();
		_pTabGroup->AddControl(pControl);
	}

	void Control::OnRender(fig::renderer_ptr pRenderer)
	{
		DrawBackground(pRenderer); //! @todo: Move
	}

	void Control::DrawBorder(fig::renderer_ptr pRenderer)
	{
		if (_pBorderRenderer)
			_pBorderRenderer->Render(pRenderer, GetDrawRect());
	}

	fig::color_ref Control::GetForegroundColor() const
	{
		if (!_foregroundColor)
		{
			auto frameParent = dynamic_cast<Control*>(_pParent.get());
			return frameParent ? frameParent->GetForegroundColor() : fig::color_ref::nullref;
		}
		return _foregroundColor;
	}

	fig::color_ref Control::GetBackgroundColor() const
	{
		if (!_backgroundColor.IsDefined())
		{
			auto parentControl = dynamic_cast<Control*>(_pParent.get());
			return parentControl ? parentControl->GetBackgroundColor() : fig::color_ref::nullref;
		}
		return _backgroundColor;
	}

	void Control::DrawBackground(fig::renderer_ptr pRenderer)
	{
		// Custom renderer
		if (_pBGRenderer)
		{
			_pBGRenderer->Render(pRenderer, GetDrawRect());
			return;
		}

		auto bgColor = GetBackgroundColor();
		if (bgColor && bgColor.a() != 0)
		{
			auto rect = to_rectf(GetRect());
			SDL_SetRenderDrawColor(pRenderer, bgColor.r(), bgColor.g(), bgColor.b(), bgColor.a());
			SDL_RenderFillRect(pRenderer, &rect);
		}
	}

	void Control::OnParent()
	{
		LayoutElement::OnParent();

		auto pParent = dynamic_cast<Control*>(_pParent.get());
		if (pParent)
		{
			_renderContext = pParent->GetRenderContext();

			if (!_foregroundColor.IsDefined())
				_foregroundColor = pParent->GetForegroundColor();
			if (!_backgroundColor.IsDefined())
				_backgroundColor = pParent->GetBackgroundColor();
		}
	}

	void Control::OnRemovedChild(ControlPtr pChild)
	{
		if (_pTabGroup)
		{
			if (auto pTabControl = dynamic_cast<ITabControl*>(pChild.get()))
				_pTabGroup->RemoveControl(pTabControl);
		}
	}

	EventResult Control::ProcessEvent(fig::event& event)
	{
		if (not _bEnabled and not IsBroadcastEvent(event))
			return EventResult::Pass;

		EventResult result { EventResult::Pass };

		// Pass to children (in reverse order)
		for (auto it = _children.rbegin(); it != std::rend(_children); ++it)
		{
			Control* pControl = dynamic_cast<Control*>(*it);
			if (pControl)
			{
				result = std::max(result, pControl->ProcessEvent(event));
				if (result == EventResult::Handled)
					return EventResult::Handled;
			}
		}

		// Pass to tab group
		if (result != EventResult::Handled and _pTabGroup and _pTabGroup->ProcessEvent(event))
			return EventResult::Handled;

		// Pass to self
		if (result != EventResult::Handled)
			return OnEvent(event);
		return result;
	}

	void Control::SetBackgroundRenderer(CustomRenderer* pRenderer)
	{
		_pBGRenderer.reset(pRenderer);
	}

	void Control::SetBorderRenderer(CustomRenderer* pRenderer)
	{
		_pBorderRenderer.reset(pRenderer);
	}

	void Control::ClearBackgroundRenderer()
	{
		_pBGRenderer.reset();
	}

	void Control::ClearBorderRenderer()
	{
		_pBorderRenderer.reset();
	}

	void Control::SetVisible(bool bVisible) noexcept
	{ 
		if (_bVisible != bVisible)
		{
			_bVisible = bVisible;
			OnVisibility(_bVisible);
		}
	}

	void Control::SetEnabled(bool bEnabled) noexcept
	{ 
		if (_bEnabled != bEnabled)
		{
			_bEnabled = bEnabled;
			
			// Pass to children
			for (auto& child : _children)
			{
				auto pControl = dynamic_cast<Control*>(child); //! @todo: remove this cast
				if (pControl)
					pControl->SetEnabled(bEnabled);
			}

			OnEnabled(_bEnabled);
		}
	}

	void Control::SetMargins(fig::coord left, fig::coord top, fig::coord right, fig::coord bottom)
	{
		_marginLeft = left;
		_marginTop = top;
		_marginRight = right;
		_marginBottom = bottom;
	}

	void Control::SetMargins(fig::rect rect)
	{
		SetMargins(rect.x, rect.y, rect.w, rect.h);
	}

	fig::rect Control::GetClientRect() const noexcept
	{
		fig::rect clientRect = GetRect();
		clientRect.x += _marginLeft;
		clientRect.y += _marginTop;
		clientRect.w -= _marginLeft + _marginRight;
		clientRect.h -= _marginTop + _marginBottom;
		return clientRect;
	}

	fig::point Control::GetMousePos() const noexcept
	{
		float x, y;
		auto _ = SDL_GetMouseState(&x, &y);
		return fig::point { toI(x), toI(y) };
	}

	std::shared_ptr<Control::ControlRenderContext> Control::GetRenderContext()
	{
		if (_renderContext)
			return _renderContext;

		if (auto pControlParent = dynamic_cast<Control*>(_pParent.get()))
		{
			_renderContext = pControlParent->GetRenderContext();
			return _renderContext;
		}
		return nullptr;
	}

	fig::window_ptr Control::GetSDLWindow() 
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext)
			return _renderContext->pWindow;
		return nullptr;
	}

	fig::renderer_ptr Control::GetSDLRenderer()
	{ 
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext)
			return _renderContext->pRenderer;
		return nullptr;
	}

	fig::renderer_ptr Control::GetSDLRenderer() const
	{
		if (_renderContext)
			return _renderContext->pRenderer;
		return nullptr;
	}

	fig::hwnd Control::GetWindowID() const
	{
		if (_renderContext)
			return _renderContext->hwnd;
		return 0;
	}

	fig::text_engine_ptr Control::GetSDLTextEngine() 
	{ 
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext)
			return _renderContext->pTextEngine;
		return nullptr;
	}

	fig::observer_ptr<Frame> Control::GetOwnerFrame()
	{ 
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext)
			return _renderContext->pFrame;
		return nullptr;
	}

	Menu& Control::CreateMenu() noexcept
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();
		
		if (_renderContext and _renderContext->pFrame)
			return _renderContext->pFrame->CreateMenu();

		assert(false && "No render context");
		static Menu err { nullptr };
		return err; // Error
	}

	CustomRenderer& Control::CreateBorder() noexcept
	{
		auto pBorder = SetBorderRenderer<TexturedBorderRenderer>(Resource::ROUNDED_BORDER_6PX, 8);
		pBorder->SetColor(Color::Border);
		return *pBorder;
	}

	void Control::ShowDialogBox(fig::string_view message, DialogBoxType type, std::function<void(bool)> fnDelegate)
	{
		auto& dlg = CreateDialogBox(message, type, fnDelegate);
		dlg.Show();
	}

	DialogBox& Control::CreateDialogBox(fig::string_view message, DialogBoxType type, std::function<void(bool)> fnDelegate)
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext and _renderContext->pFrame)
		{
			DialogButtons buttons;
			switch (type)
			{
			default:
			case DialogBoxType::Ok:
				buttons = { DialogButton::Ok };
				break;
			case DialogBoxType::OkCancel:
				buttons = { DialogButton::Ok, DialogButton::Cancel };
				break;
			case DialogBoxType::YesNo:
				buttons = { DialogButton::Yes, DialogButton::No };
				break;
			case DialogBoxType::ConfirmCancel:
				buttons = { DialogButton::Confirm, DialogButton::Cancel };
				break;
			}

			return _renderContext->pFrame->CreateModal<DialogBox>(message, buttons, [fnDelegate](auto&& button) {
				if (fnDelegate)
				{
					switch (button)
					{
					case DialogButton::Ok:
					case DialogButton::Yes:
					case DialogButton::Confirm:
						fnDelegate(true);
						break;
					default:
						fnDelegate(false);
						break;
					}
				}
			});
		}

		assert(false && "No render context");
		static DialogBox err { nullptr, {}, {}, {} };
		return err;
	}

	fig::observer_ptr<TabControlGroup> Control::CreateTabGroup()
	{
		_pTabGroup = std::make_unique<TabControlGroup>(this);
		return _pTabGroup.get();
	}

	TextInputDialogBox& Control::ShowTextInputDialogBox(fig::string_view message, std::function<void(fig::string_view)> fnDelegate)
	{
		return ShowTextInputDialogBox(message, {}, fnDelegate);
	}

	TextInputDialogBox& Control::ShowTextInputDialogBox(fig::string_view message, fig::string_view placeholder, std::function<void(fig::string_view)> fnDelegate)
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext and _renderContext->pFrame)
		{
			auto& dialog = _renderContext->pFrame->CreateModal<TextInputDialogBox>(message, fnDelegate);
			dialog.SetPlaceholder(placeholder);
			dialog.Show();
			return dialog;
		}
		
		assert(false && "No render context");
		static TextInputDialogBox err { nullptr, {}, {} };
		return err;
	}

	bool Control::CaptureMouse() noexcept
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext and _renderContext->pFrame)
			return _renderContext->pFrame->CaptureMouse(this);
		
		assert(false && "No render context");
		return false;
	}

	bool Control::HasCapture() const noexcept
	{
		if (_renderContext and _renderContext->pFrame)
			return _renderContext->pFrame->HasCapture(this);
		
		assert(false && "No render context");
		return false;
	}

	bool Control::ReleaseCapture() noexcept
	{
		if (!_renderContext)
			_renderContext = GetRenderContext();

		if (_renderContext and _renderContext->pFrame)
			return _renderContext->pFrame->ReleaseCapture();
		
		assert(false && "No render context");
		return false;
	}
}