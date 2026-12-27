// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_NAVIGATION_TRACKER_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_NAVIGATION_TRACKER_H_

#include "components/ad_blocker/public/content/adblock_activation_states.h"
#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"

namespace adblock_filter {
class NavigationTracker {
 public:
  virtual ~NavigationTracker();

  virtual const ActivationStates& GetActivations() = 0;
  virtual std::optional<RequestFilterRuleStub> GetBlockedByRule() const = 0;
};
}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_NAVIGATION_TRACKER_H_
