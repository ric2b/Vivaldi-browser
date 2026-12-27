// Copyright (c) 2016 Vivaldi Technologies AS. All rights reserved.

#ifndef UI_VIVALDI_UI_UTILS_H_
#define UI_VIVALDI_UI_UTILS_H_

#include <string>
#include <vector>

#include "build/build_config.h"
// Vivaldi VAB-12623: browser.h / browser_window.h are desktop-only. Every
// declaration below uses Browser* (and content types) only by pointer, so
// forward declarations suffice on Android; desktop keeps the full includes.
#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window.h"
#else
class Browser;
namespace content {
class BrowserContext;
class WebContents;
}  // namespace content
#endif
#include "extensions/common/api/extension_types.h"

namespace extensions {
class WebViewGuest;
}

class BrowserWindowInterface;
class VivaldiBrowserWindow;

namespace vivaldi {
namespace ui_tools {

// Returns the currently active WebViewGuest.
extern extensions::WebViewGuest* GetActiveWebViewGuest();

// Return the most recently active main window excluding settings and debug
// windows.
extern VivaldiBrowserWindow* GetLastActiveMainWindow();

extern extensions::WebViewGuest* GetActiveWebGuestFromBrowser(Browser* browser);

extern content::WebContents* GetWebContentsFromTabStrip(
    int tab_id,
    content::BrowserContext* browser_context,
    std::string* error = nullptr);

extern BrowserWindowInterface* FindBrowserForPersistentTabs(
    BrowserWindowInterface* current_browser);
extern bool MoveTabToWindow(BrowserWindowInterface* source_browser,
                            BrowserWindowInterface* target_browser,
                            int tab_index,
                            int* new_index,
                            int iteration,
                            int add_types);
extern content::WebContents* CloneTab(BrowserWindowInterface* source_browser,
                                      BrowserWindowInterface* target_browser,
                                      int source_index,
                                      int* target_index,
                                      int add_types,
                                      std::string* error_out);
extern bool GetTabById(int tab_id, content::WebContents** contents, int* index);

// Detects if the current thread can show UI elements. Used to detect if we can
// safely display Dialog boxes in case the code may run before main window shows
// up.
extern bool IsUIAvailable();

}  // namespace ui_tools
}  // namespace vivaldi

#endif  // UI_VIVALDI_UI_UTILS_H_
