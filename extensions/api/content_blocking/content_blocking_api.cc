// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "extensions/api/content_blocking/content_blocking_api.h"

#include "base/lazy_instance.h"
#include "base/strings/utf_string_conversions.h"
#include "browser/ad_blocker/adblock_rule_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/content/adblock_state_and_logs.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_stats_store.h"
#include "components/search_engines/template_url_service.h"
#include "extensions/schema/content_blocking.h"
#include "extensions/tools/vivaldi_tools.h"
#include "extensions/vivaldi_browser_component_wrapper.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"

namespace extensions {

namespace {
constexpr std::string_view kAllDomains = "*";

std::optional<adblock_filter::BlockingCategory>
FromVivaldiContentBlockingCategory(
    vivaldi::content_blocking::BlockingCategory category) {
  switch (category) {
    case vivaldi::content_blocking::BlockingCategory::kSecurity:
      return adblock_filter::BlockingCategory::kSecurity;
    case vivaldi::content_blocking::BlockingCategory::kInternal:
      return adblock_filter::BlockingCategory::kInternal;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking1:
      return adblock_filter::BlockingCategory::kAdBlocking1;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking2:
      return adblock_filter::BlockingCategory::kAdBlocking2;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking3:
      return adblock_filter::BlockingCategory::kAdBlocking3;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking4:
      return adblock_filter::BlockingCategory::kAdBlocking4;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking5:
      return adblock_filter::BlockingCategory::kAdBlocking5;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking6:
      return adblock_filter::BlockingCategory::kAdBlocking6;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking7:
      return adblock_filter::BlockingCategory::kAdBlocking7;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking8:
      return adblock_filter::BlockingCategory::kAdBlocking8;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking9:
      return adblock_filter::BlockingCategory::kAdBlocking9;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking10:
      return adblock_filter::BlockingCategory::kAdBlocking10;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking11:
      return adblock_filter::BlockingCategory::kAdBlocking11;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking12:
      return adblock_filter::BlockingCategory::kAdBlocking12;
    case vivaldi::content_blocking::BlockingCategory::kAdBlocking13:
      return adblock_filter::BlockingCategory::kAdBlocking13;
    case vivaldi::content_blocking::BlockingCategory::kNone:
      return std::nullopt;
  }
}

vivaldi::content_blocking::BlockingCategory ToVivaldiContentBlockingCategory(
    adblock_filter::BlockingCategory category) {
  switch (category) {
    case adblock_filter::BlockingCategory::kSecurity:
      return vivaldi::content_blocking::BlockingCategory::kSecurity;
    case adblock_filter::BlockingCategory::kInternal:
      return vivaldi::content_blocking::BlockingCategory::kInternal;
    case adblock_filter::BlockingCategory::kAdBlocking1:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking1;
    case adblock_filter::BlockingCategory::kAdBlocking2:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking2;
    case adblock_filter::BlockingCategory::kAdBlocking3:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking3;
    case adblock_filter::BlockingCategory::kAdBlocking4:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking4;
    case adblock_filter::BlockingCategory::kAdBlocking5:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking5;
    case adblock_filter::BlockingCategory::kAdBlocking6:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking6;
    case adblock_filter::BlockingCategory::kAdBlocking7:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking7;
    case adblock_filter::BlockingCategory::kAdBlocking8:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking8;
    case adblock_filter::BlockingCategory::kAdBlocking9:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking9;
    case adblock_filter::BlockingCategory::kAdBlocking10:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking10;
    case adblock_filter::BlockingCategory::kAdBlocking11:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking11;
    case adblock_filter::BlockingCategory::kAdBlocking12:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking12;
    case adblock_filter::BlockingCategory::kAdBlocking13:
      return vivaldi::content_blocking::BlockingCategory::kAdBlocking13;
  }
}

std::vector<vivaldi::content_blocking::BlockingCategory>
ToVivaldiContentBlockingCategories(
    adblock_filter::BlockingCategories categories) {
  std::vector<vivaldi::content_blocking::BlockingCategory> result;
  for (adblock_filter::BlockingCategory category : categories) {
    result.push_back(ToVivaldiContentBlockingCategory(category));
  }

  return result;
}

vivaldi::content_blocking::SelectedCategory
ToVivaldiContentBlockingSelectedCategory(
    adblock_filter::SelectedCategory selected_category) {
  vivaldi::content_blocking::SelectedCategory result;
  result.blocking_category =
      selected_category.blocking_category
          ? ToVivaldiContentBlockingCategory(
                *selected_category.blocking_category)
          : vivaldi::content_blocking::BlockingCategory::kNone;
  return result;
}

adblock_filter::SelectedCategory FromVivaldiContentBlockingSelectedCategory(
    const vivaldi::content_blocking::SelectedCategory& selected_category) {
  return adblock_filter::SelectedCategory{
      .blocking_category = FromVivaldiContentBlockingCategory(
          selected_category.blocking_category)};
}

adblock_filter::RuleSourceSettings FromVivaldiContentBlockingRuleSourceSettings(
    const vivaldi::content_blocking::RuleSourceSettings& settings) {
  return adblock_filter::RuleSourceSettings{
      .allow_abp_snippets = settings.allow_abp_snippets.value_or(false),
      .naked_hostname_is_pure_host =
          settings.naked_hostname_is_pure_host.value_or(true),
      .use_whole_document_allow =
          settings.use_whole_document_allow.value_or(true),
      .pure_host_is_document_block =
          settings.pure_host_is_document_block.value_or(true)};
}

vivaldi::content_blocking::DownloadResult
ToVivaldiContentBlockingDownloadResult(
    std::optional<adblock_filter::RuleSource::DownloadResult> download_result) {
  if (!download_result) {
    return vivaldi::content_blocking::DownloadResult::kUnknown;
  }
  switch (*download_result) {
    case adblock_filter::RuleSource::DownloadResult::kSuccess:
      return vivaldi::content_blocking::DownloadResult::kSuccess;
    case adblock_filter::RuleSource::DownloadResult::kDownloadFailed:
      return vivaldi::content_blocking::DownloadResult::kDownloadFailed;
    case adblock_filter::RuleSource::DownloadResult::kReplaceFailed:
      return vivaldi::content_blocking::DownloadResult::kReplaceFailed;
  }
}

vivaldi::content_blocking::ReadResult ToVivaldiContentBlockingReadResult(
    std::optional<adblock_filter::RuleSource::ReadResult> read_result) {
  if (!read_result) {
    return vivaldi::content_blocking::ReadResult::kUnknown;
  }
  switch (*read_result) {
    case adblock_filter::RuleSource::ReadResult::kSuccess:
      return vivaldi::content_blocking::ReadResult::kSuccess;
    case adblock_filter::RuleSource::ReadResult::kFileNotFound:
      return vivaldi::content_blocking::ReadResult::kFileNotFound;
    case adblock_filter::RuleSource::ReadResult::kFileReadError:
      return vivaldi::content_blocking::ReadResult::kFileReadError;
    case adblock_filter::RuleSource::ReadResult::kFileUnsupported:
      return vivaldi::content_blocking::ReadResult::kFileUnsupported;
    case adblock_filter::RuleSource::ReadResult::kFailedSavingParsedRules:
      return vivaldi::content_blocking::ReadResult::kFailedSavingParsedRules;
    case adblock_filter::RuleSource::ReadResult::kFileTooBig:
      return vivaldi::content_blocking::ReadResult::kFileTooBig;
  }
}

vivaldi::content_blocking::ErrorLevel ToVivaldiContentBlockingErrorLevel(
    adblock_filter::RuleSource::ErrorLevel error_level) {
  switch (error_level) {
    case adblock_filter::RuleSource::ErrorLevel::kNoError:
      return vivaldi::content_blocking::ErrorLevel::kNoError;
    case adblock_filter::RuleSource::ErrorLevel::kNotice:
      return vivaldi::content_blocking::ErrorLevel::kNotice;
    case adblock_filter::RuleSource::ErrorLevel::kWarning:
      return vivaldi::content_blocking::ErrorLevel::kWarning;
    case adblock_filter::RuleSource::ErrorLevel::kError:
      return vivaldi::content_blocking::ErrorLevel::kError;
  }
}

vivaldi::content_blocking::Purpose ToVivaldiContentBlockingPurpose(
    adblock_filter::RuleSource::Purpose purpose) {
  switch (purpose) {
    case adblock_filter::RuleSource::Purpose::kAds:
      return vivaldi::content_blocking::Purpose::kAds;
    case adblock_filter::RuleSource::Purpose::kAnnoyances:
      return vivaldi::content_blocking::Purpose::kAnnoyances;
    case adblock_filter::RuleSource::Purpose::kCookies:
      return vivaldi::content_blocking::Purpose::kCookies;
    case adblock_filter::RuleSource::Purpose::kMobile:
      return vivaldi::content_blocking::Purpose::kMobile;
    case adblock_filter::RuleSource::Purpose::kOther:
      return vivaldi::content_blocking::Purpose::kOther;
    case adblock_filter::RuleSource::Purpose::kPartners:
      return vivaldi::content_blocking::Purpose::kPartners;
    case adblock_filter::RuleSource::Purpose::kPrivacy:
      return vivaldi::content_blocking::Purpose::kPrivacy;
    case adblock_filter::RuleSource::Purpose::kSecurity:
      return vivaldi::content_blocking::Purpose::kSecurity;
    case adblock_filter::RuleSource::Purpose::kSocialWidgets:
      return vivaldi::content_blocking::Purpose::kSocialWidgets;
  }
}

adblock_filter::RuleSource::Purpose FromVivaldiContentBlockingPurpose(
    vivaldi::content_blocking::Purpose purpose) {
  switch (purpose) {
    case vivaldi::content_blocking::Purpose::kNone:
      // The default if not specified.
      return adblock_filter::RuleSource::Purpose::kOther;
    case vivaldi::content_blocking::Purpose::kAds:
      return adblock_filter::RuleSource::Purpose::kAds;
    case vivaldi::content_blocking::Purpose::kAnnoyances:
      return adblock_filter::RuleSource::Purpose::kAnnoyances;
    case vivaldi::content_blocking::Purpose::kCookies:
      return adblock_filter::RuleSource::Purpose::kCookies;
    case vivaldi::content_blocking::Purpose::kMobile:
      return adblock_filter::RuleSource::Purpose::kMobile;
    case vivaldi::content_blocking::Purpose::kOther:
      return adblock_filter::RuleSource::Purpose::kOther;
    case vivaldi::content_blocking::Purpose::kPartners:
      return adblock_filter::RuleSource::Purpose::kPartners;
    case vivaldi::content_blocking::Purpose::kPrivacy:
      return adblock_filter::RuleSource::Purpose::kPrivacy;
    case vivaldi::content_blocking::Purpose::kSecurity:
      return adblock_filter::RuleSource::Purpose::kSecurity;
    case vivaldi::content_blocking::Purpose::kSocialWidgets:
      return adblock_filter::RuleSource::Purpose::kSocialWidgets;
  }
}

vivaldi::content_blocking::CategoryGroup ToVivaldiContentBlockingCategoryGroup(
    adblock_filter::CategoryGroup group) {
  switch (group) {
    case adblock_filter::CategoryGroup::kSecurity:
      return vivaldi::content_blocking::CategoryGroup::kSecurity;
    case adblock_filter::CategoryGroup::kInternal:
      return vivaldi::content_blocking::CategoryGroup::kInternal;
    case adblock_filter::CategoryGroup::kAdBlocking:
      return vivaldi::content_blocking::CategoryGroup::kAdBlocking;
  }
}

adblock_filter::CategoryGroup FromVivaldiContentBlockingCategoryGroup(
    vivaldi::content_blocking::CategoryGroup group) {
  switch (group) {
    case vivaldi::content_blocking::CategoryGroup::kSecurity:
      return adblock_filter::CategoryGroup::kSecurity;
    case vivaldi::content_blocking::CategoryGroup::kInternal:
      return adblock_filter::CategoryGroup::kInternal;
    case vivaldi::content_blocking::CategoryGroup::kAdBlocking:
      return adblock_filter::CategoryGroup::kAdBlocking;
    case vivaldi::content_blocking::CategoryGroup::kNone:
      NOTREACHED();
  }
}

vivaldi::content_blocking::DocumentBlockingOverrideType
ToVivaldiDocumentBlockingOverrideType(
    std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
        document_blocking_override_type) {
  if (!document_blocking_override_type) {
    return vivaldi::content_blocking::DocumentBlockingOverrideType::kNoOverride;
  }
  switch (*document_blocking_override_type) {
    case adblock_filter::RuleManager::DocumentBlockingOverrideType::kPermanent:
      return vivaldi::content_blocking::DocumentBlockingOverrideType::
          kPermanent;
    case adblock_filter::RuleManager::DocumentBlockingOverrideType::kTemporary:
      return vivaldi::content_blocking::DocumentBlockingOverrideType::
          kTemporary;
  }
}

vivaldi::content_blocking::PresetDetails ToVivaldiContentBlockingPresetDetails(
    const adblock_filter::RuleSource::PresetDetails& preset_details) {
  vivaldi::content_blocking::PresetDetails result;
  result.has_toggle_group = preset_details.HasToggleGroup();

  result.description = preset_details.GetDescription();

  for (adblock_filter::RuleSource::Purpose purpose :
       preset_details.GetOtherPurposes()) {
    result.other_purposes.push_back(ToVivaldiContentBlockingPurpose(purpose));
  }

  for (adblock_filter::RuleSource::Country country :
       preset_details.GetCountries()) {
    result.countries.push_back(std::string(
        adblock_filter::RuleSource::kCountryToCountryCode.at(country)));
  }

  for (adblock_filter::RuleSource::Language language :
       preset_details.GetLanguages()) {
    result.languages.push_back(std::string(
        adblock_filter::RuleSource::kLanguageToLanguageCode.at(language)));
  }

  result.index = preset_details.GetIndex();
  result.matches_current_locale = preset_details.GetMatchesCurrentLocale();

  return result;
}

vivaldi::content_blocking::ParsedMetadata
ToVivaldiContentBlockingParsedMetadata(
    adblock_filter::ParsedMetadata parsed_metadata) {
  vivaldi::content_blocking::ParsedMetadata result;
  auto get_spec = [](GURL url) { return url.spec(); };

  result.mirrored_from = parsed_metadata.mirrored_from.transform(get_spec);
  result.homepage = parsed_metadata.homepage.transform(get_spec);
  result.expires = parsed_metadata.expires.transform(
      [](base::TimeDelta t) { return t.InHours(); });
  result.license = parsed_metadata.license.transform(get_spec);
  result.version = parsed_metadata.version;
  result.valid_rules = parsed_metadata.valid_rules;
  result.unsupported_rules = parsed_metadata.unsupported_rules;
  result.invalid_rules = parsed_metadata.invalid_rules;

  return result;
}

vivaldi::content_blocking::RuleSource ToVivaldiContentBlockingRuleSource(
    const adblock_filter::RuleSource& source) {
  vivaldi::content_blocking::RuleSource result;
  result.source_location = source.GetPrintableSourceLocation();
  result.id = source.GetId();

  result.enabled_for_categories =
      ToVivaldiContentBlockingCategories(source.GetEnabledForCategories());
  result.category_group =
      ToVivaldiContentBlockingCategoryGroup(source.GetCategoryGroup());

  result.settings.allow_abp_snippets = source.GetSettings().allow_abp_snippets;
  result.settings.naked_hostname_is_pure_host =
      source.GetSettings().naked_hostname_is_pure_host;
  result.settings.use_whole_document_allow =
      source.GetSettings().use_whole_document_allow;
  result.settings.pure_host_is_document_block =
      source.GetSettings().pure_host_is_document_block;

  const adblock_filter::RuleSource::PresetDetails* preset_details =
      source.GetPresetDetails();
  if (preset_details) {
    result.preset_details =
        ToVivaldiContentBlockingPresetDetails(*preset_details);
  }

  const std::optional<adblock_filter::ParsedMetadata>& parsed_metadata =
      source.GetParsedMetadata();
  if (parsed_metadata) {
    result.parsed_metadata =
        ToVivaldiContentBlockingParsedMetadata(*parsed_metadata);
  }

  result.purpose = ToVivaldiContentBlockingPurpose(source.GetPurpose());

  result.title = source.GetTitle();
  result.last_update = source.GetLastUpdateTime().transform(
      [](base::Time time) { return time.InMillisecondsFSinceUnixEpoch(); });
  result.is_fetching = source.IsFetching();
  result.last_download_result =
      ToVivaldiContentBlockingDownloadResult(source.GetDownloadResult());
  result.last_read_result =
      ToVivaldiContentBlockingReadResult(source.GetReadResult());
  result.error_level =
      ToVivaldiContentBlockingErrorLevel(source.GetErrorLevel());

  return result;
}

template <class T>
std::vector<T> CopySetToVector(const std::set<T> set) {
  return std::vector<T>(set.begin(), set.end());
}

std::vector<vivaldi::content_blocking::CountForPurpose>
ToVivaldiCountPerPurpose(
    const adblock_filter::RuleSource::PurposeArray<int64_t>&
        count_per_purpose) {
  std::vector<vivaldi::content_blocking::CountForPurpose> result;
  for (auto [purpose, count] : count_per_purpose) {
    result.emplace_back();
    result.back().purpose = ToVivaldiContentBlockingPurpose(purpose);
    result.back().count = count;
  }

  return result;
}

std::vector<vivaldi::content_blocking::BlockedCounter> ToVivaldiBlockedCounter(
    const adblock_filter::StatsData::Entries& entries) {
  std::vector<vivaldi::content_blocking::BlockedCounter> result;
  for (const auto& entry : entries) {
    result.emplace_back();
    result.back().times_blocked = entry.total_count;
    result.back().domain = entry.host;
    result.back().times_blocked_per_purpose =
        ToVivaldiCountPerPurpose(entry.counts);
  }

  return result;
}

}  // namespace

ContentBlockingAPI::ContentBlockingAPI(content::BrowserContext* context)
    : browser_context_(context) {
  EventRouter* event_router = EventRouter::Get(browser_context_);
  event_router->RegisterObserver(
      this, vivaldi::content_blocking::OnUrlsBlocked::kEventName);
  event_router->RegisterObserver(
      this,
      vivaldi::content_blocking::OnBlockingCategoryOverrideChanged::kEventName);
}

static base::LazyInstance<BrowserContextKeyedAPIFactory<ContentBlockingAPI>>::
    DestructorAtExit g_factory_content_blocking = LAZY_INSTANCE_INITIALIZER;

// static
BrowserContextKeyedAPIFactory<ContentBlockingAPI>*
ContentBlockingAPI::GetFactoryInstance() {
  return g_factory_content_blocking.Pointer();
}

ContentBlockingAPI::~ContentBlockingAPI() {}

void ContentBlockingAPI::OnListenerAdded(const EventListenerInfo& details) {
  EventRouter::Get(browser_context_)->UnregisterObserver(this);
  adblock_filter::RuleService* rules_service =
      adblock_filter::RuleServiceFactory::GetForBrowserContext(
          browser_context_);
  if (rules_service) {
    rules_service->AddObserver(this);
    if (rules_service->IsLoaded()) {
      rules_service->GetStateAndLogs()->AddObserver(this);
      rules_service->GetRuleManager()->AddObserver(this);
    }
  }
}

void ContentBlockingAPI::OnRuleServiceStateLoaded(
    adblock_filter::RuleService* rule_service) {
  rule_service->GetStateAndLogs()->AddObserver(this);
  rule_service->GetRuleManager()->AddObserver(this);
}

void ContentBlockingAPI::OnBlockingCategoryNameChanged(
    adblock_filter::BlockingCategory category,
    bool was_added,
    const std::optional<std::string>& name) {
  vivaldi::content_blocking::OnBlockingCategoryNameChanged::Name ext_name;
  if (name) {
    ext_name.as_string = *name;
  } else {
    ext_name.as_boolean = false;
  }
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnBlockingCategoryNameChanged::kEventName,
      vivaldi::content_blocking::OnBlockingCategoryNameChanged::Create(
          ToVivaldiContentBlockingCategory(category), was_added,
          std::move(ext_name)),
      browser_context_);
}

