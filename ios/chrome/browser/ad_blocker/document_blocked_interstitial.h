// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_INTERSTITIAL_H_
#define IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_INTERSTITIAL_H_

#include <memory>
#include <string>

#include "ios/components/security_interstitials/ios_security_interstitial_page.h"

namespace adblock_filter {

// Displays WebKit's document-blocking error using the shared interstitial page.
class IOSDocumentBlockedInterstitial
    : public security_interstitials::IOSSecurityInterstitialPage {
 public:
  IOSDocumentBlockedInterstitial(
      web::WebState* web_state,
      const GURL& request_url,
      std::unique_ptr<security_interstitials::IOSBlockingPageControllerClient>
          controller);
  ~IOSDocumentBlockedInterstitial() override;

  // IOSSecurityInterstitialPage:
  std::string GetHtmlContents() const override;
  void HandleCommand(
      security_interstitials::SecurityInterstitialCommand command) override;

 protected:
  bool ShouldCreateNewNavigation() const override;
  void PopulateInterstitialStrings(
      base::DictValue& load_time_data) const override;

 private:
  const std::unique_ptr<security_interstitials::IOSBlockingPageControllerClient>
      controller_;
};

}  // namespace adblock_filter

#endif  // IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_INTERSTITIAL_H_
