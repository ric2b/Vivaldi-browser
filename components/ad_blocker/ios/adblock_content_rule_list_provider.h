// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_RULE_LIST_PROVIDER_H_
#define COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_RULE_LIST_PROVIDER_H_

#include <memory>

#include "base/functional/callback.h"
#include "base/values.h"
#include "components/ad_blocker/public/core/adblock_types.h"

namespace web {
class BrowserState;
}

namespace adblock_filter {

// A provider class that handles compiling and configuring Content Blocker
// rules.
class AdBlockerContentRuleListProvider {
 public:
  static std::unique_ptr<AdBlockerContentRuleListProvider> Create(
      web::BrowserState* browser_state,
      base::OnceClosure on_loaded,
      base::RepeatingClosure on_done_applying_rules);
  virtual ~AdBlockerContentRuleListProvider();

  virtual void SetIncognitoBrowserState(web::BrowserState* browser_state) = 0;
  virtual void InstallContentRuleLists(BlockingCategory category,
                                       const base::ListValue& lists) = 0;
  virtual void ApplyLoadedRules(BlockingCategory category) = 0;
  virtual bool IsApplyingRules(BlockingCategory category) = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_RULE_LIST_PROVIDER_H_
