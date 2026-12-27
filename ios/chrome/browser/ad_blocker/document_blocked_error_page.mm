// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/chrome/browser/ad_blocker/document_blocked_error_page.h"

#include <memory>
#include <utility>

#import "base/strings/sys_string_conversions.h"
#import "components/ad_blocker/public/core/adblock_rule_manager.h"
#import "components/ad_blocker/public/ios/adblock_rule_service.h"
#import "components/application_locale_storage/application_locale_storage.h"
#import "components/security_interstitials/core/metrics_helper.h"
#import "ios/chrome/browser/ad_blocker/adblock_rule_service_factory.h"
#import "ios/chrome/browser/ad_blocker/document_blocked_interstitial.h"
#import "ios/chrome/browser/shared/model/application_context/application_context.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/components/security_interstitials/ios_blocking_page_tab_helper.h"
#import "ios/web/public/web_state.h"
#import "url/gurl.h"
#import "url/origin.h"

namespace adblock_filter {
namespace {

bool IsDocumentBlockedError(NSError* error) {
  // WebKit's content-blocker error is wrapped by Chromium's generic net error.
  // 104 is FrameLoadBlockedByContentBlocker in WebKit's APIError.h.
  constexpr NSInteger kFrameLoadBlockedByContentBlocker = 104;
  for (NSError* current = error; current;
       current = current.userInfo[NSUnderlyingErrorKey]) {
    if ([current.domain isEqualToString:@"WebKitErrorDomain"] &&
        current.code == kFrameLoadBlockedByContentBlocker) {
      return true;
    }
  }
  return false;
}

}  // namespace

NSString* GetDocumentBlockedErrorPageHTML(web::WebState* web_state,
                                          const GURL& url,
                                          NSError* error,
                                          int64_t navigation_id) {
  if (!url.SchemeIsHTTPOrHTTPS() || !IsDocumentBlockedError(error)) {
    return nil;
  }
  auto* service = RuleServiceFactory::GetForProfileIfExists(
      ProfileIOS::FromBrowserState(web_state->GetBrowserState()));
  if (!service || !service->IsLoaded()) {
    return nil;
  }
  RuleManager* manager = service->GetRuleManager();
  const auto origin = url::Origin::Create(url);
  if (manager->GetDocumentBlockingOverrideForOrigin(origin).has_value()) {
    return nil;
  }
  bool document_blocking_enabled = false;
  const auto document_blocking_categories =
      manager->GetDocumentBlockingCategories();
  for (const auto [group, selected] :
       manager->GetBlockingCategoriesForOrigin(origin)) {
    if (selected.blocking_category &&
        document_blocking_categories.Has(*selected.blocking_category)) {
      document_blocking_enabled = true;
      break;
    }
  }
  auto* helper =
      security_interstitials::IOSBlockingPageTabHelper::FromWebState(web_state);
  if (!document_blocking_enabled || !helper) {
    return nil;
  }
  auto page = std::make_unique<IOSDocumentBlockedInterstitial>(
      web_state, url,
      std::make_unique<security_interstitials::IOSBlockingPageControllerClient>(
          web_state, /*metrics_helper=*/nullptr,
          GetApplicationContext()->GetApplicationLocaleStorage()->Get()));
  NSString* html = base::SysUTF8ToNSString(page->GetHtmlContents());
  helper->AssociateBlockingPage(navigation_id, std::move(page));
  return html;
}

}  // namespace adblock_filter
