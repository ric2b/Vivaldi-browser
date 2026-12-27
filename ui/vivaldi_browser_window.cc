// Copyright (c) 2017 Vivaldi Technologies AS. All rights reserved.
//
// Copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/vivaldi_browser_window.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "app/vivaldi_constants.h"
#include "base/command_line.h"
#include "base/json/json_reader.h"
#include "base/memory/raw_ref.h"
#include "base/notimplemented.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "browser/features/vivaldi_features.h"
#include "browser/launch_update_notifier.h"
#include "browser/menus/vivaldi_menus.h"
#include "browser/related_tab_strip_helper.h"
#include "browser/sessions/vivaldi_session_utils.h"
#include "browser/vivaldi_browser_finder.h"
#include "build/build_config.h"
#include "chrome/browser/apps/platform_apps/audio_focus_web_contents_observer.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/devtools/devtools_ui_controller.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/extensions/browser_extension_window_controller.h"
#include "chrome/browser/extensions/chrome_extension_web_contents_observer.h"
#include "chrome/browser/extensions/extension_uninstall_dialog.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/password_manager/chrome_password_manager_client.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/printing/printing_init.h"
#include "chrome/browser/renderer_preferences_util.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/autofill/autofill_bubble_handler.h"
#include "chrome/browser/ui/autofill/chrome_autofill_client.h"
#include "chrome/browser/ui/autofill/save_address_bubble_controller.h"
#include "chrome/browser/ui/autofill/update_address_bubble_controller.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_active_state_manager/browser_active_state_manager.h"
#include "chrome/browser/ui/browser_init_state.h"
#include "chrome/browser/ui/browser_web_contents_delegate/browser_web_contents_delegate.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window_state.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_context.h"
#include "chrome/browser/ui/find_bar/find_bar.h"
#include "chrome/browser/ui/page_action/page_action_controller.h"
#include "chrome/browser/ui/passwords/manage_passwords_ui_controller.h"
#include "chrome/browser/ui/qrcode_generator/qrcode_generator_bubble_controller.h"
#include "chrome/browser/ui/tab_contents/core_tab_helper.h"
#include "chrome/browser/ui/tab_dialogs.h"
#include "chrome/browser/ui/tabs/public/tab_features.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toasts/api/toast_specification.h"
#include "chrome/browser/ui/unload_controller.h"
#include "chrome/browser/ui/views/autofill/autofill_bubble_handler_impl.h"
#include "chrome/browser/ui/views/download/download_in_progress_dialog_view.h"
#include "chrome/browser/ui/views/extensions/extension_keybinding_registry_views.h"
#include "chrome/browser/ui/views/eye_dropper/eye_dropper.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_specification.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_view.h"
#include "chrome/browser/ui/views/passwords/password_bubble_view_base.h"
#include "chrome/common/pref_names.h"
#include "components/direct_match/direct_match_service_factory.h"
#include "components/ext_data/tab_ext_data.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/keep_alive_registry/keep_alive_registry.h"
#include "components/keep_alive_registry/keep_alive_types.h"
#include "components/keep_alive_registry/scoped_keep_alive.h"
#include "components/send_tab_to_self/send_tab_to_self_entry.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sharing_message/sharing_dialog_data.h"
#include "components/web_modal/web_contents_modal_dialog_host.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "components/web_modal/web_contents_modal_dialog_manager_delegate.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/browser/web_contents/web_contents_impl.h"
#include "content/public/browser/keyboard_event_processing_result.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/site_instance.h"
#include "extensions/api/events/vivaldi_ui_events.h"
#include "extensions/api/tabs_private/tabs_private_api.h"
#include "extensions/api/vivaldi_utilities/vivaldi_utilities_api.h"
#include "extensions/api/window_private/window_private_api.h"
#include "extensions/browser/extension_function_dispatcher.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "extensions/browser/image_loader.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/manifest_handlers/icons_handler.h"
#include "extensions/common/mojom/app_window.mojom.h"
#include "extensions/helper/vivaldi_app_helper.h"
#include "extensions/schema/tabs_private.h"
#include "extensions/schema/vivaldi_utilities.h"
#include "extensions/schema/window_private.h"
#include "extensions/tools/vivaldi_tools.h"
#include "services/service_manager/public/cpp/interface_provider.h"
#include "sessions/index_service_factory.h"
#include "third_party/blink/public/mojom/page/draggable_region.mojom.h"
#include "third_party/skia/include/core/SkRegion.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/devtools/devtools_connector.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/dip_util.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/infobar_container_web_proxy.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/vivaldi_native_widget.h"
#include "ui/views/vivaldi_window_widget_delegate.h"
#include "ui/views/widget/native_widget.h"
#include "ui/views/widget/widget_observer.h"

#include "ui/vivaldi_browser_ui_data.h"
#include "ui/vivaldi_quit_confirmation_dialog.h"
#include "ui/vivaldi_rootdocument_handler.h"
#include "ui/vivaldi_ui_utils.h"
#include "ui/window_registry_service.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

#if defined(USE_AURA)
#include "ui/aura/client/aura_constants.h"
#include "ui/aura/window.h"
#include "ui/aura/window_occlusion_tracker.h"
#include "ui/aura/window_tree_host.h"
#include "ui/wm/core/easy_resize_window_targeter.h"
#endif

#if BUILDFLAG(IS_LINUX)
#include "chrome/browser/shell_integration_linux.h"
#include "chrome/browser/ui/views/theme_profile_key.h"
#include "ui/linux/linux_ui.h"
#endif

#if BUILDFLAG(IS_MAC)
#import "browser/vivaldi_app_observer.h"
#endif

#if BUILDFLAG(IS_WIN)
#include "base/win/windows_version.h"
#include "browser/win/vivaldi_utils.h"
#include "chrome/browser/win/jumplist_factory.h"
#include "installer/util/vivaldi_install_util.h"
#include "ui/gfx/win/hwnd_util.h"
#endif

namespace extensions {
// Copied from
// chromium/chrome/browser/extensions/extension_context_menu_model.cc
class UninstallDialogHelper : public ExtensionUninstallDialog::Delegate {
 public:
  // Kicks off the asynchronous process to confirm and uninstall the given
  // |extension|.
  static void UninstallExtension(Browser* browser, const Extension* extension) {
    UninstallDialogHelper* helper = new UninstallDialogHelper();
    helper->BeginUninstall(browser, extension);
  }

 private:
  // This class handles its own lifetime.
  UninstallDialogHelper() {}
  ~UninstallDialogHelper() override {}
  UninstallDialogHelper(const UninstallDialogHelper&) = delete;
  UninstallDialogHelper& operator=(const UninstallDialogHelper&) = delete;

  void BeginUninstall(Browser* browser, const Extension* extension) {
    uninstall_dialog_ = ExtensionUninstallDialog::Create(
        browser->GetProfile(), browser->GetWindow()->GetNativeWindow(), this);
    uninstall_dialog_->ConfirmUninstall(extension,
                                        UNINSTALL_REASON_USER_INITIATED,
                                        UNINSTALL_SOURCE_TOOLBAR_CONTEXT_MENU);
  }

  // ExtensionUninstallDialog::Delegate:
  void OnExtensionUninstallDialogClosed(bool did_start_uninstall,
                                        const std::u16string& error) override {
    delete this;
  }

  std::unique_ptr<ExtensionUninstallDialog> uninstall_dialog_;
};
}  // namespace extensions

// Used by Chrome's send tab to self functionality to pass data as events to JS.
VivaldiUIRelay::VivaldiUIRelay(Profile* profile) : profile_(profile) {}

void VivaldiUIRelay::DisplayNewEntries(
    base::span<const send_tab_to_self::SendTabToSelfEntry* const> new_entries) {
  std::vector<extensions::vivaldi::tabs_private::SendTabToSelfEntry> list;
  for (auto entry : new_entries) {
    extensions::vivaldi::tabs_private::SendTabToSelfEntry item;
    item.guid = entry->GetGUID();
    item.url = entry->GetURL().spec();
    item.title = entry->GetTitle();
    item.device_name = entry->GetDeviceName();
    item.shared_time = entry->GetSharedTime().InMillisecondsFSinceUnixEpoch();
    list.push_back(std::move(item));
  }
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::tabs_private::OnSendTabToSelfAdded::kEventName,
      extensions::vivaldi::tabs_private::OnSendTabToSelfAdded::Create(list),
      profile_);
}

void VivaldiUIRelay::DismissEntries(base::span<const std::string> guids) {
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::tabs_private::OnSendTabToSelfDismissed::kEventName,
      extensions::vivaldi::tabs_private::OnSendTabToSelfDismissed::Create(
          std::vector<std::string>(guids.begin(), guids.end())),
      profile_);
}

namespace {

BrowserWindowInterface* FindActiveBrowserWindowInterface() {
  BrowserWindowInterface* active_browser = nullptr;
  ForEachCurrentAndNewBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetWindow() && browser->GetWindow()->IsActive()) {
          active_browser = browser;
          return false;  // stop iterating
        }
        return true;  // continue iterating
      });
  return active_browser;
}

bool SegmentIntersectsRect(const gfx::Point& p0,
                           const gfx::Point& p1,
                           const gfx::Rect& rect) {
  // Shortcut: Last mouse position is inside the rect.
  if (rect.Contains(p1)) {
    return true;
  }
  // Shortcut: The previous mouse position is inside the rect, but the new one
  // is not - the mouse has left the rect.
  // Report that the segment is NOT intersecting.
  if ((rect.Contains(p0)) && !rect.Contains(p1)) {
    return false;
  }

  if (p0 == p1) {
    return false;
  }

  // Liang–Barsky algorithm - it detects when a line intersects a rectangle.
  const double x0 = static_cast<double>(p0.x());
  const double y0 = static_cast<double>(p0.y());
  const double dx = static_cast<double>(p1.x() - p0.x());
  const double dy = static_cast<double>(p1.y() - p0.y());

  const double left = rect.x();
  const double right = rect.right();
  const double top = rect.y();
  const double bottom = rect.bottom();

  const auto clip_test = [](double p, double q, double& t0, double& t1) {
    if (p == 0.0) {
      return q >= 0.0;
    }

    const double r = q / p;

    if (p < 0.0) {
      if (r > t1)
        return false;
      if (r > t0)
        t0 = r;
    } else {
      if (r < t0)
        return false;
      if (r < t1)
        t1 = r;
    }

    return true;
  };

  double t0 = 0.0;
  double t1 = 1.0;

  if (
      // x >= left
      !clip_test(-dx, x0 - left, t0, t1) ||
      // x <= right
      !clip_test(dx, right - x0, t0, t1) ||
      // y >= top
      !clip_test(-dy, y0 - top, t0, t1) ||
      // y <= bottom
      !clip_test(dy, bottom - y0, t0, t1)) {
    return false;
  }

  return t0 <= t1;
}

}  // namespace

// The document loaded in portal-windows.
#define VIVALDI_WINDOW_DOCUMENT "window.html"
#define VIVALDI_DEVTOOLS_WINDOW_DOCUMENT "devtools.html"

using extensions::vivaldi::window_private::WindowState;
WindowState ConvertToJSWindowState(ui::mojom::WindowShowState state) {
  switch (state) {
    case ui::mojom::WindowShowState::kFullscreen:
      return WindowState::kFullscreen;
    case ui::mojom::WindowShowState::kMaximized:
      return WindowState::kMaximized;
    case ui::mojom::WindowShowState::kMinimized:
      return WindowState::kMinimized;
    default:
      return WindowState::kNormal;
  }
  NOTREACHED();
  // return WindowState::kNormal;
}

