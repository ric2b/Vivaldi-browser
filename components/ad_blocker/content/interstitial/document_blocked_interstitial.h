// Copyright 2019 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_INTERSTITIAL_DOCUMENT_BLOCKED_INTERSTITIAL_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_INTERSTITIAL_DOCUMENT_BLOCKED_INTERSTITIAL_H_

#include <memory>
#include <string>

#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "components/security_interstitials/content/security_interstitial_page.h"

class GURL;

namespace adblock_filter {
// This class is responsible for showing/hiding the interstitial page that
// occurs when a document gets blocked by the ad/tracker blocker
class DocumentBlockedInterstitial
    : public security_interstitials::SecurityInterstitialPage {
 public:
  // Interstitial type, used in tests.
  static const security_interstitials::SecurityInterstitialPage::TypeID
      kTypeForTesting;

  DocumentBlockedInterstitial(
      content::WebContents* web_contents,
      const GURL& request_url,
      BlockingCategory blocking_group,
      std::string_view rule_text,
      std::string rule_source_name,
      GURL rule_source_link,
      std::unique_ptr<
          security_interstitials::SecurityInterstitialControllerClient>
          controller_client);

  ~DocumentBlockedInterstitial() override;
  DocumentBlockedInterstitial(const DocumentBlockedInterstitial&) = delete;
  DocumentBlockedInterstitial& operator=(const DocumentBlockedInterstitial&) =
      delete;

  // SecurityInterstitialPage method:
  security_interstitials::SecurityInterstitialPage::TypeID GetTypeForTesting()
      override;

 protected:
  // SecurityInterstitialPage implementation:
  void CommandReceived(const std::string& command) override;
  void PopulateInterstitialStrings(base::DictValue& load_time_data) override;
  void OnInterstitialClosing() override;
  bool ShouldDisplayURL() const override;
  int GetHTMLTemplateId() override;

 private:
  friend class LookalikeUrlNavigationThrottleBrowserTest;

  BlockingCategory blocking_category_;
  std::string rule_text_;
  std::string rule_source_name_;
  GURL rule_source_link_;
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_INTERSTITIAL_DOCUMENT_BLOCKED_INTERSTITIAL_H_
