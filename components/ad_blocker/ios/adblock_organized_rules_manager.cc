// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/ios/adblock_organized_rules_manager.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_string_value_serializer.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/core/utils.h"
#include "components/ad_blocker/ios/adblock_content_injection_handler.h"
#include "components/ad_blocker/ios/adblock_content_rule_list_provider.h"
#include "components/ad_blocker/ios/adblock_rules_organizer.h"
#include "components/ad_blocker/ios/ios_rule_utils.h"
#include "components/ad_blocker/ios/ios_rules_compiler.h"
#include "components/ad_blocker/ios/utils.h"
#include "components/ad_blocker/public/ios/adblock_rule_service.h"

namespace adblock_filter {

namespace {
std::unique_ptr<base::Value> GetJsonFromFile(
    const base::FilePath& compiled_rules_path,
    const std::string& checksum,
    const std::optional<int> expected_version) {
  std::string file_contents;
  base::ReadFileToString(compiled_rules_path, &file_contents);

  if (checksum != CalculateBufferChecksum(file_contents))
    return nullptr;

  std::unique_ptr<base::Value> result =
      JSONStringValueDeserializer(file_contents).Deserialize(nullptr, nullptr);

  CHECK(result->is_dict());
  if (expected_version) {
    auto& result_dict = result->GetDict();
    std::optional<int> version = result_dict.FindInt(ios_rule_utils::kVersion);
    if (version != expected_version) {
      return nullptr;
    }
  }
  return result;
}

bool IsDisabledSource(const RuleSource& rule_source) {
  return rule_source.GetEnabledForCategories().empty() ||
         rule_source.GetReadResult() ==
             RuleSource::ReadResult::kFileUnsupported;
}

}  // namespace

class OrganizedRulesManager::NonIosRulesAndMetadataWriter {
 public:
  NonIosRulesAndMetadataWriter(base::FilePath filename,
                               base::DictValue non_ios_rules_and_metadata)
      : filename_(filename),
        non_ios_rules_and_metadata_(std::move(non_ios_rules_and_metadata)) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  }

  ~NonIosRulesAndMetadataWriter() {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  }

  NonIosRulesAndMetadataWriter(const NonIosRulesAndMetadataWriter&) = delete;
  NonIosRulesAndMetadataWriter& operator=(const NonIosRulesAndMetadataWriter&) =
      delete;

  std::optional<std::string> UpdateCategories(
      BlockingCategory category,
      std::optional<base::DictValue> non_ios_rules_and_metadata_for_category) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (!non_ios_rules_and_metadata_for_category) {
      non_ios_rules_and_metadata_.Remove(
          ios_rule_utils::kCategoryDict[category]);
    } else {
      non_ios_rules_and_metadata_.Set(
          ios_rule_utils::kCategoryDict[category],
          std::move(*non_ios_rules_and_metadata_for_category));
    }

    std::string json;
    // We use this instead of JSONFileValueSerializer, because we want to assert
    // that the actual serialization always succeed (Which it should, since we
    // control its content).
    CHECK(JSONStringValueSerializer(&json).Serialize(
        non_ios_rules_and_metadata_));
    if (!base::WriteFile(filename_, json))
      return std::nullopt;
    return CalculateBufferChecksum(json);
  }

 private:
  base::FilePath filename_;
  base::DictValue non_ios_rules_and_metadata_;

  SEQUENCE_CHECKER(sequence_checker_);
};

OrganizedRulesManager::OrganizedRulesManager(
    RuleManagerImpl* rule_manager,
    std::unique_ptr<AdBlockerContentRuleListProvider>
        content_rule_list_provider,
    ContentInjectionHandler* content_injection_handler,
    base::FilePath browser_state_path,
    std::optional<std::string> organized_rules_checksum,
    OrganizedRulesChangedCallback organized_rules_changed_callback,
    base::RepeatingClosure on_start_applying_rules,
    base::RepeatingClosure on_done_applying_rules,
    scoped_refptr<base::SequencedTaskRunner> file_task_runner)
    : rule_manager_(rule_manager),
      rules_list_folder_(browser_state_path.Append(GetAdBlockerFolderName())),
      content_rule_list_provider_(std::move(content_rule_list_provider)),
      content_injection_handler_(content_injection_handler),
      is_loaded_(false),
      organized_rules_checksum_(std::move(organized_rules_checksum)),
      organized_rules_changed_callback_(organized_rules_changed_callback),
      on_start_applying_rules_(on_start_applying_rules),
      on_done_applying_rules_(on_done_applying_rules),
      file_task_runner_(file_task_runner) {
  if (!organized_rules_checksum_) {
    // We want OnOrganizedRulesLoaded to execute after all loading has been
    // done, to avoid slowing things down.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&OrganizedRulesManager::OnOrganizedRulesLoaded,
                       weak_factory_.GetWeakPtr(), nullptr));
  } else {
    file_task_runner_->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&GetJsonFromFile,
                       rules_list_folder_.Append(kOrganizedRulesFileName),
                       *organized_rules_checksum_, std::nullopt),
        base::BindOnce(&OrganizedRulesManager::OnOrganizedRulesLoaded,
                       weak_factory_.GetWeakPtr()));
  }
}

