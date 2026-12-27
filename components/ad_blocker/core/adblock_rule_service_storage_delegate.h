// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SERVICE_STORAGE_DELEGATE_H_
#define COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SERVICE_STORAGE_DELEGATE_H_

#include <string>

#include "components/ad_blocker/core/adblock_rule_manager_impl.h"
#include "components/ad_blocker/public/core/adblock_types.h"

namespace adblock_filter {
class KnownRuleSourcesHandler;

class RuleServiceStorageDelegate {
 public:
  struct LoadResult {
    LoadResult();
    ~LoadResult();
    LoadResult(LoadResult&& load_result);
    LoadResult& operator=(LoadResult&& load_result);

    CategoryGroupArray<
        std::optional<std::vector<RuleManager::BlockingCategoryDetails>>>
        blocking_categories_details;
    RuleManagerImpl::LoadedRuleSources rule_sources;
    SelectedCategories global_blocking_categories;
    CategoryGroupArray<RuleManager::BlockingCategoriesOverrides>
        blocking_categories_overrides;
    BlockingCategories document_blocking_categories;
    RuleManager::OverridesSet document_blocking_overrides;
    BlockingCategories first_party_blocking_categories;
    RuleManager::OverridesSet first_party_blocking_overrides;
    std::optional<std::string> index_checksum;

    std::optional<int> storage_version;
  };

  virtual void OnStorageDoneLoading(LoadResult load_results) = 0;

  virtual ~RuleServiceStorageDelegate() = 0;

  virtual const RuleManagerImpl& GetRuleManagerImpl() = 0;

  // Gets the checksum of the index used for fast-finding of the rules.
  // This will be an empty string until an index gets built for the first
  // time. If it remains empty or becomes empty later on, this means saving
  // the index to disk is failing. On iOS, this gives the checksum for the
  // organized rules instead, which are just the rules from all lists put
  // together in a way that overcomes some of the limitations of WebKit
  virtual std::optional<std::string> GetRulesIndexChecksum() = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SERVICE_STORAGE_DELEGATE_H_