class VivaldiBrowserWindow::InterfaceHelper final
    : public ExclusiveAccessContext,
      public autofill::AutofillBubbleHandler,
      public extensions::ExtensionFunctionDispatcher::Delegate,
      public extensions::ExtensionKeybindingRegistry::Delegate,
      public extensions::ExtensionRegistryObserver,
      public extensions::VivaldiRootDocumentHandlerObserver,
      public ui::AcceleratorProvider,
      public views::WidgetObserver,
      public web_modal::WebContentsModalDialogHost,
      public web_modal::WebContentsModalDialogManagerDelegate {
 public:
  InterfaceHelper(VivaldiBrowserWindow& window) : window_(window) {}
  ~InterfaceHelper() override = default;

 private:
  // ExclusiveAccessContext overrides

  Profile* GetProfile() override { return window_->GetProfile(); }

  autofill::AutofillBubbleHandler* GetAutofillBubbleHandler() {
    return window_->autofill_bubble_handler_.get();
  }

  bool IsFullscreen() const override { return window_->IsFullscreen(); }

  void EnterFullscreen(const url::Origin& origin,
                       ExclusiveAccessBubbleType bubble_type,
                       FullscreenTabParams fullscreen_tab_params) override {
    window_->SetFullscreen(true, fullscreen_tab_params.display_id);
  }

  void ExitFullscreen() override {
    window_->SetFullscreen(false, display::kInvalidDisplayId);
  }

  bool CanUserEnterFullscreen() const override { return true; }

  bool CanUserExitFullscreen() const override { return true; }

  void UpdateExclusiveAccessBubble(
      const ExclusiveAccessBubbleParams& params,
      ExclusiveAccessBubbleHideCallback first_hide_callback) override {}

  bool IsExclusiveAccessBubbleDisplayed() const override { return false; }

  void OnExclusiveAccessUserInput() override {}

  content::WebContents* GetWebContentsForExclusiveAccess() override {
    return window_->GetActiveWebContents();
  }

  // autofill::AutofillBubbleHandler overrides

  autofill::AutofillBubbleBase* ShowSaveCreditCardBubble(
      content::WebContents* web_contents,
      autofill::SaveCardBubbleController* controller,
      bool is_user_gesture) override {
    // Hold a AutofillBubbleHandlerImpl and implement a toolbarprovider for
    // anchor points.
    return GetAutofillBubbleHandler()->ShowSaveCreditCardBubble(
        web_contents, controller, is_user_gesture);
  }

  autofill::AutofillBubbleBase* ShowIbanBubble(
      content::WebContents* web_contents,
      autofill::IbanBubbleController* controller,
      bool is_user_gesture,
      autofill::IbanBubbleType bubble_type) override {
    return GetAutofillBubbleHandler()->ShowIbanBubble(
        web_contents, controller, is_user_gesture, bubble_type);
  }

  autofill::AutofillBubbleBase* ShowOfferNotificationBubble(
      content::WebContents* web_contents,
      autofill::OfferNotificationBubbleController* controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowOfferNotificationBubble(
        web_contents, controller, is_user_gesture);
  }

  autofill::AutofillBubbleBase* ShowSaveAutofillAiDataBubble(
      content::WebContents* web_contents,
      autofill::AutofillAiImportDataController* controller) override {
    return GetAutofillBubbleHandler()->ShowSaveAutofillAiDataBubble(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowAutofillAiLocalSaveNotification(
      content::WebContents* web_contents,
      autofill::AutofillAiImportDataController* controller) override {
    return GetAutofillBubbleHandler()->ShowAutofillAiLocalSaveNotification(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowSaveAddressProfileBubble(
      content::WebContents* web_contents,
      std::unique_ptr<autofill::SaveAddressBubbleController> controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowSaveAddressProfileBubble(
        web_contents, std::move(controller), is_user_gesture);
  }

#if BUILDFLAG(ENABLE_DICE_SUPPORT)
  autofill::AutofillBubbleBase* ShowAddressSignInPromo(
      content::WebContents* web_contents,
      const autofill::AutofillProfile& autofill_profile) override {
    // This relies on kImprovedSigninUIOnDesktop, currently disabled. Returning
    // false might propegate problems. Leave for now. 134 intake VB-113625
    return GetAutofillBubbleHandler()->ShowAddressSignInPromo(web_contents,
                                                              autofill_profile);
  }
#endif  // BUILDFLAG(ENABLE_DICE_SUPPORT)

  autofill::AutofillBubbleBase* ShowUpdateAddressProfileBubble(
      content::WebContents* web_contents,
      std::unique_ptr<autofill::UpdateAddressBubbleController> controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowUpdateAddressProfileBubble(
        web_contents, std::move(controller), is_user_gesture);
  }

  virtual autofill::AutofillBubbleBase* ShowFilledCardInformationBubble(
      content::WebContents* web_contents,
      autofill::FilledCardInformationBubbleController* controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowFilledCardInformationBubble(
        web_contents, std::move(controller), is_user_gesture);
  }

  autofill::AutofillBubbleBase* ShowVirtualCardEnrollBubble(
      content::WebContents* web_contents,
      autofill::VirtualCardEnrollBubbleController* controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowVirtualCardEnrollBubble(
        web_contents, controller, is_user_gesture);
  }

  autofill::AutofillBubbleBase* ShowVirtualCardEnrollConfirmationBubble(
      content::WebContents* web_contents,
      autofill::VirtualCardEnrollBubbleController* controller) override {
    return GetAutofillBubbleHandler()->ShowVirtualCardEnrollConfirmationBubble(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowMandatoryReauthBubble(
      content::WebContents* web_contents,
      autofill::MandatoryReauthBubbleController* controller,
      bool is_user_gesture,
      autofill::MandatoryReauthBubbleType bubble_type) override {
    return GetAutofillBubbleHandler()->ShowMandatoryReauthBubble(
        web_contents, controller, is_user_gesture, bubble_type);
  }

  autofill::AutofillBubbleBase* ShowSaveCardConfirmationBubble(
      content::WebContents* web_contents,
      autofill::SaveCardBubbleController* controller) override {
    return GetAutofillBubbleHandler()->ShowSaveCardConfirmationBubble(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowSaveIbanConfirmationBubble(
      content::WebContents* web_contents,
      autofill::IbanBubbleController* controller) override {
    return GetAutofillBubbleHandler()->ShowSaveIbanConfirmationBubble(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowOmniboxAutofillBubble(
      content::WebContents* web_contents,
      autofill::OmniboxAutofillBubbleController* controller) override {
    return GetAutofillBubbleHandler()->ShowOmniboxAutofillBubble(web_contents,
                                                                 controller);
  }

  autofill::AutofillBubbleBase* ShowPaymentsChurnedUsersBubble(
      content::WebContents* web_contents,
      autofill::PaymentsChurnedUsersBubbleController* controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowPaymentsChurnedUsersBubble(
        web_contents, controller, is_user_gesture);
  }

  autofill::AutofillBubbleBase* ShowPaymentsChurnedUsersConfirmationBubble(
      content::WebContents* web_contents,
      autofill::PaymentsChurnedUsersBubbleController* controller) override {
    return GetAutofillBubbleHandler()
        ->ShowPaymentsChurnedUsersConfirmationBubble(
        web_contents, controller);
  }

  autofill::AutofillBubbleBase* ShowWalletReminderNoticeBubble(
      content::WebContents* web_contents,
      autofill::WalletReminderNoticeBubbleController* controller,
      bool is_user_gesture) override {
    return GetAutofillBubbleHandler()->ShowWalletReminderNoticeBubble(
        web_contents, controller, is_user_gesture);
  }

  // ExtensionFunctionDispatcher::Delegate overrides

  extensions::WindowController* GetExtensionWindowController() override {
    // Workaround for "VB-122900 Tile tab addon crashes Vivaldi"
    if (!window_->browser()) {
      LOG(WARNING) << "GetExtensionWindowController: Expected to find browser";
      return nullptr;
    }
    return extensions::BrowserExtensionWindowController::From(
        window_->browser());
  }

  // ExtensionRegistryObserver overrides

  void OnExtensionUnloaded(
      content::BrowserContext* browser_context,
      const extensions::Extension* extension,
      extensions::UnloadedExtensionReason reason) override {
    if (vivaldi::kVivaldiAppId == extension->id()) {
      window_->Close();
    }
  }

  void OnMediaKeysAccelerator(const ui::Accelerator& accelerator) override {}

  // VivaldiRootDocumentHandlerObserver

  void OnRootDocumentDidFinishNavigation() override {
    // This window is no longer interested in states from the root document.
    window_->root_doc_handler_->RemoveObserver(this);
  }

  content::WebContents* GetRootDocumentWebContents() override {
    return window_->web_contents_.get();
  }

  // ui::AcceleratorProvider overrides

  bool GetAcceleratorForCommandId(int command_id,
                                  ui::Accelerator* accelerator) const override {
    return vivaldi::GetFixedAcceleratorForCommandId(command_id, accelerator);
  }

  // web_modal::WebContentsModalDialogHost overrides

  gfx::NativeView GetHostView() const override {
    return window_->GetNativeView();
  }

  gfx::Point GetDialogPosition(const gfx::Size& size) override {
    if (!window_->widget_)
      return gfx::Point();
    gfx::Size window_size = window_->widget_->GetWindowBoundsInScreen().size();
    return gfx::Point(window_size.width() / 2 - size.width() / 2,
                      window_size.height() / 2 - size.height() / 2);
  }

  gfx::Size GetMaximumDialogSize() override {
    if (!window_->widget_)
      return gfx::Size();
    return window_->widget_->GetWindowBoundsInScreen().size();
  }

  void AddObserver(web_modal::ModalDialogHostObserver* observer) override {
    window_->modal_dialog_observers_.AddObserver(observer);
  }

  void RemoveObserver(web_modal::ModalDialogHostObserver* observer) override {
    window_->modal_dialog_observers_.RemoveObserver(observer);
  }

  // web_modal::WebContentsModalDialogManagerDelegate overrides

  web_modal::WebContentsModalDialogHost* GetWebContentsModalDialogHost(
      content::WebContents* web_contents) override {
    return window_->GetWebContentsModalDialogHost();
  }

  void SetWebContentsBlocked(content::WebContents* web_contents,
                             bool blocked) override {
    // The implementation is copied from
    // ChromeAppDelegate::SetWebContentsBlocked().
    if (!blocked) {
      content::RenderWidgetHostView* rwhv =
          web_contents->GetRenderWidgetHostView();
      if (rwhv)
        rwhv->Focus();
    }
    // RenderViewHost may be NULL during shutdown.
    content::RenderFrameHost* host = web_contents->GetPrimaryMainFrame();
    if (host && host->GetRemoteInterfaces()) {
      mojo::Remote<extensions::mojom::AppWindow> app_window;
      host->GetRemoteInterfaces()->GetInterface(
          app_window.BindNewPipeAndPassReceiver());
      app_window->SetVisuallyDeemphasized(blocked);
    }
  }

  bool IsWebContentsVisible(content::WebContents* web_contents) override {
    if (web_contents->GetNativeView())
      return platform_util::IsVisible(web_contents->GetNativeView());
    return false;
  }

  const raw_ref<VivaldiBrowserWindow> window_;
};

namespace {

static base::TimeTicks g_first_window_creation_time;

#if defined(USE_AURA)
// The class is copied from app_window_easy_resize_window_targeter.cc
// in chromium/chrome/browser/ui/views/apps.
// An EasyResizeEventTargeter whose behavior depends on the state of the app
// window.
class VivaldiWindowEasyResizeWindowTargeter
    : public wm::EasyResizeWindowTargeter {
 public:
  VivaldiWindowEasyResizeWindowTargeter(const gfx::Insets& insets,
                                        VivaldiBrowserWindow* window)
      : wm::EasyResizeWindowTargeter(insets, insets), window_(window) {}

  ~VivaldiWindowEasyResizeWindowTargeter() override = default;
  VivaldiWindowEasyResizeWindowTargeter(
      const VivaldiWindowEasyResizeWindowTargeter&) = delete;
  VivaldiWindowEasyResizeWindowTargeter& operator=(
      const VivaldiWindowEasyResizeWindowTargeter&) = delete;

 protected:
  // aura::WindowTargeter:
  bool GetHitTestRects(aura::Window* window,
                       gfx::Rect* rect_mouse,
                       gfx::Rect* rect_touch) const override {
    // EasyResizeWindowTargeter intercepts events landing at the edges of the
    // window. Since maximized and fullscreen windows can't be resized anyway,
    // skip EasyResizeWindowTargeter so that the web contents receive all mouse
    // events.
    if (window_->IsMaximized() || window_->IsFullscreen())
      return WindowTargeter::GetHitTestRects(window, rect_mouse, rect_touch);

    return EasyResizeWindowTargeter::GetHitTestRects(window, rect_mouse,
                                                     rect_touch);
  }

 private:
  raw_ptr<VivaldiBrowserWindow> window_;
};
#endif

std::unique_ptr<content::WebContents> CreateBrowserWebContents(
    Browser* browser,
    content::RenderFrameHost* creator_frame,
    const GURL& app_url) {
  Profile* profile = browser->GetProfile();
  scoped_refptr<content::SiteInstance> site_instance =
      content::SiteInstance::CreateForURL(profile, app_url);

  content::WebContents::CreateParams create_params(profile,
                                                   site_instance.get());
  int extension_process_id = site_instance->GetProcess()->GetID().value();
  if (creator_frame) {
    Profile* creatorprofile = Profile::FromBrowserContext(
        creator_frame->GetSiteInstance()->GetBrowserContext());

    if (!creatorprofile->IsOffTheRecord()) {
      create_params.opener_id = creator_frame->GetGlobalId();
    }
  }
  LOG(INFO) << "VivaldiWindow WebContents will be created in the process "
            << extension_process_id
            << ", window_id=" << browser->GetSessionID().id();

  std::unique_ptr<content::WebContents> web_contents =
      content::WebContents::Create(create_params);

  // Create this early as it's used in GetOrCreateWebPreferences's call to
  // VivaldiContentBrowserClientParts::OverrideWebkitPrefs.
  extensions::VivaldiAppHelper::CreateForWebContents(web_contents.get());

  blink::RendererPreferences* render_prefs =
      web_contents->GetMutableRendererPrefs();
  DCHECK(render_prefs);

  // We must update from system settings otherwise many settings would fallback
  // to default values when syncing below.  Guest views use these values from
  // the owner as default values in BrowserPluginGuest::InitInternal().
  renderer_preferences_util::UpdateFromSystemSettings(render_prefs, profile);

  web_contents->GetMutableRendererPrefs()
      ->browser_handles_all_top_level_requests = true;
  web_contents->SyncRendererPrefs();

  // Enable opening of dropped files if nothing can handle the drop.
  web_contents->GetMutableRendererPrefs()->can_accept_load_drops = true;

  return web_contents;
}

// This is based on GetInitialWindowBounds() from
// chromium/extensions/browser/app_window/app_window.cc
gfx::Rect GetInitialWindowBounds(const VivaldiBrowserWindowParams& params,
                                 const gfx::Insets& frame_insets) {
  // Combine into a single window bounds.
  gfx::Rect combined_bounds(VivaldiBrowserWindowParams::kUnspecifiedPosition,
                            VivaldiBrowserWindowParams::kUnspecifiedPosition, 0,
                            0);
  if (params.content_bounds.x() !=
      VivaldiBrowserWindowParams::kUnspecifiedPosition)
    combined_bounds.set_x(params.content_bounds.x() - frame_insets.left());
  if (params.content_bounds.y() !=
      VivaldiBrowserWindowParams::kUnspecifiedPosition)
    combined_bounds.set_y(params.content_bounds.y() - frame_insets.top());
  if (params.content_bounds.width() > 0) {
    combined_bounds.set_width(params.content_bounds.width() +
                              frame_insets.width());
  }
  if (params.content_bounds.height() > 0) {
    combined_bounds.set_height(params.content_bounds.height() +
                               frame_insets.height());
  }

  // Constrain the bounds.
  gfx::Size size = combined_bounds.size();
  size.SetToMax(params.minimum_size);
  combined_bounds.set_size(size);

  return combined_bounds;
}

}  // namespace

// VivaldiBrowserWindow --------------------------------------------------------

VivaldiBrowserWindow::VivaldiBrowserWindow()
    : interface_helper_(std::make_unique<InterfaceHelper>(*this)) {
  if (g_first_window_creation_time.is_null()) {
    g_first_window_creation_time = base::TimeTicks::Now();
  }
}

VivaldiBrowserWindow::~VivaldiBrowserWindow() {
  // The WindowRegistryService can return null.
  if (vivaldi::WindowRegistryService::Get(profile_)) {
    vivaldi::WindowRegistryService::Get(profile_)->RemoveWindow(window_key_);
  }

#if defined(USE_AURA)
  // Remove the event targeter before destroying the widget. This prevents
  // use-after-free when X11 geometry callbacks fire asynchronously after
  // VivaldiBrowserWindow starts being destroyed. See VB-127324.
  if (aura::Window* native_window = GetNativeWindow()) {
    event_targeter_ = native_window->SetEventTargeter(nullptr);
  }
#endif

  DCHECK(root_doc_handler_);
  root_doc_handler_->RemoveObserver(interface_helper_.get());

  if (quit_dialog_owner_ == this) {
    SetQuitDialogOwner(nullptr);
  }

  // Making sure all foreign bubbles and dialogs are removed.
  views::Widget::ForEachOwnedWidget(widget_->GetNativeView(),
                                    [this](views::Widget* widget) {
                                      if (widget != GetWidget()) {
                                        widget->CloseNow();
                                      }
                                    });

  browser_->GetFeatures().TearDownPreBrowserWindowDestruction();

  widget_->RemoveObserver(this);

#if BUILDFLAG(IS_WIN)
  // Make sure any asynchronous calls into
  // VivaldiDesktopNativeWidgetWin::OnHostWorkspaceChanged reference a deleted
  // VivaldiBrowserWindow. VB-129877.
  SetVivaldiBrowserWindow(widget_->native_widget(), nullptr);
#endif  // IS_WIN
  widget_.reset();
}

// static
base::TimeTicks VivaldiBrowserWindow::GetFirstWindowCreationTime() {
  return g_first_window_creation_time;
}

// static
VivaldiBrowserWindow* VivaldiBrowserWindow::FromBrowser(
    const BrowserWindowInterface* browser) {
  if (!browser || !browser->is_vivaldi())
    return nullptr;

  auto* win = browser->GetWindow();
  if (!win)
    return nullptr;
  return win->VivaldiWindowCast();
  //  return static_cast<VivaldiBrowserWindow*>(browser->GetWindow());
}

VivaldiBrowserWindow* VivaldiBrowserWindow::VivaldiWindowCast() const {
  return const_cast<VivaldiBrowserWindow*>(this);
}

// static
web_modal::WebContentsModalDialogManagerDelegate*
VivaldiBrowserWindow::ModalDialogDelegateFor(const Browser* browser) {
  VivaldiBrowserWindow* window = FromBrowser(browser);
  return window ? window->interface_helper_.get() : nullptr;
}

VivaldiBrowserWindow* VivaldiBrowserWindow::FromId(int32_t window_id) {
  BrowserWindowInterface* browser = vivaldi::FindBrowserByWindowId(window_id);
  VivaldiBrowserWindow* window = VivaldiBrowserWindow::FromBrowser(browser);
  if (window && !window->web_contents()) {
    // Window is about to be destroyed, do not return it.
    window = nullptr;
  }
  return window;
}

// static
std::unique_ptr<BrowserWindow, BrowserWindowDeleter>
VivaldiBrowserWindow::CreateVivaldiBrowserWindow(Browser* browser) {
  DCHECK(browser);

  VivaldiBrowserWindow* named_window =
      vivaldi::WindowRegistryService::Get(browser->GetProfile())
          ->GetNamedWindow(
              BrowserInitState::From(browser)->create_params().window_name);

  if (named_window) {
    named_window->Activate();
    return std::unique_ptr<BrowserWindow, BrowserWindowDeleter>(named_window);
  }

#if defined(USE_AURA)
  // Avoid generating too many occlusion tracking calculation events before this
  // function returns. To minimize cpu cycles on start.
  aura::WindowOcclusionTracker::ScopedPause pause_occlusion;
#endif

  gfx::Size display_size =
      display::Screen::Get()->GetPrimaryDisplay().GetSizeInPixel();

  VivaldiBrowserWindowParams params;
  // Note that this differ from VivaldiWindowClientView::GetMinimumSize() which
  // among other things determine how small a window can be resized from WM. The
  // minimum size here controls how small a window can be when opened.
  params.minimum_size = gfx::Size(std::min(500, display_size.width()),
                                  std::min(300, display_size.height()));
  params.native_decorations = browser->GetType() == BrowserWindowInterface::TYPE_DEVTOOLS ||
                              browser->GetProfile()->GetPrefs()->GetBoolean(
                                  vivaldiprefs::kWindowsUseNativeDecoration);

  chrome::GetSavedWindowBoundsAndShowState(browser, &params.content_bounds,
                                           &params.state);
  params.workspace = BrowserInitState::From(browser)->initial_workspace();
  params.visible_on_all_workspaces =
      BrowserInitState::From(browser)
          ->initial_visible_on_all_workspaces_state();

  VivaldiBrowserWindow* window = new VivaldiBrowserWindow();

  window->SetWindowKey(
      BrowserInitState::From(browser)->create_params().window_name);

  if (browser->GetType() == BrowserWindowInterface::TYPE_DEVTOOLS) {
    window->SetWindowURL(VIVALDI_DEVTOOLS_WINDOW_DOCUMENT);
  } else {
    window->SetWindowURL(VIVALDI_WINDOW_DOCUMENT);
  }

  window->CreateWebContents(browser, params);

  return std::unique_ptr<BrowserWindow, BrowserWindowDeleter>(window);
}

void VivaldiBrowserWindow::CreateWebContents(
    Browser* browser,
    const VivaldiBrowserWindowParams& params) {
  DCHECK(browser);
  DCHECK(!browser_);
  DCHECK(!web_contents());
  // We should always be set as vivaldi in Browser.
  DCHECK(browser->is_vivaldi());
  DCHECK(!browser->GetWindow() || browser->GetWindow() == this);
  browser_ = browser;
  profile_ = browser_->GetProfile();

  devtools_ui_controller_ = std::make_unique<DevtoolsUIController>(
      browser_, unused_contents_container_views_);

  vivaldi::VivaldiBrowserUiData* browser_ui_data =
      vivaldi::VivaldiBrowserUiData::From(browser);
  CHECK(browser_ui_data);

  // |window_type_| defaults to NORMAL for BrowserType Browser::TYPE_NORMAL,
  // and defaults to popup for Browser::TYPE_POPUP.
  if (browser_->GetType() == BrowserWindowInterface::TYPE_POPUP) {
    window_type_ = POPUP;
  }

  std::optional<base::Value> json = base::JSONReader::Read(
      browser_ui_data->viv_ext_data(), base::JSON_PARSE_RFC);
  if (json && json->is_dict()) {
    const std::string* window_type = json->GetDict().FindString("windowType");
    // Overridden with types in extData.
    if (window_type) {
      if (*window_type == "normal") {
        window_type_ = NORMAL;
      } else if (*window_type == "popup") {
        window_type_ = POPUP;
      } else if (*window_type == "settings") {
        window_type_ = SETTINGS;
      } else if (*window_type == "mail-composer") {
        window_type_ = MAIL_COMPOSER;
      } else if (*window_type == "devtools") {
        window_type_ = DEVTOOLS;
      }
    }
  }

  with_native_frame_ = params.native_decorations;

  minimum_size_ = params.minimum_size;
#if BUILDFLAG(IS_WIN)
  JumpListFactory::GetForProfile(browser_->GetProfile());
#endif
  DCHECK(!extension_);
  extension_ = const_cast<extensions::Extension*>(
      extensions::ExtensionRegistry::Get(browser_->GetProfile())
          ->GetExtensionById(vivaldi::kVivaldiAppId,
                             extensions::ExtensionRegistry::EVERYTHING));
  DCHECK(extension_);

  GURL app_url = extension_->url();
  DCHECK(app_url.possibly_invalid_spec() == vivaldi::kVivaldiAppURLDomain);

  web_contents_ =
      CreateBrowserWebContents(browser_, params.creator_frame, app_url);

  web_contents_delegate_.Initialize();

  extensions::SetViewType(web_contents(),
                          extensions::mojom::ViewType::kAppWindow);

  // The following lines are copied from ChromeAppDelegate::InitWebContents().
  favicon::CreateContentFaviconDriverForWebContents(web_contents());
  extensions::ChromeExtensionWebContentsObserver::CreateForWebContents(
      web_contents());
  apps::AudioFocusWebContentsObserver::CreateForWebContents(web_contents());
  zoom::ZoomController::CreateForWebContents(web_contents());
  // end of lines copied from ChromeAppDelegate::InitWebContents().

  extensions::ExtensionWebContentsObserver::GetForWebContents(web_contents())
      ->dispatcher()
      ->set_delegate(interface_helper_.get());

  autofill::ChromeAutofillClient::CreateForWebContents(web_contents());
  ChromePasswordManagerClient::CreateForWebContents(web_contents());
  ManagePasswordsUIController::CreateForWebContents(web_contents());
  TabDialogs::CreateForWebContents(web_contents());

  web_modal::WebContentsModalDialogManager::CreateForWebContents(
      web_contents());

  web_modal::WebContentsModalDialogManager::FromWebContents(web_contents())
      ->SetDelegate(interface_helper_.get());

  InitWidget(params);

  BrowserInitState::From(browser_)->set_initial_show_state(params.state);

  if (!window_key_.empty()) {
    vivaldi::WindowRegistryService::Get(profile_)->AddWindow(this, window_key_);
  }

  std::vector<extensions::ImageLoader::ImageRepresentation> info_list;
  for (const auto& iter : extensions::IconsInfo::GetIcons(extension()).map()) {
    extensions::ExtensionResource resource =
        extension()->GetResource(iter.second);
    if (!resource.empty()) {
      info_list.push_back(extensions::ImageLoader::ImageRepresentation(
          resource, extensions::ImageLoader::ImageRepresentation::ALWAYS_RESIZE,
          gfx::Size(iter.first, iter.first), ui::k100Percent));
    }
  }
  extensions::ImageLoader* loader = extensions::ImageLoader::Get(GetProfile());
  loader->LoadImageFamilyAsync(
      extension(), info_list,
      base::BindOnce(&VivaldiBrowserWindow::OnIconImagesLoaded,
                     weak_ptr_factory_.GetWeakPtr()));

  // Set this as a listener for the root document holding portal-windows.
  root_doc_handler_ =
      extensions::VivaldiRootDocumentHandlerFactory::GetForBrowserContext(
          GetProfile());

  DCHECK(root_doc_handler_);
  root_doc_handler_->AddObserver(interface_helper_.get());
  GURL resource_url = extension_->GetResourceURL(resource_relative_url_);
  web_contents()->GetController().LoadURL(resource_url, content::Referrer(),
                                          ui::PAGE_TRANSITION_LINK,
                                          std::string());

  toolbar_button_provider_ =
      std::make_unique<VivaldiToolbarButtonProvider>(this);

  toolbar_button_provider_->scoped_unowned_user_data_.emplace(
      browser_->GetUnownedUserDataHost(), *toolbar_button_provider_);

  pageaction_model_observer_ =
      std::make_unique<VivaldiPageActionModelObserver>(this);

  autofill_bubble_handler_ =
      std::make_unique<autofill::AutofillBubbleHandlerImpl>(
          browser, toolbar_button_provider_.get());
}

void VivaldiBrowserWindow::InitWidget(
    const VivaldiBrowserWindowParams& create_params) {
  widget_delegate_ = std::make_unique<VivaldiWindowWidgetDelegate>(this);
  widget_delegate_->SetCanResize(
      BrowserInitState::From(browser_)->create_params().can_resize);

  // widget_ is owned by this VivaldiBrowserWindow.
  widget_ = std::make_unique<views::Widget>();
  widget_->MakeCloseSynchronous(
      base::BindOnce(&VivaldiBrowserWindow::CloseBrowserWindow,
                     weak_ptr_factory_.GetWeakPtr()));

  widget_->AddObserver(interface_helper_.get());
  widget_->AddObserver(this);

  views::Widget::InitParams init_params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET);

  init_params.delegate = widget_delegate_.get();

  // On Windows it is not enough just to set this flag in InitParams to control
  // the native frame. ShouldUseNativeFrame() and GetFrameMode() methods in
  // VivaldiDesktopWindowTreeHostWin should be overwritten as well.
  init_params.remove_standard_frame = !with_native_frame_;

  if (create_params.alpha_enabled) {
    init_params.opacity =
        views::Widget::InitParams::WindowOpacity::kTranslucent;
    if (!with_native_frame_) {
      init_params.shadow_type = views::Widget::InitParams::ShadowType::kNone;
    }
  }
  init_params.visible_on_all_workspaces =
      create_params.visible_on_all_workspaces;
  init_params.workspace = create_params.workspace;

#if BUILDFLAG(IS_MAC)
  // Widget does manual memory management of NativeWidget
  init_params.native_widget = CreateVivaldiNativeWidget(this).release();
#elif BUILDFLAG(IS_LINUX)
  init_params.wm_class_name = shell_integration_linux::GetProgramClassName();
  init_params.wm_class_class = shell_integration_linux::GetProgramClassClass();
  init_params.wayland_app_id = init_params.wm_class_class;
  const char kX11WindowRoleBrowser[] = "browser";
  const char kX11WindowRolePopup[] = "pop-up";
  const int32_t windowType = window_type();
  init_params.wm_role_name =
      windowType == VivaldiBrowserWindow::WindowType::SETTINGS ||
              windowType == VivaldiBrowserWindow::WindowType::MAIL_COMPOSER
          ? std::string(kX11WindowRolePopup)
          : std::string(kX11WindowRoleBrowser);
#elif BUILDFLAG(IS_WIN)
  // Widget does manual memory management of NativeWidget
  init_params.native_widget = CreateVivaldiNativeWidget(this).release();
#endif

  widget_->Init(std::move(init_params));

  // Stow a pointer to the browser's profile onto the window handle so that we
  // can get it later when all we have is a native view.
  widget_->SetNativeWindowProperty(Profile::kProfileKey,
                                   browser()->GetProfile());

  // The frame insets are required to resolve the bounds specifications
  // correctly. So we set the window bounds and constraints now.
  gfx::Insets frame_insets = GetFrameInsets();

  widget_->OnSizeConstraintsChanged();

  gfx::Rect window_bounds = GetInitialWindowBounds(create_params, frame_insets);
  if (!window_bounds.IsEmpty()) {
    if (window_bounds.x() != VivaldiBrowserWindowParams::kUnspecifiedPosition &&
        window_bounds.y() != VivaldiBrowserWindowParams::kUnspecifiedPosition) {
      widget_->SetBounds(window_bounds);
    } else {
      widget_->CenterWindow(window_bounds.size());
    }
  }

#if BUILDFLAG(IS_WIN)
  SetupShellIntegration(create_params);
#endif

#if BUILDFLAG(IS_LINUX)
  // This is required to make the code work.
  SetThemeProfileForWindow(GetNativeWindow(), GetProfile());
  // Setting the native theme on the top widget improves performance as the
  // widget code would otherwise have to do more work in every call to
  // Widget::GetNativeTheme(). Chrome does this in
  // BrowserFrame::SelectNativeTheme()

  // Update for ch142 (VB-120923). The code below can no longer be used, but I
  // can not reproduce original problem anymore on Ubuntu. Original fix was to
  // get dark menus when dark mode was selected in DE settings. Keeping code for
  // now in case there are issues in other desktop environments so we have a
  // starting point.
  /*
  ui::NativeTheme* native_theme = ui::NativeTheme::GetInstanceForNativeUi();
  const auto* linux_ui_theme =
      ui::LinuxUiTheme::GetForWindow(GetNativeWindow());
  if (linux_ui_theme) {
    native_theme = linux_ui_theme->GetNativeTheme();
  }
  widget_->SetNativeThemeForTest(native_theme);
  */
#endif

  paint_as_active_subscription_ =
      widget_->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
          &VivaldiBrowserWindow::PaintAsActiveChanged, base::Unretained(this)));
}

views::View* VivaldiBrowserWindow::GetWebView() const {
  views::ClientView* client_view = widget_->client_view();
  if (!client_view || client_view->children().empty())
    return nullptr;
  return client_view->children()[0];
}

void VivaldiBrowserWindow::OnIconImagesLoaded(gfx::ImageFamily image_family) {
  icon_family_ = std::move(image_family);
  widget_->UpdateWindowIcon();
}

void VivaldiBrowserWindow::ContentsDidStartNavigation() {}

void VivaldiBrowserWindow::ContentsLoadCompletedInMainFrame() {
  // Inject the browser id when the document is done loading.
  std::u16string window_id_string = base::UTF8ToUTF16(std::to_string(id()));
  std::u16string script = u"window.vivaldiWindowId = " + window_id_string +
                          u"; window.selectWindow = map => map.get(" +
                          window_id_string + u");";

  // Unretained is safe here because VivaldiBrowserWindow owns everything.
  web_contents_->GetPrimaryMainFrame()->ExecuteJavaScript(
      script,
      base::BindOnce(&VivaldiBrowserWindow::InjectVivaldiWindowIdComplete,
                     base::Unretained(this)));
}

void VivaldiBrowserWindow::InjectVivaldiWindowIdComplete(base::Value result) {
  Profile* profile = GetProfile();
  // Seen in VB-122297. If profile/browser is gone this window has been closed.
  if (!profile) {
    return;
  }
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnWebContentsHasWindow::kEventName,
      extensions::vivaldi::window_private::OnWebContentsHasWindow::Create(id()),
      profile);
}

void VivaldiBrowserWindow::OnUIReady() {
#if BUILDFLAG(IS_MAC)
  Profile* profile = GetProfile();
  // If profile/browser is gone this window has been closed. Seen in VB-123763.
  if (profile) {
    auto* app_observer = vivaldi::VivaldiAppObserver::Get(profile);

    if (app_observer) {
      app_observer->OnWindowShown(this, true);
    }
  }
#endif
}

void VivaldiBrowserWindow::Show() {
  // This function can not do the actual showing of window. It is called too
  // early by StartupBrowserCreatorImpl::OpenTabsInBrowser() &&
  // SessionRestoreImpl::RestoreTab() for VivaldiSplashBackground to be ready.
  // Actual showing of window takes place in ShowForReal().
#if !BUILDFLAG(IS_WIN)
  // The Browser associated with this browser window must become the active
  // browser at the time |Show()| is called. This is the natural behavior under
  // Windows and Ash, but other platforms will not trigger
  // OnWidgetActivationChanged() until we return to the runloop. Therefore any
  // calls to Browser::GetLastActive() will return the wrong result if we do not
  // explicitly set it here.
  // A similar block also appears in BrowserWindowCocoa::Show().
  if (browser()) {
    BrowserActiveStateManager::From(browser())->DidBecomeActive();
  }
#endif

#if BUILDFLAG(IS_WIN)
  // Do not launch update notifier if we just have restored an about page to
  // avoid conflicts running update checks coming from the about component.
  if (BrowserInitState::From(browser())->is_session_restore()) {
    content::WebContents* active_contents = GetActiveWebContents();
    if (active_contents &&
        active_contents->GetLastCommittedURL().spec() ==
            "chrome-extension://mpognobbkildjkofajifpdfhcoklimli/components/"
            "about/about.html") {
      // Kills any started update notifiers started in
      // startup_vivaldi_browser.cpp:LaunchVivaldi
      base::FilePath dir;
      base::PathService::Get(base::DIR_EXE, &dir);
      vivaldi::SendQuitUpdateNotifier(dir,
                                      /*global=*/false);
    }
  }
#endif  // buildflag(IS_WIN)
}

void VivaldiBrowserWindow::ShowForReal() {
  is_hidden_ = false;

  keep_alive_ = std::make_unique<ScopedKeepAlive>(
      KeepAliveOrigin::CHROME_APP_DELEGATE, KeepAliveRestartOption::DISABLED);

  // In maximized state IsVisible is true and activate does not show a
  // hidden window.
  ui::mojom::WindowShowState current_state = GetRestoredState();
  if (widget_->IsVisible() &&
      current_state != ui::mojom::WindowShowState::kMaximized) {
    widget_->Activate();
  } else {
    widget_->Show();
  }

  ui::mojom::WindowShowState initial_show_state =
      BrowserInitState::From(browser_)->initial_show_state();
  if (initial_show_state == ui::mojom::WindowShowState::kFullscreen) {
    auto* screen = display::Screen::Get();
    auto display = screen->GetDisplayNearestWindow(GetNativeWindow());
    SetFullscreen(true, display.id());
  } else if (initial_show_state == ui::mojom::WindowShowState::kMaximized)
    Maximize();
  else if (initial_show_state == ui::mojom::WindowShowState::kMinimized)
    Minimize();

  OnNativeWindowChanged();

  // If not already present, load any persistent tabs (pinned and ws) that were
  // present when last window was closed without quitting application. Only Mac
  // saves this informantion now, but we may have to extend this for all due to
  // extension that allow the application to run in background with no windows.
  // These tabs are already present when we open the window using the profile
  // selector.
  sessions::OpenPersistentTabs(browser_, HasPersistentTabs());
}

void VivaldiBrowserWindow::Hide() {
  is_hidden_ = true;
  widget_->Hide();
  keep_alive_.reset();
}

bool VivaldiBrowserWindow::IsVisible() const {
  return widget_->IsVisible();
}

void VivaldiBrowserWindow::SetBounds(const gfx::Rect& bounds) {
  widget_->SetBounds(bounds);
}

// Close can be called three times when closing a window:
// WM-'x' button -> Close() -> ConfirmWindowClose() -> Close() ->
// ConfirmWindowClose() -> Browser::ShouldCloseWindow() -> Close() ->
// ConfirmWindowClose()
// Any dialogs in ConfirmWindowClose() are only showed the first time but it
// is broken due to that onbeforeunload can interfere.
void VivaldiBrowserWindow::Close() {
#if BUILDFLAG(IS_WIN)
  // This must be as early as possible.
  bool should_quit_if_last_browser =
      browser_shutdown::IsTryingToQuit() ||
      KeepAliveRegistry::GetInstance()->IsKeepingAliveOnlyByBrowserOrigin();
  if (should_quit_if_last_browser) {
    vivaldi::OnShutdownStarted();
  }
#endif  // BUILDFLAG(IS_WIN)

  if (widget_) {
    // This can trigger our confirm dialogs and onbeforeunload events.
    widget_->Close();
    // widget_ is nulled in OnWidgetDestroyed.
  } else {
    // No widget - no callback to ConfirmWindowClose() or its delegate.
    CloseCleanup();
  }
}

// This function should:
// 1 Ideally be called only once during the window-close-sequence.
// 2 Must be called before any tabs have been removed.
// 3 Must be called after any dialog or code that can abort the close-sequence
//   (note: onbeforeunload)
void VivaldiBrowserWindow::CloseCleanup() {
  MovePersistentTabsToOtherWindowIfNeeded();
  extensions::DevtoolsConnectorAPI::CloseDevtoolsForBrowser(GetProfile(),
                                                            browser());
}

bool VivaldiBrowserWindow::HasPersistentTabs() {
  TabStripModel* tab_strip_model = browser_->tab_strip_model();
  for (int i = 0; i < tab_strip_model->count(); ++i) {
    if (tab_strip_model->IsTabPinned(i)) {
      return true;
    }
    content::WebContents* content = tab_strip_model->GetWebContentsAt(i);
    if (::vivaldi::TabExtData::Get(content)->GetWorkspaceId()) {
      return true;
    }
  }
  return false;
}

std::vector<int> VivaldiBrowserWindow::GetPersistentTabIds() {
  std::vector<int> ids;
  TabStripModel* tab_strip_model = browser_->tab_strip_model();
  for (int i = 0; i < tab_strip_model->count(); ++i) {
    if (tab_strip_model->IsTabPinned(i)) {
      content::WebContents* content = tab_strip_model->GetWebContentsAt(i);
      ids.push_back(sessions::SessionTabHelper::IdForTab(content).id());
    } else {
      content::WebContents* content = tab_strip_model->GetWebContentsAt(i);
      if (::vivaldi::TabExtData::Get(content)->GetWorkspaceId()) {
        ids.push_back(sessions::SessionTabHelper::IdForTab(content).id());
      }
    }
  }
  return ids;
}

void VivaldiBrowserWindow::MovePersistentTabsToOtherWindowIfNeeded() {
  BrowserWindowInterface* candidate =
      ::vivaldi::ui_tools::FindBrowserForPersistentTabs(browser_);
  if (!candidate) {
    return;
  }

  is_moving_persistent_tabs_ = true;

  std::vector<int> pinned_tabs_to_move;
  std::vector<int> workspace_tabs_to_move;
  TabStripModel* tab_strip_model = browser_->tab_strip_model();

  // NOTE(ondrej@vivaldi.com): moving a set of tabs - we can run the sanitizer
  // only when all the tabs are properly placed. The tabstrip can be temporarily
  // inconsistent during the moves and the sanitizer may cause stacks deletion
  // for instance.
  ::vivaldi::related_tabs::VivaldiSanitizerGuard sanitizer_guard;
  sanitizer_guard.Insert(candidate->tab_strip_model());
  sanitizer_guard.Insert(tab_strip_model);

  for (int i = 0; i < tab_strip_model->count(); ++i) {
    content::WebContents* content = tab_strip_model->GetWebContentsAt(i);
    if (tab_strip_model->IsTabPinned(i)) {
      pinned_tabs_to_move.push_back(
          sessions::SessionTabHelper::IdForTab(content).id());
    } else if (::vivaldi::TabExtData::Get(content)->GetWorkspaceId()) {
      workspace_tabs_to_move.push_back(
          sessions::SessionTabHelper::IdForTab(content).id());
    }
  }

  // Ensure that all tabs are added after the last pinned tab in the target
  // window.
  int new_index = 0;
  tab_strip_model = candidate->tab_strip_model();
  for (int i = 0; i < tab_strip_model->count(); ++i) {
    if (tab_strip_model->IsTabPinned(i)) {
      new_index = i + 1;
    }
  }

  // We increment the 'new_index' by one ourselves to get all moved pinned tabs
  // alongside to each other.
  int index = 0;
  for (size_t i = 0; i < pinned_tabs_to_move.size(); i++) {
    if (::vivaldi::ui_tools::GetTabById(pinned_tabs_to_move[i], nullptr,
                                        &index)) {
      if (!::vivaldi::ui_tools::MoveTabToWindow(browser_, candidate, index,
                                                &new_index, 0,
                                                AddTabTypes::ADD_PINNED)) {
        NOTREACHED();
        // break;
      }
      new_index += 1;
    }
  }

  for (size_t i = 0; i < workspace_tabs_to_move.size(); i++) {
    if (::vivaldi::ui_tools::GetTabById(workspace_tabs_to_move[i], nullptr,
                                        &index)) {
      if (!::vivaldi::ui_tools::MoveTabToWindow(browser_, candidate, index,
                                                &new_index, 0,
                                                AddTabTypes::ADD_NONE)) {
        NOTREACHED();
        // break;
      }
      new_index += 1;
    }
  }
  is_moving_persistent_tabs_ = false;
}

// Saves to session if possible.
void VivaldiBrowserWindow::AutoSaveSession() {
#if !BUILDFLAG(IS_MAC)
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->is_vivaldi()) {
          Profile* profile = browser->GetProfile();
          // VivaldiBrowserWindow might have a destroyed browser without
          // profile.
          if (profile && !profile->IsGuestSession()) {
            if (sessions::IndexServiceFactory::GetForBrowserContextIfExists(
                    profile)) {
              sessions::AutoSave(profile, true);
              return false;  // stop iterating
            }
          }
        }
        return true;  // continue iterating
      });
#endif  // !IS_MAC
}

// Similar to `CanClose()` and `OnWindowCloseRequested()` in views::BrowserView
bool VivaldiBrowserWindow::ConfirmWindowClose() {
  if (is_moving_persistent_tabs_) {
    // Returning false means the window will not be closed.
    return false;
  }

#if !BUILDFLAG(IS_MAC)
  int tabbed_windows_cnt = vivaldi::GetBrowserCountOfType(Browser::TYPE_NORMAL);
  bool isQuit = browser_shutdown::IsTryingToQuit() || tabbed_windows_cnt == 1;
  if (isQuit) {
    switch (GetQuitAction()) {
      case QuitAction::SaveSessionOnQuit:
        AutoSaveSession();
        break;
      case QuitAction::ShowDialogOnQuit: {
        // Only one window (in case there are more) shall open dialog.
        bool show = AcquireQuitDialog();
        if (show) {
          // We can attempt a close for a non-active window from the window
          // panel.
          if (!IsActive()) {
            this->Activate();
          }
          // Dialog needs a visible window.
          if (IsMinimized()) {
            Restore();
          }
          new vivaldi::VivaldiQuitConfirmationDialog(
              base::BindOnce(&VivaldiBrowserWindow::ContinueClose,
                             weak_ptr_factory_.GetWeakPtr(),
                             CloseDialogMode::QuitApplication),
              nullptr, GetNativeWindow(),
              new vivaldi::VivaldiDialogQuitDelegate());
        }
        return false;
      }
      default:
        break;
    }
  }
  if (!browser_shutdown::IsTryingToQuit() && tabbed_windows_cnt >= 1) {
    if (ShouldShowDialogOnCloseWindow()) {
      // We can attempt a close for a non-active window from the window panel.
      if (!IsActive()) {
        this->Activate();
      }
      // Dialog needs a visible window.
      if (IsMinimized()) {
        Restore();
      }
      new vivaldi::VivaldiQuitConfirmationDialog(
          base::BindOnce(&VivaldiBrowserWindow::ContinueClose,
                         weak_ptr_factory_.GetWeakPtr(),
                         CloseDialogMode::CloseWindow),
          nullptr, GetNativeWindow(),
          new vivaldi::VivaldiDialogCloseWindowDelegate());
      return false;
    }
  }
#endif  // !BUILDFLAG(IS_MAC)

#if BUILDFLAG(IS_MAC)
  // Save pinned tabs and/or WS tabs to a session file when we close the last
  // normal window (without quitting). It will be used to restore those tabs if
  // we open a new window.
  if (!browser_shutdown::IsTryingToQuit() &&
      ShouldSavePersistentTabsOnCloseWindow()) {
    std::vector<int> ids = GetPersistentTabIds();
    sessions::SavePersistentTabs(GetProfile(), ids);
  }
#endif  // BUILDFLAG(IS_MAC)

  // Since we do not show any dialog we have to call code that the delegate
  // would otherwise do.
  // TODO: This is too early (because of ShouldCloseWindow() below), but we do
  // not have a later hook at the moment that can be used with all tabs in
  // place.
  CloseCleanup();

  if (!UnloadController::From(browser_)->HandleBeforeClose()) {
    // Onbeforunload events may have been fired with the call above. This means
    // the whole close operation can still be called off.
    return false;
  }

  // This adds a quick hide code path to avoid VB-33480
  int count;
  if (UnloadController::From(browser_)->OkToCloseWithInProgressDownloads(
          &count) == UnloadController::DownloadCloseType::kOk) {
    Hide();
  }
  if (!browser()->tab_strip_model()->empty()) {
    Hide();
    UnloadController::From(browser_)->OnWindowClosing();
    return false;
  }

  if (GetProfile()->IsIncognitoProfile()) {
    // Delete the thumbnails created by the private Window.
    VivaldiImageStore::ScheduleRemovalOfUnusedUrlData(GetProfile(), 0);
  }

  int id = browser()->GetSessionID().id();
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnWindowClosed::kEventName,
      extensions::vivaldi::window_private::OnWindowClosed::Create(id),
      GetProfile());

  // In case of windows without any tabs, like a settings window.
  UnloadController::From(browser_)->OnWindowClosing();

  return true;
}

void VivaldiBrowserWindow::ContinueClose(CloseDialogMode mode,
                                         bool accepted,
                                         bool stop_asking) {
  PrefService* prefs = GetProfile()->GetPrefs();
  if (accepted) {
    quit_dialog_shown_ = true;

    if (mode == CloseDialogMode::QuitApplication) {
      SetQuitDialogOwner(nullptr);
      prefs->SetBoolean(vivaldiprefs::kSystemShowExitConfirmationDialog,
                        !stop_asking);

      // Only one window shows a dialog and the rest must follow.
      AcceptQuitForAllWindows();
    } else {
      prefs->SetBoolean(vivaldiprefs::kWindowsShowWindowCloseConfirmationDialog,
                        !stop_asking);
      // TODO: This is too early as the browser() may fire onbeforeunload events
      // that again can abort the close sequence.
      CloseCleanup();
      Close();
    }
  } else {
    browser_shutdown::SetTryingToQuit(false);
  }
}

// static
// We used this function from Chromium to signal that a close action
// (application or window) has been stopped by the user due to beforeunload
// handling
void VivaldiBrowserWindow::CancelWindowClose() {
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->is_vivaldi()) {
          VivaldiBrowserWindow* window =
              static_cast<VivaldiBrowserWindow*>(browser->GetWindow());
          window->quit_dialog_shown_ = false;
          window->close_dialog_shown_ = false;
        }
        return true;  // iterating over all browsers
      });
}

