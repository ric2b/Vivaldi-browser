// Copyright (c) 2017 Vivaldi Technologies AS. All rights reserved.
//
// Copyright 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <map>

#include "ui/views/vivaldi_window_widget_delegate.h"

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/stl_util.h"
#include "build/build_config.h"
#include "browser/vivaldi_browser_finder.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/app_mode/app_mode_utils.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window_state.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/window_sizer/window_sizer.h"
#include "chrome/common/chrome_switches.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/api/vivaldi_utilities/vivaldi_utilities_api.h"
#include "extensions/api/window_private/window_private_api.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "extensions/browser/image_loader.h"
#include "extensions/common/manifest_handlers/icons_handler.h"
#include "extensions/tools/vivaldi_tools.h"
#include "grit/vivaldi_native_resources.h"
#include "third_party/skia/include/core/SkRegion.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/compositor/layer.h"
#include "ui/devtools/devtools_connector.h"
#include "ui/events/base_event_utils.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/image/image_family.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/background.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/non_client_view.h"
#include "ui/wm/core/easy_resize_window_targeter.h"

#include "ui/views/vivaldi_window_frame_view.h"
#include "ui/vivaldi_browser_window.h"
#include "ui/vivaldi_quit_confirmation_dialog.h"
#include "ui/vivaldi_ui_utils.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"
#include "vivaldi/ui/vector_icons/vector_icons.h"

#if defined(USE_AURA)
#include "ui/aura/window.h"
#endif

#if BUILDFLAG(IS_WIN)
#include "browser/win/vivaldi_utils.h"
#endif  // BUILDFLAG(IS_WIN)

#define TOPLEVEL_MINIMUM_WIDTH \
  500  // Minimum width for main window, popups and Settings.
#define TOPLEVEL_MINIMUM_HEIGHT \
  400  // Minimum height for main window, popups and Settings.

namespace {

// Make sure we answer correctly for ClientView::CanClose to make sure the exit
// sequence is started when closing a BrowserWindow. See comment in
// fast_unload_controller.h.
class VivaldiWindowClientView : public views::ClientView {
 public:
  VivaldiWindowClientView(views::Widget* widget,
                          views::View* contents_view,
                          VivaldiBrowserWindow* window)
      : views::ClientView(widget, contents_view), window_(window) {}
  VivaldiWindowClientView(const VivaldiWindowClientView&) = delete;
  VivaldiWindowClientView& operator=(const VivaldiWindowClientView&) = delete;

  // views::ClientView:
  views::CloseRequestResult OnWindowCloseRequested() override {
    views::CloseRequestResult result =
        (window_->ConfirmWindowClose()
             ? views::CloseRequestResult::kCanClose
             : views::CloseRequestResult::kCannotClose);
    return result;
  }

  // Reimplemented to prevent windows to be resized into "nothing" by mistake.
  // A typical issue is a tiny window with a blocking dialog inside.
  // On X11 this value is forwarded as a hint to the WM for its resize actions
  // using mouse and more. See VB-104294.
  // This size is used by settings, regular windows and popups.
  // Size increased from 100x100 to the defined values with VB-118699
  gfx::Size GetMinimumSize() const override {
    return gfx::Size(TOPLEVEL_MINIMUM_WIDTH, TOPLEVEL_MINIMUM_HEIGHT);
  }

 private:
  const raw_ptr<VivaldiBrowserWindow> window_;
};

#if !BUILDFLAG(IS_WIN)
const int kLargeIconSizeViv = 256;
const int kSmallIconSizeViv = 16;
#endif

class VivaldiSplashBackground : public views::Background {
 public:
  explicit VivaldiSplashBackground(SkColor top_color,
                                   SkColor bottom_color,
                                   SkColor text_color,
                                   const gfx::VectorIcon* icon,
                                   SkColor icon_color)
      : top_color_(top_color),
        bottom_color_(bottom_color),
        text_color_(text_color),
        icon_(icon),
        icon_color_(icon_color) {}

  VivaldiSplashBackground(const VivaldiSplashBackground&) = delete;
  VivaldiSplashBackground& operator=(const VivaldiSplashBackground&) = delete;

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const gfx::Rect& b = view->GetContentsBounds();

    cc::PaintFlags flags;

