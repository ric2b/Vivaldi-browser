// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/ios/adblock_rule_service_impl.h"

#include <memory>
#include <utility>

#include "base/base_paths.h"
#include "base/containers/enum_set.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "components/ad_blocker/core/adblock_rule_manager_impl.h"
#include "components/ad_blocker/core/utils.h"
#include "components/ad_blocker/ios/adblock_content_injection_handler.h"
#include "components/ad_blocker/ios/adblock_content_rule_list_provider.h"
#include "components/ad_blocker/ios/ios_rules_compiler.h"
#include "components/prefs/pref_service.h"
#include "ios/web/public/browser_state.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace adblock_filter {

namespace {

void DeleteLeakedCompilationResult() {
  // Webkit fails to delete intermediary compilation results if the browser is
  // shut down while compilation takes place. We clean up for it here.
  base::FilePath temp_dir;
  if (!base::PathService::Get(base::DIR_TEMP, &temp_dir))
    return;
  base::FileEnumerator enumerator(temp_dir, false, base::FileEnumerator::FILES,
                                  FILE_PATH_LITERAL("ContentRuleList*"));

  for (base::FilePath path = enumerator.Next(); !path.empty();
       path = enumerator.Next()) {
    base::DeleteFile(path);
  }
}

base::FilePath ConvertPathToStorage(base::FilePath path) {
  base::FilePath app_data_path;
  if (!base::PathService::Get(base::DIR_APP_DATA, &app_data_path)) {
    return path;
  }

  base::FilePath relative_path;
  if (app_data_path.AppendRelativePath(path, &relative_path)) {
    return relative_path;
  }
  return path;
}

base::FilePath ConvertPathFromStorage(base::FilePath path) {
  if (path.IsAbsolute()) {
    return path;
  }

  base::FilePath app_data_path;
  if (!base::PathService::Get(base::DIR_APP_DATA, &app_data_path)) {
    return path;
  }
  return app_data_path.Append(path);
}

class Loader {
 private:
  enum class LoadedFlags {
    kLoadedFromStorage = 0,
    kMigrateRuleFilesFromDeprecatedFolders,
    kContentRuleProviderLoaded,
    kLeakedCompilationResultDeleted,

    kLoadedFlagsMin = kLoadedFromStorage,
    kLoadedFlagsMax = kLeakedCompilationResultDeleted,
  };

 public:
  using LoadedCallback = base::OnceCallback<void(
      std::unique_ptr<AdBlockerContentRuleListProvider>
          loaded_content_rule_list_provider,
      RuleServiceStorageDelegate::LoadResult load_result)>;

  Loader(web::BrowserState* browser_state,
         base::FilePath ad_blocker_path,
         LoadedCallback on_loaded,
         base::RepeatingClosure on_done_applying_rules)
      : on_loaded_(std::move(on_loaded)) {
    loading_content_rule_list_provider_ =
        AdBlockerContentRuleListProvider::Create(
            browser_state,
            base::BindOnce(&Loader::OnTaskComplete, base::Unretained(this),
                           LoadedFlags::kContentRuleProviderLoaded),
            on_done_applying_rules);

    base::ThreadPool::PostTaskAndReply(
        FROM_HERE, {base::MayBlock()},
        base::BindOnce(&DeleteLeakedCompilationResult),
        base::BindOnce(&Loader::OnTaskComplete, base::Unretained(this),
                       LoadedFlags::kLeakedCompilationResultDeleted));

    base::ThreadPool::PostTaskAndReply(
        FROM_HERE, {base::MayBlock()},
        base::BindOnce(&MigrateRuleFilesFromDeprecatedFolders, ad_blocker_path,
                       OrganizedRulesManager::kOrganizedRulesFileName, true),
        base::BindOnce(&Loader::OnTaskComplete, base::Unretained(this),
                       LoadedFlags::kMigrateRuleFilesFromDeprecatedFolders));
  }

  Loader(const Loader&) = delete;
  Loader& operator=(const Loader&) = delete;

  void OnTaskComplete(LoadedFlags flag) {
    loaded_flags_.Put(flag);
    CallOnLoadedIfReady();
  }

