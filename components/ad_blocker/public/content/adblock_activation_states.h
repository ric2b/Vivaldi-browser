// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_ACTIVATION_STATES_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_ACTIVATION_STATES_H_

#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"

namespace adblock_filter {

class ActivationStates {
 public:
  virtual ~ActivationStates();

  virtual BlockingCategories HasActivationDecision(
      ActivationType type,
      RuleDecision decision) const = 0;
  virtual BlockingCategories GetActiveCategories() const = 0;

  virtual BlockingCategoryArray<const RequestFilterRuleStub*>
  GetActivationRules(ActivationType type) const = 0;
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_ACTIVATION_STATES_H_