void ContentBlockingAPI::OnBlockingCategoryDescriptionChanged(
    adblock_filter::BlockingCategory category,
    const std::string& description) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnBlockingCategoryDescriptionChanged::
          kEventName,
      vivaldi::content_blocking::OnBlockingCategoryDescriptionChanged::Create(
          ToVivaldiContentBlockingCategory(category), description),
      browser_context_);
}

void ContentBlockingAPI::OnRuleSourceUpdated(
    const adblock_filter::RuleSource& rule_source) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnRuleSourceUpdated::kEventName,
      vivaldi::content_blocking::OnRuleSourceUpdated::Create(
          ToVivaldiContentBlockingRuleSource(rule_source)),
      browser_context_);
}

void ContentBlockingAPI::OnRuleSourceRemoved(uint32_t rule_source_id) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnRuleSourceRemoved::kEventName,
      vivaldi::content_blocking::OnRuleSourceRemoved::Create(rule_source_id),
      browser_context_);
}

void ContentBlockingAPI::OnGlobalBlockingCategoryChanged(
    adblock_filter::CategoryGroup group,
    adblock_filter::SelectedCategory categories) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnGlobalBlockingCategoryChanged::kEventName,
      vivaldi::content_blocking::OnGlobalBlockingCategoryChanged::Create(
          ToVivaldiContentBlockingCategoryGroup(group),
          ToVivaldiContentBlockingSelectedCategory(categories)),
      browser_context_);
}

