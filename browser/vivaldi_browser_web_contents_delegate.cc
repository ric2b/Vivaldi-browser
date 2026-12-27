// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "chrome/browser/ui/browser_web_contents_delegate/browser_web_contents_delegate.h"

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"


// Overrides WebContentsDelegate::IsWebApp.
bool BrowserWebContentsDelegate::IsWebApp() {
  return browser_->GetType() == BrowserWindowInterface::TYPE_APP;
}