VivaldiBrowserWindow::QuitAction VivaldiBrowserWindow::GetQuitAction() {
  bool closed_due_to_profile =
      extensions::VivaldiWindowsAPI::IsWindowClosingBecauseProfileClose(
          browser());
  if (!closed_due_to_profile && !quit_dialog_shown_ &&
      browser()->GetType() == Browser::TYPE_NORMAL &&
      !GetProfile()->IsGuestSession()) {
    PrefService* prefs = GetProfile()->GetPrefs();
    return prefs->GetBoolean(vivaldiprefs::kSystemShowExitConfirmationDialog)
               ? QuitAction::ShowDialogOnQuit
               : QuitAction::SaveSessionOnQuit;
  } else {
    return QuitAction::DoNothingOnQuit;
  }
}

bool VivaldiBrowserWindow::ShouldShowDialogOnCloseWindow() {
  const PrefService* prefs = GetProfile()->GetPrefs();
  bool prompt_on_close = prefs->GetBoolean(
      vivaldiprefs::kWindowsShowWindowCloseConfirmationDialog);
  bool closed_due_to_profile =
      extensions::VivaldiWindowsAPI::IsWindowClosingBecauseProfileClose(
          browser());
  return prompt_on_close && !closed_due_to_profile && !quit_dialog_shown_ &&
         !close_dialog_shown_ &&
         // Can happen if all tabs have been moved (eg, if all are pinned)
         !browser()->tab_strip_model()->empty() &&
         browser()->GetType() == Browser::TYPE_NORMAL &&
         !GetProfile()->IsGuestSession();
}