void ContentBlockingAPI::OnBlockingCategoryOverrideChanged(
    adblock_filter::CategoryGroup group,
    const std::optional<std::string_view> domain,
    std::optional<adblock_filter::SelectedCategory> category) {
  vivaldi::content_blocking::OnBlockingCategoryOverrideChanged::Category
      event_category;
  if (category) {
    event_category.as_override_removed =
        vivaldi::content_blocking::OverrideRemoved::kNone;
    event_category.as_selected_category =
        ToVivaldiContentBlockingSelectedCategory(*category);
  } else {
    event_category.as_override_removed =
        vivaldi::content_blocking::OverrideRemoved::kOverrideRemoved;
  }
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnBlockingCategoryOverrideChanged::kEventName,
      vivaldi::content_blocking::OnBlockingCategoryOverrideChanged::Create(
          ToVivaldiContentBlockingCategoryGroup(group),
          domain ? std::string(*domain) : std::string(kAllDomains),
          std::move(event_category)),
      browser_context_);
}

void ContentBlockingAPI::OnDocumentBlockingCategoriesChanged(
    adblock_filter::BlockingCategories categories) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnDocumentBlockingCategoriesChanged::
          kEventName,
      vivaldi::content_blocking::OnDocumentBlockingCategoriesChanged::Create(
          ToVivaldiContentBlockingCategories(categories)),
      browser_context_);
}