OrganizedRulesManager::~OrganizedRulesManager() {
  rule_manager_->RemoveObserver(this);
}

void OrganizedRulesManager::SetIncognitoBrowserState(
    web::BrowserState* browser_state) {
  content_rule_list_provider_->SetIncognitoBrowserState(browser_state);
}

void OrganizedRulesManager::OnRuleSourceUpdated(const RuleSource& rule_source) {
  if (IsDisabledSource(rule_source)) {
    // For the purpose of the index, a rule source that's fully disabled is the
    // same as a removed one.
    OnRuleSourceRemoved(rule_source.GetId());

    return;
  }

  if (rule_source.IsFetching())
    return;

  HandleRuleSourceChange(rule_manager_->rule_sources().at(rule_source.GetId()));
}

void OrganizedRulesManager::OnRuleSourceRemoved(uint32_t source_id) {
  auto rule_source_properties = rule_sources_properties_.find(source_id);
  if (rule_source_properties == rule_sources_properties_.end()) {
    return;
  }

  modified_categories_.PutAll(
      rule_source_properties->second.last_seen_categories);
  rule_sources_properties_.erase(rule_source_properties);

  ReorganizeRules();
}

void OrganizedRulesManager::HandleRuleSourceChange(
    const RuleSourceImpl& rule_source) {
  if (!rule_source.checksum()) {
    // If the source was added, it had a checksum before, and it's not expected
    // that it would lose it without being explicitly removed.
    CHECK(!rule_sources_properties_.contains(rule_source.GetId()));
    return;
  }

  CHECK(rule_source.checksum() && !IsDisabledSource(rule_source));
  RuleSourceProperties& properties =
      rule_sources_properties_.try_emplace(rule_source.GetId()).first->second;
  bool should_read = properties.last_seen_checksum != *rule_source.checksum();

  // This is essentially an XOR, defined by the relation (!x && y) || (x && !y)
  BlockingCategories modified_categories =
      base::Union(base::Difference(properties.last_seen_categories,
                                   rule_source.GetEnabledForCategories()),
                  base::Difference(rule_source.GetEnabledForCategories(),
                                   properties.last_seen_categories));

  properties.last_seen_checksum = *rule_source.checksum();
  properties.last_seen_categories = rule_source.GetEnabledForCategories();

  if (!should_read && modified_categories.empty()) {
    return;
  }

  modified_categories_.PutAll(modified_categories);

  if (!should_read) {
    ReorganizeRules();
    return;
  }

  properties.on_read_callback.Reset(base::BindOnce(
      &OrganizedRulesManager::OnRulesRead, weak_factory_.GetWeakPtr(),
      rule_source.GetId(), *rule_source.checksum()));

  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&GetJsonFromFile,
                     rules_list_folder_.AppendASCII(
                         base::NumberToString(rule_source.GetId())),
                     *rule_source.checksum(),
                     GetIntermediateRepresentationVersionNumber()),
      properties.on_read_callback.callback());
}

void OrganizedRulesManager::OnGlobalBlockingCategoryChanged(
    CategoryGroup group,
    SelectedCategory category) {
  UpdateBlockingCategoriesOverrideRule();
}

void OrganizedRulesManager::OnBlockingCategoryOverrideChanged(
    CategoryGroup group,
    const std::optional<std::string_view> domain,
    std::optional<SelectedCategory> category) {
  UpdateBlockingCategoriesOverrideRule();
}