// To be used when window closes while the application keeps running (typical
// behavior for Mac). Returns true if pinned tabs and open workspaces
// should be saved to a separate session entry. Normal session code does not
// handle saving pinned tabs and workspaces when last window closes. Behavior is
// to discard all. We want to keep it.
bool VivaldiBrowserWindow::ShouldSavePersistentTabsOnCloseWindow() {
  if (GetProfile()->IsGuestSession() || GetProfile()->IsOffTheRecord()) {
    return false;
  }
  int tabbed_windows_cnt = 0;

  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
          if (!browser->GetProfile()->IsGuestSession() &&
              !browser->GetProfile()->IsOffTheRecord()) {
            tabbed_windows_cnt++;
          }
        }
        return true;  // iterating over all browsers
      });

  if (tabbed_windows_cnt != 1) {
    return false;
  }

  return HasPersistentTabs();
}

void VivaldiBrowserWindow::SetQuitDialogOwner(VivaldiBrowserWindow* owner) {
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->is_vivaldi()) {
          static_cast<VivaldiBrowserWindow*>(browser->GetWindow())
              ->quit_dialog_owner_ = owner;
        }
        return true;  // iterating over all browsers
      });
}

// We may have several windows. They will all call this function almost at the
// same time on quit. Only one will show the dialog.
bool VivaldiBrowserWindow::AcquireQuitDialog() {
  if (!quit_dialog_owner_) {
    if (vivaldi::GetBrowserCountOfType(Browser::TYPE_NORMAL) == 1) {
      SetQuitDialogOwner(this);
    } else {
      BrowserWindowInterface* browser = FindActiveBrowserWindowInterface();
      if (!browser || browser->GetWindow() == this) {
        SetQuitDialogOwner(this);
      }
    }
  }
  return quit_dialog_owner_ == this;
}