void ContentBlockingAPI::OnDocumentBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
        do_override) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnDocumentBlockingOverrideChanged::kEventName,
      vivaldi::content_blocking::OnDocumentBlockingOverrideChanged::Create(
          domain ? std::string(*domain) : std::string(kAllDomains),
          ToVivaldiDocumentBlockingOverrideType(do_override)),
      browser_context_);
}

void ContentBlockingAPI::OnFirstPartyBlockingCategoriesChanged(
    adblock_filter::BlockingCategories categories) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnFirstPartyBlockingCategoriesChanged::
          kEventName,
      vivaldi::content_blocking::OnFirstPartyBlockingCategoriesChanged::Create(
          ToVivaldiContentBlockingCategories(categories)),
      browser_context_);
}

void ContentBlockingAPI::OnFirstPartyBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    bool do_override) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnFirstPartyBlockingOverrideChanged::
          kEventName,
      vivaldi::content_blocking::OnFirstPartyBlockingOverrideChanged::Create(
          domain ? std::string(*domain) : std::string(kAllDomains),
          do_override),
      browser_context_);
}

void ContentBlockingAPI::OnNewBlockedUrlsReported(
    std::set<content::WebContents*> tabs_with_new_blocks) {
  std::vector<int> tab_ids;
  for (const auto* web_content : tabs_with_new_blocks) {
    tab_ids.push_back(
        VivaldiBrowserComponentWrapper::GetInstance()->ExtensionTabUtilGetTabId(
            web_content));
  }
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnUrlsBlocked::kEventName,
      vivaldi::content_blocking::OnUrlsBlocked::Create(tab_ids),
      browser_context_);
}

void ContentBlockingAPI::OnAllowAttributionChanged(
    content::WebContents* web_contents) {
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnAdAttributionDomainChanged::kEventName,
      vivaldi::content_blocking::OnAdAttributionDomainChanged::Create(
          VivaldiBrowserComponentWrapper::GetInstance()
              ->ExtensionTabUtilGetTabId(web_contents)),
      browser_context_);
}

void ContentBlockingAPI::OnNewAttributionTrackerAllowed(
    std::set<content::WebContents*> tabs_with_new_attribution_trackers) {
  std::vector<int> tab_ids;
  for (const auto* web_content : tabs_with_new_attribution_trackers) {
    tab_ids.push_back(
        VivaldiBrowserComponentWrapper::GetInstance()->ExtensionTabUtilGetTabId(
            web_content));
  }
  ::vivaldi::BroadcastEvent(
      vivaldi::content_blocking::OnAdAttributionTrackersAllowed::kEventName,
      vivaldi::content_blocking::OnAdAttributionTrackersAllowed::Create(
          tab_ids),
      browser_context_);
}

// KeyedService implementation.
void ContentBlockingAPI::Shutdown() {
  EventRouter::Get(browser_context_)->UnregisterObserver(this);
  adblock_filter::RuleService* rules_service =
      adblock_filter::RuleServiceFactory::GetForBrowserContext(
          browser_context_);
  if (rules_service) {
    rules_service->RemoveObserver(this);
    if (rules_service->IsLoaded()) {
      rules_service->GetStateAndLogs()->RemoveObserver(this);
      rules_service->GetRuleManager()->RemoveObserver(this);
    }
  }
}

