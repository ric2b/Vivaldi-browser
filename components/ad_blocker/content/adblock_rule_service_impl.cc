// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_rule_service_impl.h"

#include <memory>
#include <utility>

#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "components/ad_blocker/content/adblock_activation_states_impl.h"
#include "components/ad_blocker/content/adblock_cosmetic_filter.h"
#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_request_filter.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/content/index/adblock_rules_index_manager.h"
#include "components/ad_blocker/content/index/flat_rules_compiler.h"
#include "components/ad_blocker/core/adblock_rule_manager_impl.h"
#include "components/ad_blocker/core/adblock_stats_store_impl.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/core/utils.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "components/prefs/pref_service.h"
#include "components/request_filter/request_filter_registry.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"

#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace adblock_filter {

RuleServiceImpl::RuleServiceImpl(std::unique_ptr<Client> client,
                                 content::BrowserContext* context,
                                 std::string locale)
    : client_(std::move(client)),
      context_(context),
      locale_(std::move(locale)) {
  CHECK(client_);
}

RuleServiceImpl::~RuleServiceImpl() {}

void RuleServiceImpl::AddObserver(RuleService::Observer* observer) {
  observers_.AddObserver(observer);
}

void RuleServiceImpl::RemoveObserver(RuleService::Observer* observer) {
  observers_.RemoveObserver(observer);
}

void RuleServiceImpl::Load(
    vivaldi::RequestFilterRegistry* request_filter_registry,
    PrefService* prefs) {
  CHECK(request_filter_registry);
  CHECK(!is_loaded_ && !state_store_);
  file_task_runner_ = base::ThreadPool::CreateSequencedTaskRunner(
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
  resources_.emplace(file_task_runner_.get());
  state_and_logs_.emplace(this);

  auto request_filter =
      std::make_unique<AdBlockRequestFilter>(weak_factory_.GetWeakPtr(), prefs);
  request_filter_registry->AddFilter(std::move(request_filter));

  stats_store_.emplace(context_->GetPath());

  prefs->ClearPref(vivaldiprefs::kPrivacyAdBlockerEnableDocumentBlocking);

  // Make sure this gets posted before we load state. It will be executed first
  // since this is a sequenced task runner, ensuring the files are in place.
  file_task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&MigrateRuleFilesFromDeprecatedFolders,
                     context_->GetPath().Append(GetAdBlockerFolderName()),
                     RulesIndexManager::kIndexFileName, false));

  auto noop_converter = [](base::FilePath path) { return path; };
  state_store_.emplace(context_->GetPath(), this, file_task_runner_,
                       RuleServiceStorage::PathConversions{
                           .convert_to_storage = noop_converter,
                           .convert_from_storage = noop_converter});
  state_store_->Load();
}

const RulesIndex* RuleServiceImpl::GetRuleIndex() {
  if (!is_loaded_) {
    return nullptr;
  }

  const std::optional<RulesIndex>& index = index_manager_->rules_index();
  if (!index) {
    return nullptr;
  }

  return &*index;
}

StateAndLogsImpl& RuleServiceImpl::GetStateAndLogsImpl() {
  CHECK(state_and_logs_);
  return *state_and_logs_;
}

StatsStoreImpl& RuleServiceImpl::GetStatsStoreImpl() {
  CHECK(stats_store_);
  return *stats_store_;
}

Resources& RuleServiceImpl::GetResources() {
  CHECK(resources_);
  return *resources_;
}

const std::optional<std::string_view>
RuleServiceImpl::GetBrowserOwnedFrameUrlPrefix() {
  return client_->GetBrowserOwnedFrameUrlPrefix();
}

bool RuleServiceImpl::IsLoaded() const {
  return is_loaded_;
}

void RuleServiceImpl::Shutdown() {
  if (!is_loaded_) {
    return;
  }

  state_store_->OnRuleServiceShutdown();
  rule_manager_->RemoveObserver(this);
  index_manager_->Shutdown();
}

const RuleManagerImpl& RuleServiceImpl::GetRuleManagerImpl() {
  CHECK(rule_manager_);
  return *rule_manager_;
}

std::optional<std::string> RuleServiceImpl::GetRulesIndexChecksum() {
  CHECK(is_loaded_);
  CHECK(index_manager_);
  return index_manager_->index_checksum();
}