// This is to signal a quit to all windows. Even those the do not show the
// dialog.
void VivaldiBrowserWindow::AcceptQuitForAllWindows() {
  AutoSaveSession();

  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->is_vivaldi()) {
          VivaldiBrowserWindow* window =
              static_cast<VivaldiBrowserWindow*>(browser->GetWindow());
          window->quit_dialog_shown_ = true;
          window->CloseCleanup();
          window->Close();
        }
        return true;  // iterating over all browsers
      });
}

DownloadBubbleUIController*
VivaldiBrowserWindow::GetDownloadBubbleUIController() {
  return nullptr;
}

void VivaldiBrowserWindow::ConfirmBrowserCloseWithPendingDownloads(
    int download_count,
    DownloadCloseType dialog_type,
    base::OnceCallback<void(bool)> callback) {
#if BUILDFLAG(IS_MAC)
  // We allow closing the window here since the real quit decision on Mac is
  // made in [AppController quit:].
  std::move(callback).Run(true);
#else
  DownloadInProgressDialogView::Show(GetNativeWindow(), download_count,
                                     dialog_type, std::move(callback));
#endif  // OS_MAC
}

void VivaldiBrowserWindow::Activate() {
  widget_->Activate();
}

void VivaldiBrowserWindow::Deactivate() {
  widget_->Deactivate();
}

bool VivaldiBrowserWindow::IsActive() const {
  if (!widget_)
    return false;
  return widget_->IsActive();
}

gfx::NativeWindow VivaldiBrowserWindow::GetNativeWindow() const {
  if (!widget_)
    return gfx::NativeWindow();
  return widget_->GetNativeWindow();
}

std::vector<StatusBubble*> VivaldiBrowserWindow::GetStatusBubbles() {
  return std::vector<StatusBubble*>();
}

gfx::Rect VivaldiBrowserWindow::GetRestoredBounds() const {
  if (!widget_) {
    return gfx::Rect();
  }

  gfx::Rect bounds = widget_->GetRestoredBounds();
#if BUILDFLAG(IS_WIN)
  // NOTE(andre@vivaldi.com) : VB-111399.
  // If the current window is maximized we need to take into account the magic
  // happening in the hwnd_message_handler where borders are added and removed
  // based on window state. This is just to make sure that we don't bleed onto
  // another monitor space and any new windows that should go to the same as
  // |this| stays. A border of 1 pixel is added in maximized state.
  if (IsMaximized()) {
    bounds.set_x(bounds.x() + 2);
    bounds.set_width(bounds.width() - 2);

    bounds.set_y(bounds.y() + 2);
    bounds.set_height(bounds.height() - 2);
  }
#endif  // IS_WIN
  return bounds;
}

ui::mojom::WindowShowState VivaldiBrowserWindow::GetRestoredState() const {
  if (!widget_)
    return ui::mojom::WindowShowState::kDefault;

  // First normal states are checked.
  if (IsFullscreen())
    return ui::mojom::WindowShowState::kFullscreen;
  if (IsMaximized())
    return ui::mojom::WindowShowState::kMaximized;

#if defined(USE_AURA)
  // Use kRestoreShowStateKey in case a window is minimized/hidden.
  ui::mojom::WindowShowState restore_state =
      widget_->GetNativeWindow()->GetProperty(
          aura::client::kRestoreShowStateKey);

  // Whitelist states to return so that invalid and transient states
  // are not saved and used to restore windows when they are recreated.
  switch (restore_state) {
    case ui::mojom::WindowShowState::kNormal:
    case ui::mojom::WindowShowState::kMaximized:
    case ui::mojom::WindowShowState::kFullscreen:
      return restore_state;
    default:
      break;
  }
#endif

  return ui::mojom::WindowShowState::kNormal;
}

gfx::Rect VivaldiBrowserWindow::GetBounds() const {
  if (!widget_)
    return gfx::Rect();

  gfx::Rect bounds = widget_->GetWindowBoundsInScreen();
  gfx::Insets frame_insets = GetFrameInsets();
  bounds.Inset(frame_insets);
  return bounds;
}

gfx::Insets VivaldiBrowserWindow::GetFrameInsets() const {
  gfx::Insets frame_insets = gfx::Insets();
#if !BUILDFLAG(IS_WIN)
  if (with_native_frame_) {
    // The pretend client_bounds passed in need to be large enough to ensure
    // that GetWindowBoundsForClientBounds() doesn't decide that it needs more
    // than the specified amount of space to fit the window controls in, and
    // return a number larger than the real frame insets. Most window controls
    // are smaller than 1000x1000px, so this should be big enough.
    gfx::Rect client_bounds = gfx::Rect(1000, 1000);
    gfx::Rect window_bounds =
        widget_->non_client_view()->GetWindowBoundsForClientBounds(
            client_bounds);
    frame_insets = window_bounds.InsetsFrom(client_bounds);
  }
#endif
  return frame_insets;
}

bool VivaldiBrowserWindow::IsMaximized() const {
  if (!widget_)
    return false;
  return widget_->IsMaximized();
}

bool VivaldiBrowserWindow::IsMinimized() const {
  if (!widget_)
    return false;
  return widget_->IsMinimized();
}

void VivaldiBrowserWindow::Maximize() {
  if (!widget_)
    return;
  widget_->Maximize();
}

void VivaldiBrowserWindow::Minimize() {
  if (!widget_)
    return;
  widget_->Minimize();
}

void VivaldiBrowserWindow::Restore() {
  if (!widget_)
    return;
  if (IsFullscreen()) {
    widget_->SetFullscreen(false);
  } else {
    widget_->Restore();
  }
}

LocationBar* VivaldiBrowserWindow::GetLocationBar() const {
  return nullptr;
}

void VivaldiBrowserWindow::UpdateToolbar(content::WebContents* contents) {
  tabs::TabInterface* tab_interface = browser()->GetActiveTabInterface();

  page_actions::PageActionController* page_action_controller = nullptr;

  if (tab_interface && tab_interface->GetTabFeatures()) {
    page_action_controller =
        tab_interface->GetTabFeatures()->page_action_controller();
  }

  pageaction_model_observer_->OnNewActiveController(page_action_controller);
}