AdBlockFunction::~AdBlockFunction() {
  StopObserving();
}
void AdBlockFunction::OnBrowserContextShutdown() {
  StopObserving();
}

void AdBlockFunction::StopObserving() {
  if (browser_context()) {
    adblock_filter::RuleService* rules_service =
        adblock_filter::RuleServiceFactory::GetForBrowserContext(
            browser_context());
    if (rules_service) {
      rules_service->RemoveObserver(this);
    }
  }
}

ExtensionFunction::ResponseAction AdBlockFunction::Run() {
  adblock_filter::RuleService* rules_service =
      adblock_filter::RuleServiceFactory::GetForBrowserContext(
          browser_context());

  if (!rules_service->IsLoaded()) {
    rules_service->AddObserver(this);
    return RespondLater();
  }

  return RunWithService(rules_service);
}

void AdBlockFunction::OnRuleServiceStateLoaded(
    adblock_filter::RuleService* rule_service) {
  rule_service->RemoveObserver(this);
  RunWithService(rule_service);
}

/*static*/
ExtensionFunction::ResponseValue AdBlockFunction::ValidationFailure(
    AdBlockFunction* function) {
  return function->BadMessage();
}

AdBlockFunction::ResponseAction
ContentBlockingSetAdBlockingCategoryNameFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::SetAdBlockingCategoryName::Params;
  std::optional<Params> params(Params::Create(args()));

  if (!rules_service->GetRuleManager()->SetAdBlockingCategoryName(
          FromVivaldiContentBlockingCategory(params->blocking_category),
          params->name)) {
    return RespondNow(Error("Unable to set this name for this category"));
  }
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingSetAdBlockingCategoryDescriptionFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::SetAdBlockingCategoryDescription::Params;
  std::optional<Params> params(Params::Create(args()));

  if (!rules_service->GetRuleManager()->SetAdBlockingCategoryDescription(
          *FromVivaldiContentBlockingCategory(params->blocking_category),
          params->description)) {
    return RespondNow(Error("Unable to set the description for this category"));
  }
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetBlockingCategoriesDetailsFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetBlockingCategoriesDetails::Results;
  using vivaldi::content_blocking::GetBlockingCategoriesDetails::Params;
  std::optional<Params> params(Params::Create(args()));

  const std::vector<adblock_filter::RuleManager::BlockingCategoryDetails>&
      details_list =
          rules_service->GetRuleManager()->GetBlockingCategoriesDetails(
              FromVivaldiContentBlockingCategoryGroup(params->group));
  std::vector<vivaldi::content_blocking::BlockingCategoryDetails> result;
  for (const auto& details : details_list) {
    result.emplace_back();
    result.back().blocking_category =
        ToVivaldiContentBlockingCategory(details.blocking_category);
    result.back().is_default = details.is_default;
    result.back().name = details.name;
    result.back().description = details.description;
  }
  return RespondNow(ArgumentList(Results::Create(result)));
}

AdBlockFunction::ResponseAction
ContentBlockingResetBlockingCategoryPresetsFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::ResetBlockingCategoryPresets::Params;
  std::optional<Params> params(Params::Create(args()));

  if (!rules_service->GetRuleManager()->ResetBlockingCategoryPresets(
          *FromVivaldiContentBlockingCategory(params->blocking_category),
          params->disable_custom_sources)) {
    return RespondNow(Error("Unable to reset this category"));
  }
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingAddRuleSourceFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::AddRuleSource::Params;
  namespace Results = vivaldi::content_blocking::AddRuleSource::Results;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource::Location source_location;
  if (params->location_is_file) {
    source_location = base::FilePath::FromUTF8Unsafe(params->location);
  } else {
    source_location = GURL(params->location);
  }

  base::expected<uint32_t, std::string> source_id =
      rules_service->GetRuleManager()->AddRulesSource(
          source_location,
          params->source_settings
              ? FromVivaldiContentBlockingRuleSourceSettings(
                    *params->source_settings)
              : adblock_filter::RuleSourceSettings(),
          FromVivaldiContentBlockingPurpose(params->purpose),
          FromVivaldiContentBlockingCategory(params->enable_for_category));

  if (source_id.has_value()) {
    return RespondNow(ArgumentList(Results::Create(*source_id)));
  }

  return RespondNow(Error(source_id.error()));
}

AdBlockFunction::ResponseAction
ContentBlockingSetRuleSourceSettingsFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::SetRuleSourceSettings::Params;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  source->UpdateSettings(
      FromVivaldiContentBlockingRuleSourceSettings(params->source_settings));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingSetRuleSourcePurposeFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::SetRuleSourcePurpose::Params;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  source->SetPurpose(FromVivaldiContentBlockingPurpose(params->purpose));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingEnableRuleSourceFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::EnableRuleSource::Params;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  return std::visit(
      absl::Overload{
          [&](adblock_filter::RuleSource::GroupWiseToggler* toggler) {
            if (params->for_category !=
                vivaldi::content_blocking::BlockingCategory::kNone) {
              return RespondNow(Error(
                  "The category must be omitted when enabling this source"));
            }
            toggler->Enable();
            return RespondNow(NoArguments());
          },
          [&](adblock_filter::RuleSource::CategoryWiseToggler* toggler) {
            if (params->for_category ==
                vivaldi::content_blocking::BlockingCategory::kNone) {
              return RespondNow(Error(
                  "A category must be specified when enabling this source"));
            }
            toggler->EnableForCategory(
                *FromVivaldiContentBlockingCategory(params->for_category));
            return RespondNow(NoArguments());
          }},
      source->GetTogglerTrait());
}

AdBlockFunction::ResponseAction
ContentBlockingDisableRuleSourceFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::DisableRuleSource::Params;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  return std::visit(
      absl::Overload{
          [&](adblock_filter::RuleSource::GroupWiseToggler* toggler) {
            if (params->for_category !=
                vivaldi::content_blocking::BlockingCategory::kNone) {
              return RespondNow(Error(
                  "The category must be omitted when disabling this source"));
            }
            toggler->Disable();
            return RespondNow(NoArguments());
          },
          [&](adblock_filter::RuleSource::CategoryWiseToggler* toggler) {
            if (params->for_category ==
                vivaldi::content_blocking::BlockingCategory::kNone) {
              return RespondNow(Error(
                  "A category must be specified when disabling this source"));
            }
            toggler->DisableForCategory(
                *FromVivaldiContentBlockingCategory(params->for_category));
            return RespondNow(NoArguments());
          }},
      source->GetTogglerTrait());
}

