// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_INJECTION_HANDLER_H_
#define COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_INJECTION_HANDLER_H_

#include <memory>

#include "base/values.h"
#include "components/ad_blocker/public/core/adblock_types.h"

namespace web {
class BrowserState;
}

namespace adblock_filter {
class Resources;
class RuleService;

// A provider class that handles compiling and configuring Content Blocker
// rules.
class ContentInjectionHandler {
 public:
  static std::unique_ptr<ContentInjectionHandler> Create(
      web::BrowserState* browser_state,
      RuleService* rule_service,
      Resources* resources);
  virtual ~ContentInjectionHandler();

  virtual void SetIncognitoBrowserState(web::BrowserState* browser_state) = 0;
  virtual void SetScriptletInjectionRules(
      BlockingCategory category,
      std::optional<base::DictValue> injection_rules) = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_CONTENT_INJECTION_HANDLER_H_
