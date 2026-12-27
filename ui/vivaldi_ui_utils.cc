// Copyright (c) 2016 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/vivaldi_ui_utils.h"

#include <string>
#include <vector>

#include "app/vivaldi_constants.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_external.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_base.h"
#include "chrome/browser/sessions/session_service_lookup.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/browser/web_contents/web_contents_impl.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "skia/ext/image_operations.h"
#include "skia/ext/platform_canvas.h"
#include "ui/base/base_window.h"
#include "ui/views/widget/widget.h"
#include "ui/vivaldi_browser_window.h"

#include "base/run_loop.h"
#include "base/task/current_thread.h"
#include "ui/base/resource/resource_bundle.h"
namespace vivaldi {
namespace ui_tools {

namespace {

bool IsMainVivaldiBrowserWindow(VivaldiBrowserWindow* window) {
  DCHECK(window);
  // Don't track popup windows (like settings) in the session.
  return window->browser()->GetType() != BrowserWindowInterface::TYPE_POPUP;
}

}  // namespace

extensions::WebViewGuest* GetActiveWebGuestFromBrowser(Browser* browser) {
  content::WebContents* active_web_contents =
      browser->tab_strip_model()->GetActiveWebContents();
  if (!active_web_contents)
    return nullptr;

  return extensions::WebViewGuest::FromWebContents(active_web_contents);
}

VivaldiBrowserWindow* GetLastActiveMainWindow() {
  VivaldiBrowserWindow* last_active_main_vivaldi_window = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        // VB-132371 - FromBrowser() handles null and non-Vivaldi windows.
        VivaldiBrowserWindow* window = VivaldiBrowserWindow::FromBrowser(
            browser);
        if (window && IsMainVivaldiBrowserWindow(window)) {
          last_active_main_vivaldi_window = window;
          return false;  // Stop iterating.
        }
        return true;  // Continue iterating.
      });
  return last_active_main_vivaldi_window;
}

content::WebContents* GetWebContentsFromTabStrip(
    int tab_id,
    content::BrowserContext* browser_context,
    std::string* error) {
  content::WebContents* contents = nullptr;
  bool include_incognito = true;
  extensions::WindowController* browser;
  int tab_index;
  extensions::ExtensionTabUtil::GetTabById(tab_id, browser_context,
                                           include_incognito, &browser,
                                           &contents, &tab_index);
  if (error && !contents) {
    *error = "Failed to find a tab with id " + std::to_string(tab_id);
  }
  return contents;
}

BrowserWindowInterface* FindBrowserForPersistentTabs(
    BrowserWindowInterface* current_browser) {
  if (!current_browser)
    return nullptr;
  if (browser_shutdown::IsTryingToQuit() ||
      browser_shutdown::GetShutdownType() !=
          browser_shutdown::ShutdownType::kNotValid) {
    // Do not move anything on shutdown
    return nullptr;
  }

  BrowserWindowInterface* target_browser = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser == current_browser) {
          return true;  // continue
        }
        TabStripModel* tab_strip = browser->GetTabStripModel();
        if (!tab_strip || tab_strip->empty() || tab_strip->closing_all()) {
          // The browser window is not yet fully initialized or is about to
          // close.
          return true;  // continue
        }
        // VB-132371 - FromBrowser() handles null and non-Vivaldi windows
        // (e.g., PWA app windows) which must not be cast as such.
        VivaldiBrowserWindow* window = VivaldiBrowserWindow::FromBrowser(
            browser);
        if (!window || !IsMainVivaldiBrowserWindow(window)) {
          return true;  // continue
        }
        if (browser->GetType() != static_cast<BrowserWindowInterface::Type>(
                                      current_browser->GetType())) {
          return true;
        }
        if (browser->GetType() == BrowserWindowInterface::TYPE_DEVTOOLS) {
          return true;  // continue
        }
        // Only move within the same profile.
        if (current_browser->GetProfile() != browser->GetProfile()) {
          return true;
        }
        target_browser = browser;
        return false;  // done
      });
  return target_browser;
}