void OrganizedRulesManager::OnDocumentBlockingCategoriesChanged(
    BlockingCategories categories) {
  UpdateDocumentBlockingOverrideRule();
}

void OrganizedRulesManager::OnDocumentBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    std::optional<RuleManager::DocumentBlockingOverrideType> do_override) {
  UpdateDocumentBlockingOverrideRule();
}

void OrganizedRulesManager::OnFirstPartyBlockingCategoriesChanged(
    BlockingCategories categories) {
  UpdateFirstPartyBlockingOverrideRule();
}

void OrganizedRulesManager::OnFirstPartyBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    bool do_override) {
  UpdateFirstPartyBlockingOverrideRule();
}

void OrganizedRulesManager::OnRulesRead(
    uint32_t source_id,
    const std::string& checksum,
    std::unique_ptr<base::Value> compiled_rules) {
  // This callback would not have run if the properties had been removed
  RuleSourceProperties& rule_source_properties =
      rule_sources_properties_.at(source_id);

  // This callback should have been cancelled otherwise
  CHECK(rule_source_properties.last_seen_checksum == checksum);

  if (!compiled_rules) {
    // Stop tracking it until it's been recompiled.
    rule_sources_properties_.erase(source_id);
    rule_manager_->OnCompiledRulesReadFailed(source_id);
    // Don't ask to reorganize just yet. We expect to retry soon anyway.
    return;
  }

  rule_source_properties.compiled_rules = base::MakeRefCounted<CompiledRules>(
      std::move(*compiled_rules), std::move(checksum));

  if (is_loaded_) {
    // If we are still loading, don't mark categories as dirty. Reads that are
    // triggered wile we are reading will be queued after the call to
    // `OnAllRulesLoaded` which does enable the is_loaded flag, so those will
    // cause reorganization.
    modified_categories_.PutAll(rule_source_properties.last_seen_categories);
  }

  ReorganizeRules();
}

void OrganizedRulesManager::UpdateBlockingCategoriesOverrideRule() {
  SelectedCategories global_blocking_categories =
      rule_manager_->GetGlobalBlockingCategories();

  BlockingCategories enabled_categories =
      ToBlockingCategories(global_blocking_categories);
  modified_categories_.PutAll(base::Union(
      base::Difference(last_enabled_categories_, enabled_categories),
      base::Difference(enabled_categories, last_enabled_categories_)));
  last_enabled_categories_ = enabled_categories;

  BlockingCategoryArray<absl::flat_hash_set<std::string>>
      blocking_category_exceptions;

  for (CategoryGroup group : CategoryGroups::All()) {
    for (const auto& [domain, selected_category] :
         rule_manager_->GetAllBlockingCategoryOverrides(group)) {
      if (selected_category == global_blocking_categories[group]) {
        continue;
      }

      if (global_blocking_categories[group].blocking_category) {
        blocking_category_exceptions[*global_blocking_categories[group]
                                          .blocking_category]
            .insert(domain);
      }

      if (selected_category.blocking_category) {
        blocking_category_exceptions[*selected_category.blocking_category]
            .insert(domain);
      }
    }
  }

  for (const auto [category, exceptions] : blocking_category_exceptions) {
    base::Value new_override_rule;
    if (!exceptions.empty()) {
      new_override_rule = CompileOverrideRule(
          &exceptions, enabled_categories.Has(category)
                           ? OverrideRuleType::kExcludeCategory
                           : OverrideRuleType::kIncludeCategory);
    }

    if (new_override_rule != category_override_rules_[category]) {
      modified_categories_.Put(category);
      category_override_rules_[category] = std::move(new_override_rule);
    }
  }

  ReorganizeRules();
}

void OrganizedRulesManager::UpdateDocumentBlockingOverrideRule() {
  for (BlockingCategory category : BlockingCategories::All()) {
    base::Value new_override_rule;
    if (rule_manager_->GetDocumentBlockingCategories().Has(category)) {
      const RuleManager::OverridesSet& overrides =
          rule_manager_->GetAllDocumentBlockingOverrides();
      if (!overrides.empty()) {
        new_override_rule = CompileOverrideRule(
            &overrides, OverrideRuleType::kDocumentBlocking);
      }
    } else {
      new_override_rule =
          CompileOverrideRule(nullptr, OverrideRuleType::kDocumentBlocking);
    }

    if (new_override_rule != document_blocking_override_rules_[category]) {
      modified_categories_.Put(category);
      document_blocking_override_rules_[category] =
          std::move(new_override_rule);
    }
  }

  ReorganizeRules();
}