    if (top_color_ != bottom_color_) {
      // 2 points for the gradient - top and bottom.
      SkPoint points[2] = {SkPoint{}, SkPoint::Make(0, b.height())};

      // Force colors to be fully opaque.
      SkColor opaque_top = SkColorSetA(top_color_, 0xFF);
      SkColor opaque_bottom = SkColorSetA(bottom_color_, 0xFF);

      // Convert to SkColor4f - top and bottom gradient colors.
      SkColor4f colors[2] = {SkColor4f::FromColor(opaque_top),
                             SkColor4f::FromColor(opaque_bottom)};

      flags.setShader(cc::PaintShader::MakeLinearGradient(
          points, colors, nullptr, 2,
          SkTileMode::kClamp));  // end index
    } else {
      flags.setColor(top_color_);
    }

    flags.setAntiAlias(true);

    // Gradient/solid color fill for whole canvas.
    canvas->DrawRect(gfx::RectF(b), flags);

    // Draw the icon (centered)
    if (icon_ != nullptr) {
      int size = b.width() * 0.16;
      const ui::ThemedVectorIcon& logo =
          ui::ThemedVectorIcon(icon_, icon_color_, size);
      canvas->DrawImageInt(logo.GetImageSkia(view->GetColorProvider()),
                           (b.width() - size) / 2, (b.height() - size) / 2);
    }

    // Heart at the bottom center:
    int size = 178;
    int margin = 48;  // Spacing from the bottom of the window.
    const ui::ThemedVectorIcon& logo =
        ui::ThemedVectorIcon(&kVivaldiHeartIcon, text_color_, size);
    canvas->DrawImageInt(logo.GetImageSkia(view->GetColorProvider()),
                         (b.width() - size) / 2, b.height() - margin);
  }

 private:
  SkColor top_color_;
  SkColor bottom_color_;
  SkColor text_color_;
  const gfx::VectorIcon* icon_;
  SkColor icon_color_;
};

}  // namespace

VivaldiWindowWidgetDelegate::VivaldiWindowWidgetDelegate(
    VivaldiBrowserWindow* window)
    : window_(window) {}

VivaldiWindowWidgetDelegate::~VivaldiWindowWidgetDelegate() = default;

// WidgetDelegate implementation.

views::Widget* VivaldiWindowWidgetDelegate::GetWidget() {
  return window_->GetWidget();
}

const views::Widget* VivaldiWindowWidgetDelegate::GetWidget() const {
  return window_->GetWidget();
}

std::unique_ptr<views::FrameView> VivaldiWindowWidgetDelegate::CreateFrameView(
    views::Widget* widget) {
  DCHECK_EQ(widget, window_->GetWidget());

#if defined(USE_AURA)
  // On Mac Vivaldi Frame view handles both frameless and with-native-frame
  // cases.
  if (window_->with_native_frame()) {
    return std::make_unique<VivaldiNativeFrameView>(window_);
  }
#endif
  return CreateVivaldiWindowFrameView(window_);
}

ui::ImageModel VivaldiWindowWidgetDelegate::GetWindowAppIcon() {
  if (window_->window_type() == VivaldiBrowserWindow::MAIL_COMPOSER) {
    ui::ResourceBundle& rb = ui::ResourceBundle::GetSharedInstance();
    return ui::ImageModel::FromImage(rb.GetImageNamed(IDR_VIVALDI_MAIL_LOGO));
  }
  if (window_->browser() &&
      window_->browser()->GetType() == BrowserWindowInterface::TYPE_POPUP) {
    content::WebContents* web_contents =
        window_->browser()->tab_strip_model()->GetActiveWebContents();
    if (web_contents) {
      favicon::FaviconDriver* favicon_driver =
          favicon::ContentFaviconDriver::FromWebContents(web_contents);
      gfx::Image app_icon = favicon_driver->GetFavicon();
      if (!app_icon.IsEmpty())
        return ui::ImageModel::FromImage(app_icon);
    }
  }
  // NOTE(pettern@vivaldi.com): Returning empty icons on Windows will make OS
  // grab the icons from the resource section instead, fixing VB-34191.
#if !BUILDFLAG(IS_WIN)
  if (!window_->icon_family_.empty()) {
    const gfx::Image* img =
        window_->icon_family_.GetBest(kLargeIconSizeViv, kLargeIconSizeViv);
    if (img)
      return ui::ImageModel::FromImage(*img);
  }
#endif
  return ui::ImageModel();
}