bool VivaldiBrowserWindow::UpdateToolbarSecurityState() {
  // We may end up here during destruction.
  /* if (toolbar_.get()) {
    return toolbar_->UpdateSecurityState();
  }*/

  return false;
}

void VivaldiBrowserWindow::HandleMouseChange(bool motion) {
  if (last_motion_ != motion || motion == false) {
    extensions::VivaldiUIEvents::SendMouseChangeEvent(browser_->GetProfile(),
                                                      motion);
  }
  last_motion_ = motion;
}

content::KeyboardEventProcessingResult
VivaldiBrowserWindow::PreHandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  return content::KeyboardEventProcessingResult::NOT_HANDLED;
}

bool VivaldiBrowserWindow::HandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  bool is_auto_repeat;
#if BUILDFLAG(IS_MAC)
  is_auto_repeat = event.GetModifiers() & blink::WebInputEvent::kIsAutoRepeat;
#else
  // Ideally we should do what we do above for Mac, but it is not 100% reliable
  // (at least on Linux). Try pressing F1 for a while and switch to F2. The
  // first auto repeat is not flagged as such.
  is_auto_repeat = false;
  if (event.GetType() == blink::WebInputEvent::Type::kRawKeyDown) {
    is_auto_repeat = event.windows_key_code == last_key_code_;
    last_key_code_ = event.windows_key_code;
  } else if (event.GetType() != blink::WebInputEvent::Type::kKeyDown &&
             event.GetType() != blink::WebInputEvent::Type::kChar) {
    last_key_code_ = 0;
  }
#endif  // BUILDFLAG(IS_MAC)

  extensions::VivaldiUIEvents::SendKeyboardShortcutEvent(
      id(), browser_->GetProfile(), event, is_auto_repeat, false);

  if (!widget_)
    return false;

  return unhandled_keyboard_event_handler_.HandleKeyboardEvent(
      event, widget_->GetFocusManager());
}

ui::AcceleratorProvider* VivaldiBrowserWindow::GetAcceleratorProvider() {
  return interface_helper_.get();
}

PinnedToolbarActions* VivaldiBrowserWindow::GetPinnedToolbarActions() {
  return nullptr;
}

bool VivaldiBrowserWindow::IsTabStripEditable() const {
  return true;
}

bool VivaldiBrowserWindow::IsToolbarVisible() const {
  return false;
}

// See comments on: BrowserWindow.VivaldiShowWebSiteSettingsAt.
void VivaldiBrowserWindow::VivaldiShowWebsiteSettingsAt(
    Profile* profile,
    content::WebContents* web_contents,
    const GURL& url,
    gfx::Point pos) {
#if defined(USE_AURA)
  gfx::Rect anchor_rect = gfx::Rect();
#else  // Mac
  gfx::Rect anchor_rect = gfx::Rect(pos, gfx::Size());
#endif
  views::BubbleDialogDelegateView* bubble =
      PageInfoBubbleView::CreatePageInfoBubble(
          PageInfoBubbleSpecification::Builder({}, GetNativeWindow(),
                                               web_contents, url)
              .AddAnchorRect(anchor_rect)
              .AddPageInfoClosingCallback(base::BindOnce(
                  &VivaldiBrowserWindow::OnWebsiteSettingsStatClosed,
                  weak_ptr_factory_.GetWeakPtr()))
              .Build());
  bubble->SetAnchorRect(gfx::Rect(pos, gfx::Size()));
  bubble->GetWidget()->Show();
  ReportWebsiteSettingsState(true);
}

void VivaldiBrowserWindow::OnWebsiteSettingsStatClosed(
    views::Widget::ClosedReason closed_reason,
    bool reload_prompt) {
  ReportWebsiteSettingsState(false);
}

void VivaldiBrowserWindow::ReportWebsiteSettingsState(bool visible) {
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnPageInfoPopupChanged::kEventName,
      extensions::vivaldi::window_private::OnPageInfoPopupChanged::Create(
          id(), visible),
      GetProfile());
}

std::unique_ptr<FindBar> VivaldiBrowserWindow::CreateFindBar() {
  return std::unique_ptr<FindBar>();
}

ExclusiveAccessContext* VivaldiBrowserWindow::GetExclusiveAccessContext() {
  return interface_helper_.get();
}

void VivaldiBrowserWindow::DeleteBrowserWindow() {
  delete this;
}

gfx::Size VivaldiBrowserWindow::GetContentsSize() const {
  // TODO(pettern): This is likely not correct, should be tab contents.
  return GetBounds().size();
}

void VivaldiBrowserWindow::ShowEmojiPanel() {
  if (!widget_)
    return;
  widget_->ShowEmojiPanel();
}

bool VivaldiBrowserWindow::IsUnframedModeEnabled() const {
  // Only for IWA, isolated web apps, enterprise only feature.
  return false;
}

std::string VivaldiBrowserWindow::GetWorkspace() const {
  if (!widget_)
    return std::string();
  return widget_->GetWorkspace();
}

bool VivaldiBrowserWindow::IsVisibleOnAllWorkspaces() const {
  if (!widget_)
    return false;
  return widget_->IsVisibleOnAllWorkspaces();
}

Profile* VivaldiBrowserWindow::GetProfile() const {
  return browser_ ? browser_->GetProfile() : nullptr;
}

content::WebContents* VivaldiBrowserWindow::GetActiveWebContents() const {
  return browser_->tab_strip_model()->GetActiveWebContents();
}

ShowTranslateBubbleResult VivaldiBrowserWindow::ShowTranslateBubble(
    content::WebContents* contents,
    translate::TranslateStep step,
    const std::string& source_language,
    const std::string& target_language,
    translate::TranslateErrors error_type,
    bool is_user_gesture) {
  return ShowTranslateBubbleResult::kBrowserWindowNotValid;
}

void VivaldiBrowserWindow::UpdateDevTools(
    content::WebContents* inspected_web_contents) {
  TabStripModel* tab_strip_model = browser_->tab_strip_model();

  // DevToolsWindow code has already activated the tab.
  content::WebContents* contents = tab_strip_model->GetActiveWebContents();
  int tab_id = sessions::SessionTabHelper::IdForTab(contents).id();
  extensions::DevtoolsConnectorAPI* api =
      extensions::DevtoolsConnectorAPI::GetFactoryInstance()->Get(
          browser_->GetProfile());
  DCHECK(api);

  // Iterate the list of inspected tabs and send events if any is
  // in the process of closing.
  for (int i = 0; i < tab_strip_model->count(); ++i) {
    content::WebContents* inspected_contents =
        tab_strip_model->GetWebContentsAt(i);
    DevToolsWindow* w =
        DevToolsWindow::GetInstanceForInspectedWebContents(inspected_contents);
    if (w && w->IsClosing()) {
      int id = sessions::SessionTabHelper::IdForTab(inspected_contents).id();
      extensions::DevtoolsConnectorAPI::SendClosed(browser_->GetProfile(), id);
      ResetDockingState(id);
    }
  }

  // Get the docking state.
  auto& prefs =
      browser_->GetProfile()->GetPrefs()->GetDict(prefs::kDevToolsPreferences);

  std::string docking_state;

  DevToolsWindow* window =
      DevToolsWindow::GetInstanceForInspectedWebContents(contents);

  if (window) {
    // We handle the closing devtools windows above.
    if (!window->IsClosing()) {
      const std::string* tmp_str = prefs.FindString("currentDockState");
      extensions::DevtoolsConnectorItem* item =
          api->GetOrCreateDevtoolsConnectorItem(tab_id);
      if (tmp_str) {
        docking_state = *tmp_str;
        // Strip quotation marks from the state.
        base::ReplaceChars(docking_state, "\"", "", &docking_state);
        if (item->docking_state() != docking_state) {
          item->set_docking_state(docking_state);

          extensions::DevtoolsConnectorAPI::SendDockingStateChanged(
              browser_->GetProfile(), tab_id, docking_state);
        }
      }
    }
  }
}

void VivaldiBrowserWindow::ResetDockingState(int tab_id) {
  extensions::DevtoolsConnectorAPI* api =
      extensions::DevtoolsConnectorAPI::GetFactoryInstance()->Get(
          browser_->GetProfile());
  DCHECK(api);

  extensions::DevtoolsConnectorItem* item =
      api->GetOrCreateDevtoolsConnectorItem(tab_id);

  item->ResetDockingState();

  extensions::DevtoolsConnectorAPI::SendDockingStateChanged(
      browser_->GetProfile(), tab_id, item->docking_state());
}

bool VivaldiBrowserWindow::IsToolbarShowing() const {
  return false;
}

bool VivaldiBrowserWindow::IsLocationBarVisible() const {
  return false;
}

views::View* VivaldiBrowserWindow::GetContentsView() const {
  if (!widget_)
    return nullptr;
  return widget_->GetContentsView();
}

gfx::NativeView VivaldiBrowserWindow::GetNativeView() {
  if (!widget_)
    return gfx::NativeView();
  return widget_->GetNativeView();
}

views::View* VivaldiBrowserWindow::GetBubbleDialogAnchor() const {
  return GetWebView();
}

void VivaldiBrowserWindow::OnNativeWindowChanged(bool moved) {
  // This may be called during Init before |widget_| is set.
  if (!widget_)
    return;

#if defined(USE_AURA)
  int resize_inside =
      (IsFullscreen() || IsMaximized()) ? 0 : resize_inside_bounds_size();
  gfx::Insets inset = gfx::Insets::TLBR(resize_inside, resize_inside,
                                        resize_inside, resize_inside);
  if (aura::Window* native_window = GetNativeWindow()) {
    // Add the targeter on the window, not its root window. The root window does
    // not have a delegate, which is needed to handle the event in Linux.
    event_targeter_ = native_window->SetEventTargeter(
        std::make_unique<VivaldiWindowEasyResizeWindowTargeter>(
            gfx::Insets(inset), this));
  }
#endif

  WindowStateData old_state = window_state_data_;
  WindowStateData new_state;
  if (widget_->IsFullscreen()) {
    new_state.state = ui::mojom::WindowShowState::kFullscreen;
  } else if (widget_->IsMaximized()) {
    new_state.state = ui::mojom::WindowShowState::kMaximized;
  } else if (widget_->IsMinimized()) {
    new_state.state = ui::mojom::WindowShowState::kMinimized;
  } else {
    new_state.state = ui::mojom::WindowShowState::kNormal;
  }
  new_state.bounds = widget_->GetWindowBoundsInScreen();

  // Call the delegate so it can dispatch events to the js side.
  // Ignore the case when moving away from the initial value
  //  ui::mojom::WindowShowState::kDefault to the first valid state.
  if (old_state.state != ui::mojom::WindowShowState::kDefault &&
      old_state.state != new_state.state) {
    OnStateChanged(new_state.state);
  }

  if (old_state.bounds.x() != new_state.bounds.x() ||
      old_state.bounds.y() != new_state.bounds.y()) {
    // We only send an event when the position of the window changes.
    OnPositionChanged();
  }

  window_state_data_ = new_state;
}

void VivaldiBrowserWindow::OnNativeClose() {
  web_modal::WebContentsModalDialogManager* modal_dialog_manager =
      web_modal::WebContentsModalDialogManager::FromWebContents(web_contents());
  if (modal_dialog_manager) {
    modal_dialog_manager->SetDelegate(nullptr);
  }
}

void VivaldiBrowserWindow::OnNativeWindowActivationChanged(bool active) {
  UpdateActivation(active);
}

void VivaldiBrowserWindow::UpdateActivation(bool is_active) {
  if (is_active_ != is_active) {
    is_active_ = is_active;
    OnActivationChanged(is_active_);
  }
}

void VivaldiBrowserWindow::OnViewWasResized() {
  for (auto& observer : modal_dialog_observers_) {
    observer.OnPositionRequiresUpdate();
  }
}

void VivaldiBrowserWindow::UpdateTitleBar() {
  if (!widget_)
    return;
  widget_->UpdateWindowTitle();
  widget_->UpdateWindowIcon();
}

std::u16string VivaldiBrowserWindow::GetTitle() {
  if (!extension_)
    return std::u16string();

  // WebContents::GetTitle() will return the page's URL if there's no <title>
  // specified. However, we'd prefer to show the name of the extension in that
  // case, so we directly inspect the NavigationEntry's title.
  std::u16string title;
  content::NavigationEntry* entry =
      web_contents() ? web_contents()->GetController().GetLastCommittedEntry()
                     : nullptr;
  if (!entry || entry->GetTitle().empty()) {
    title = base::UTF8ToUTF16(extension_->name());
  } else {
    title = web_contents()->GetTitle();
  }
  title += u" - Vivaldi";
  base::RemoveChars(title, u"\n", &title);
  return title;
}

void VivaldiBrowserWindow::OnActiveTabChanged(
    content::WebContents* old_contents,
    content::WebContents* new_contents,
    int index,
    int reason) {
  UpdateTitleBar();

  extensions::VivaldiRootDocumentHandler* rootdocument_handler =
      extensions::VivaldiRootDocumentHandlerFactory::GetForBrowserContext(
          browser_->GetProfile());

  rootdocument_handler->InfoBarContainer()->ChangeInfoBarManager(
      infobars::ContentInfoBarManager::FromWebContents(new_contents));
}

web_modal::WebContentsModalDialogHost*
VivaldiBrowserWindow::GetWebContentsModalDialogHost() {
  return interface_helper_.get();
}

web_modal::WebContentsModalDialogHost*
VivaldiBrowserWindow::GetWebContentsModalDialogHostFor(
    content::WebContents* web_contents) {
  return interface_helper_.get();
}

void VivaldiBrowserWindow::SetFullscreen(bool enable, int64_t display_id) {
  if (!widget_)
    return;

  is_in_fullscreen_transition_ = true;

  views::WebView* webview = static_cast<views::WebView*>(GetWebView());
  webview->SetFastResize(true);

  widget_->SetFullscreen(enable);
}

bool VivaldiBrowserWindow::IsFullscreen() const {
  if (!widget_)
    return false;
  return widget_->IsFullscreen();
}

void VivaldiBrowserWindow::OnStateChanged(ui::mojom::WindowShowState state) {
  using extensions::vivaldi::window_private::WindowState;
  WindowState window_state = ConvertToJSWindowState(state);
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnStateChanged::kEventName,
      extensions::vivaldi::window_private::OnStateChanged::Create(id(),
                                                                  window_state),
      browser_->GetProfile());
}