AdBlockFunction::ResponseAction
ContentBlockingFetchRuleSourceNowFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::FetchRuleSourceNow::Params;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  source->Fetch();

  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingDeleteRuleSourceFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::DeleteRuleSource::Params;
  std::optional<Params> params(Params::Create(args()));

  if (!rules_service->GetRuleManager()->DeleteRuleSource(params->source_id)) {
    return RespondNow(Error("Could not delete this source"));
  }

  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetRuleSourceFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetRuleSource::Params;
  namespace Results = vivaldi::content_blocking::GetRuleSource::Results;
  std::optional<Params> params(Params::Create(args()));

  adblock_filter::RuleSource* source =
      rules_service->GetRuleManager()->GetRuleSource(params->source_id);
  if (!source) {
    return RespondNow(Error("Source not found"));
  }

  return RespondNow(ArgumentList(
      Results::Create(ToVivaldiContentBlockingRuleSource(*source))));
}

AdBlockFunction::ResponseAction
ContentBlockingGetRuleSourcesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results = vivaldi::content_blocking::GetRuleSources::Results;
  std::map<uint32_t, const adblock_filter::RuleSource&> sources =
      rules_service->GetRuleManager()->GetRuleSources();

  std::vector<vivaldi::content_blocking::RuleSource> result;
  for (const auto& [id, source] : sources) {
    result.push_back(ToVivaldiContentBlockingRuleSource(source));
  }

  return RespondNow(ArgumentList(Results::Create(result)));
}

AdBlockFunction::ResponseAction
ContentBlockingSetGlobalBlockingCategoryFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::SetGlobalBlockingCategory::Params;
  std::optional<Params> params(Params::Create(args()));

  rules_service->GetRuleManager()->SetGlobalBlockingCategory(
      FromVivaldiContentBlockingCategoryGroup(params->group),
      FromVivaldiContentBlockingSelectedCategory(params->category));

  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetGlobalBlockingCategoriesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetGlobalBlockingCategories::Results;

  std::vector<Results::CategoriesType> result;

  const adblock_filter::SelectedCategories& selected_categories =
      rules_service->GetRuleManager()->GetGlobalBlockingCategories();

  for (auto [group, selected_category] : selected_categories) {
    result.emplace_back();
    result.back().group = ToVivaldiContentBlockingCategoryGroup(group);
    result.back().selected_category =
        ToVivaldiContentBlockingSelectedCategory(selected_category);
  }

  return RespondNow(ArgumentList(Results::Create(result)));
}

AdBlockFunction::ResponseAction
ContentBlockingOverrideBlockingCategoryForDomainFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::OverrideBlockingCategoryForDomain::Results;
  using vivaldi::content_blocking::OverrideBlockingCategoryForDomain::Params;
  std::optional<Params> params(Params::Create(args()));

  return RespondNow(ArgumentList(Results::Create(
      rules_service->GetRuleManager()->SetBlockingCategoryOverride(
          params->domain,
          FromVivaldiContentBlockingCategoryGroup(params->group),
          params->category.transform(
              FromVivaldiContentBlockingSelectedCategory)))));
}

AdBlockFunction::ResponseAction
ContentBlockingGetEffectiveBlockingCategoriesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetEffectiveBlockingCategories::Params;
  namespace Results =
      vivaldi::content_blocking::GetEffectiveBlockingCategories::Results;
  std::optional<Params> params(Params::Create(args()));

  std::vector<Results::CategoriesType> result;

  const adblock_filter::SelectedCategories& selected_categories =
      rules_service->GetRuleManager()->GetBlockingCategoriesForOrigin(
          url::Origin::Create(GURL(params->url)));

  for (auto [group, selected_category] : selected_categories) {
    result.emplace_back();
    result.back().group = ToVivaldiContentBlockingCategoryGroup(group);
    result.back().selected_category =
        ToVivaldiContentBlockingSelectedCategory(selected_category);
  }

  return RespondNow(ArgumentList(Results::Create(result)));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAllBlockingCategoryOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetAllBlockingCategoryOverrides::Results;
  using vivaldi::content_blocking::GetAllBlockingCategoryOverrides::Params;
  std::optional<Params> params(Params::Create(args()));

  std::vector<Results::OverridesType> results;

  for (const auto& [domain, selected_category] :
       rules_service->GetRuleManager()->GetAllBlockingCategoryOverrides(
           FromVivaldiContentBlockingCategoryGroup(params->group))) {
    Results::OverridesType categories_override;
    categories_override.domain = domain;
    categories_override.selected_category =
        ToVivaldiContentBlockingSelectedCategory(selected_category);
    results.push_back(std::move(categories_override));
  }

  return RespondNow(ArgumentList(Results::Create(results)));
}

AdBlockFunction::ResponseAction
ContentBlockingRemoveAllBlockingCategoryOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::RemoveAllBlockingCategoryOverrides::Params;
  std::optional<Params> params(Params::Create(args()));
  rules_service->GetRuleManager()->RemoveAllBlockingCategoryOverrides(
      FromVivaldiContentBlockingCategoryGroup(params->group));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingEnableDocumentBlockingForCategoryFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::EnableDocumentBlockingForCategory::Params;
  std::optional<Params> params(Params::Create(args()));

  rules_service->GetRuleManager()->EnableDocumentBlockingForCategory(
      *FromVivaldiContentBlockingCategory(params->blocking_category));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingDisableDocumentBlockingForCategoryFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::DisableDocumentBlockingForCategory::Params;
  std::optional<Params> params(Params::Create(args()));

  rules_service->GetRuleManager()->DisableDocumentBlockingForCategory(
      *FromVivaldiContentBlockingCategory(params->blocking_category));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetDocumentBlockingCategoriesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetDocumentBlockingCategories::Results;
  return RespondNow(
      ArgumentList(Results::Create(ToVivaldiContentBlockingCategories(
          rules_service->GetRuleManager()->GetDocumentBlockingCategories()))));
}

AdBlockFunction::ResponseAction
ContentBlockingOverrideDocumentBlockingForDomainFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::OverrideDocumentBlockingForDomain::Results;
  using vivaldi::content_blocking::OverrideDocumentBlockingForDomain::Params;
  std::optional<Params> params(Params::Create(args()));

  return RespondNow(ArgumentList(Results::Create(
      rules_service->GetRuleManager()->SetDocumentBlockingOverride(
          params->domain,
          params->do_override
              ? std::make_optional(adblock_filter::RuleManager::
                                       DocumentBlockingOverrideType::kPermanent)
              : std::nullopt))));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAllDocumentBlockingOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetAllDocumentBlockingOverrides::Results;
  std::vector<vivaldi::content_blocking::GetAllDocumentBlockingOverrides::
                  Results::OverridesType>
      document_blocking_overrides;

  for (const std::string& domain :
       rules_service->GetRuleManager()->GetAllDocumentBlockingOverrides()) {
    document_blocking_overrides.push_back({});
    document_blocking_overrides.back().domain = domain;
  }

  return RespondNow(ArgumentList(Results::Create(document_blocking_overrides)));
}

