// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_TAB_STATE_AND_LOGS_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_TAB_STATE_AND_LOGS_H_

#include <map>
#include <set>

#include "components/ad_blocker/public/core/adblock_rule_source.h"
#include "content/public/browser/navigation_throttle_registry.h"

namespace content {
class WebContents;
}

namespace adblock_filter {
class TabStateAndLogs {
 public:
  struct BlockedUrlInfo {
    // How many time a given url was blocked.
    int64_t blocked_count = 0;

    // TODO(julien): Add informations about which rule blocked it.
  };
  using BlockedUrlInfoMap =
      RuleSource::PurposeArray<std::map<std::string, BlockedUrlInfo>>;

  struct TabBlockedUrlInfo {
    TabBlockedUrlInfo();
    ~TabBlockedUrlInfo();

    TabBlockedUrlInfo(TabBlockedUrlInfo&& other);
    TabBlockedUrlInfo& operator=(TabBlockedUrlInfo&& other);

    // Total amount of request blocked for the tab
    int64_t total_count = 0;

    // Total amount of request blocked for the tab based on the purpose of the
    // list which held the rule that caused the blocking.
    RuleSource::PurposeArray<int64_t> count_per_purpose{};

    // Details of blocked urls
    BlockedUrlInfoMap blocked_urls;
  };

  virtual ~TabStateAndLogs();

  // Gets the current website for which ad attribution is enabled on this tab.
  // Trackers may be allowed through so long as the tab is on this domain.
  virtual const std::string& GetCurrentAdLandingDomain() const = 0;

  // Gets a list of tracker urls that were allowed to load as part of ad
  // attribution on this tab.
  virtual const std::set<std::string>& GetAllowedAttributionTrackers()
      const = 0;

  // Whether we believe this tab is on the same domain as the one returned by
  // GetCurrentAdLandingDomain(). If it is, ad attribution trackers may be
  // allowed.
  virtual bool IsOnAdLandingSite() const = 0;

  // Gets the list of urls that were blocked and how many times they were
  // blocked on the currently loaded page for this tab.
  virtual const TabBlockedUrlInfo& GetBlockedUrlsInfo() const = 0;

  // Helper which adds the ad blocker Navigation throttle for this tab.
  virtual void MaybeAddNavigationThrottle(
      content::NavigationThrottleRegistry& registry) const = 0;
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_TAB_STATE_AND_LOGS_H_