void VivaldiBrowserWindow::OnActivationChanged(bool activated) {
  // Browser can be nullptr if our UI renderer has crashed.
  if (!browser_)
    return;

  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnActivated::kEventName,
      extensions::vivaldi::window_private::OnActivated::Create(id(), activated),
      browser_->GetProfile());
}

void VivaldiBrowserWindow::OnPositionChanged() {
  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnPositionChanged::kEventName,
      extensions::vivaldi::window_private::OnPositionChanged::Create(id()),
      browser_->GetProfile());
}

bool VivaldiBrowserWindow::DoBrowserControlsShrinkRendererSize(
    const content::WebContents* contents) const {
  return false;
}

ui::NativeTheme* VivaldiBrowserWindow::GetNativeTheme() {
  return nullptr;
}

const ui::ThemeProvider* VivaldiBrowserWindow::GetThemeProvider() const {
  return &ThemeService::GetThemeProviderForProfile(browser_->GetProfile());
}

const ui::ColorProvider* VivaldiBrowserWindow::GetColorProvider() const {
  return nullptr;
}

int VivaldiBrowserWindow::GetTopControlsHeight() const {
  return 0;
}

void VivaldiBrowserWindow::OnTabDetached(content::WebContents* contents,
                                         bool was_active) {
  extensions::VivaldiRootDocumentHandler* rootdocument_handler =
      extensions::VivaldiRootDocumentHandlerFactory::GetForBrowserContext(
          browser_->GetProfile());

  rootdocument_handler->InfoBarContainer()->ChangeInfoBarManager(nullptr);
}

/*
sharing_hub::SharingHubBubbleView* VivaldiBrowserWindow::ShowSharingHubBubble(
    share::ShareAttempt attempt) {
  return nullptr;
}
*/

void VivaldiBrowserWindow::NavigationStateChanged(
    content::WebContents* source,
    content::InvalidateTypes changed_flags) {
  if (changed_flags & content::INVALIDATE_TYPE_LOAD) {
    if (source == GetActiveWebContents()) {
      std::u16string statustext =
          CoreTabHelper::FromWebContents(source)->GetStatusText();
      ::vivaldi::BroadcastEvent(
          extensions::vivaldi::window_private::OnActiveTabStatusText::
              kEventName,
          extensions::vivaldi::window_private::OnActiveTabStatusText::Create(
              id(), base::UTF16ToUTF8(statustext)),
          GetProfile());
    }
  }
}

ui::ZOrderLevel VivaldiBrowserWindow::GetZOrderLevel() const {
  return ui::ZOrderLevel::kNormal;
}

/*
SharingDialog* VivaldiBrowserWindow::ShowSharingDialog(
    content::WebContents* contents,
    SharingDialogData data) {
  NOTIMPLEMENTED();
  return nullptr;
}
*/

bool VivaldiBrowserWindow::IsOnCurrentWorkspace() const {
#if BUILDFLAG(IS_WIN)
  // This is based on BrowserView::IsOnCurrentWorkspace()
  gfx::NativeWindow native_win = GetNativeWindow();
  if (!native_win)
    return true;

  if (base::win::GetVersion() < base::win::Version::WIN10)
    return true;

  Microsoft::WRL::ComPtr<IVirtualDesktopManager> virtual_desktop_manager;
  if (!SUCCEEDED(::CoCreateInstance(__uuidof(VirtualDesktopManager), nullptr,
                                    CLSCTX_ALL,
                                    IID_PPV_ARGS(&virtual_desktop_manager)))) {
    return true;
  }

  // Assume the current desktop if IVirtualDesktopManager fails.
  if (gfx::IsWindowOnCurrentVirtualDesktop(
          native_win->GetHost()->GetAcceleratedWidget(),
          virtual_desktop_manager) == false) {
    return false;
  }
#endif
  return true;
}

bool VivaldiBrowserWindow::IsVisibleOnScreen() const {
  return widget_->IsVisibleOnScreen();
}

autofill::AutofillBubbleHandler*
VivaldiBrowserWindow::GetAutofillBubbleHandler() {
  return interface_helper_.get();
}

void VivaldiBrowserWindow::SetDidFinishNavigationCallback(
    DidFinishNavigationCallback callback) {
  DCHECK(callback);
  DCHECK(!did_finish_navigation_callback_);
  did_finish_navigation_callback_ = std::move(callback);
}

void VivaldiBrowserWindow::OnDidFinishNavigation(bool success) {
  if (did_finish_navigation_callback_) {
    std::move(did_finish_navigation_callback_).Run(success ? this : nullptr);
  }
  // Set initial focus to the ui-document. Was VB-100061, and friends.
  web_contents()->Focus();
}

std::unique_ptr<content::EyeDropper> VivaldiBrowserWindow::OpenEyeDropper(
    content::RenderFrameHost* frame,
    content::EyeDropperListener* listener) {
  return ShowEyeDropper(frame, listener);
}

void VivaldiBrowserWindow::DraggableRegionsChanged(
    const std::vector<blink::mojom::DraggableRegionPtr>& regions,
    content::WebContents* contents) {
  if (with_native_frame_) {
    // The system handles the drag.
    return;
  }

  // This is based on RawDraggableRegionsToSkRegion from
  // chromium/extensions/browser/app_window/app_window.cc
  draggable_region_ = std::make_unique<SkRegion>();
  for (auto& region : regions) {
    draggable_region_->op(
        SkIRect::MakeLTRB(region->bounds.x(), region->bounds.y(),
                          region->bounds.right(), region->bounds.bottom()),
        region->draggable ? SkRegion::kUnion_Op : SkRegion::kDifference_Op);
  }

  OnViewWasResized();
}

void VivaldiBrowserWindow::UpdateMaximizeButtonPosition(const gfx::Rect& rect) {
  maximize_button_bounds_ = rect;
}

bool VivaldiBrowserWindow::GetCanResize() {
  // Will change in the future to handle multi-tab windows.
  // crbug.com/1493617 & SetCanResizeFromWebAPI.
  bool can_ever_resize = widget_->widget_delegate()
                             ? widget_->widget_delegate()->CanResize()
                             : false;

  return can_ever_resize;
}

std::optional<bool> VivaldiBrowserWindow::GetWebApiWindowResizable() const {
  // The API is allowed only for PWAs and IWAs
  return false;
}

void VivaldiBrowserWindow::SetResizableFromWebApi(
    std::optional<bool> resizable) {
  // The API is allowed only for PWAs and IWAs
}

ui::mojom::WindowShowState VivaldiBrowserWindow::GetWindowShowState() const {
  if (IsMaximized()) {
    return ui::mojom::WindowShowState::kMaximized;
  } else if (IsMinimized()) {
    return ui::mojom::WindowShowState::kMinimized;
  } else if (IsFullscreen()) {
    return ui::mojom::WindowShowState::kFullscreen;
  } else {
    return ui::mojom::WindowShowState::kDefault;
  }
}

BrowserView* VivaldiBrowserWindow::AsBrowserView() {
  return nullptr;
}

void VivaldiBrowserWindow::BeforeUnloadFired(content::WebContents* source) {
  // Our ui should not have any unload handlers, but in case.
  web_contents_->DispatchBeforeUnload(false /* auto_cancel */);
}

void VivaldiBrowserWindow::ShowToast(
    const ToastSpecification* spec,
    std::vector<std::u16string> body_string_replacement_params) {
  extensions::vivaldi::window_private::ToastParameters params;
  std::u16string body = l10n_util::GetStringFUTF16(
      spec->body_string_id(), body_string_replacement_params, nullptr);
  params.body = base::UTF16ToUTF8(body);

  ::vivaldi::BroadcastEvent(
      extensions::vivaldi::window_private::OnToastMessage::kEventName,
      extensions::vivaldi::window_private::OnToastMessage::Create(id(), params),
      browser_->GetProfile());
}

void VivaldiBrowserWindow::UninstallExtensionViaDialog(
    const extensions::Extension* extension) {
  extensions::UninstallDialogHelper::UninstallExtension(browser_, extension);
}

int VivaldiBrowserWindow::GetHotSpotReach() {
  // Area in pixels we want reporting from.
  constexpr int hotspot_reach = 10;
  // Linux users, in special, found 1px too narrow.
  constexpr int fullscreen_hotspot_reach = 4;

  if (IsFullscreen() || IsMaximized()) {
    // Avoid overlapping with critical components like scrollbars when in
    // fullscreen- or maximized-state.
    return fullscreen_hotspot_reach;
  }
  return hotspot_reach;
}

void VivaldiBrowserWindow::ReportMousePosition(const gfx::Point& point,
                                               const bool is_dragging) {
  const bool auto_hide_enabled =
      GetProfile()->GetPrefs()->GetBoolean(vivaldiprefs::kAutoHideEnabled);
  const bool auto_hide_enabled_in_fullscreen =
      GetProfile()->GetPrefs()->GetBoolean(vivaldiprefs::kAutoHideInFullscreen);

  // Do not report when autohide is disabled, or window is not in fullscreen and
  // autohide is not enabled in fullscreen.
  if (!auto_hide_enabled &&
      !(widget_->IsFullscreen() && auto_hide_enabled_in_fullscreen)) {
    return;
  }

  gfx::Rect window_rect = widget_->GetClientAreaBoundsInScreen();
  if (widget_->IsFullscreen()) {
    window_rect = widget_->GetWindowBoundsInScreen();
  }

  const bool point_is_in_screen = window_rect.Contains(point);
  // Using 200 because the difference between 2 mouse positions never reach
  // this value.
  constexpr int MAX_POINTER_JUMP = 200;
  constexpr int WINDOW_EDGE_THRESHOLD = 20;
  gfx::Rect rect = window_rect;
  rect.Inset(WINDOW_EDGE_THRESHOLD);
  const bool mouse_on_window_edges =
      point_is_in_screen && !rect.Contains(point);

  // With no position seen yet (very first event) there is nothing to compare
  // against: use the point itself, which is never a jump and makes the segment
  // below degenerate to a plain Contains().
  const gfx::Point previous_pos = last_seen_mouse_pos_.value_or(point);
  const gfx::Vector2d delta = point - previous_pos;
  // Will be true if the mouse goes insanely fast, but that's fine,
  // it most certainly means the user isn't going to interact with the browser.
  const bool is_spurious_jump =
      delta.LengthSquared() > MAX_POINTER_JUMP * MAX_POINTER_JUMP;

  // VB-130424: It can happen that mouse position is wrong
  // (depending on display, mouse, hardware, platform).
  // Check if this position makes sense regarding last known position.
  // If not, then don't report anything (we can't tell where the pointer came
  // from), but do re-anchor on it: keeping the old anchor would make every
  // later move look like a jump too, so nothing would ever be reported again
  // and visible wrappers would never hide.
  if (is_spurious_jump && !mouse_on_window_edges) {
    last_seen_mouse_pos_ = point;
    return;
  }

  constexpr int DEAD_CORNER_SIZE_IN_PX = 34;

  const gfx::Size dead_corner_size =
      gfx::Size(DEAD_CORNER_SIZE_IN_PX, DEAD_CORNER_SIZE_IN_PX);
  const gfx::Rect dead_corner_top_left(window_rect.origin(), dead_corner_size);
  const gfx::Rect dead_corner_bottom_left(
      window_rect.bottom_left() - gfx::Vector2d(0, DEAD_CORNER_SIZE_IN_PX),
      dead_corner_size);
  const gfx::Rect dead_corner_top_right(
      window_rect.top_right() - gfx::Vector2d(DEAD_CORNER_SIZE_IN_PX, 0),
      dead_corner_size);
  const gfx::Rect dead_corner_bottom_right(
      window_rect.bottom_right() -
          gfx::Vector2d(DEAD_CORNER_SIZE_IN_PX, DEAD_CORNER_SIZE_IN_PX),
      dead_corner_size);

  const auto dispatch_hit_test = [&point_is_in_screen](const gfx::Point& p0,
                                                       const gfx::Point& p1,
                                                       const gfx::Rect& rect) {
    // We only want to interpolate the mouse movement only if the mouse goes
    // outside the window, for other cases basic rect.Contains() is enough.
    return point_is_in_screen ? rect.Contains(p1)
                              : SegmentIntersectsRect(p0, p1, rect);
  };

  // Do not emit if point is inside a 'dead' corner left, right, bottom, top.
  if (dispatch_hit_test(previous_pos, point, dead_corner_top_right) ||
      dispatch_hit_test(previous_pos, point, dead_corner_top_left) ||
      dispatch_hit_test(previous_pos, point, dead_corner_bottom_left) ||
      dispatch_hit_test(previous_pos, point, dead_corner_bottom_right)) {
    last_seen_mouse_pos_ = point;
    return;
  }

  const auto get_mouse_edge_type_location =
      [&dispatch_hit_test, &previous_pos](const auto& top_border,
                                          const auto& bottom_border,
                                          const auto& left_border,
                                          const auto& right_border,
                                          const auto& point) {
    extensions::vivaldi::window_private::MouseEdgeType location =
        extensions::vivaldi::window_private::MouseEdgeType::kNone;
    if (dispatch_hit_test(previous_pos, point, top_border)) {
      location = extensions::vivaldi::window_private::MouseEdgeType::kTop;
    } else if (dispatch_hit_test(previous_pos, point, left_border)) {
      location = extensions::vivaldi::window_private::MouseEdgeType::kLeft;
    } else if (dispatch_hit_test(previous_pos, point, right_border)) {
      location = extensions::vivaldi::window_private::MouseEdgeType::kRight;
    } else if (dispatch_hit_test(previous_pos, point, bottom_border)) {
      location = extensions::vivaldi::window_private::MouseEdgeType::kBottom;
    }
    return location;
  };

  const auto get_hot_location_rect = [this, &window_rect]() {
    // Hotspot size comes from JS that is unaware of the always-present thin
    // window borders. Hotspots must not overlap thin borders, but must appear
    // correctly sized relative to the client area. Calculations offset and
    // extend the hotspot to reconcile these two models.
    gfx::Rect hot_rect;
    if (hot_spot_.location ==
        extensions::vivaldi::window_private::HotSpotLocation::kLeft) {
      // X - Starts on the X of the window
      // Y - Starts in the Y of the window + the thin border size (it cannot
      //     overlap with it)
      // W - Dynamic width coming from JS + the thin border
      // H - Height of the window without top and bottom borders (it cannot
      //     overlap with it)
      hot_rect = gfx::Rect(window_rect.x(), window_rect.y() + GetHotSpotReach(),
                           hot_spot_.width + GetHotSpotReach(),
                           window_rect.height() - (2 * GetHotSpotReach()));
    } else if (hot_spot_.location ==
               extensions::vivaldi::window_private::HotSpotLocation::kRight) {
      // Similar to kLeft, but we need to start at different X
      hot_rect =
          gfx::Rect(window_rect.right() - hot_spot_.width - GetHotSpotReach(),
                    window_rect.y() + GetHotSpotReach(),
                    hot_spot_.width + GetHotSpotReach(),
                    window_rect.height() - (2 * GetHotSpotReach()));
    } else if (hot_spot_.location ==
               extensions::vivaldi::window_private::HotSpotLocation::kTop) {
      // X - Starts on the X of the window + the thin border size (it cannot
      //     overlap with it)
      // Y - Starts in the Y of the window
      // W - Width of the window without top and bottom borders (it cannot
      //     overlap with it)
      // H - Dynamic height coming from JS + the thin border
      hot_rect = gfx::Rect(window_rect.x() + GetHotSpotReach(), window_rect.y(),
                           window_rect.width() - (2 * GetHotSpotReach()),
                           hot_spot_.height + GetHotSpotReach());
    } else if (hot_spot_.location ==
               extensions::vivaldi::window_private::HotSpotLocation::kBottom) {
      // Similar to kTop, but we need to start at different Y
      hot_rect =
          gfx::Rect(window_rect.x() + GetHotSpotReach(),
                    window_rect.bottom() - hot_spot_.height -
                        GetHotSpotReach(),
                    window_rect.width() - (2 * GetHotSpotReach()),
                    hot_spot_.height + GetHotSpotReach());
    }
    return hot_rect;
  };

  const gfx::Rect top_border(window_rect.x(), window_rect.y(),
                             window_rect.width(), GetHotSpotReach());
  const gfx::Rect bottom_border(window_rect.x(),
                                window_rect.bottom() - GetHotSpotReach(),
                                window_rect.width(), GetHotSpotReach());
  const gfx::Rect left_border(window_rect.x(), window_rect.y(),
                              GetHotSpotReach(), window_rect.height());
  const gfx::Rect right_border(window_rect.right() - GetHotSpotReach(),
                               window_rect.y(), GetHotSpotReach(),
                               window_rect.height());

  const extensions::vivaldi::window_private::MouseEdgeType location =
      get_mouse_edge_type_location(top_border, bottom_border, left_border,
                                   right_border, point);
  if (last_reported_thin_edge_location_ != location) {
    last_reported_thin_edge_location_ = location;
    if (location != extensions::vivaldi::window_private::MouseEdgeType::kNone &&
        !is_dragging) {
      extensions::vivaldi::window_private::EdgeMouseParameters params;
      params.mouse_position = location;
      ::vivaldi::BroadcastEvent(
          extensions::vivaldi::window_private::OnMouseCloseToEdge::kEventName,
          extensions::vivaldi::window_private::OnMouseCloseToEdge::Create(
              id(), params),
          browser_->GetProfile());
    }
  }

  extensions::vivaldi::window_private::HotSpotStatus hot_location =
      extensions::vivaldi::window_private::HotSpotStatus::kAway;
  const gfx::Rect hot_rect = get_hot_location_rect();
  if (dispatch_hit_test(previous_pos, point, hot_rect)) {
    hot_location = extensions::vivaldi::window_private::HotSpotStatus::kAbove;
  }

  if (last_reported_hotspot_location_ != hot_location) {
    last_reported_hotspot_location_ = hot_location;
    if (!is_dragging) {
      ::vivaldi::BroadcastEvent(
          extensions::vivaldi::window_private::OnMouseInHotSpot::kEventName,
          extensions::vivaldi::window_private::OnMouseInHotSpot::Create(
              id(), hot_location),
          browser_->GetProfile());
    }
  }

  last_seen_mouse_pos_ = point;
}

