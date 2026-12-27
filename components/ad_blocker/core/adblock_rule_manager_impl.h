// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_MANAGER_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_MANAGER_IMPL_H_

#include <map>

#include "base/files/file_path.h"
#include "base/observer_list.h"
#include "base/timer/timer.h"
#include "components/ad_blocker/core/adblock_rule_source_impl.h"
#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/ad_blocker/public/core/adblock_rule_service_core.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "third_party/abseil-cpp/absl/container/node_hash_map.h"
#include "url/origin.h"

namespace base {
class SequencedTaskRunner;
}

namespace adblock_filter {
class RuleManagerImpl : public RuleManager {
 public:
  static constexpr SelectedCategories kDefaultGlobalBLockingCategories =
      SelectedCategories(
          SelectedCategory{.blocking_category = BlockingCategory::kSecurity},
          SelectedCategory{.blocking_category = BlockingCategory::kInternal},
          SelectedCategory{.blocking_category =
                               BlockingCategory::kAdBlocking1});
  static constexpr BlockingCategories kDefaultDocumentBlockingCategories = {
      BlockingCategory::kSecurity, BlockingCategory::kInternal,
      BlockingCategory::kAdBlocking3};
  static constexpr BlockingCategories kDefaultFirstPartyBlockingCategories = {
      BlockingCategory::kSecurity, BlockingCategory::kInternal,
      BlockingCategory::kAdBlocking3};

  struct LoadedRuleSource {
    std::optional<base::Uuid> preset_id;
    RuleSourceImpl::Params params;
  };

  using LoadedRuleSources = absl::flat_hash_map<uint32_t, LoadedRuleSource>;

  RuleManagerImpl(
      scoped_refptr<base::SequencedTaskRunner> file_task_runner,
      const base::FilePath& profile_path,
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
      const std::string_view locale,
      CategoryGroupArray<std::optional<std::vector<BlockingCategoryDetails>>>
          blocking_categories_details,
      LoadedRuleSources loaded_rule_sources,
      CategoryGroupArray<SelectedCategory> global_blocking_categories,
      CategoryGroupArray<BlockingCategoriesOverrides>
          blocking_categories_overrides,
      BlockingCategories document_blocking_categories,
      OverridesSet document_blocking_overrides,
      BlockingCategories first_party_blocking_categories,
      OverridesSet first_party_blocking_overrides,
      std::optional<int> storage_version,
      base::RepeatingClosure schedule_save,
      RuleSourceImpl::RulesCompiler rules_compiler);
  ~RuleManagerImpl() override;
  RuleManagerImpl(const RuleManagerImpl&) = delete;
  RuleManagerImpl& operator=(const RuleManagerImpl&) = delete;

  const absl::node_hash_map<uint32_t, RuleSourceImpl>& rule_sources() const {
    return rule_sources_;
  }
  const CategoryGroupArray<BlockingCategoriesOverrides>&
  blocking_category_overrides() const {
    return blocking_categories_overrides_;
  }

  void OnCompiledRulesReadFailed(uint32_t source_id);

  // Implementing RuleManager
  bool SetAdBlockingCategoryName(std::optional<BlockingCategory> category,
                                 std::optional<std::string> name) override;
  bool SetAdBlockingCategoryDescription(BlockingCategory category,
                                        std::string description) override;
  const std::vector<BlockingCategoryDetails>& GetBlockingCategoriesDetails(
      CategoryGroup group) const override;
  bool ResetBlockingCategoryPresets(BlockingCategory category,
                                    bool disable_custom_sources) override;
  base::expected<uint32_t, std::string> AddRulesSource(
      RuleSource::Location location,
      RuleSourceSettings settings,
      RuleSource::Purpose purpose,
      std::optional<BlockingCategory> enable_for_category) override;
  bool DeleteRuleSource(uint32_t source_id) override;
  RuleSource* GetRuleSource(uint32_t source_id) override;
  std::map<uint32_t, const RuleSource&> GetRuleSources() const override;
#if BUILDFLAG(IS_ANDROID)
  std::map<int64_t, const RuleSource&> GetRuleSourcesInt64t() const override;
#endif  // BUILDFLAG(IS_ANDROID)
  bool HasPartnerListEnabled() const override;
  void SetGlobalBlockingCategory(CategoryGroup group,
                                 SelectedCategory category) override;
  const SelectedCategories& GetGlobalBlockingCategories() const override;
  bool SetBlockingCategoryOverride(
      std::string_view domain,
      CategoryGroup group,
      std::optional<SelectedCategory> category) override;
  const BlockingCategoriesOverrides& GetAllBlockingCategoryOverrides(
      CategoryGroup group) const override;
  void RemoveAllBlockingCategoryOverrides(CategoryGroup group) override;
  SelectedCategories GetBlockingCategoriesForOrigin(
      const url::Origin& domain) override;
  void EnableDocumentBlockingForCategory(BlockingCategory category) override;
  void DisableDocumentBlockingForCategory(BlockingCategory category) override;
  BlockingCategories GetDocumentBlockingCategories() const override;
  bool SetDocumentBlockingOverride(
      std::string_view domain,
      std::optional<DocumentBlockingOverrideType> do_override) override;
  const OverridesSet& GetAllDocumentBlockingOverrides() const override;
  void RemoveAllDocumentBlockingOverrides() override;
  std::optional<DocumentBlockingOverrideType>
  GetDocumentBlockingOverrideForOrigin(
      const url::Origin& origin) const override;
  void EnableFirstPartyBlockingForCategory(BlockingCategory category) override;
  void DisableFirstPartyBlockingForCategory(BlockingCategory category) override;
  BlockingCategories GetFirstPartyBlockingCategories() const override;
  bool SetFirstPartyBlockingOverride(std::string_view domain,
                                     bool do_override) override;
  const OverridesSet& GetAllFirstPartyBlockingOverrides() const override;
  void RemoveAllFirstPartyBlockingOverrides() override;
  bool GetFirstPartyBlockingOverrideForOrigin(
      const url::Origin& origin) const override;
  void AddObserver(Observer* observer) override;
  void RemoveObserver(Observer* observer) override;

 private:
  void OnRuleSourceUpdated(const RuleSource& rule_source);
  void ClearBlockingCategory(BlockingCategory category);
  BlockingCategories GetInactiveCategories(CategoryGroup group) const;
  void ClearTemporaryDocumentBlockingOverride(std::string domain);
  void NotifyDocumentBLockingOverrideChanged(std::string_view domain);

  absl::node_hash_map<uint32_t, RuleSourceImpl> rule_sources_;
  CategoryGroupArray<SelectedCategory> global_blocking_categories_;
  CategoryGroupArray<BlockingCategoriesOverrides>
      blocking_categories_overrides_;

  BlockingCategories document_blocking_categories_;
  OverridesSet document_blocking_overrides_;
  std::map<std::string, base::OneShotTimer>
      temporary_document_blocking_overrides_;
  BlockingCategories first_party_blocking_categories_;
  OverridesSet first_party_blocking_overrides_;

  absl::flat_hash_set<uint32_t> enabled_partner_source_ids_;

  CategoryGroupArray<std::vector<BlockingCategoryDetails>>
      blocking_categories_details_;
  base::RepeatingClosure schedule_save_;
  base::FilePath profile_path_;
  std::string locale_;
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  RuleSourceImpl::RulesCompiler rules_compiler_;

  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  base::ObserverList<Observer> observers_;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_MANAGER_IMPL_H_
