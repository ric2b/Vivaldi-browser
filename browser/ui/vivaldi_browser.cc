// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved.

#include "chrome/browser/ui/browser.h"

#include "app/vivaldi_apptools.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_web_contents_delegate/browser_web_contents_delegate.h"

// static
BrowserWindowCreateParams
BrowserWindowCreateParams::CreateForDevToolsForVivaldi(
    Profile* profile) {
  BrowserWindowCreateParams params(BrowserWindowInterface::TYPE_DEVTOOLS, profile, true);
  params.app_name = DevToolsWindow::kDevToolsApp;
  params.is_trusted_source = true;
  params.is_vivaldi = true;
  return params;
}

void Browser::DoBeforeUnloadFired(content::WebContents* web_contents,
                                  bool proceed,
                                  bool* proceed_to_fire_unload) {
  BrowserWebContentsDelegate::From(this)
      ->BeforeUnloadFired(web_contents, proceed, proceed_to_fire_unload);
}

void Browser::DoCloseContents(content::WebContents* source) {
  BrowserWebContentsDelegate::From(this)->CloseContents(source);
}

content::WebContents* Browser::AddNewContentsVivaldi(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  return BrowserWebContentsDelegate::From(this)->AddNewContents(
      source, std::move(new_contents), target_url, disposition, window_features,
      user_gesture, was_blocked);
}
