// Copyright (c) 2016 Vivaldi. All rights reserved.

#ifndef BROWSER_VIVALDI_BROWSER_FINDER_H_
#define BROWSER_VIVALDI_BROWSER_FINDER_H_

#include "chrome/browser/ui/browser.h"

class VivaldiBrowserWindow;

namespace content {
class WebContents;
class RenderWidgetHostView;
}  // namespace content

namespace vivaldi {

BrowserWindowInterface* FindBrowserForEmbedderWebContents(
    const content::WebContents* contents);

VivaldiBrowserWindow* FindWindowForEmbedderWebContents(
    const content::WebContents* contents);

BrowserWindowInterface* FindBrowserWithTab(
    const content::WebContents* web_contents);
BrowserWindowInterface* FindBrowserWithNonTabContent(
    const content::WebContents* web_contents);

// VB-132371 - true for our web UI windows and window-less contents.
bool IsVivaldiWebUIHosted(const content::WebContents* web_contents);

BrowserWindowInterface* FindBrowserByWindowId(int32_t window_id);

int GetBrowserCountOfType(BrowserWindowInterface::Type type);

}  // namespace vivaldi

#endif  // BROWSER_VIVALDI_BROWSER_FINDER_H_
