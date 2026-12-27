// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "extensions/api/tabs_private/tabs_private_api_helper.h"

#include "base/check.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/extensions/api/tabs/tabs_constants.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_function.h"

class BrowserWindowInterface;
class ExtensionFunction;

namespace extensions {

class Extension;

int VivaldiMoveTabToWindow(ExtensionFunction* function,
                           int tab_id,
                           BrowserWindowInterface* target_browser,
                           int new_index,
                           bool allow_other_window_types,
                           std::string* error);

namespace tabs_internal {

bool GetTabById(int tab_id,
                content::BrowserContext* context,
                bool include_incognito,
                WindowController** window_out,
                content::WebContents** contents_out,
                int* index_out,
                std::string* error_out,
                const Extension* extension = nullptr);

}  // namespace tabs_internal

namespace {

// Default argument for VivaldiMoveTabToWindow.
constexpr bool kAllowOtherWindowTypes = true;

}  // namespace

bool VivaldiMoveTab(int tab_id,
                    int new_index,
                    const std::optional<int>& window_id,
                    ExtensionFunction* fn,
                    std::string* error) {
  CHECK(fn);
  WindowController* source_window = nullptr;
  content::WebContents* contents = nullptr;
  int tab_index = -1;
  if (!tabs_internal::GetTabById(
          tab_id, fn->browser_context(), fn->include_incognito_information(),
          &source_window, &contents, &tab_index, error) ||
      !source_window) {
    return false;
  }

  if (DevToolsWindow::IsDevToolsWindow(contents)) {
    *error = tabs_constants::kNotAllowedForDevToolsError;
    return false;
  }

  // Don't let the extension move the tab if the user is dragging tabs.
  if (!ExtensionTabUtil::IsTabStripEditable(
          *Profile::FromBrowserContext(fn->browser_context()))) {
    *error = ExtensionTabUtil::kTabStripNotEditableError;
    return false;
  }

  if (window_id && *window_id != ExtensionTabUtil::GetWindowIdOfTab(contents)) {
    WindowController* target_controller =
        ExtensionTabUtil::GetControllerFromWindowID(
            ChromeExtensionFunctionDetails(fn), *window_id, error);
    if (!target_controller) {
      return false;
    }

    BrowserWindowInterface* target_browser = target_controller->GetBrowser();

    int inserted_index = extensions::VivaldiMoveTabToWindow(
        fn, tab_id, target_browser, new_index, kAllowOtherWindowTypes, error);
    if (inserted_index < 0) {
      return false;
    }

    return true;
  }

  // Perform a simple within-window move.
  // Clamp move location to the last position.
  // This is ">=" because the move must be to an existing location.
  // -1 means set the move location to the last position.
  TabStripModel* source_tab_strip =
      source_window->GetBrowser()->tab_strip_model();
  if (new_index >= source_tab_strip->count() || new_index < 0) {
    new_index = source_tab_strip->count() - 1;
  }

  if (new_index != tab_index) {
    source_tab_strip->MoveWebContentsAt(tab_index, new_index, false);
  }

  return true;
}

}  // namespace extensions
