// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_ORGANIZED_RULES_MANAGER_H_
#define COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_ORGANIZED_RULES_MANAGER_H_

#include <map>

#include "base/cancelable_callback.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/threading/sequence_bound.h"
#include "base/values.h"
#include "components/ad_blocker/core/adblock_rule_manager_impl.h"
#include "components/ad_blocker/ios/adblock_rules_organizer.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "components/ad_blocker/public/ios/adblock_rule_service.h"

namespace adblock_filter {
class RuleService;
class CompiledRules;
class AdBlockerContentRuleListProvider;
class ContentInjectionHandler;

class OrganizedRulesManager : public RuleManager::Observer {
  using OrganizedRulesChangedCallback =
      base::RepeatingCallback<void(BlockingCategory category,
                                   RuleService::RulesOrganizerResult result)>;
  using RulesReadFailCallback =
      base::RepeatingCallback<void(uint32_t source_id)>;

 public:
  static constexpr base::FilePath::StringType kOrganizedRulesFileName =
      FILE_PATH_LITERAL("Organized");
  OrganizedRulesManager(
      RuleManagerImpl* rule_manager,
      std::unique_ptr<AdBlockerContentRuleListProvider>
          content_rule_list_provider,
      ContentInjectionHandler* content_injection_handler,
      base::FilePath browser_state_path,
      std::optional<std::string> organized_rules_checksum,
      OrganizedRulesChangedCallback organized_rules_changed_callback,
      base::RepeatingClosure on_start_applying_rules,
      base::RepeatingClosure on_done_applying_rules,
      scoped_refptr<base::SequencedTaskRunner> file_task_runner);
  ~OrganizedRulesManager() override;
  OrganizedRulesManager(const OrganizedRulesManager&) = delete;
  OrganizedRulesManager& operator=(const OrganizedRulesManager&) = delete;

  void SetIncognitoBrowserState(web::BrowserState* browser_state);

  std::optional<std::string> organized_rules_checksum() const {
    return IsApplyingRules() ? std::nullopt : organized_rules_checksum_;
  }

  bool IsApplyingRules() const;

  const BlockingCategoryArray<base::ListValue>&
  partner_list_allowed_documents() {
    return partner_list_allowed_documents_;
  }

  const BlockingCategoryArray<std::optional<RuleService::RulesOrganizerResult>>&
  organizer_result() const {
    return build_result_;
  }

 private:
  struct RuleSourceProperties {
    BlockingCategories last_seen_categories;
    std::string last_seen_checksum;
    scoped_refptr<CompiledRules> compiled_rules;
    base::CancelableOnceCallback<void(std::unique_ptr<base::Value>)>
        on_read_callback;
  };

  class NonIosRulesAndMetadataWriter;

  // Implementing RuleManager::Observer
  void OnRuleSourceUpdated(const RuleSource& rule_source) override;
  void OnRuleSourceRemoved(uint32_t source_id) override;
  void OnGlobalBlockingCategoryChanged(CategoryGroup group,
                                       SelectedCategory category) override;
  void OnBlockingCategoryOverrideChanged(
      CategoryGroup group,
      const std::optional<std::string_view> domain,
      std::optional<SelectedCategory> category) override;
  void OnDocumentBlockingCategoriesChanged(
      BlockingCategories categories) override;
  void OnDocumentBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      std::optional<RuleManager::DocumentBlockingOverrideType> do_override)
      override;
  void OnFirstPartyBlockingCategoriesChanged(
      BlockingCategories categories) override;
  void OnFirstPartyBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      bool do_override) override;

  void HandleRuleSourceChange(const RuleSourceImpl& rule_source);

  void OnRulesRead(uint32_t source_id,
                   const std::string& checksum,
                   std::unique_ptr<base::Value> compiled_rules);

  bool HasReadsInProgress();

  void UpdateBlockingCategoriesOverrideRule();
  void UpdateDocumentBlockingOverrideRule();
  void UpdateFirstPartyBlockingOverrideRule();

  void ReorganizeRules();

  void OnOrganizedRulesLoaded(std::unique_ptr<base::Value> rules);
  bool CheckOrganizedRules(BlockingCategory category,
                           base::DictValue* rules_and_metadata_for_category);
  void OnAllRulesLoaded();

  void OnOrganizedRulesReady(BlockingCategory category,
                             std::optional<base::DictValue> rules);
  void OnOrganizedRulesWritten(BlockingCategory category,
                               std::optional<std::string> checksum_and_rules);
  void Disable(BlockingCategory category);

  const raw_ptr<RuleManagerImpl> rule_manager_;
  base::FilePath rules_list_folder_;

  std::map<uint32_t, RuleSourceProperties> rule_sources_properties_;
  BlockingCategories modified_categories_;

  std::unique_ptr<AdBlockerContentRuleListProvider> content_rule_list_provider_;
  ContentInjectionHandler* content_injection_handler_;

  bool is_loaded_;
  BlockingCategories is_reorgnanizing_;

  BlockingCategoryArray<std::optional<RuleService::RulesOrganizerResult>>
      build_result_;

  BlockingCategories last_enabled_categories_;
  BlockingCategoryArray<base::Value> category_override_rules_;
  BlockingCategoryArray<base::Value> document_blocking_override_rules_;
  BlockingCategoryArray<base::Value> first_party_blocking_override_rules_;

  BlockingCategoryArray<base::ListValue> partner_list_allowed_documents_;

  std::optional<std::string> organized_rules_checksum_;
  base::SequenceBound<NonIosRulesAndMetadataWriter>
      non_ios_rules_and_metadata_writer_;

  OrganizedRulesChangedCallback organized_rules_changed_callback_;
  RulesReadFailCallback rule_read_fail_callback_;
  base::RepeatingClosure on_start_applying_rules_;
  base::RepeatingClosure on_done_applying_rules_;

  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  base::WeakPtrFactory<OrganizedRulesManager> weak_factory_{this};
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_IOS_ADBLOCK_ORGANIZED_RULES_MANAGER_H_