AdBlockFunction::ResponseAction
ContentBlockingRemoveAllDocumentBlockingOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  rules_service->GetRuleManager()->RemoveAllDocumentBlockingOverrides();
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetEffectiveDocumentBlockingOverrideFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetEffectiveDocumentBlockingOverride::Params;
  namespace Results =
      vivaldi::content_blocking::GetEffectiveDocumentBlockingOverride::Results;
  std::optional<Params> params(Params::Create(args()));

  return RespondNow(
      ArgumentList(Results::Create(ToVivaldiDocumentBlockingOverrideType(
          rules_service->GetRuleManager()->GetDocumentBlockingOverrideForOrigin(
              url::Origin::Create(GURL(params->url)))))));
}

AdBlockFunction::ResponseAction
ContentBlockingEnableFirstPartyBlockingForCategoryFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::EnableFirstPartyBlockingForCategory::Params;
  std::optional<Params> params(Params::Create(args()));

  rules_service->GetRuleManager()->EnableFirstPartyBlockingForCategory(
      *FromVivaldiContentBlockingCategory(params->blocking_category));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingDisableFirstPartyBlockingForCategoryFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::DisableFirstPartyBlockingForCategory::Params;
  std::optional<Params> params(Params::Create(args()));

  rules_service->GetRuleManager()->DisableFirstPartyBlockingForCategory(
      *FromVivaldiContentBlockingCategory(params->blocking_category));
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetFirstPartyBlockingCategoriesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetFirstPartyBlockingCategories::Results;
  return RespondNow(
      ArgumentList(Results::Create(ToVivaldiContentBlockingCategories(
          rules_service->GetRuleManager()
              ->GetFirstPartyBlockingCategories()))));
}

AdBlockFunction::ResponseAction
ContentBlockingOverrideFirstPartyBlockingForDomainFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::OverrideFirstPartyBlockingForDomain::Results;
  using vivaldi::content_blocking::OverrideFirstPartyBlockingForDomain::Params;
  std::optional<Params> params(Params::Create(args()));

  return RespondNow(ArgumentList(Results::Create(
      rules_service->GetRuleManager()->SetFirstPartyBlockingOverride(
          params->domain, params->do_override))));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAllFirstPartyBlockingOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  namespace Results =
      vivaldi::content_blocking::GetAllFirstPartyBlockingOverrides::Results;
  std::vector<vivaldi::content_blocking::GetAllFirstPartyBlockingOverrides::
                  Results::OverridesType>
      first_party_blocking_overrides;

  for (const std::string& domain :
       rules_service->GetRuleManager()->GetAllFirstPartyBlockingOverrides()) {
    first_party_blocking_overrides.push_back({});
    first_party_blocking_overrides.back().domain = domain;
  }

  return RespondNow(
      ArgumentList(Results::Create(first_party_blocking_overrides)));
}

AdBlockFunction::ResponseAction
ContentBlockingRemoveAllFirstPartyBlockingOverridesFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  rules_service->GetRuleManager()->RemoveAllFirstPartyBlockingOverrides();
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingGetEffectiveFirstPartyBlockingOverrideFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetEffectiveFirstPartyBlockingOverride::
      Params;
  namespace Results = vivaldi::content_blocking::
      GetEffectiveFirstPartyBlockingOverride::Results;
  std::optional<Params> params(Params::Create(args()));

  return RespondNow(ArgumentList(Results::Create(std::move(
      rules_service->GetRuleManager()->GetFirstPartyBlockingOverrideForOrigin(
          url::Origin::Create(GURL(params->url)))))));
}

AdBlockFunction::ResponseAction
ContentBlockingGetBlockedUrlsInfoFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetBlockedUrlsInfo::Params;
  namespace Results = vivaldi::content_blocking::GetBlockedUrlsInfo::Results;
  std::optional<Params> params(Params::Create(args()));

  std::vector<vivaldi::content_blocking::TabBlockedUrlsInfo>
      tab_blocked_urls_infos;

  for (auto tab_id : params->tab_ids) {
    content::WebContents* web_contents;
    if (VivaldiBrowserComponentWrapper::GetInstance()
            ->ExtensionTabUtilGetTabById(tab_id, browser_context(), true,
                                         &web_contents) &&
        web_contents) {
      adblock_filter::TabStateAndLogs* tab_state_and_logs =
          rules_service->GetStateAndLogs()->GetTabHelper(web_contents);
      if (!tab_state_and_logs)
        continue;

      const adblock_filter::TabStateAndLogs::TabBlockedUrlInfo&
          tab_blocked_urls_info = tab_state_and_logs->GetBlockedUrlsInfo();
      if (tab_blocked_urls_info.total_count == 0) {
        continue;
      }
      tab_blocked_urls_infos.emplace_back();
      tab_blocked_urls_infos.back().tab_id =
          VivaldiBrowserComponentWrapper::GetInstance()
              ->ExtensionTabUtilGetTabId(web_contents);
      tab_blocked_urls_infos.back().total_blocked_count =
          tab_blocked_urls_info.total_count;
      tab_blocked_urls_infos.back().total_blocked_per_purpose =
          ToVivaldiCountPerPurpose(tab_blocked_urls_info.count_per_purpose);

      for (const auto [purpose, blocked_urls] :
           tab_blocked_urls_info.blocked_urls) {
        tab_blocked_urls_infos.back().blocked_urls_info.emplace_back();
        tab_blocked_urls_infos.back().blocked_urls_info.back().purpose =
            ToVivaldiContentBlockingPurpose(purpose);
        for (const auto& [url, info] : blocked_urls) {
          tab_blocked_urls_infos.back()
              .blocked_urls_info.back()
              .urls_blocked.emplace_back();
          tab_blocked_urls_infos.back()
              .blocked_urls_info.back()
              .urls_blocked.back()
              .url = url;
          tab_blocked_urls_infos.back()
              .blocked_urls_info.back()
              .urls_blocked.back()
              .blocked_count = info.blocked_count;
        }
      }
    }
  }

  return RespondNow(ArgumentList(Results::Create(tab_blocked_urls_infos)));
}

