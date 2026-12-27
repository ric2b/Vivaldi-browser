// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/chrome/browser/ad_blocker/document_blocked_interstitial.h"

#include <utility>

#import "base/check.h"
#import "components/ad_blocker/core/document_blocked_interstitial_strings.h"
#import "components/grit/components_resources.h"
#import "components/security_interstitials/core/utils.h"
#import "ios/components/ui_util/dynamic_type_util.h"
#import "ui/base/l10n/l10n_util.h"
#import "ui/base/resource/resource_bundle.h"
#import "ui/base/webui/web_ui_util.h"
#import "vivaldi/app/grit/vivaldi_native_strings.h"
#import "vivaldi/ios/grit/vivaldi_ios_native_strings.h"

namespace adblock_filter {

IOSDocumentBlockedInterstitial::IOSDocumentBlockedInterstitial(
    web::WebState* web_state,
    const GURL& request_url,
    std::unique_ptr<security_interstitials::IOSBlockingPageControllerClient>
        controller)
    : IOSSecurityInterstitialPage(web_state, request_url, controller.get()),
      controller_(std::move(controller)) {
  CHECK(controller_);
}

IOSDocumentBlockedInterstitial::~IOSDocumentBlockedInterstitial() = default;

std::string IOSDocumentBlockedInterstitial::GetHtmlContents() const {
  base::DictValue load_time_data;
  load_time_data.Set("url_to_reload", request_url().spec());
  PopulateInterstitialStrings(load_time_data);
  webui::SetLoadTimeDataDefaults(controller_->GetApplicationLocale(),
                                 &load_time_data);
  security_interstitials::AdjustFontSize(
      load_time_data, ui_util::SystemSuggestedFontSizeMultiplier());
  std::string html =
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_DOCUMENT_BLOCKED_INTERSTITIAL_HTML);
  webui::AppendWebUiCssTextDefaults(&html);
  return webui::GetLocalizedHtml(html, load_time_data);
}

bool IOSDocumentBlockedInterstitial::ShouldCreateNewNavigation() const {
  return true;
}

void IOSDocumentBlockedInterstitial::PopulateInterstitialStrings(
    base::DictValue& load_time_data) const {
  PopulateDocumentBlockedInterstitialStrings(request_url(), load_time_data);
  load_time_data.Set("heading",
                     l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_TAB_TITLE));
  load_time_data.Set(
      "description",
      l10n_util::GetStringUTF16(IDS_VIVALDI_IOS_DOCUMENT_BLOCKED_DESCRIPTION));
}

void IOSDocumentBlockedInterstitial::HandleCommand(
    security_interstitials::SecurityInterstitialCommand) {
  // We don't have any action buttons now. Implement this when we add the
  // Proceed and Cancel buttons.
}

}  // namespace adblock_filter