void OrganizedRulesManager::UpdateFirstPartyBlockingOverrideRule() {
  for (BlockingCategory category : BlockingCategories::All()) {
    base::Value new_override_rule;
    if (rule_manager_->GetFirstPartyBlockingCategories().Has(category)) {
      const RuleManager::OverridesSet& overrides =
          rule_manager_->GetAllFirstPartyBlockingOverrides();
      if (!overrides.empty()) {
        new_override_rule = CompileOverrideRule(
            &overrides, OverrideRuleType::kFirstPartyBlocking);
      }
    } else {
      new_override_rule =
          CompileOverrideRule(nullptr, OverrideRuleType::kFirstPartyBlocking);
    }

    if (new_override_rule != first_party_blocking_override_rules_[category]) {
      modified_categories_.Put(category);
      first_party_blocking_override_rules_[category] =
          std::move(new_override_rule);
    }
  }

  ReorganizeRules();
}

bool OrganizedRulesManager::HasReadsInProgress() {
  if (!is_loaded_) {
    return true;
  }
  for (const auto& [rule_source_id, rule_source_properties] :
       rule_sources_properties_) {
    if (!rule_source_properties.on_read_callback.IsCancelled()) {
      return true;
    }
  }
  return false;
}

void OrganizedRulesManager::ReorganizeRules() {
  if (HasReadsInProgress()) {
    // We have some rule sources still being read, so bail out for now. A
    // rebuild will be tried again whenever a source finishes reading.
    return;
  }

  BlockingCategories to_reorganize = modified_categories_;
  for (BlockingCategory category : to_reorganize) {
    std::map<uint32_t, scoped_refptr<CompiledRules>> compiled_rules;

    if (is_reorgnanizing_.Has(category)) {
      // Avoid queing a reorganizing on the task runner while we wait for the
      // previous one. Modified categories will be looked up to check if a new
      // reorganizing is needed once the current one completes, This avoids a
      // situation where multiple state changes in quick succession each queue a
      // reorganizing on the task runner, causing them to accumulate.
      return;
    }
    modified_categories_.Remove(category);

    for (const auto& [id, properties] : rule_sources_properties_) {
      if (properties.last_seen_categories.Has(category)) {
        compiled_rules[id] = properties.compiled_rules;
      }
    }

    if (compiled_rules.empty() ||
        (!ToBlockingCategories(rule_manager_->GetGlobalBlockingCategories())
              .Has(category) &&
         category_override_rules_[category].is_none())) {
      Disable(category);
      continue;
    }

    is_reorgnanizing_.Put(category);
    on_start_applying_rules_.Run();

    file_task_runner_->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&OrganizeRules, compiled_rules,
                       category == BlockingCategory::kInternal,
                       category_override_rules_[category].Clone(),
                       document_blocking_override_rules_[category].Clone(),
                       first_party_blocking_override_rules_[category].Clone()),
        base::BindOnce(&OrganizedRulesManager::OnOrganizedRulesReady,
                       weak_factory_.GetWeakPtr(), category));
  }
}

