// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULE_SERVICE_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULE_SERVICE_IMPL_H_

#include <memory>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "components/ad_blocker/content/adblock_content_injection_provider.h"
#include "components/ad_blocker/content/adblock_state_and_logs_impl.h"
#include "components/ad_blocker/content/index/adblock_rules_index_manager.h"
#include "components/ad_blocker/core/adblock_resources.h"
#include "components/ad_blocker/core/adblock_rule_manager_impl.h"
#include "components/ad_blocker/core/adblock_rule_service_storage.h"
#include "components/ad_blocker/core/adblock_rule_service_storage_delegate.h"
#include "components/ad_blocker/core/adblock_stats_store_impl.h"
#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/core/adblock_stats_store.h"
#include "components/ad_blocker/public/core/adblock_types.h"

#if BUILDFLAG(IS_ANDROID)
#include "components/ad_blocker/public/content/android/adblock_service_bridge.h"
#endif  // BUILDFLAG(IS_ANDROID)

class PrefService;

namespace base {
class SequencedTaskRunner;
}

namespace content {
class BrowserContext;
}

namespace vivaldi {
class RequestFilterRegistry;
}

namespace adblock_filter {
class AdBlockRequestFilter;
class RulesIndex;

class RuleServiceImpl : public RuleService,
                        public RuleServiceStorageDelegate,
                        public RuleManager::Observer {
 public:
  RuleServiceImpl(std::unique_ptr<Client> client,
                  content::BrowserContext* context,
                  std::string locale);
  ~RuleServiceImpl() override;
  RuleServiceImpl(const RuleServiceImpl&) = delete;
  RuleServiceImpl& operator=(const RuleServiceImpl&) = delete;

  void Load(vivaldi::RequestFilterRegistry* request_filter_registry,
            PrefService* prefs);

  const RulesIndex* GetRuleIndex();
  StateAndLogsImpl& GetStateAndLogsImpl();
  StatsStoreImpl& GetStatsStoreImpl();
  Resources& GetResources();

  static const ActivationStatesImpl& GetDefaultActivations();

  const std::optional<std::string_view> GetBrowserOwnedFrameUrlPrefix();

  // Implementing RuleService
  bool IsLoaded() const override;
  RuleManager* GetRuleManager() override;
  void AddObserver(RuleService::Observer* observer) override;
  void RemoveObserver(RuleService::Observer* observer) override;
  bool HasDocumentActivationFromPartnerRule(
      content::WebContents* web_contents) override;
  std::unique_ptr<mojom::CosmeticFilter> MakeCosmeticFilter(
      content::RenderFrameHost* frame) override;
  StateAndLogs* GetStateAndLogs() override;
  StatsStore* GetStatsStore() override;
#if BUILDFLAG(IS_ANDROID)
  jni_zero::ScopedJavaLocalRef<jobject> GetJavaService() override;
#endif  // BUILDFLAG(IS_ANDROID)

  // Implementing RuleServiceStorageDelegate
  const RuleManagerImpl& GetRuleManagerImpl() override;
  std::optional<std::string> GetRulesIndexChecksum() override;
  void OnStorageDoneLoading(
      RuleServiceStorageDelegate::LoadResult load_result) override;

  // Implementing KeyedService
  void Shutdown() override;

  // Implementing RuleManager::Observer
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

 private:
  void OnRulesIndexLoaded();
  void OnRulesIndexChanged();

  const std::unique_ptr<Client> client_;
  const raw_ptr<content::BrowserContext> context_;

  std::string locale_;

  std::optional<ContentInjectionProvider> content_injection_provider_;

  std::optional<StateAndLogsImpl> state_and_logs_;
  std::optional<RuleServiceStorage> state_store_;
  std::optional<StatsStoreImpl> stats_store_;
  std::optional<Resources> resources_;

#if BUILDFLAG(IS_ANDROID)
  AdblockServiceBridge service_android_{this};
#endif  // BUILDFLAG(IS_ANDROID)

  bool is_loaded_ = false;
  std::optional<RuleManagerImpl> rule_manager_;

  std::optional<RulesIndexManager> index_manager_;

  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  base::ObserverList<RuleService::Observer> observers_;

  base::WeakPtrFactory<RuleServiceImpl> weak_factory_{this};
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULE_SERVICE_IMPL_H_
