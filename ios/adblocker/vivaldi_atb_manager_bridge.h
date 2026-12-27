// Copyright 2023-2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_BRIDGE_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_BRIDGE_H_

#import <Foundation/Foundation.h>

#import "base/memory/raw_ptr.h"
#import "components/ad_blocker/public/core/adblock_rule_manager.h"
#import "components/ad_blocker/public/ios/adblock_rule_service.h"
#import "ios/adblocker/vivaldi_atb_consumer.h"

namespace vivaldi_adblocker {

// Translates the current C++ ad blocker observer APIs into Objective-C
// callbacks.
class VivaldiATBManagerBridge : public adblock_filter::RuleService::Observer,
                                public adblock_filter::RuleManager::Observer {
 public:
  VivaldiATBManagerBridge(id<VivaldiATBConsumer> observer,
                          adblock_filter::RuleService* rule_service);
  ~VivaldiATBManagerBridge() override;

  VivaldiATBManagerBridge(const VivaldiATBManagerBridge&) = delete;
  VivaldiATBManagerBridge& operator=(const VivaldiATBManagerBridge&) = delete;

 private:
  // RuleService::Observer:
  void OnRuleServiceStateLoaded(
      adblock_filter::RuleService* rule_service) override;
  void OnRulesOrganized(
      adblock_filter::BlockingCategory category,
      adblock_filter::RuleService::RulesOrganizerResult status) override;
  void OnStartApplyingRules() override;
  void OnDoneApplyingRules() override;

  // RuleManager::Observer:
  void OnRuleSourceUpdated(
      const adblock_filter::RuleSource& rule_source) override;
  void OnRuleSourceRemoved(uint32_t source_id) override;
  void OnBlockingCategoryNameChanged(
      adblock_filter::BlockingCategory category,
      bool was_added,
      const std::optional<std::string>& name) override;
  void OnBlockingCategoryDescriptionChanged(
      adblock_filter::BlockingCategory category,
      const std::string& description) override;
  void OnGlobalBlockingCategoryChanged(
      adblock_filter::CategoryGroup group,
      adblock_filter::SelectedCategory category) override;
  void OnBlockingCategoryOverrideChanged(
      adblock_filter::CategoryGroup group,
      const std::optional<std::string_view> domain,
      std::optional<adblock_filter::SelectedCategory> category) override;
  void OnDocumentBlockingCategoriesChanged(
      adblock_filter::BlockingCategories categories) override;
  void OnDocumentBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
          type) override;
  void OnFirstPartyBlockingCategoriesChanged(
      adblock_filter::BlockingCategories categories) override;
  void OnFirstPartyBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      bool overridden) override;

  // Starts observing the rule manager. This is called when the rule service
  // is loaded and the rule manager is available.
  void StartObservingRuleManager();

  __weak id<VivaldiATBConsumer> observer_;
  raw_ptr<adblock_filter::RuleService> rule_service_ = nullptr;
  bool observing_rule_manager_ = false;
};

}  // namespace vivaldi_adblocker

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_BRIDGE_H_