void OrganizedRulesManager::OnOrganizedRulesLoaded(
    std::unique_ptr<base::Value> non_ios_rules_and_metadata) {
  rule_manager_->AddObserver(this);
  UpdateBlockingCategoriesOverrideRule();
  UpdateDocumentBlockingOverrideRule();
  UpdateFirstPartyBlockingOverrideRule();

  for (const auto& [rule_source_id, rule_source] :
       rule_manager_->rule_sources()) {
    if (!IsDisabledSource(rule_source)) {
      HandleRuleSourceChange(rule_source);
    }
  }

  if (!non_ios_rules_and_metadata || !non_ios_rules_and_metadata->is_dict()) {
    non_ios_rules_and_metadata_writer_ =
        base::SequenceBound<NonIosRulesAndMetadataWriter>(
            file_task_runner_,
            rules_list_folder_.Append(kOrganizedRulesFileName),
            base::DictValue());
    modified_categories_ = BlockingCategories::All();
    organized_rules_checksum_.reset();
    OnAllRulesLoaded();
    return;
  }

  // Disregard any category marked as modified by the initial rule source
  // handling. We'll know if they're really modified when checking with the last
  // saved state
  modified_categories_.Clear();

  non_ios_rules_and_metadata_writer_ =
      base::SequenceBound<NonIosRulesAndMetadataWriter>(
          file_task_runner_, rules_list_folder_.Append(kOrganizedRulesFileName),
          non_ios_rules_and_metadata->GetDict().Clone());

  for (BlockingCategory category : BlockingCategories::All()) {
    base::DictValue* non_ios_rules_and_metadata_for_category =
        non_ios_rules_and_metadata->GetDict().FindDict(
            ios_rule_utils::kCategoryDict[category]);
    if (!CheckOrganizedRules(category,
                             non_ios_rules_and_metadata_for_category)) {
      modified_categories_.Put(category);
      continue;
    }
    if (!non_ios_rules_and_metadata_for_category) {
      continue;
    }
    base::DictValue* scriptlet_rules =
        non_ios_rules_and_metadata_for_category->FindDict(
            ios_rule_utils::kScriptletRules);
    if (scriptlet_rules)
      content_injection_handler_->SetScriptletInjectionRules(
          category, std::move(*scriptlet_rules));

    content_rule_list_provider_->ApplyLoadedRules(category);
    base::ListValue* partner_list_allowed_documents =
        std::move(non_ios_rules_and_metadata_for_category->FindList(
            ios_rule_utils::kPartnerListAllowedDocuments));
    CHECK(partner_list_allowed_documents);
    partner_list_allowed_documents_[category] =
        std::move(*partner_list_allowed_documents);
  }

  // Queue firing OnAllRulesLoaded after all the loads queued in
  // HandleRuleSourceChange. This ensures that OnAllRulesLoaded is queued after
  // all of the OnRulesRead callbacks.
  file_task_runner_->PostTaskAndReply(
      FROM_HERE, base::DoNothing(),
      base::BindOnce(&OrganizedRulesManager::OnAllRulesLoaded,
                     weak_factory_.GetWeakPtr()));
}

bool OrganizedRulesManager::CheckOrganizedRules(
    BlockingCategory category,
    base::DictValue* non_ios_rules_and_metadata_for_category) {
  bool is_disabled_category = true;
  for (const auto& [id, properties] : rule_sources_properties_) {
    if (properties.last_seen_categories.Has(category)) {
      is_disabled_category = false;
      break;
    }
  }
  is_disabled_category =
      is_disabled_category ||
      (!ToBlockingCategories(rule_manager_->GetGlobalBlockingCategories())
            .Has(category) &&
       category_override_rules_[category].is_none());

  if (!non_ios_rules_and_metadata_for_category) {
    return is_disabled_category;
  }

  std::optional<int> version = non_ios_rules_and_metadata_for_category->FindInt(
      ios_rule_utils::kVersion);
  if (version.value_or(0) != GetOrganizedRulesVersionNumber()) {
    return false;
  }

  base::DictValue* metadata = non_ios_rules_and_metadata_for_category->FindDict(
      ios_rule_utils::kMetadata);
  if (!metadata) {
    return false;
  }

  base::DictValue* list_checksums =
      metadata->FindDict(ios_rule_utils::kListChecksums);

  if (!list_checksums) {
    return false;
  }

  size_t valid_count = 0;
  for (const auto& [source_id, properties] : rule_sources_properties_) {
    if (!properties.last_seen_categories.Has(category)) {
      continue;
    }
    std::string string_id = base::NumberToString(source_id);
    auto* compiled_checksum = list_checksums->Find(string_id);
    if (!compiled_checksum ||
        compiled_checksum->GetString() != properties.last_seen_checksum) {
      return false;
    }
    ++valid_count;
  }

  if (list_checksums->size() != valid_count) {
    return false;
  }

  // Cached lists must match the current blocking settings and exceptions.
  const auto matches_metadata = [metadata](const base::Value& override_rule,
                                           std::string_view checksum_key) {
    const base::Value* checksum = metadata->Find(checksum_key);
    if (override_rule.is_none()) {
      return !checksum;
    }
    if (!checksum || !checksum->is_string()) {
      return false;
    }
    CHECK(override_rule.is_dict());
    std::string serialized_rule;
    CHECK(JSONStringValueSerializer(&serialized_rule).Serialize(override_rule));
    return checksum->GetString() == CalculateBufferChecksum(serialized_rule);
  };
  return matches_metadata(category_override_rules_[category],
                          ios_rule_utils::kCategoryOverrides) &&
         matches_metadata(document_blocking_override_rules_[category],
                          ios_rule_utils::kDocumentBlockingOverrides) &&
         matches_metadata(first_party_blocking_override_rules_[category],
                          ios_rule_utils::kFirstPartyBlockingOverrides);
}

