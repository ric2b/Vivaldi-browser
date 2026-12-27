// Copyright 2023-2026 Vivaldi Technologies. All rights reserved.

#import "ios/adblocker/vivaldi_atb_manager_bridge.h"

#import "base/check.h"
#import "base/strings/sys_string_conversions.h"

namespace vivaldi_adblocker {
namespace {

NSString* ToNSString(const std::optional<std::string_view>& value) {
  return value ? base::SysUTF8ToNSString(*value) : nil;
}

}  // namespace

VivaldiATBManagerBridge::VivaldiATBManagerBridge(
    id<VivaldiATBConsumer> observer,
    adblock_filter::RuleService* rule_service)
    : observer_(observer), rule_service_(rule_service) {
  DCHECK(observer_);
  DCHECK(rule_service_);
  rule_service_->AddObserver(this);
  if (rule_service_->IsLoaded()) {
    StartObservingRuleManager();
  }
}

VivaldiATBManagerBridge::~VivaldiATBManagerBridge() {
  if (!rule_service_) {
    return;
  }
  if (observing_rule_manager_) {
    rule_service_->GetRuleManager()->RemoveObserver(this);
  }
  rule_service_->RemoveObserver(this);
}

void VivaldiATBManagerBridge::OnRuleServiceStateLoaded(
    adblock_filter::RuleService* rule_service) {
  DCHECK_EQ(rule_service_, rule_service);
  StartObservingRuleManager();
}

void VivaldiATBManagerBridge::OnRulesOrganized(
    adblock_filter::BlockingCategory category,
    adblock_filter::RuleService::RulesOrganizerResult status) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:@selector(rulesDidOrganizeForCategory:result:)]) {
    [observer rulesDidOrganizeForCategory:category result:status];
  }
}

void VivaldiATBManagerBridge::OnStartApplyingRules() {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(rulesListDidStartApplying)]) {
    [observer rulesListDidStartApplying];
  }
}

void VivaldiATBManagerBridge::OnDoneApplyingRules() {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(rulesListDidEndApplying)]) {
    [observer rulesListDidEndApplying];
  }
}

void VivaldiATBManagerBridge::OnRuleSourceUpdated(
    const adblock_filter::RuleSource& rule_source) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(ruleSourceDidUpdate:)]) {
    [observer ruleSourceDidUpdate:rule_source.GetId()];
  }
}

void VivaldiATBManagerBridge::OnRuleSourceRemoved(uint32_t source_id) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(ruleSourceDidRemove:)]) {
    [observer ruleSourceDidRemove:source_id];
  }
}

void VivaldiATBManagerBridge::OnBlockingCategoryNameChanged(
    adblock_filter::BlockingCategory category,
    bool was_added,
    const std::optional<std::string>& name) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:
                    @selector(blockingCategoryNameDidChange:wasAdded:name:)]) {
    [observer
        blockingCategoryNameDidChange:category
                             wasAdded:was_added
                                 name:name ? base::SysUTF8ToNSString(*name)
                                           : nil];
  }
}

void VivaldiATBManagerBridge::OnBlockingCategoryDescriptionChanged(
    adblock_filter::BlockingCategory category,
    const std::string& description) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector
                (blockingCategoryDescriptionDidChange:description:)]) {
    [observer blockingCategoryDescriptionDidChange:category
                                       description:base::SysUTF8ToNSString(
                                                       description)];
  }
}

void VivaldiATBManagerBridge::OnGlobalBlockingCategoryChanged(
    adblock_filter::CategoryGroup group,
    adblock_filter::SelectedCategory category) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:@selector(
                                 globalBlockingCategoryDidChange:category:)]) {
    [observer globalBlockingCategoryDidChange:group category:category];
  }
}

void VivaldiATBManagerBridge::OnBlockingCategoryOverrideChanged(
    adblock_filter::CategoryGroup group,
    const std::optional<std::string_view> domain,
    std::optional<adblock_filter::SelectedCategory> category) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(blockingCategoryOverrideDidChange:
                                             domain:category:)]) {
    [observer blockingCategoryOverrideDidChange:group
                                         domain:ToNSString(domain)
                                       category:category];
  }
}

void VivaldiATBManagerBridge::OnDocumentBlockingCategoriesChanged(
    adblock_filter::BlockingCategories categories) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:@selector(documentBlockingCategoriesDidChange:)]) {
    [observer documentBlockingCategoriesDidChange:categories];
  }
}

void VivaldiATBManagerBridge::OnDocumentBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
        type) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:@selector(
                                 documentBlockingOverrideDidChange:type:)]) {
    [observer documentBlockingOverrideDidChange:ToNSString(domain) type:type];
  }
}

void VivaldiATBManagerBridge::OnFirstPartyBlockingCategoriesChanged(
    adblock_filter::BlockingCategories categories) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:@selector(
                                 firstPartyBlockingCategoriesDidChange:)]) {
    [observer firstPartyBlockingCategoriesDidChange:categories];
  }
}

void VivaldiATBManagerBridge::OnFirstPartyBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    bool overridden) {
  id<VivaldiATBConsumer> observer = observer_;
  if ([observer
          respondsToSelector:
              @selector(firstPartyBlockingOverrideDidChange:overridden:)]) {
    [observer firstPartyBlockingOverrideDidChange:ToNSString(domain)
                                       overridden:overridden];
  }
}

void VivaldiATBManagerBridge::StartObservingRuleManager() {
  if (observing_rule_manager_) {
    return;
  }

  adblock_filter::RuleManager* rule_manager = rule_service_->GetRuleManager();
  DCHECK(rule_manager);
  rule_manager->AddObserver(this);
  observing_rule_manager_ = true;

  id<VivaldiATBConsumer> observer = observer_;
  if ([observer respondsToSelector:@selector(ruleServiceStateDidLoad)]) {
    [observer ruleServiceStateDidLoad];
  }
}

}  // namespace vivaldi_adblocker