// Based on TabsMoveFunction::MoveTab() but greatly simplified.
bool MoveTabToWindow(BrowserWindowInterface* source_browser,
                     BrowserWindowInterface* target_browser,
                     int tab_index,
                     int* new_index,
                     int iteration,
                     int add_types) {
  DCHECK(source_browser != target_browser);

  // Insert the tabs one after another.
  *new_index += iteration;

  TabStripModel* source_tab_strip = source_browser->tab_strip_model();
  std::unique_ptr<tabs::TabModel> tab =
      source_tab_strip->DetachTabAtForInsertion(tab_index);
  if (!tab) {
    return false;
  }
  TabStripModel* target_tab_strip = target_browser->tab_strip_model();

  // Clamp move location to the last position.
  // This is ">" because it can append to a new index position.
  // -1 means set the move location to the last position.
  if (*new_index > target_tab_strip->count() || *new_index < 0)
    *new_index = target_tab_strip->count();

  target_tab_strip->InsertDetachedTabAt(*new_index, std::move(tab), add_types);

  return true;
}

content::WebContents* CloneTab(
    BrowserWindowInterface* source_browser,
    BrowserWindowInterface* target_browser,
    int source_index,   // of tab to move in source browser
    int* target_index,  // in target browser
    int add_types,
    std::string* error_out) {
  if (!WindowFeatureController::From(target_browser)->CanSupportWindowFeature(
               WindowFeatureController::WindowFeature::kFeatureTabStrip)) {
    if (error_out) {
      *error_out = "Can not clone without tab strip support";
    }
    return nullptr;
  }

  TabStripModel* source_tab_strip_model = source_browser->tab_strip_model();
  TabStripModel* target_tab_strip_model = target_browser->tab_strip_model();

  if (!source_tab_strip_model->delegate()->CanDuplicateContentsAt(
          source_index)) {
    if (error_out) {
      *error_out = "Can not clone at given index";
    }
    return nullptr;
  }

  content::WebContents* raw_contents = nullptr;

  int real_target_index = *target_index;
  if ((real_target_index > target_tab_strip_model->count()) ||
      real_target_index < 0) {
    real_target_index = target_tab_strip_model->count();
  }

  if (source_browser == target_browser) {
    // Using std chrome code (with a vivaldi wrapper) when cloning within a
    // window to a random index.
    vivaldi::TabDuplicateParams dup_args;
    dup_args.add_types = add_types;
    dup_args.requested_index = real_target_index;
    raw_contents = chrome::VivaldiDuplicateTabAt(source_browser, source_index,
                                                 real_target_index, &dup_args);
    if (!raw_contents) {
      if (error_out) {
        *error_out = "Can not clone within window";
      }
      return nullptr;
    }
  } else {
    content::WebContents* contents =
        source_tab_strip_model->GetWebContentsAt(source_index);
    if (!contents) {
      if (error_out) {
        *error_out = "Can not clone missing content";
      }
      return nullptr;
    }
    std::unique_ptr<content::WebContents> cloned_contents = contents->Clone();
    raw_contents = cloned_contents.get();

    const auto old_group =
        source_tab_strip_model->GetTabGroupForTab(source_index);
    target_tab_strip_model->InsertWebContentsAt(
        real_target_index, std::move(cloned_contents), add_types, old_group);

    if (!(add_types & ADD_ACTIVE)) {
      resource_coordinator::TabLifecycleUnitExternal::FromWebContents(
          raw_contents)
          ->SetIsDiscarded();
    }
  }

  SessionServiceBase* session_service =
      GetAppropriateSessionServiceIfExisting(source_browser);
  if (session_service) {
    bool pinned = (add_types & AddTabTypes::ADD_PINNED) ? true : false;
    session_service->TabRestored(raw_contents, pinned);
  }

  *target_index = real_target_index;

  return raw_contents;
}

bool GetTabById(int tab_id, content::WebContents** contents, int* index) {
  bool result = false;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        TabStripModel* target_tab_strip = browser->GetTabStripModel();

        for (int i = 0; i < target_tab_strip->count(); ++i) {
          content::WebContents* target_contents =
              target_tab_strip->GetWebContentsAt(i);
          if (sessions::SessionTabHelper::IdForTab(target_contents).id() ==
              tab_id) {
            if (contents)
              *contents = target_contents;
            if (index)
              *index = i;
            result = true;
            return false;  // continue
          }
        }
        return true;  // Continue iterating.
      });
  return result;
}

bool IsUIAvailable() {
  return base::CurrentUIThread::IsSet() &&
         base::RunLoop::IsRunningOnCurrentThread() &&
         ui::ResourceBundle::HasSharedInstance();
}

}  // namespace ui_tools
}  // namespace vivaldi