ui::ImageModel VivaldiWindowWidgetDelegate::GetWindowIcon() {
  // See comments in GetWindowAppIcon()
#if !BUILDFLAG(IS_WIN)
  if (!window_->icon_family_.empty()) {
    const gfx::Image* img =
        window_->icon_family_.GetBest(kSmallIconSizeViv, kSmallIconSizeViv);
    if (img)
      return ui::ImageModel::FromImage(*img);
  }
#endif
  return ui::ImageModel();
}

views::ClientView* VivaldiWindowWidgetDelegate::CreateClientView(
    views::Widget* widget) {
  DCHECK_EQ(widget, window_->GetWidget());
  content::WebContents* contents = window_->web_contents();
  auto web_view =
      std::make_unique<views::WebView>(contents->GetBrowserContext());

  // Events in the webview are handled in VivaldiEventHooks::HandleXXX.
  web_view->SetCanProcessEventsWithinSubtree(false);
  web_view->SetWebContents(contents);

  bool is_private_window =
      window_->browser()->GetProfile()->IsIncognitoProfile();
  // The purpose of setting a background color for settings & popup windows is
  // to have something to render when resizing windows. Additionally for
  // browser windows is to show splash logo before first content is rendered.
  SkColor background_color_top;
  SkColor background_color_bottom;
  SkColor text_color;
  ui::NativeTheme* theme = widget->GetNativeTheme();
  if (is_private_window) {
    background_color_top = SkColorSetRGB(0x23, 0x23, 0x4f);
    background_color_bottom = background_color_top;
    text_color = SkColorSetRGB(0x5B, 0x66, 0x7f);
  } else {
    if (theme && theme->preferred_color_scheme() ==
                     ui::NativeTheme::PreferredColorScheme::kDark) {
      // Dark: 292929
      background_color_top = SkColorSetRGB(0x29, 0x29, 0x29);
      background_color_bottom = background_color_top;
      text_color = SkColorSetARGB(0x33, 0xff, 0xff, 0xff);
    } else {
      // Light: E4E3EC > C5C9D3
      background_color_top = SkColorSetRGB(0xe4, 0xe3, 0xec);
      background_color_bottom = SkColorSetRGB(0xc5, 0xc9, 0xd3);
      text_color = SkColorSetARGB(0x66, 0x00, 0x00, 0x00);
    }
  }
  const gfx::VectorIcon* icon = nullptr;
  SkColor icon_color;
  bool show_logo =
      window_->browser()->GetType() == BrowserWindowInterface::TYPE_NORMAL;
  if (show_logo) {
    if (is_private_window) {
      icon_color = SkColorSetRGB(0x57, 0x55, 0x8D);
      icon = &kVivaldiSplashGhostIcon;
    } else {
      if (theme && theme->preferred_color_scheme() ==
                       ui::NativeTheme::PreferredColorScheme::kDark) {
        // Dark FFFFFF1A
        icon_color = SkColorSetARGB(0x1a, 0xff, 0xff, 0xff);
      } else {
        // Light 00000040
        icon_color = SkColorSetARGB(0x40, 0x00, 0x00, 0x00);
      }
      icon = &kVivaldiSplashIcon;
    }
  }

  web_view->SetBackground(std::make_unique<VivaldiSplashBackground>(
      background_color_top, background_color_bottom, text_color, icon,
      icon_color));

  // ClientView manages the lifetime of its contents view manually.
  return new VivaldiWindowClientView(widget, web_view.release(), window_);
}

std::string VivaldiWindowWidgetDelegate::GetWindowName() const {
  if (window_->browser()) {
    return chrome::GetWindowName(window_->browser());
  }
  return std::string();
}

bool VivaldiWindowWidgetDelegate::WidgetHasHitTestMask() const {
  return false;
}

void VivaldiWindowWidgetDelegate::GetWidgetHitTestMask(SkPath* mask) const {
  NOTREACHED();
}

void VivaldiWindowWidgetDelegate::OnWidgetMove() {
  window_->OnNativeWindowChanged(true);
}

views::View* VivaldiWindowWidgetDelegate::GetInitiallyFocusedView() {
  return window_->GetWebView();
}

bool VivaldiWindowWidgetDelegate::CanMaximize() const {
  return true;
}

bool VivaldiWindowWidgetDelegate::CanMinimize() const {
  return true;
}