  void OnLoadedFromStorage(RuleServiceStorageDelegate::LoadResult load_result) {
    load_result_ = std::move(load_result);
    loaded_flags_.Put(LoadedFlags::kLoadedFromStorage);
    CallOnLoadedIfReady();
  }

  void CallOnLoadedIfReady() {
    if (!(loaded_flags_.HasAll(LoadedFlagsSet::All()))) {
      return;
    }

    std::move(on_loaded_)
        .Run(std::move(loading_content_rule_list_provider_),
             std::move(load_result_));
    delete this;
  }

 private:
  using LoadedFlagsSet = base::EnumSet<LoadedFlags,
                                       LoadedFlags::kLoadedFlagsMin,
                                       LoadedFlags::kLoadedFlagsMax>;

  ~Loader() = default;
  LoadedFlagsSet loaded_flags_;
  LoadedCallback on_loaded_;
  std::unique_ptr<AdBlockerContentRuleListProvider>
      loading_content_rule_list_provider_;
  RuleServiceStorageDelegate::LoadResult load_result_;
};

}  // namespace

RuleServiceImpl::RuleServiceImpl(web::BrowserState* browser_state,
                                 PrefService* prefs,
                                 std::string locale)
    : browser_state_(browser_state), prefs_(prefs), locale_(std::move(locale)) {
  prefs->ClearPref(vivaldiprefs::kPrivacyAdBlockerEnableDocumentBlocking);
}

RuleServiceImpl::~RuleServiceImpl() = default;

void RuleServiceImpl::AddObserver(RuleService::Observer* observer) {
  observers_.AddObserver(observer);
}

void RuleServiceImpl::RemoveObserver(RuleService::Observer* observer) {
  observers_.RemoveObserver(observer);
}

