// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/adblock_rule_service_storage.h"

#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/files/file_util.h"
#include "base/json/json_file_value_serializer.h"
#include "base/json/json_string_value_serializer.h"
#include "base/json/values_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/ad_blocker/core/adblock_rule_service_storage_delegate.h"
#include "components/ad_blocker/core/types.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"

namespace adblock_filter {

namespace {
constexpr std::string_view kBlockingCategoriesDetails =
    "blocking-categories-details";
constexpr std::string_view kBlockingCategory = "blocking-category";
constexpr std::string_view kBlockingCategoryName = "name";
constexpr std::string_view kBlockingCategoryDescription = "description";
constexpr std::string_view kRuleSourcesKey = "rule-sources";
constexpr std::string_view kGlobalBlockingCategoryKey =
    "global-blocking-category";
constexpr std::string_view kBlockingCategoriesOverridesKey =
    "blocking-categories-overrides";
constexpr std::string_view kDocumentBlockingCategoriesKey =
    "document-blocking-categories";
constexpr std::string_view kDocumentBlockingOverridesKey =
    "document-blocking-overrides";
constexpr std::string_view kFirstPartyBlockingCategoriesKey =
    "first-party-blocking-categories";
constexpr std::string_view kFirstPartyBlockingOverridesKey =
    "first-party-blocking-overrides";
constexpr std::string_view kCategoryGroupSecurity = "security";
constexpr std::string_view kCategoryGroupInternal = "internal";
constexpr std::string_view kCategoryGroupAdBlocking = "ad-blocking";
constexpr std::string_view kBlockingCategorySecurity = "security";
constexpr std::string_view kBlockingCategoryInternal = "internal";
constexpr std::string_view kBlockingCategoryAdBLocking1 = "ad-blocking-1";
constexpr std::string_view kBlockingCategoryAdBLocking2 = "ad-blocking-2";
constexpr std::string_view kBlockingCategoryAdBLocking3 = "ad-blocking-3";
constexpr std::string_view kBlockingCategoryAdBLocking4 = "ad-blocking-4";
constexpr std::string_view kBlockingCategoryAdBLocking5 = "ad-blocking-5";
constexpr std::string_view kBlockingCategoryAdBLocking6 = "ad-blocking-6";
constexpr std::string_view kBlockingCategoryAdBLocking7 = "ad-blocking-7";
constexpr std::string_view kBlockingCategoryAdBLocking8 = "ad-blocking-8";
constexpr std::string_view kBlockingCategoryAdBLocking9 = "ad-blocking-9";
constexpr std::string_view kBlockingCategoryAdBLocking10 = "ad-blocking-10";
constexpr std::string_view kBlockingCategoryAdBLocking11 = "ad-blocking-11";
constexpr std::string_view kBlockingCategoryAdBLocking12 = "ad-blocking-12";
constexpr std::string_view kBlockingCategoryAdBLocking13 = "ad-blocking-13";
constexpr std::string_view kIndexChecksum = "index-checksum";

constexpr std::string_view kSourceUrlKey = "source-url";
constexpr std::string_view kSourceFileKey = "source-file";
constexpr std::string_view kEnabledForCategories = "enabled-for-categories";
constexpr std::string_view kPurposeKey = "purpose";

constexpr std::string_view kRulesListChecksumKey = "rules-list-checksum";
constexpr std::string_view kLastUpdateKey = "last-upate";
constexpr std::string_view kNextFetchKey = "next-fetch";

constexpr std::string_view kAllowAbpSnippets = "allow-abp-snippets";
constexpr std::string_view kNakedHostnameIsPureHost =
    "naked-hostname-is-pure-host";
constexpr std::string_view kUseWholeDocumentAllow = "use-whole-document-allow";
constexpr std::string_view kAllowAttributionTrackerRules =
    "allow-attribution-tracker-rules";
constexpr std::string_view kPureHostIsDocumentBlock =
    "pure-host-is-document-block";

constexpr std::string_view kLastReadResultKey = "last-read-result";
constexpr std::string_view kLastDownloadResultKey = "last-download-result";
constexpr std::string_view kParsedMetadata = "parsed-metadata";
constexpr std::string_view kValidRulesCountKey = "valid-rules-count";
constexpr std::string_view kUnsupportedRulesCountKey =
    "unsupported-rules-count";
constexpr std::string_view kInvalidRulesCountKey = "invalid-rules-count";
constexpr std::string_view kTitleKey = "title";
constexpr std::string_view kHomePageKey = "homepage";
constexpr std::string_view kLicenseKey = "license";
constexpr std::string_view kVersionKey = "version";
constexpr std::string_view kExpiresKey = "expires";

/* Obsolete strings, used by previous storage formats. Still kept around to
 * support loading*/
// Deprecated keys as of 2026-09
constexpr std::string_view kTrackingRulesKey = "tracking-rules";
constexpr std::string_view kAdBlockingRulesKey = "ad-blocking-rules";
constexpr std::string_view kExceptionsTypeKey = "exceptions-type";
constexpr std::string_view kProcessListKey = "process_list";
constexpr std::string_view kExemptListKey = "exempt_list";

constexpr std::string_view kKnownSourcesKey = "known-sources";

// Deprecated key as of 2026-01
constexpr std::string_view kLastFetchResultKey = "last-fetch-result";

constexpr std::string_view kPresetIdKey = "preset-id";

constexpr int kCurrentStorageVersion = 14;

constexpr base::FilePath::StringViewType kSourcesFileName =
    FILE_PATH_LITERAL("AdBlockState");

// Extension used for backup files (copy of main file created during startup).
constexpr base::FilePath::StringViewType kBackupExtension =
    FILE_PATH_LITERAL("bak");

// How often we save.
constexpr base::TimeDelta kSaveDelay = base::Seconds(2);

static constexpr auto kStringToBlockingCategory =
    base::MakeFixedFlatMap<std::string_view, BlockingCategory>({
        {kBlockingCategorySecurity, BlockingCategory::kSecurity},
        {kBlockingCategoryInternal, BlockingCategory::kInternal},
        {kBlockingCategoryAdBLocking1, BlockingCategory::kAdBlocking1},
        {kBlockingCategoryAdBLocking2, BlockingCategory::kAdBlocking2},
        {kBlockingCategoryAdBLocking3, BlockingCategory::kAdBlocking3},
        {kBlockingCategoryAdBLocking4, BlockingCategory::kAdBlocking4},
        {kBlockingCategoryAdBLocking5, BlockingCategory::kAdBlocking5},
        {kBlockingCategoryAdBLocking6, BlockingCategory::kAdBlocking6},
        {kBlockingCategoryAdBLocking7, BlockingCategory::kAdBlocking7},
        {kBlockingCategoryAdBLocking8, BlockingCategory::kAdBlocking8},
        {kBlockingCategoryAdBLocking9, BlockingCategory::kAdBlocking9},
        {kBlockingCategoryAdBLocking10, BlockingCategory::kAdBlocking10},
        {kBlockingCategoryAdBLocking11, BlockingCategory::kAdBlocking11},
        {kBlockingCategoryAdBLocking12, BlockingCategory::kAdBlocking12},
        {kBlockingCategoryAdBLocking13, BlockingCategory::kAdBlocking13},
    });

std::string_view SerializeCategoryGroupName(CategoryGroup group) {
  switch (group) {
    case CategoryGroup::kSecurity:
      return kCategoryGroupSecurity;
    case CategoryGroup::kInternal:
      return kCategoryGroupInternal;
    case CategoryGroup::kAdBlocking:
      return kCategoryGroupAdBlocking;
  }
}

void BackupCallback(const base::FilePath& path) {
  base::FilePath backup_path = path.ReplaceExtension(kBackupExtension);
  base::CopyFile(path, backup_path);
}

std::optional<RuleSourceImpl::ValidatedLocation> LoadRuleSourceLocation(
    base::DictValue& source_dict,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  const std::string* source_url_string = source_dict.FindString(kSourceUrlKey);
  const std::string* source_file = source_dict.FindString(kSourceFileKey);

  std::optional<RuleSource::Location> location;
  if (source_url_string) {
    location = RuleSource::Location(GURL(*source_url_string));
  } else if (source_file) {
    location = RuleSource::Location(convert_path_from_storage(
        base::FilePath::FromUTF8Unsafe(*source_file)));
  }

  if (!location) {
    return std::nullopt;
  }

  return RuleSourceImpl::ValidatedLocation::Create(*location);
}

std::optional<RuleManagerImpl::LoadedRuleSource> LoadRuleSourceCore(
    base::DictValue& source_dict,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  std::optional<RuleSourceImpl::ValidatedLocation> location =
      LoadRuleSourceLocation(source_dict, convert_path_from_storage);

  if (!location) {
    return std::nullopt;
  }

  RuleParser::RuleSourceSettingsImpl settings;

  settings.public_settings.allow_abp_snippets =
      source_dict.FindBool(kAllowAbpSnippets).value_or(false);
  settings.public_settings.naked_hostname_is_pure_host =
      source_dict.FindBool(kNakedHostnameIsPureHost).value_or(true);
  settings.public_settings.use_whole_document_allow =
      source_dict.FindBool(kUseWholeDocumentAllow).value_or(true);
  settings.allow_attribution_tracker_rules =
      source_dict.FindBool(kAllowAttributionTrackerRules).value_or(false);
  settings.public_settings.pure_host_is_document_block =
      source_dict.FindBool(kPureHostIsDocumentBlock).value_or(true);

  return RuleManagerImpl::LoadedRuleSource{
      .params = {.location = std::move(*location),
                 .settings = std::move(settings)}};
}

std::optional<ParsedMetadata> LoadParsedMetadata(
    base::DictValue& parsed_metadata_dict,
    bool may_be_empty) {
  ParsedMetadata parsed_metadata;

  std::optional<int> valid_rules_count =
      parsed_metadata_dict.FindInt(kValidRulesCountKey);
  if (valid_rules_count)
    parsed_metadata.valid_rules = *valid_rules_count;

  std::optional<int> unsupported_rules_count =
      parsed_metadata_dict.FindInt(kUnsupportedRulesCountKey);
  if (unsupported_rules_count)
    parsed_metadata.unsupported_rules = *unsupported_rules_count;

  std::optional<int> invalid_rules_count =
      parsed_metadata_dict.FindInt(kInvalidRulesCountKey);
  if (invalid_rules_count)
    parsed_metadata.invalid_rules = *invalid_rules_count;

  auto to_gurl = [](const std::string& s) -> std::optional<GURL> {
    GURL url(s);
    if (url.is_valid()) {
      return url;
    }

    return std::nullopt;
  };

  const std::string* homepage = parsed_metadata_dict.FindString(kHomePageKey);
  if (homepage)
    parsed_metadata.homepage = to_gurl(*homepage);

  const std::string* license = parsed_metadata_dict.FindString(kLicenseKey);
  if (license)
    parsed_metadata.license = to_gurl(*license);

  std::optional<int64_t> version =
      base::ValueToInt64(parsed_metadata_dict.Find(kVersionKey));
  parsed_metadata.version = version;

  std::optional<base::TimeDelta> expires =
      base::ValueToTimeDelta(parsed_metadata_dict.Find(kExpiresKey));
  parsed_metadata.expires = expires;

  if (may_be_empty && parsed_metadata == ParsedMetadata()) {
    return std::nullopt;
  }

  return parsed_metadata;
}

std::optional<RuleManagerImpl::LoadedRuleSource> LoadRuleSource(
    bool old_source,
    base::DictValue& source_dict,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  std::optional<RuleManagerImpl::LoadedRuleSource> rule_source =
      LoadRuleSourceCore(source_dict, convert_path_from_storage);

  if (!rule_source) {
    return std::nullopt;
  }

  std::string* rules_list_checksum =
      source_dict.FindString(kRulesListChecksumKey);
  if (rules_list_checksum && !rules_list_checksum->empty())
    rule_source->params.rules_list_checksum = std::move(*rules_list_checksum);

  std::optional<base::Time> last_update_time =
      base::ValueToTime(source_dict.Find(kLastUpdateKey));
  if (last_update_time && last_update_time != base::Time()) {
    rule_source->params.last_update_time = last_update_time.value();
  }

  std::optional<base::Time> next_fetch_time =
      base::ValueToTime(source_dict.Find(kNextFetchKey));
  if (next_fetch_time) {
    rule_source->params.next_fetch_time = next_fetch_time.value();
  }

  {
    // Migrate kLastFetchResultKey if it exists.
    std::optional<int> last_fetch_result =
        source_dict.FindInt(kLastFetchResultKey);

    if (last_fetch_result) {
      enum FetchResult {
        kSuccess = 0,
        kDownloadFailed,
        kFileNotFound,
        kFileReadError,
        kFileUnsupported,
        kFailedSavingParsedRules,
        // Skipping Unknown case, as it is equivalent to not set either of the
        // new states.

        kFirst = kSuccess,
        kLast = kFailedSavingParsedRules
      };
      switch (*last_fetch_result) {
        case kSuccess:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kSuccess;
          rule_source->params.last_read_result =
              RuleSource::ReadResult::kSuccess;
          break;

        case kDownloadFailed:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kDownloadFailed;
          break;

        case kFileNotFound:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kSuccess;
          rule_source->params.last_read_result =
              RuleSource::ReadResult::kFileNotFound;
          break;

        case kFileReadError:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kSuccess;
          rule_source->params.last_read_result =
              RuleSource::ReadResult::kFileReadError;
          break;
        case kFileUnsupported:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kSuccess;
          rule_source->params.last_read_result =
              RuleSource::ReadResult::kFileUnsupported;
          break;
        case kFailedSavingParsedRules:
          rule_source->params.last_download_result =
              RuleSource::DownloadResult::kSuccess;
          rule_source->params.last_read_result =
              RuleSource::ReadResult::kFailedSavingParsedRules;
          break;
      }
    }
  }

  std::optional<int> last_download_result =
      source_dict.FindInt(kLastDownloadResultKey);
  if (last_download_result >=
          std::to_underlying(RuleSource::DownloadResult::kFirst) &&
      last_download_result <=
          std::to_underlying(RuleSource::DownloadResult::kLast))
    rule_source->params.last_download_result =
        RuleSource::DownloadResult(last_download_result.value());

  std::optional<int> last_read_result = source_dict.FindInt(kLastReadResultKey);
  if (last_read_result >= std::to_underlying(RuleSource::ReadResult::kFirst) &&
      last_read_result <= std::to_underlying(RuleSource::ReadResult::kLast))
    rule_source->params.last_read_result =
        RuleSource::ReadResult(last_read_result.value());

  std::string* title = source_dict.FindString(kTitleKey);
  if (title && !title->empty())
    rule_source->params.parsed_title = std::move(*title);

  base::DictValue* metadata = source_dict.FindDict(kParsedMetadata);
  if (metadata) {
    rule_source->params.parsed_metadata = LoadParsedMetadata(*metadata, false);
  } else if (old_source) {
    rule_source->params.parsed_metadata = LoadParsedMetadata(source_dict, true);
  }

  return rule_source;
}

void LoadOldSourcesList(
    BlockingCategories categories,
    base::ListValue& sources_list,
    RuleManagerImpl::LoadedRuleSources& rule_sources,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  for (auto& source_value : sources_list) {
    if (!source_value.is_dict())
      continue;

    std::optional<RuleManagerImpl::LoadedRuleSource> rule_source =
        LoadRuleSource(true, source_value.GetDict(), convert_path_from_storage);

    if (!rule_source) {
      continue;
    }

    // A source with an identical location was already found. We have to pick
    // one of them. It could be a known source or a loaded source from a
    // different category, but there is no easy test to distinguish them
    // reliably. Since we need to replace known sources and it doesn't matter
    // which we pick otherwise, we just always overwrite.
    auto existing_source = rule_sources.find(rule_source->params.location.id());
    if (existing_source != rule_sources.end()) {
      if (existing_source->second.preset_id) {
        rule_source->preset_id = existing_source->second.preset_id;
      }
      rule_source->params.enabled_for_categories =
          existing_source->second.params.enabled_for_categories;
    }
    rule_source->params.enabled_for_categories.PutAll(categories);

    rule_sources.insert_or_assign(rule_source->params.location.id(),
                                  std::move(*rule_source));
  }
}

void LoadOldKnownSources(
    base::ListValue& sources_list,
    RuleManagerImpl::LoadedRuleSources& rule_sources,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  for (auto& source_value : sources_list) {
    if (!source_value.is_dict())
      continue;

    auto& source_dict = source_value.GetDict();

    std::optional<RuleManagerImpl::LoadedRuleSource> rule_source =
        LoadRuleSourceCore(source_dict, convert_path_from_storage);

    if (!rule_source) {
      continue;
    }

    std::string* preset_id = source_dict.FindString(kPresetIdKey);
    if (!preset_id) {
      continue;
    }

    // If there is an existing source with this id, it has to be a full rule
    // source added by the current or another group. Give it priority.
    auto existing_source = rule_sources.find(rule_source->params.location.id());
    if (existing_source != rule_sources.end()) {
      existing_source->second.preset_id =
          base::Uuid::ParseLowercase(*preset_id);
      continue;
    }

    rule_source->preset_id = base::Uuid::ParseLowercase(*preset_id);
    rule_sources.insert_or_assign(rule_source->params.location.id(),
                                  *std::move(rule_source));
  }
}

void LoadOldRulesGroup(
    BlockingCategory category,
    BlockingCategory last_category_for_migration,
    base::DictValue& rule_group_dict,
    RuleServiceStorage::PathConverter convert_path_from_storage,
    RuleServiceStorageDelegate::LoadResult& load_result) {
  // Note that we skip loading the index checksums. We will need to rebuilkd the
  // index anyway

  enum ExceptionsList {
    kProcessList = 0,
    kExemptList,
    kFirstExceptionList = kProcessList,
    kLastExceptionList = kExemptList,
  };

  std::optional<int> active_exception_list =
      rule_group_dict.FindInt(kExceptionsTypeKey);
  if (active_exception_list) {
    if (*active_exception_list == kExemptList) {
      load_result.global_blocking_categories[CategoryGroup::kAdBlocking] =
          SelectedCategory{.blocking_category = category};
    }
  }

  base::ListValue* process_list = rule_group_dict.FindList(kProcessListKey);
  if (process_list) {
    for (auto& process : *process_list) {
      if (process.is_string()) {
        load_result.blocking_categories_overrides[CategoryGroup::kAdBlocking]
                                                 [process.GetString()] =
            SelectedCategory{.blocking_category = category};
      }
    }
  }

  if (category == BlockingCategory::kAdBlocking1) {
    base::ListValue* exempt_list = rule_group_dict.FindList(kExemptListKey);
    if (exempt_list) {
      for (auto& exempt : *exempt_list) {
        if (exempt.is_string()) {
          load_result.blocking_categories_overrides[CategoryGroup::kAdBlocking]
                                                   [exempt.GetString()] =
              SelectedCategory{};
        }
      }
    }
  }

  base::ListValue* sources_list = rule_group_dict.FindList(kRuleSourcesKey);
  if (sources_list)
    LoadOldSourcesList(
        BlockingCategories::FromRange(category, last_category_for_migration),
        *sources_list, load_result.rule_sources, convert_path_from_storage);

  base::ListValue* known_sources_list =
      rule_group_dict.FindList(kKnownSourcesKey);
  if (known_sources_list)
    LoadOldKnownSources(*known_sources_list, load_result.rule_sources,
                        convert_path_from_storage);
}

void LoadOldFormat(base::DictValue& root,
                   RuleServiceStorage::PathConverter convert_path_from_storage,
                   RuleServiceStorageDelegate::LoadResult& load_result) {
  // Note: The migration relies on loading the tracking group before the ad
  // blocking group.
  base::DictValue* tracking_rules = root.FindDict(kTrackingRulesKey);
  if (tracking_rules) {
    LoadOldRulesGroup(BlockingCategory::kAdBlocking1,
                      BlockingCategory::kAdBlocking3, *tracking_rules,
                      convert_path_from_storage, load_result);
  }
  base::DictValue* ad_blocking_rules = root.FindDict(kAdBlockingRulesKey);
  if (ad_blocking_rules) {
    LoadOldRulesGroup(BlockingCategory::kAdBlocking2,
                      BlockingCategory::kAdBlocking3, *ad_blocking_rules,
                      convert_path_from_storage, load_result);
  }

  std::optional<int> version = root.FindInt(kVersionKey);
  if (version)
    load_result.storage_version =
        std::max(0, std::min(kCurrentStorageVersion, version.value()));
}

BlockingCategories LoadBlockingCategories(
    base::ListValue& blocking_categories) {
  BlockingCategories result;

  for (auto& blocking_category : blocking_categories) {
    if (!blocking_category.is_string()) {
      continue;
    }

    auto blocking_category_from_string =
        (kStringToBlockingCategory.find(blocking_category.GetString()));
    if (blocking_category_from_string != kStringToBlockingCategory.end()) {
      result.Put(blocking_category_from_string->second);
    }
  }

  return result;
}

RuleManagerImpl::OverridesSet LoadOverridesSet(
    base::ListValue& overrides_list) {
  RuleManagerImpl::OverridesSet result;

  for (auto& domain : overrides_list) {
    if (domain.is_string())
      result.insert(domain.GetString());
  }

  return result;
}

RuleManagerImpl::LoadedRuleSources LoadRuleSources(
    base::ListValue& sources_list,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  RuleManagerImpl::LoadedRuleSources result;

  for (auto& source_value : sources_list) {
    base::DictValue* source_dict = source_value.GetIfDict();
    if (!source_dict)
      continue;

    std::optional<RuleManagerImpl::LoadedRuleSource> rule_source =
        LoadRuleSource(false, *source_dict, convert_path_from_storage);

    if (!rule_source) {
      continue;
    }

    std::optional<int> purpose = source_dict->FindInt(kPurposeKey);
    if (purpose >= std::to_underlying(RuleSource::Purpose::kFirst) &&
        purpose <= std::to_underlying(RuleSource::Purpose::kLast)) {
      rule_source->params.purpose = RuleSource::Purpose(*purpose);
    }

    std::string* preset_id = source_dict->FindString(kPresetIdKey);
    if (preset_id) {
      rule_source->preset_id = base::Uuid::ParseCaseInsensitive(*preset_id);
    }

    base::ListValue* enabled_for_categories =
        source_dict->FindList(kEnabledForCategories);
    if (enabled_for_categories) {
      rule_source->params.enabled_for_categories =
          LoadBlockingCategories(*enabled_for_categories);
    }

    result.insert_or_assign(rule_source->params.location.id(),
                            std::move(*rule_source));
  }

  return result;
}

void LoadSelectedCategory(base::Value& selected_category_value,
                          SelectedCategory& selected_category) {
  if (selected_category_value.is_none()) {
    selected_category.blocking_category.reset();
    return;
  }

  if (!selected_category_value.is_string()) {
    return;
  }

  auto blocking_category_from_string =
      (kStringToBlockingCategory.find(selected_category_value.GetString()));
  if (blocking_category_from_string == kStringToBlockingCategory.end()) {
    return;
  }

  selected_category.blocking_category = blocking_category_from_string->second;
}

void LoadCategoriesDetails(
    base::ListValue& categories_details_list,
    std::optional<std::vector<RuleManager::BlockingCategoryDetails>>&
        categories_details) {
  categories_details.emplace();
  for (auto& category_details : categories_details_list) {
    base::DictValue* category_details_dict = category_details.GetIfDict();
    if (!category_details_dict) {
      continue;
    }
    std::string* blocking_category_string =
        category_details_dict->FindString(kBlockingCategory);
    if (!blocking_category_string) {
      continue;
    }
    std::string* blocking_category_name =
        category_details_dict->FindString(kBlockingCategoryName);
    if (!blocking_category_name) {
      continue;
    }
    std::string* blocking_category_description =
        category_details_dict->FindString(kBlockingCategoryDescription);

    auto blocking_category_from_string =
        (kStringToBlockingCategory.find(*blocking_category_string));
    if (blocking_category_from_string == kStringToBlockingCategory.end()) {
      continue;
    }
    categories_details->push_back(
        {.blocking_category = blocking_category_from_string->second,
         .name = std::move(*blocking_category_name),
         .description = blocking_category_description
                            ? std::move(*blocking_category_description)
                            : ""});
  }
}

RuleManagerImpl::BlockingCategoriesOverrides LoadBlockingCategoriesOverrides(
    base::DictValue& blocking_categories_overrides) {
  RuleManagerImpl::BlockingCategoriesOverrides result;

  for (auto [domain, categorey_override] : blocking_categories_overrides) {
    LoadSelectedCategory(categorey_override, result[domain]);
  }

  return result;
}

void LoadCategoryGroup(CategoryGroup group,
                       base::DictValue& group_dict,
                       RuleServiceStorageDelegate::LoadResult& load_result) {
  base::ListValue* blocking_categories_details =
      group_dict.FindList(kBlockingCategoriesDetails);
  if (blocking_categories_details) {
    LoadCategoriesDetails(*blocking_categories_details,
                          load_result.blocking_categories_details[group]);
  }

  base::Value* selected_category = group_dict.Find(kGlobalBlockingCategoryKey);
  if (selected_category) {
    LoadSelectedCategory(*selected_category,
                         load_result.global_blocking_categories[group]);
  }

  base::DictValue* blocking_categories_overrides =
      group_dict.FindDict(kBlockingCategoriesOverridesKey);
  if (blocking_categories_overrides) {
    load_result.blocking_categories_overrides[group] =
        LoadBlockingCategoriesOverrides(*blocking_categories_overrides);
  }
}

void LoadNewFormat(base::DictValue& root,
                   RuleServiceStorage::PathConverter convert_path_from_storage,
                   RuleServiceStorageDelegate::LoadResult& load_result) {
  for (CategoryGroup group : CategoryGroups::All()) {
    base::DictValue* group_dict =
        root.FindDict(SerializeCategoryGroupName(group));
    if (group_dict) {
      LoadCategoryGroup(group, *group_dict, load_result);
    }
  }

  std::string* index_checksum = root.FindString(kIndexChecksum);
  if (index_checksum)
    load_result.index_checksum = std::move(*index_checksum);

  base::ListValue* document_blocking_categories =
      root.FindList(kDocumentBlockingCategoriesKey);
  if (document_blocking_categories) {
    load_result.document_blocking_categories =
        LoadBlockingCategories(*document_blocking_categories);
  }

  base::ListValue* document_blocking_overrides =
      root.FindList(kDocumentBlockingOverridesKey);
  if (document_blocking_overrides) {
    load_result.document_blocking_overrides =
        LoadOverridesSet(*document_blocking_overrides);
  }

  base::ListValue* first_party_blocking_categories =
      root.FindList(kFirstPartyBlockingCategoriesKey);
  if (first_party_blocking_categories) {
    load_result.first_party_blocking_categories =
        LoadBlockingCategories(*first_party_blocking_categories);
  }

  base::ListValue* first_party_blocking_overrides =
      root.FindList(kFirstPartyBlockingOverridesKey);
  if (first_party_blocking_overrides) {
    load_result.first_party_blocking_overrides =
        LoadOverridesSet(*first_party_blocking_overrides);
  }

  base::ListValue* rule_sources = root.FindList(kRuleSourcesKey);
  if (rule_sources) {
    load_result.rule_sources =
        LoadRuleSources(*rule_sources, convert_path_from_storage);
  }
}

RuleServiceStorageDelegate::LoadResult DoLoad(
    const base::FilePath& path,
    RuleServiceStorage::PathConverter convert_path_from_storage) {
  RuleServiceStorageDelegate::LoadResult load_result;

  load_result.global_blocking_categories =
      RuleManagerImpl::kDefaultGlobalBLockingCategories;
  load_result.document_blocking_categories =
      RuleManagerImpl::kDefaultDocumentBlockingCategories;
  load_result.first_party_blocking_categories =
      RuleManagerImpl::kDefaultFirstPartyBlockingCategories;

  JSONFileValueDeserializer serializer(path);
  std::unique_ptr<base::Value> root(serializer.Deserialize(nullptr, nullptr));

  if (root.get() && root->is_dict()) {
    std::optional<int> version = root->GetDict().FindInt(kVersionKey);
    if (!version) {
      // Mising version number means the file probably got corrupted. Let's go
      // back to defaults
      return load_result;
    }

    bool new_format = *version >= 14;
    load_result.storage_version =
        std::max(0, std::min(kCurrentStorageVersion, *version));

    if (new_format) {
      LoadNewFormat(root->GetDict(), convert_path_from_storage, load_result);
    } else {
      LoadOldFormat(root->GetDict(), convert_path_from_storage, load_result);
    }
  }

  return load_result;
}

std::string_view SerializeBlockingCategory(BlockingCategory category) {
  switch (category) {
    case BlockingCategory::kSecurity:
      return kBlockingCategorySecurity;
    case BlockingCategory::kInternal:
      return kBlockingCategoryInternal;
    case BlockingCategory::kAdBlocking1:
      return kBlockingCategoryAdBLocking1;
    case BlockingCategory::kAdBlocking2:
      return kBlockingCategoryAdBLocking2;
    case BlockingCategory::kAdBlocking3:
      return kBlockingCategoryAdBLocking3;
    case BlockingCategory::kAdBlocking4:
      return kBlockingCategoryAdBLocking4;
    case BlockingCategory::kAdBlocking5:
      return kBlockingCategoryAdBLocking5;
    case BlockingCategory::kAdBlocking6:
      return kBlockingCategoryAdBLocking6;
    case BlockingCategory::kAdBlocking7:
      return kBlockingCategoryAdBLocking7;
    case BlockingCategory::kAdBlocking8:
      return kBlockingCategoryAdBLocking8;
    case BlockingCategory::kAdBlocking9:
      return kBlockingCategoryAdBLocking9;
    case BlockingCategory::kAdBlocking10:
      return kBlockingCategoryAdBLocking10;
    case BlockingCategory::kAdBlocking11:
      return kBlockingCategoryAdBLocking11;
    case BlockingCategory::kAdBlocking12:
      return kBlockingCategoryAdBLocking12;
    case BlockingCategory::kAdBlocking13:
      return kBlockingCategoryAdBLocking13;
  }
}

base::ListValue SerializeBlockingCategories(
    const BlockingCategories& categories) {
  base::ListValue categories_list;
  for (BlockingCategory category : categories) {
    categories_list.Append(SerializeBlockingCategory(category));
  }

  return categories_list;
}

base::Value SerializeSelectedCategory(SelectedCategory category) {
  if (!category.blocking_category) {
    return base::Value();
  }

  return base::Value(SerializeBlockingCategory(*category.blocking_category));
}

base::ListValue SerializeBlockingCategoriesDetails(
    const std::vector<RuleManager::BlockingCategoryDetails>&
        categories_details) {
  base::ListValue categories_details_list;
  for (const RuleManager::BlockingCategoryDetails& category_details :
       categories_details) {
    base::DictValue category_details_dict;
    // The default categories are always prepended to the list of custom ones,
    // so we don't record them here.
    if (category_details.is_default) {
      continue;
    }
    category_details_dict.Set(
        kBlockingCategory,
        SerializeBlockingCategory(category_details.blocking_category));
    category_details_dict.Set(kBlockingCategoryName, category_details.name);
    category_details_dict.Set(kBlockingCategoryDescription,
                              category_details.description);
    categories_details_list.Append(std::move(category_details_dict));
  }
  return categories_details_list;
}

base::DictValue SerializeBlockingCategoriesOverrides(
    const RuleManager::BlockingCategoriesOverrides& categories_overrides) {
  base::DictValue categories_overrides_dict;

  for (auto [domain, category_override] : categories_overrides) {
    categories_overrides_dict.Set(domain,
                                  SerializeSelectedCategory(category_override));
  }
  return categories_overrides_dict;
}

base::ListValue SerializeOverridesSet(
    const RuleManager::OverridesSet& overrides_set) {
  base::ListValue overrides_list;

  for (const std::string& domain : overrides_set) {
    overrides_list.Append(domain);
  }
  return overrides_list;
}

base::DictValue SerializeRuleLocation(
    const RuleSource::Location& location,
    RuleServiceStorage::PathConverter convert_path_to_storage) {
  base::DictValue location_dict;

  std::visit(
      absl::Overload{
          [&](GURL url) { location_dict.Set(kSourceUrlKey, url.spec()); },
          [&](base::FilePath path) {
            location_dict.Set(kSourceFileKey,
                              convert_path_to_storage(path).AsUTF8Unsafe());
          }},
      location);
  return location_dict;
}

base::DictValue SerializeParsedMetadata(const ParsedMetadata& metadata) {
  base::DictValue metadata_dict;

  metadata_dict.Set(kValidRulesCountKey, metadata.valid_rules);
  metadata_dict.Set(kUnsupportedRulesCountKey, metadata.unsupported_rules);
  metadata_dict.Set(kInvalidRulesCountKey, metadata.invalid_rules);

  if (metadata.homepage) {
    metadata_dict.Set(kHomePageKey, metadata.homepage->spec());
  }

  if (metadata.license) {
    metadata_dict.Set(kLicenseKey, metadata.license->spec());
  }

  if (metadata.version) {
    metadata_dict.Set(kVersionKey, base::Int64ToValue(*metadata.version));
  }
  if (metadata.expires) {
    metadata_dict.Set(kExpiresKey, base::TimeDeltaToValue(*metadata.expires));
  }

  return metadata_dict;
}

base::ListValue SerializeSourcesList(
    const absl::node_hash_map<uint32_t, RuleSourceImpl>& rule_sources,
    RuleServiceStorage::PathConverter convert_path_to_storage) {
  base::ListValue sources_list;
  for (const auto& [id, rule_source] : rule_sources) {
    base::DictValue source_dict = SerializeRuleLocation(
        rule_source.GetLocation(), convert_path_to_storage);

    if (rule_source.preset_details_impl()) {
      source_dict.Set(
          kPresetIdKey,
          rule_source.preset_details_impl()->id().AsLowercaseString());
    }

    const RuleParser::RuleSourceSettingsImpl& settings = rule_source.settings();
    source_dict.Set(kAllowAbpSnippets,
                    settings.public_settings.allow_abp_snippets);
    source_dict.Set(kNakedHostnameIsPureHost,
                    settings.public_settings.naked_hostname_is_pure_host);
    source_dict.Set(kUseWholeDocumentAllow,
                    settings.public_settings.use_whole_document_allow);
    source_dict.Set(kAllowAttributionTrackerRules,
                    settings.allow_attribution_tracker_rules);
    source_dict.Set(kPureHostIsDocumentBlock,
                    settings.public_settings.pure_host_is_document_block);

    source_dict.Set(
        kEnabledForCategories,
        SerializeBlockingCategories(rule_source.GetEnabledForCategories()));

    if (!rule_source.preset_details_impl()) {
      // No need to save this for presets
      source_dict.Set(kPurposeKey,
                      std::to_underlying(rule_source.GetPurpose()));
    }

    if (rule_source.checksum()) {
      source_dict.Set(kRulesListChecksumKey, *rule_source.checksum());
    }
    if (rule_source.GetLastUpdateTime()) {
      source_dict.Set(kLastUpdateKey,
                      base::TimeToValue(*rule_source.GetLastUpdateTime()));
    }
    source_dict.Set(kNextFetchKey,
                    base::TimeToValue(rule_source.next_fetch_time()));

    if (rule_source.GetDownloadResult()) {
      source_dict.Set(kLastDownloadResultKey,
                      std::to_underlying(*rule_source.GetDownloadResult()));
    }
    if (rule_source.GetReadResult()) {
      source_dict.Set(kLastReadResultKey,
                      std::to_underlying(*rule_source.GetReadResult()));
    }
    if (rule_source.parsed_title()) {
      source_dict.Set(kTitleKey, *rule_source.parsed_title());
    }

    const std::optional<ParsedMetadata>& metadata =
        rule_source.GetParsedMetadata();

    if (metadata) {
      source_dict.Set(kParsedMetadata, SerializeParsedMetadata(*metadata));
    }

    sources_list.Append(std::move(source_dict));
  }

  return sources_list;
}

base::DictValue SerializeCategoryGroup(CategoryGroup group,
                                       const RuleManagerImpl& rule_manager) {
  base::DictValue result;

  result.Set(kBlockingCategoriesDetails,
             SerializeBlockingCategoriesDetails(
                 rule_manager.GetBlockingCategoriesDetails(group)));
  result.Set(kGlobalBlockingCategoryKey,
             SerializeSelectedCategory(
                 rule_manager.GetGlobalBlockingCategories()[group]));
  result.Set(kBlockingCategoriesOverridesKey,
             SerializeBlockingCategoriesOverrides(
                 rule_manager.blocking_category_overrides()[group]));

  return result;
}
}  // namespace

RuleServiceStorage::RuleServiceStorage(
    const base::FilePath& profile_path,
    RuleServiceStorageDelegate* delegate,
    scoped_refptr<base::SequencedTaskRunner> file_io_task_runner,
    PathConversions path_conversions)
    : file_io_task_runner_(std::move(file_io_task_runner)),
      path_conversions_(std::move(path_conversions)),
      delegate_(delegate),
      writer_(profile_path.Append(kSourcesFileName),
              file_io_task_runner_,
              kSaveDelay),
      weak_factory_(this) {
  file_io_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&BackupCallback, writer_.path()));
}