std::u16string VivaldiWindowWidgetDelegate::GetWindowTitle() const {
  return window_->GetTitle();
}

bool VivaldiWindowWidgetDelegate::ShouldShowWindowTitle() const {
  return true;
}

void VivaldiWindowWidgetDelegate::SaveWindowPlacement(
    const gfx::Rect& bounds,
    ui::mojom::WindowShowState show_state) {
  if (window_->browser() &&
      chrome::ShouldSaveWindowPlacement(window_->browser())) {
    WidgetDelegate::SaveWindowPlacement(bounds, show_state);
    chrome::SaveWindowPlacement(window_->browser(), bounds, show_state);
  }
  window_->OnNativeWindowChanged();
}

bool VivaldiWindowWidgetDelegate::GetSavedWindowPlacement(
    const views::Widget* widget,
    gfx::Rect* bounds,
    ui::mojom::WindowShowState* show_state) const {
  Browser* browser = window_->browser();
  if (!browser) {
    return false;
  }

  chrome::GetSavedWindowBoundsAndShowState(browser, bounds, show_state);

  if (chrome::SavedBoundsAreContentBounds(browser)) {
    // This is normal non-app popup window. The value passed in |bounds|
    // represents two pieces of information:
    // - the position of the window, in screen coordinates (outer position).
    // - the size of the content area (inner size).
    // We need to use these values to determine the appropriate size and
    // position of the resulting window.
    gfx::Rect window_rect =
        GetWidget()->non_client_view()->GetWindowBoundsForClientBounds(*bounds);
    window_rect.set_origin(bounds->origin());

    // When we are given x/y coordinates of 0 on a created popup window,
    // assume none were given by the window.open() command.
    if (window_rect.x() == 0 && window_rect.y() == 0) {
      gfx::Size size = window_rect.size();
      window_rect.set_origin(WindowSizer::GetDefaultPopupOrigin(size));
    }
    *bounds = window_rect;
    *show_state = ui::mojom::WindowShowState::kNormal;
  }
  // We return true because we can _always_ locate reasonable bounds using the
  // WindowSizer, and we don't want to trigger the Window's built-in "size to
  // default" handling because the browser window has no default preferred
  // size.
  return true;
}

bool VivaldiWindowWidgetDelegate::ShouldDescendIntoChildForEventHandling(
    gfx::NativeView child,
    const gfx::Point& location) {
  // TODO(igor@vivaldi.com): Figure out why it is not done on Mac and comment
  // about it.
  bool retval = true;
#if defined(USE_AURA)
  if (child->Contains(window_->web_contents()->GetNativeView())) {
    // App window should claim mouse events that fall within the draggable
    // region.
    const SkRegion* draggable = window_->draggable_region();
    retval = !draggable || !draggable->contains(location.x(), location.y());
  }
#endif
  return retval;
}

void VivaldiWindowWidgetDelegate::HandleKeyboardCode(ui::KeyboardCode code) {
  Browser* browser = window_->browser();
  if (!browser)
    return;
  extensions::WebViewGuest* current_webviewguest =
      vivaldi::ui_tools::GetActiveWebGuestFromBrowser(browser);
  if (current_webviewguest) {
    input::NativeWebKeyboardEvent synth_event(
        blink::WebInputEvent::Type::kRawKeyDown,
        blink::WebInputEvent::kNoModifiers, ui::EventTimeForNow());
    synth_event.windows_key_code = code;
    current_webviewguest->web_contents()->GetDelegate()->HandleKeyboardEvent(
        window_->web_contents(), synth_event);
  }
}

bool VivaldiWindowWidgetDelegate::ExecuteWindowsCommand(int command_id) {
  Browser* browser = window_->browser();
  if (!browser) {
    return false;
  }
#if BUILDFLAG(IS_WIN)
  // Windows-specific, see BrowserView::ExecuteWindowsCommand()
  int command_id_from_app_command =
      window_->GetCommandIDForAppCommandID(command_id);
  if (command_id_from_app_command != -1) {
    command_id = command_id_from_app_command;
  }
#endif

  if (command_id == IDC_FOCUS_SEARCH) {
    return false; // VB-130322: Cannot handle this in Chromium because we do not have a Location bar
  }

  return chrome::ExecuteCommand(browser, command_id);
}

void VivaldiWindowWidgetDelegate::WindowClosing() {}