void VivaldiBrowserWindow::SetHotSpot(HotSpot hot_spot) {
  if (hot_spot == hot_spot_) {
    return;
  }
  // In some cases, such as when the window is in the background, not all mouse
  // movements are recorded (on macOS). As a result, we may lose the kAbove
  // location and never report kAway again due to the cache. Invalidate the
  // cache of the last reported location after setting a new HotSpot.
  last_reported_hotspot_location_ =
      extensions::vivaldi::window_private::HotSpotStatus::kNone;
  last_reported_thin_edge_location_ =
      extensions::vivaldi::window_private::MouseEdgeType::kNone;

  hot_spot_ = hot_spot;
}

bool VivaldiBrowserWindow::TrackInSession() {
  if (window_type() == VivaldiBrowserWindow::WindowType::NORMAL) {
    return true;
  }
  return false;
}

void VivaldiBrowserWindow::CloseBrowserWindow(
    views::Widget::ClosedReason reason) {
  // Give the user, or policy, a chance to cancel closing.
  if (!ConfirmWindowClose()) {
    // Need to reset the synchronous close callback after each Close() call as
    // it's reset once used. Close() is generally called twice during shutdown.
    widget_->MakeCloseSynchronous(base::BindOnce(
        &VivaldiBrowserWindow::CloseBrowserWindow, base::Unretained(this)));
    return;
  }

  // Give beforeunload handlers, the chance to cancel the close before we hide
  // the window below.
  if (!UnloadController::From(browser_)->HandleBeforeClose()) {
    // Need to reset the synchronous close callback after each Close() call as
    // it's reset once used. Close() is generally called twice during shutdown.
    widget_->MakeCloseSynchronous(base::BindOnce(
        &VivaldiBrowserWindow::CloseBrowserWindow, base::Unretained(this)));
    return;
  }

  UnloadController::From(browser_)->OnWindowClosing();
  if (!browser_->tab_strip_model()->empty()) {
    // Tab strip isn't empty.  Hide the frame (so it appears to have closed
    // immediately) and close all the tabs, allowing the renderers to shut
    // down. When the tab strip is empty we'll be called back again.
    widget_->Hide();
  }
}

void VivaldiBrowserWindow::OnWidgetDestroying(views::Widget* widget) {
  for (auto& observer : modal_dialog_observers_) {
    observer.OnHostDestroying();
  }
}

void VivaldiBrowserWindow::OnWidgetDestroyed(views::Widget* widget) {
  widget_->RemoveObserver(this);
}

void VivaldiBrowserWindow::OnWidgetVisibilityChanged(views::Widget* widget,
                                                     bool visible) {
  OnNativeWindowChanged();
}

void VivaldiBrowserWindow::OnWidgetActivationChanged(views::Widget* widget,
                                                     bool active) {
  if (widget_->IsClosed()) {
    // Copied from |BrowserView::Activate()| :
    // Since the activation is asynchronous, it's possible that the browser has
    // been closed before the activation is ready, in this case, we don't have
    // to continue.
    return;
  }

  OnNativeWindowChanged();
  OnNativeWindowActivationChanged(active);

  // Only normal and popup browsers get extension_keybinding_registry set.
  if (browser_->GetType() == BrowserWindowInterface::TYPE_NORMAL ||
      browser_->GetType() == BrowserWindowInterface::TYPE_POPUP) {
    ExtensionKeybindingRegistryViews::From(browser_)->OnHostActivationChanged(
        active);
  }
}

void VivaldiBrowserWindow::PaintAsActiveChanged() {
  // Do not propagate Browser active state changes if the Browser has already
  // been scheduled for destruction.
  if (browser_->IsDeleteScheduled()) {
    return;
  }

  const bool is_active = widget_->ShouldPaintAsActive();

  // TODO: Unify semantics of "active" between the BrowserList and
  // BrowserWindowInterface clients. The latter is more accurate definition
  // where the top level window or any of its child widgets can have focus.
  if (is_active) {
    BrowserActiveStateManager::From(browser_)->DidBecomeActive();
  } else {
    BrowserActiveStateManager::From(browser_)->DidBecomeInactive();
  }
}

void VivaldiBrowserWindow::OnWidgetShowStateChanged(views::Widget* widget) {
  is_in_fullscreen_transition_ = false;

  views::WebView* webview = static_cast<views::WebView*>(GetWebView());
  if (webview) {
    webview->SetFastResize(false);
  }
}

/*********************/

VivaldiPageActionModelObserver::VivaldiPageActionModelObserver(
    VivaldiBrowserWindow* window)
    : window_(window) {
  actions::ActionItem* passwords_action_item =
      actions::ActionManager::Get().FindAction(
          kActionShowPasswordsBubbleOrPage,
          BrowserActions::From(window_->browser())->root_action_item());

  action_show_passwords_item_ = passwords_action_item->GetAsWeakPtr();
}

VivaldiPageActionModelObserver::~VivaldiPageActionModelObserver() {
  window_ = nullptr;
  observation_.Reset();
}

void VivaldiPageActionModelObserver::OnPageActionModelChanged(
    const page_actions::PageActionModelInterface& model) {
  SetVisible(model.GetVisible());
}

void VivaldiPageActionModelObserver::OnPageActionModelWillBeDeleted(
    const page_actions::PageActionModelInterface& model) {
  SetVisible(false);
  observation_.Reset();
}

void VivaldiPageActionModelObserver::OnNewActiveController(
    page_actions::PageActionController* controller) {
  observation_.Reset();
  action_item_controller_subscription_ = {};
  if (controller) {
    controller->AddObserver(action_show_passwords_item_->GetActionId().value(),
                            observation_);

    action_item_controller_subscription_ =
        controller->CreateActionItemSubscription(
            action_show_passwords_item_.get());

    OnPageActionModelChanged(*observation_.GetSource());
  } else {
    SetVisible(false);
  }
}

void VivaldiPageActionModelObserver::SetVisible(bool show) {
  extensions::VivaldiUtilitiesAPI* utils_api =
      extensions::VivaldiUtilitiesAPI::GetFactoryInstance()->Get(
          window_->browser()->GetProfile());
  utils_api->OnPasswordIconStatusChanged(window_->id(), show);
}

/*********************/

VivaldiToolbarButtonProvider::VivaldiToolbarButtonProvider(
    VivaldiBrowserWindow* window)
    : window_(window) {}

VivaldiToolbarButtonProvider::~VivaldiToolbarButtonProvider() {
  window_ = nullptr;
}

ExtensionsContainerViews*
VivaldiToolbarButtonProvider::GetExtensionsContainerViews() {
  return nullptr;
}

PinnedToolbarActions* VivaldiToolbarButtonProvider::GetPinnedToolbarActions() {
  return nullptr;
}

gfx::Size VivaldiToolbarButtonProvider::GetToolbarButtonSize() const {
  const int size = 48;
  return gfx::Size(size, size);
}

views::BubbleAnchor
VivaldiToolbarButtonProvider::GetDefaultExtensionDialogAnchor() {
  return views::BubbleAnchor(window_->GetBubbleDialogAnchor());
}

page_actions::PageActionViewInterface*
VivaldiToolbarButtonProvider::GetPageActionViewInterface(
    actions::ActionId action_id) {
  // TODO(crbug.com/386376455): Return the appropriate view once web apps
  // support the new Page Actions framework.
  return static_cast<page_actions::PageActionView*>(window_->GetWebView());
}

AppMenuControl* VivaldiToolbarButtonProvider::GetAppMenuControl() {
  return nullptr;
}

gfx::Rect VivaldiToolbarButtonProvider::GetFindBarBoundingBox(
    int contents_bottom) {
  return gfx::Rect();
}

void VivaldiToolbarButtonProvider::FocusToolbar() {}

views::AccessiblePaneView*
VivaldiToolbarButtonProvider::GetAsAccessiblePaneView() {
  return nullptr;
}

views::BubbleAnchor VivaldiToolbarButtonProvider::GetBubbleAnchor(
    std::optional<actions::ActionId> action_id) {
  if (action_id == kActionQrCodeGenerator) {
    // TODO: Look into how this might get cleaned up by looking at
    // WebUIToolbarExtensionsContainer.

    content::WebContents* active_contents = window_->GetActiveWebContents();

    // This is called if the user uses the page context menu to generate a QR
    // code.
    vivaldi::BroadcastEvent(
        extensions::vivaldi::utilities::OnShowQRCode::kEventName,
        extensions::vivaldi::utilities::OnShowQRCode::Create(
            active_contents->GetLastCommittedURL().spec()),
        window_->browser()->GetProfile());

    auto* bubble_controler =
        qrcode_generator::QRCodeGeneratorBubbleController::Get(active_contents);

    DCHECK(bubble_controler);
    if (bubble_controler) {
      // This function doesn't actually open the bubble. It just broadcasts
      // the event and javascript opens the bubble.
      //
      // This makes the "C++ bubble" think, it's closed.
      bubble_controler->GetOnBubbleClosedCallback().Run();
    }
    return views::BubbleAnchor();
  }

  return views::BubbleAnchor(window_->GetWebView());
}

views::BubbleAnchor VivaldiToolbarButtonProvider::GetPageActionBubbleAnchor(
    actions::ActionId action_id) {
  return {};
}

void VivaldiToolbarButtonProvider::ZoomChangedForActiveTab(
    bool can_show_bubble) {}

AvatarToolbarButtonInterface*
VivaldiToolbarButtonProvider::GetAvatarToolbarButtonInterface() {
  return nullptr;
}

ToolbarButton* VivaldiToolbarButtonProvider::GetBackButton() {
  return nullptr;
}

ReloadControl* VivaldiToolbarButtonProvider::GetReloadButton() {
  return nullptr;
}

ToolbarButton* VivaldiToolbarButtonProvider::GetDownloadButton() {
  return nullptr;
}

WebUIToolbarWebView*
VivaldiToolbarButtonProvider::GetWebUIToolbarViewForTesting() {
  return nullptr;
}

// SidePanelToolbarButton* VivaldiToolbarButtonProvider::GetSidePanelButton() {
//   return nullptr;
// }