void OrganizedRulesManager::OnAllRulesLoaded() {
  is_loaded_ = true;
  // Start reorganizing for any category that was found to be modified;
  ReorganizeRules();
}

void OrganizedRulesManager::Disable(BlockingCategory category) {
  build_result_[category] = RuleService::RulesOrganizerResult::kSuccess;
  organized_rules_changed_callback_.Run(category, *build_result_[category]);

  content_rule_list_provider_->InstallContentRuleLists(category,
                                                       base::ListValue());
  partner_list_allowed_documents_[category].clear();
  content_injection_handler_->SetScriptletInjectionRules(category,
                                                         std::nullopt);

  non_ios_rules_and_metadata_writer_
      .AsyncCall(&NonIosRulesAndMetadataWriter::UpdateCategories)
      .WithArgs(category, std::nullopt)
      .Then(base::BindOnce(&OrganizedRulesManager::OnOrganizedRulesWritten,
                           weak_factory_.GetWeakPtr(), category));
}

void OrganizedRulesManager::OnOrganizedRulesReady(
    BlockingCategory category,
    std::optional<base::DictValue> rules) {
  is_reorgnanizing_.Remove(category);
  if (modified_categories_.Has(category)) {
    ReorganizeRules();
    return;
  }

  build_result_[category] =
      rules ? RuleService::RulesOrganizerResult::kSuccess
            : RuleService::RulesOrganizerResult::kTooManyAllowRules;

  if (build_result_[category] != RuleService::RulesOrganizerResult::kSuccess) {
    organized_rules_changed_callback_.Run(category, *build_result_[category]);
    on_done_applying_rules_.Run();
    return;
  }

  base::ListValue* ios_content_blocker_rules_rules =
      rules->FindList(ios_rule_utils::kIosContentBlockerRules);
  CHECK(ios_content_blocker_rules_rules);
  content_rule_list_provider_->InstallContentRuleLists(
      category, *ios_content_blocker_rules_rules);

  base::DictValue* non_ios_rules_and_metadata =
      rules->FindDict(ios_rule_utils::kNonIosRulesAndMetadata);
  CHECK(non_ios_rules_and_metadata);

  base::DictValue* scriptlet_rules =
      non_ios_rules_and_metadata->FindDict(ios_rule_utils::kScriptletRules);
  CHECK(scriptlet_rules);
  content_injection_handler_->SetScriptletInjectionRules(
      category, scriptlet_rules->Clone());

  base::ListValue* partner_list_allowed_documents =
      non_ios_rules_and_metadata->FindList(
          ios_rule_utils::kPartnerListAllowedDocuments);
  CHECK(partner_list_allowed_documents);
  partner_list_allowed_documents_[category] =
      partner_list_allowed_documents->Clone();

  organized_rules_changed_callback_.Run(category, *build_result_[category]);

  non_ios_rules_and_metadata_writer_
      .AsyncCall(&NonIosRulesAndMetadataWriter::UpdateCategories)
      .WithArgs(category, std::move(*non_ios_rules_and_metadata))
      .Then(base::BindOnce(&OrganizedRulesManager::OnOrganizedRulesWritten,
                           weak_factory_.GetWeakPtr(), category));
}

void OrganizedRulesManager::OnOrganizedRulesWritten(
    BlockingCategory category,
    std::optional<std::string> checksum) {
  if (checksum) {
    // If write failed, we keep operating as if it succeeded and hope the next
    // attempt succeeds. Otherwise, the next reload will trigger a rebuild
    // anyway.
    organized_rules_checksum_ = checksum;
  }
}

bool OrganizedRulesManager::IsApplyingRules() const {
  if (!is_reorgnanizing_.empty()) {
    return true;
  }
  for (BlockingCategory category : BlockingCategories::All()) {
    if (content_rule_list_provider_->IsApplyingRules(category)) {
      return true;
    }
  }
  return false;
}
}  // namespace adblock_filter