RuleServiceStorage::~RuleServiceStorage() {
  if (writer_.HasPendingWrite())
    writer_.DoScheduledWrite();
}

void RuleServiceStorage::Load() {
  file_io_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&DoLoad, writer_.path(),
                     path_conversions_.convert_from_storage),
      base::BindOnce(&RuleServiceStorage::OnLoadFinished,
                     weak_factory_.GetWeakPtr()));
}

void RuleServiceStorage::OnLoadFinished(
    RuleServiceStorageDelegate::LoadResult load_result) {
  delegate_->OnStorageDoneLoading(std::move(load_result));
}

void RuleServiceStorage::ScheduleSave() {
  writer_.ScheduleWrite(this);
}

void RuleServiceStorage::OnRuleServiceShutdown() {
  if (writer_.HasPendingWrite())
    writer_.DoScheduledWrite();
}

std::optional<std::string> RuleServiceStorage::SerializeData() {
  base::DictValue root;
  const RuleManagerImpl& rules_manager = delegate_->GetRuleManagerImpl();

  for (CategoryGroup group : CategoryGroups::All()) {
    root.Set(SerializeCategoryGroupName(group),
             SerializeCategoryGroup(group, rules_manager));
  }
  root.Set(kRuleSourcesKey,
           SerializeSourcesList(rules_manager.rule_sources(),
                                path_conversions_.convert_to_storage));
  root.Set(kDocumentBlockingCategoriesKey,
           SerializeBlockingCategories(
               rules_manager.GetDocumentBlockingCategories()));
  root.Set(
      kDocumentBlockingOverridesKey,
      SerializeOverridesSet(rules_manager.GetAllDocumentBlockingOverrides()));
  root.Set(kFirstPartyBlockingCategoriesKey,
           SerializeBlockingCategories(
               rules_manager.GetFirstPartyBlockingCategories()));
  root.Set(
      kFirstPartyBlockingOverridesKey,
      SerializeOverridesSet(rules_manager.GetAllFirstPartyBlockingOverrides()));
  std::optional<std::string> index_checksum =
      delegate_->GetRulesIndexChecksum();
  if (index_checksum) {
    root.Set(kIndexChecksum, *index_checksum);
  }
  root.Set(kVersionKey, kCurrentStorageVersion);

  std::string output;
  JSONStringValueSerializer serializer(&output);
  serializer.set_pretty_print(true);
  if (!serializer.Serialize(root))
    return std::nullopt;

  return output;
}

}  // namespace adblock_filter
