// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef BROWSER_CHROME_WEBSTORE_CHROME_WEBSTORE_INJECTION_PROVIDER_H_
#define BROWSER_CHROME_WEBSTORE_CHROME_WEBSTORE_INJECTION_PROVIDER_H_

#include <map>
#include <optional>
#include <string>

#include "base/supports_user_data.h"
#include "components/content_injection/content_injection_provider.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace vivaldi {

// VAB-13386: injects the script that makes the Chrome Web Store say Vivaldi.
// Owned by the browser context it is created for.
class ChromeWebStoreInjectionProvider : public content_injection::Provider,
                                        public base::SupportsUserData::Data {
 public:
  ~ChromeWebStoreInjectionProvider() override;
  ChromeWebStoreInjectionProvider(const ChromeWebStoreInjectionProvider&) =
      delete;
  ChromeWebStoreInjectionProvider& operator=(
      const ChromeWebStoreInjectionProvider&) = delete;

  static void CreateForBrowserContext(content::BrowserContext* context);

  // Implementing content_injection::Provider
  content_injection::mojom::InjectionsForFramePtr GetInjectionsForFrame(
      const GURL& url,
      content::RenderFrameHost* frame) override;
  const std::map<std::string, content_injection::StaticInjectionItem>&
  GetStaticContent() override;

 private:
  explicit ChromeWebStoreInjectionProvider(content::BrowserContext* context);

  std::optional<int> javascript_world_id_;
  std::map<std::string, content_injection::StaticInjectionItem> static_content_;
};

}  // namespace vivaldi

#endif  // BROWSER_CHROME_WEBSTORE_CHROME_WEBSTORE_INJECTION_PROVIDER_H_
