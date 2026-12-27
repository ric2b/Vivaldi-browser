// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SERVICE_CORE_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SERVICE_CORE_H_

#include "components/keyed_service/core/keyed_service.h"

namespace web {
class BrowserState;
}

namespace adblock_filter {
class RuleManager;

class RuleServiceCore : public KeyedService {
 public:
  class Client {
   public:
    virtual ~Client();
  };

  ~RuleServiceCore() override;

  // Returns whether the service has completed loading. The adblocker cannot
  // be configured before loading is complete.
  virtual bool IsLoaded() const = 0;

  // Obtains the rule manager, which is in charge of most of the rule source
  // manipulation and ad blocker configuration. This will return null if loading
  // was not completed.
  virtual RuleManager* GetRuleManager() = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SERVICE_CORE_H_