void RuleServiceImpl::Load() {
  CHECK(!is_loaded_ && !state_store_);
  file_task_runner_ = base::ThreadPool::CreateSequencedTaskRunner(
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
  resources_.emplace(file_task_runner_.get());

  content_injection_handler_ = ContentInjectionHandler::Create(
      browser_state_, this, &resources_.value());

  Loader* loader = new Loader(
      browser_state_,
      browser_state_->GetStatePath().Append(GetAdBlockerFolderName()),
      base::BindOnce(&RuleServiceImpl::OnFullyLoaded,
                     weak_ptr_factory_.GetWeakPtr()),
      base::BindRepeating(&RuleServiceImpl::OnDoneApplyingRules,
                          weak_ptr_factory_.GetWeakPtr()));
  on_storage_loaded_ =
      base::BindOnce(&Loader::OnLoadedFromStorage, base::Unretained(loader));

  state_store_.emplace(browser_state_->GetStatePath(), this, file_task_runner_,
                       RuleServiceStorage::PathConversions{
                           .convert_to_storage = &ConvertPathToStorage,
                           .convert_from_storage = &ConvertPathFromStorage});
  state_store_->Load();
}

void RuleServiceImpl::OnStorageDoneLoading(
    RuleServiceStorageDelegate::LoadResult load_result) {
  std::move(on_storage_loaded_).Run(std::move(load_result));
}

const RuleManagerImpl& RuleServiceImpl::GetRuleManagerImpl() {
  CHECK(rule_manager_);
  return *rule_manager_;
}

bool RuleServiceImpl::IsLoaded() const {
  return is_loaded_;
}

void RuleServiceImpl::Shutdown() {
  if (is_loaded_) {
    state_store_->OnRuleServiceShutdown();
    rule_manager_->RemoveObserver(this);
  }
}

void RuleServiceImpl::SetIncognitoBrowserState(
    web::BrowserState* browser_state) {
  incognito_browser_state_ = browser_state;
  if (is_loaded_) {
    organized_rules_manager_->SetIncognitoBrowserState(browser_state);
  }

  content_injection_handler_->SetIncognitoBrowserState(browser_state);
}

bool RuleServiceImpl::IsPartnerListAllowedDocument(GURL url) {
  const BlockingCategoryArray<base::ListValue>& partner_list_allowed_documents =
      organized_rules_manager_->partner_list_allowed_documents();

  for (const auto [_, list] : partner_list_allowed_documents) {
    for (const auto& partner_list_allowed_document : list) {
      const std::string& host = partner_list_allowed_document.GetString();
      if (!url.host().ends_with(host)) {
        continue;
      }

      if (url.host().size() == host.size()) {
        return true;
      }

      if (url.host().size() > host.size()) {
        size_t size_diff = url.host().size() - host.size();

        if (url.host().at(size_diff - 1) == '.') {
          return true;
        }
      }
    }
  }

  return false;
}

void RuleServiceImpl::OnFullyLoaded(
    std::unique_ptr<AdBlockerContentRuleListProvider>
        loaded_content_rule_list_providers,
    RuleServiceStorageDelegate::LoadResult load_result) {
  // All cases of base::Unretained here are safe. We are generally passing
  // callbacks to objects that we own, calling to either this or other objects
  // that we own.
  rule_manager_.emplace(
      file_task_runner_, browser_state_->GetStatePath(),
      browser_state_->GetSharedURLLoaderFactory(), locale_,
      std::move(load_result.blocking_categories_details),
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
      base::BindRepeating(&CompileIosRules));
  rule_manager_->AddObserver(this);

  organized_rules_manager_.emplace(
      &rule_manager_.value(), std::move(loaded_content_rule_list_providers),
      content_injection_handler_.get(), browser_state_->GetStatePath(),
      load_result.index_checksum,
      base::BindRepeating(&RuleServiceImpl::OnOrganizedRulesChanged,
                          base::Unretained(this)),
      base::BindRepeating(&RuleServiceImpl::OnStartApplyingRules,
                          base::Unretained(this)),
      base::BindRepeating(&RuleServiceImpl::OnDoneApplyingRules,
                          base::Unretained(this)),
      file_task_runner_);

  organized_rules_manager_->SetIncognitoBrowserState(incognito_browser_state_);

  is_loaded_ = true;
  observers_.Notify(&RuleService::Observer::OnRuleServiceStateLoaded, this);
}

bool RuleServiceImpl::IsApplyingRules() {
  CHECK(is_loaded_);
  CHECK(organized_rules_manager_);
  return organized_rules_manager_->IsApplyingRules();
}

std::optional<std::string> RuleServiceImpl::GetRulesIndexChecksum() {
  CHECK(is_loaded_);
  CHECK(organized_rules_manager_);
  return organized_rules_manager_->organized_rules_checksum();
}

BlockingCategoryArray<std::optional<RuleServiceImpl::RulesOrganizerResult>>
RuleServiceImpl::GetOrganizerBuildResult() {
  CHECK(is_loaded_);
  CHECK(organized_rules_manager_);
  return organized_rules_manager_->organizer_result();
}

RuleManager* RuleServiceImpl::GetRuleManager() {
  CHECK(is_loaded_);
  CHECK(rule_manager_);
  return &rule_manager_.value();
}

void RuleServiceImpl::OnOrganizedRulesChanged(
    BlockingCategory category,
    RuleService::RulesOrganizerResult organizer_result) {
  // The state store will read all checksums when saving. No need to worry about
  // which has changed.
  state_store_->ScheduleSave();
  observers_.Notify(&RuleService::Observer::OnRulesOrganized, category,
                    organizer_result);
}

void RuleServiceImpl::OnStartApplyingRules() {
  observers_.Notify(&RuleService::Observer::OnStartApplyingRules);
}

void RuleServiceImpl::OnDoneApplyingRules() {
  // We receive this signal when the AdBlockerContentRuleListProvider is done
  // with all processing, but the OrganizedRulesManager may have started with
  // new processing that has not yet reached the
  // AdBlockerContentRuleListProvider. We block the signal when that happens.
  if (IsApplyingRules())
    return;

  state_store_->ScheduleSave();

  observers_.Notify(&RuleService::Observer::OnDoneApplyingRules);
}

}  // namespace adblock_filter
