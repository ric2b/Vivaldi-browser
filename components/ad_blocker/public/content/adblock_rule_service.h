// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_RULE_SERVICE_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_RULE_SERVICE_H_

#include <optional>
#include <string_view>

#include "base/observer_list_types.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/content/mojom/adblock_cosmetic_filter.mojom.h"
#include "components/ad_blocker/public/core/adblock_rule_service_core.h"

#if BUILDFLAG(IS_ANDROID)
#include "third_party/jni_zero/jni_zero.h"
#endif  // BUILDFLAG(IS_ANDROID)

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace adblock_filter {
class RuleManager;
class StateAndLogs;
class CosmeticFilter;
class StatsStore;

class RuleService : public RuleServiceCore {
 public:
  class Client : public RuleServiceCore::Client {
   public:
    ~Client() override;
    virtual const std::optional<std::string_view>
    GetBrowserOwnedFrameUrlPrefix() = 0;
  };

  class Observer : public base::CheckedObserver {
   public:
    ~Observer() override;
    virtual void OnRuleServiceStateLoaded(RuleService* rule_service) {}
    virtual void OnRulesIndexLoaded() {}
  };

  ~RuleService() override;

  virtual void AddObserver(Observer* observer) = 0;
  virtual void RemoveObserver(Observer* observer) = 0;

  // Returns whether a rule from a partner list disabled the adblocker for the
  // whole page.
  virtual bool HasDocumentActivationFromPartnerRule(
      content::WebContents* web_contents) = 0;

  // Helper method for building a new cosmetic filter.
  virtual std::unique_ptr<mojom::CosmeticFilter> MakeCosmeticFilter(
      content::RenderFrameHost* frame) = 0;

  // Returns the state and logs facility, which deals with tab handling and
  // reports information about the state of the adblocker.
  virtual StateAndLogs* GetStateAndLogs() = 0;

  // Returns the stats store, which holds statistics related to blocked rules.
  virtual StatsStore* GetStatsStore() = 0;

#if BUILDFLAG(IS_ANDROID)
  virtual jni_zero::ScopedJavaLocalRef<jobject> GetJavaService() = 0;
#endif  // BUILDFLAG(IS_ANDROID)
};

}  // namespace adblock_filter

#if BUILDFLAG(IS_ANDROID)
namespace jni_zero {

// @JniType conversion function.
template <>
inline ScopedJavaLocalRef<jobject> ToJniType(
    JNIEnv* env,
    adblock_filter::RuleService* rule_service) {
  if (!rule_service) {
    return nullptr;
  }
  return rule_service->GetJavaService();
}
}  // namespace jni_zero
#endif  // BUILDFLAG(IS_ANDROID)

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_RULE_SERVICE_H_