void ContentBlockingGetAdBlockingStatsFunction::OnStatsDataLoaded(
    std::unique_ptr<adblock_filter::StatsData> data) {
  namespace Results = vivaldi::content_blocking::GetAdBlockingStats::Results;

  if (!data) {
    RespondWithError("Invalid data recieved.");
    return;
  }

  const auto& host_entries = data->HostEntries();
  const auto& for_domain_entries = data->ForDomainEntries();
  const auto reporting_start = data->ReportingStart();

  vivaldi::content_blocking::AdBlockingStatsData results;

  results.reporting_start = reporting_start.InMillisecondsFSinceUnixEpoch();
  results.total_blocked_per_purpose =
      ToVivaldiCountPerPurpose(data->TotalRequestsBlocked());
  results.blocked_domains = ToVivaldiBlockedCounter(host_entries);
  results.blocked_for_origin = ToVivaldiBlockedCounter(for_domain_entries);

  Respond(ArgumentList(Results::Create(results)));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAdBlockingStatsFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  const auto* stats_store = rules_service->GetStatsStore();
  if (!stats_store) {
    return RespondNow(Error("Stats store invalid."));
  }

  using vivaldi::content_blocking::GetAdBlockingStats::Params;
  std::optional<Params> params(Params::Create(args()));

  std::optional<int> number_of_days = params->number_of_days;
  base::Time interval_time;

  if (number_of_days) {
    if (number_of_days <= 0) {
      return RespondNow(Error(
          "Number of days must be a strictly positive integer when provided."));
    }
    interval_time = base::Time::Now() - base::Days(*number_of_days);
  } else {
    interval_time = base::Time::UnixEpoch();
  }

  stats_store->GetStatsData(
      interval_time, base::Time::Now(),
      base::BindOnce(
          &ContentBlockingGetAdBlockingStatsFunction::OnStatsDataLoaded, this));

  return RespondLater();
}

AdBlockFunction::ResponseAction
ContentBlockingClearAdBlockingStatsFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  auto* stats_store = rules_service->GetStatsStore();
  if (stats_store) {
    stats_store->ClearStatsData(base::Time::UnixEpoch(), base::Time::Now());
  }
  return RespondNow(NoArguments());
}

AdBlockFunction::ResponseAction
ContentBlockingIsExemptByPartnerURLFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::IsExemptByPartnerURL::Params;
  namespace Results = vivaldi::content_blocking::IsExemptByPartnerURL::Results;
  std::optional<Params> params(Params::Create(args()));

  GURL url{params->url};
  int tab_id{params->tab_id};
  vivaldi::content_blocking::URLPartnerInfo url_partner_info;
  url_partner_info.status = false;

  content::WebContents* web_contents;
  if (VivaldiBrowserComponentWrapper::GetInstance()->ExtensionTabUtilGetTabById(
          tab_id, browser_context(), true, &web_contents) &&
      web_contents) {
    url_partner_info.status =
        rules_service->HasDocumentActivationFromPartnerRule(web_contents);
  }

  // detect template name based on url
  auto* templateURLService = TemplateURLServiceFactory::GetForProfile(
      Profile::FromBrowserContext(browser_context()));
  TemplateURL* templateURL =
      templateURLService->GetTemplateURLForHost(url.GetHost());

  if (templateURL)
    url_partner_info.name = base::UTF16ToUTF8(templateURL->short_name());

  return RespondNow(ArgumentList(Results::Create(url_partner_info)));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAdAttributionDomainFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetAdAttributionDomain::Params;
  namespace Results =
      vivaldi::content_blocking::GetAdAttributionDomain::Results;
  std::optional<Params> params(Params::Create(args()));
  std::vector<vivaldi::content_blocking::AdAttributionDomain>
      tab_attribution_domains;

  for (auto tab_id : params->tab_ids) {
    content::WebContents* web_contents;
    if (!VivaldiBrowserComponentWrapper::GetInstance()
             ->ExtensionTabUtilGetTabById(tab_id, browser_context(), true,
                                          &web_contents) ||
        !web_contents) {
      continue;
    }
    adblock_filter::TabStateAndLogs* tab_state_and_logs =
        rules_service->GetStateAndLogs()->GetTabHelper(web_contents);
    if (!tab_state_and_logs) {
      continue;
    }
    vivaldi::content_blocking::AdAttributionDomain attribution_for_tab;
    attribution_for_tab.tab_id = tab_id;
    attribution_for_tab.domain =
        tab_state_and_logs->GetCurrentAdLandingDomain();
    attribution_for_tab.active = tab_state_and_logs->IsOnAdLandingSite();
    tab_attribution_domains.push_back(std::move(attribution_for_tab));
  }
  return RespondNow(ArgumentList(Results::Create(tab_attribution_domains)));
}

AdBlockFunction::ResponseAction
ContentBlockingGetAdAttributionAllowedTrackersFunction::RunWithService(
    adblock_filter::RuleService* rules_service) {
  using vivaldi::content_blocking::GetAdAttributionAllowedTrackers::Params;
  namespace Results =
      vivaldi::content_blocking::GetAdAttributionAllowedTrackers::Results;
  std::optional<Params> params(Params::Create(args()));
  std::vector<vivaldi::content_blocking::AllowedAdAttributionTrackers>
      allowed_ad_attribution_trackers;

  for (auto tab_id : params->tab_ids) {
    content::WebContents* web_contents;
    if (!VivaldiBrowserComponentWrapper::GetInstance()
             ->ExtensionTabUtilGetTabById(tab_id, browser_context(), true,
                                          &web_contents) ||
        !web_contents) {
      continue;
    }
    adblock_filter::TabStateAndLogs* tab_state_and_logs =
        rules_service->GetStateAndLogs()->GetTabHelper(web_contents);

    if (!tab_state_and_logs) {
      continue;
    }
    vivaldi::content_blocking::AllowedAdAttributionTrackers
        allowed_ad_attribution_trackers_for_tab;
    allowed_ad_attribution_trackers_for_tab.tab_id = tab_id;
    allowed_ad_attribution_trackers_for_tab.tracker_urls =
        std::vector<std::string>(
            tab_state_and_logs->GetAllowedAttributionTrackers().begin(),
            tab_state_and_logs->GetAllowedAttributionTrackers().end());
    allowed_ad_attribution_trackers.push_back(
        std::move(allowed_ad_attribution_trackers_for_tab));
  }

  return RespondNow(
      ArgumentList(Results::Create(allowed_ad_attribution_trackers)));
}

AdBlockFunction::ResponseAction ContentBlockingGetPurposeNamesFunction::Run() {
  namespace Results = vivaldi::content_blocking::GetPurposeNames::Results;

  base::NoDestructor<base::ListValue> results([]() {
    std::vector<Results::Purpose_namesType> results;

    for (const auto [purpose, name] :
         adblock_filter::RuleSource::GetPurposeName()) {
      results.emplace_back();
      results.back().purpose = ToVivaldiContentBlockingPurpose(purpose);
      results.back().name = name;
    }
    return Results::Create(results);
  }());

  return RespondNow(ArgumentList(results->Clone()));
}
}  // namespace extensions
