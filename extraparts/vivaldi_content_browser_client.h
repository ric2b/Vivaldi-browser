// Copyright (c) 2019-2020 Vivaldi Technologies AS. All rights reserved

#ifndef EXTRAPARTS_VIVALDI_CONTENT_BROWSER_CLIENT_H_
#define EXTRAPARTS_VIVALDI_CONTENT_BROWSER_CLIENT_H_

#include "build/build_config.h"
#include "chrome/browser/chrome_content_browser_client.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "mojo/public/cpp/bindings/binder_map.h"

namespace content {
class RenderFrameHost;
class SiteInstance;
class WebContents;
}  // namespace content

class VivaldiContentBrowserClient : public ChromeContentBrowserClient {
 public:
  VivaldiContentBrowserClient();

  ~VivaldiContentBrowserClient() override;

  std::unique_ptr<content::BrowserMainParts> CreateBrowserMainParts(
      bool is_integration_test) override;

  void CreateThrottlesForNavigation(
      content::NavigationThrottleRegistry& registry) override;

#if !BUILDFLAG(IS_ANDROID)
  bool CanCommitURL(content::RenderProcessHost* process_host,
                    const GURL& url) override;
#endif

#ifdef VIVALDI_V8_CONTEXT_SNAPSHOT
#if BUILDFLAG(IS_LINUX)
  void AppendExtraCommandLineSwitches(base::CommandLine* command_line,
                                      int child_process_id) override;
#endif
#endif

  void RegisterBrowserInterfaceBindersForFrame(
      content::RenderFrameHost* render_frame_host,
      mojo::BinderMapWithContext<content::RenderFrameHost*>* map) override;

  void OnWebContentsCreated(content::WebContents* web_contents) override;

#if !BUILDFLAG(IS_ANDROID)
  bool WebPreferencesNeedUpdateForColorRelatedStateChanges(
      content::WebContents& web_contents,
      const content::SiteInstance& main_frame_site) const override;
#endif  // !IS_ANDROID
};

#endif  // EXTRAPARTS_VIVALDI_CONTENT_BROWSER_CLIENT_H_
