// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/interstitial/document_blocked_interstitial.h"

#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "browser/ad_blocker/adblock_rule_service_factory.h"
#include "components/ad_blocker/core/document_blocked_interstitial_strings.h"
#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/grit/components_resources.h"
#include "components/security_interstitials/content/security_interstitial_controller_client.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/l10n/l10n_util.h"
#include "vivaldi/app/grit/vivaldi_native_strings.h"

namespace adblock_filter {
// static
const security_interstitials::SecurityInterstitialPage::TypeID
    DocumentBlockedInterstitial::kTypeForTesting =
        &DocumentBlockedInterstitial::kTypeForTesting;

DocumentBlockedInterstitial::DocumentBlockedInterstitial(
    content::WebContents* web_contents,
    const GURL& request_url,
    BlockingCategory blocking_category,
    std::string_view rule_text,
    std::string rule_source_name,
    GURL rule_source_link,
    std::unique_ptr<
        security_interstitials::SecurityInterstitialControllerClient>
        controller_client)
    : security_interstitials::SecurityInterstitialPage(
          web_contents,
          request_url,
          std::move(controller_client)),
      blocking_category_(std::move(blocking_category)),
      rule_text_(std::move(rule_text)),
      rule_source_name_(std::move(rule_source_name)),
      rule_source_link_(std::move(rule_source_link)) {}

DocumentBlockedInterstitial::~DocumentBlockedInterstitial() = default;

security_interstitials::SecurityInterstitialPage::TypeID
DocumentBlockedInterstitial::GetTypeForTesting() {
  return DocumentBlockedInterstitial::kTypeForTesting;
}

bool DocumentBlockedInterstitial::ShouldDisplayURL() const {
  return false;
}

void DocumentBlockedInterstitial::OnInterstitialClosing() {}

void DocumentBlockedInterstitial::PopulateInterstitialStrings(
    base::DictValue& load_time_data) {
  PopulateDocumentBlockedInterstitialStrings(request_url(), load_time_data);
  std::u16string blocker_name = [](BlockingCategory category) {
    switch (category) {
      case BlockingCategory::kSecurity:
        return l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_SECURITY_FILTER);
      case BlockingCategory::kInternal:
        return l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_INTERNAL_FILTER);
      default:
        return l10n_util::GetStringUTF16(
            IDS_DOCUMENT_BLOCKED_AD_BLOCKING_FILTER);
    }
  }(blocking_category_);
  load_time_data.Set(
      "heading",
      l10n_util::GetStringFUTF16(IDS_DOCUMENT_BLOCKED_HEADING, blocker_name));
  load_time_data.Set("rule", rule_text_);
  load_time_data.Set("ruleListName", rule_source_name_);
  load_time_data.Set("ruleListAddress", rule_source_link_.spec());
}

// This handles the commands sent from the interstitial JavaScript.
void DocumentBlockedInterstitial::CommandReceived(const std::string& command) {
  if (command == "\"pageLoadComplete\"") {
    // content::WaitForRenderFrameReady sends this message when the page
    // load completes. Ignore it.
    return;
  }

  int cmd = 0;
  bool retval = base::StringToInt(command, &cmd);
  DCHECK(retval);

  switch (cmd) {
    case security_interstitials::CMD_DONT_PROCEED:
      controller()->GoBack();
      break;
    case security_interstitials::CMD_RELOAD:
    case security_interstitials::CMD_PROCEED: {
      auto* service = RuleServiceFactory::GetForBrowserContext(
          web_contents()->GetBrowserContext());
      std::string domain(request_url().host());
      service->GetRuleManager()->SetDocumentBlockingOverride(
          domain, cmd == security_interstitials::CMD_RELOAD
                      ? RuleManager::DocumentBlockingOverrideType::kTemporary
                      : RuleManager::DocumentBlockingOverrideType::kPermanent);
      controller()->Proceed();
    } break;
    case security_interstitials::CMD_ERROR:
    case security_interstitials::CMD_TEXT_FOUND:
    case security_interstitials::CMD_TEXT_NOT_FOUND:
      // Commands are for testing.
      break;
    case security_interstitials::CMD_DO_REPORT:
    case security_interstitials::CMD_DONT_REPORT:
    case security_interstitials::CMD_SHOW_MORE_SECTION:
    case security_interstitials::CMD_OPEN_DATE_SETTINGS:
    case security_interstitials::CMD_OPEN_REPORTING_PRIVACY:
    case security_interstitials::CMD_OPEN_WHITEPAPER:
    case security_interstitials::CMD_OPEN_HELP_CENTER:
    case security_interstitials::CMD_OPEN_DIAGNOSTIC:
    case security_interstitials::CMD_OPEN_LOGIN:
    case security_interstitials::CMD_REPORT_PHISHING_ERROR:
    case security_interstitials::CMD_OPEN_ENHANCED_PROTECTION_SETTINGS:
    case security_interstitials::CMD_CLOSE_INTERSTITIAL_WITHOUT_UI:
    case security_interstitials::CMD_REQUEST_SITE_ACCESS_PERMISSION:
      NOTREACHED() << "Unsupported command: " << command;
  }
}

int DocumentBlockedInterstitial::GetHTMLTemplateId() {
  return IDR_DOCUMENT_BLOCKED_INTERSTITIAL_HTML;
}

}  // namespace adblock_filter