// All cases of base::Unretained in this method are safe. We are generally
// passing callbacks to objects that we own, calling to either this or other
// objects that we own.
void RuleServiceImpl::OnStorageDoneLoading(
    RuleServiceStorageDelegate::LoadResult load_result) {
  rule_manager_.emplace(
      file_task_runner_, context_->GetPath(),
      context_->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess(),
      locale_, std::move(load_result.blocking_categories_details),
      std::move(load_result.rule_sources),
      load_result.global_blocking_categories,
      std::move(load_result.blocking_categories_overrides),
      load_result.document_blocking_categories,
      std::move(load_result.document_blocking_overrides),

      load_result.first_party_blocking_categories,
      std::move(load_result.first_party_blocking_overrides),
      load_result.storage_version,
      base::BindRepeating(&RuleServiceStorage::ScheduleSave,
                          base::Unretained(&state_store_.value())),
      base::BindRepeating(&CompileFlatRules));
  rule_manager_->AddObserver(this);

  index_manager_.emplace(
      context_, &rule_manager_.value(), load_result.index_checksum,
      base::BindRepeating(&RuleServiceImpl::OnRulesIndexChanged,
                          base::Unretained(this)),
      base::BindRepeating(&RuleServiceImpl::OnRulesIndexLoaded,
                          base::Unretained(this)),
      file_task_runner_);

  content_injection_provider_.emplace(context_, this, &(resources_.value()));

  is_loaded_ = true;

  // Save the state, in case any migration took place.
  state_store_->ScheduleSave();

  observers_.Notify(&RuleService::Observer::OnRuleServiceStateLoaded, this);
}

RuleManager* RuleServiceImpl::GetRuleManager() {
  CHECK(is_loaded_);
  CHECK(rule_manager_);
  return &rule_manager_.value();
}

StateAndLogs* RuleServiceImpl::GetStateAndLogs() {
  CHECK(state_and_logs_);
  return &state_and_logs_.value();
}

StatsStore* RuleServiceImpl::GetStatsStore() {
  CHECK(stats_store_);
  return &stats_store_.value();
}

#if BUILDFLAG(IS_ANDROID)
base::android::ScopedJavaLocalRef<jobject> RuleServiceImpl::GetJavaService() {
  return service_android_.GetJavaObject();
}
#endif  // BUILDFLAG(IS_ANDROID)

/*static*/
const ActivationStatesImpl& RuleServiceImpl::GetDefaultActivations() {
  static base::NoDestructor<ActivationStatesImpl> instance(BlockingCategories{},
                                                           nullptr, nullptr);
  return *instance;
}

void RuleServiceImpl::OnGlobalBlockingCategoryChanged(
    CategoryGroup group,
    SelectedCategory category) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnBlockingCategoryOverrideChanged(
    CategoryGroup group,
    const std::optional<std::string_view> domain,
    std::optional<SelectedCategory> category) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnDocumentBlockingCategoriesChanged(
    BlockingCategories categories) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnDocumentBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    std::optional<RuleManager::DocumentBlockingOverrideType> do_override) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnFirstPartyBlockingCategoriesChanged(
    BlockingCategories categories) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnFirstPartyBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    bool do_override) {
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnRulesIndexLoaded() {
  observers_.Notify(&RuleService::Observer::OnRulesIndexLoaded);
  vivaldi::RequestFilterRegistry::ClearCacheOnNavigation();
}

void RuleServiceImpl::OnRulesIndexChanged() {
  // The state store will read all checksums when saving. No need to worry about
  // which has changed.
  state_store_->ScheduleSave();
}

std::unique_ptr<mojom::CosmeticFilter> RuleServiceImpl::MakeCosmeticFilter(
    content::RenderFrameHost* frame) {
  return std::make_unique<CosmeticFilter>(weak_factory_.GetWeakPtr(),
                                          frame->GetProcess()->GetID(),
                                          frame->GetRoutingID());
}

bool RuleServiceImpl::HasDocumentActivationFromPartnerRule(
    content::WebContents* web_contents) {
  BlockingCategoryArray<const RequestFilterRuleStub*> activation_rules =
      DocumentState::GetActivations(web_contents->GetPrimaryMainFrame())
          .GetActivationRules(ActivationType::kWholeDocument);
  for (auto [_, rule_stub] : activation_rules) {
    if (rule_stub && rule_stub->decision == RuleDecision::kPass &&
        rule_manager_->GetRuleSource(rule_stub->rule_source_id)->GetPurpose() ==
            RuleSource::Purpose::kPartners) {
      return true;
    }
  }

  return false;
}

}  // namespace adblock_filter
