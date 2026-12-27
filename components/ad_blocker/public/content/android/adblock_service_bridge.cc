// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "components/ad_blocker/public/content/android/adblock_service_bridge.h"

#include "base/android/callback_android.h"
#include "base/android/jni_string.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "build/build_config.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/content/android/adblock_types_android.h"
#include "components/ad_blocker/public/core/adblock_rule_source.h"
#include "components/ad_blocker/public/core/adblock_stats_store.h"
#include "content/public/browser/web_contents.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "third_party/jni_zero/jni_zero.h"

// Must come after all headers that specialize FromJniType() / ToJniType().
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/AdblockServiceBridge_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/StatsData_jni.h"

namespace adblock_filter {

AdblockServiceBridge::AdblockServiceBridge(RuleService* rules_service)
    : rules_service_(rules_service) {}

AdblockServiceBridge::~AdblockServiceBridge() = default;

jni_zero::ScopedJavaLocalRef<JAdblockServiceBridge>
AdblockServiceBridge::GetJavaObject() {
  JNIEnv* env = base::android::AttachCurrentThread();
  if (!java_ref_) {
    java_ref_.Reset(
        AdblockServiceBridgeJni::New(env, reinterpret_cast<intptr_t>(this)));
    rules_service_->AddObserver(this);
    if (rules_service_->IsLoaded()) {
      OnRuleServiceStateLoaded(rules_service_);
    }
  }
  return jni_zero::ScopedJavaLocalRef<JAdblockServiceBridge>(java_ref_);
}

void AdblockServiceBridge::SetAdBlockingCategoryName(
    JNIEnv* env,
    std::optional<BlockingCategory> blocking_category,
    std::optional<std::string> name) {
  rules_service_->GetRuleManager()->SetAdBlockingCategoryName(blocking_category,
                                                              std::move(name));
}

void AdblockServiceBridge::SetAdBlockingCategoryDescription(
    JNIEnv* env,
    BlockingCategory blocking_category,
    std::string description) {
  rules_service_->GetRuleManager()->SetAdBlockingCategoryDescription(
      blocking_category, std::move(description));
}

std::vector<RuleManager::BlockingCategoryDetails>
AdblockServiceBridge::GetBlockingCategoryDetails(JNIEnv* env,
                                                 CategoryGroup group) {
  std::vector<std::optional<std::string>> result(
      std::to_underlying(BlockingCategory::kLast) + 1);
  return rules_service_->GetRuleManager()->GetBlockingCategoriesDetails(group);
}

void AdblockServiceBridge::ResetBlockingCategoryPresets(
    JNIEnv* env,
    BlockingCategory blocking_category,
    bool disable_custom_sources) {
  rules_service_->GetRuleManager()->ResetBlockingCategoryPresets(
      blocking_category, disable_custom_sources);
}

std::optional<int64_t> AdblockServiceBridge::AddRuleSource(
    JNIEnv* env,
    const std::string& location,
    bool location_is_file,
    const std::optional<BlockingCategory>& enable_for_category,
    const std::optional<RuleSourceSettings>& settings,
    const std::optional<RuleSource::Purpose>& purpose) {
  RuleSource::Location source_location;
  if (location_is_file) {
    source_location = base::FilePath::FromUTF8Unsafe(location);
  } else {
    source_location = GURL(location);
  }

  base::expected<uint32_t, std::string> result =
      rules_service_->GetRuleManager()->AddRulesSource(
          source_location, settings.value_or(RuleSourceSettings()),
          purpose.value_or(RuleSource::Purpose::kOther), enable_for_category);

  if (result.has_value()) {
    return *result;
  }

  Java_AdblockServiceBridge_onAddSourceError(env, java_ref_, result.error());

  return std::nullopt;
}

void AdblockServiceBridge::DeleteRuleSource(JNIEnv* env, jlong source_id) {
  if (!base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    // Same as trying to delete a non-existen source.
    return;
  }
  rules_service_->GetRuleManager()->DeleteRuleSource(
      base::checked_cast<uint32_t>(source_id));
}

std::map<int64_t, const RuleSource&> AdblockServiceBridge::GetRuleSources(
    JNIEnv* env) {
  return rules_service_->GetRuleManager()->GetRuleSourcesInt64t();
}

const RuleSource* AdblockServiceBridge::GetRuleSource(JNIEnv* env,
                                                      jlong source_id) {
  if (!base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    // Same as trying to get a non-existen source.
    return nullptr;
  }
  return rules_service_->GetRuleManager()->GetRuleSource(
      base::checked_cast<uint32_t>(source_id));
}

void AdblockServiceBridge::FetchRuleSourceNow(JNIEnv* env, jlong source_id) {
  if (base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    // Same as trying to get a non-existen source.
    rules_service_->GetRuleManager()
        ->GetRuleSource(base::checked_cast<uint32_t>(source_id))
        ->Fetch();
  }
}

void AdblockServiceBridge::SetRuleSourcePurpose(JNIEnv* env,
                                                jlong source_id,
                                                RuleSource::Purpose purpose) {
  if (base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    // Same as trying to get a non-existen source.
    rules_service_->GetRuleManager()
        ->GetRuleSource(base::checked_cast<uint32_t>(source_id))
        ->SetPurpose(purpose);
  }
}

void AdblockServiceBridge::SetRuleSourceSettings(JNIEnv* env,
                                                 jlong source_id,
                                                 RuleSourceSettings settings) {
  if (base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    // Same as trying to get a non-existen source.
    rules_service_->GetRuleManager()
        ->GetRuleSource(base::checked_cast<uint32_t>(source_id))
        ->UpdateSettings(std::move(settings));
  }
}

void AdblockServiceBridge::EnableRuleSource(
    JNIEnv* env,
    jlong source_id,
    std::optional<BlockingCategory> blocking_category) {
  if (!base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    return;
  }
  // Same as trying to get a non-existen source.
  std::visit(absl::Overload{[&](RuleSource::CategoryWiseToggler* toggler) {
                              CHECK(blocking_category);
                              toggler->EnableForCategory(*blocking_category);
                            },
                            [&](RuleSource::GroupWiseToggler* toggler) {
                              CHECK(!blocking_category);
                              toggler->Enable();
                            }},
             rules_service_->GetRuleManager()
                 ->GetRuleSource(base::checked_cast<uint32_t>(source_id))
                 ->GetTogglerTrait());
}

void AdblockServiceBridge::DisableRuleSource(
    JNIEnv* env,
    jlong source_id,
    std::optional<BlockingCategory> blocking_category) {
  if (!base::IsValueInRangeForNumericType<uint32_t>(source_id)) {
    return;
  }
  // Same as trying to get a non-existen source.
  std::visit(absl::Overload{[&](RuleSource::CategoryWiseToggler* toggler) {
                              CHECK(blocking_category);
                              toggler->DisableForCategory(*blocking_category);
                            },
                            [&](RuleSource::GroupWiseToggler* toggler) {
                              CHECK(!blocking_category);
                              toggler->Disable();
                            }},
             rules_service_->GetRuleManager()
                 ->GetRuleSource(base::checked_cast<uint32_t>(source_id))
                 ->GetTogglerTrait());
}

void AdblockServiceBridge::SetGlobalBlockingCategory(
    JNIEnv* env,
    CategoryGroup group,
    SelectedCategory category) {
  return rules_service_->GetRuleManager()->SetGlobalBlockingCategory(group,
                                                                     category);
}

std::map<CategoryGroup, SelectedCategory>
AdblockServiceBridge::GetGlobalBlockingCategories(JNIEnv* env) {
  std::map<CategoryGroup, SelectedCategory> result;
  std::ranges::transform(
      rules_service_->GetRuleManager()->GetGlobalBlockingCategories(),
      std::inserter(result, result.end()), [](auto item) { return item; });
  return result;
}

bool AdblockServiceBridge::SetBlockingCategoryOverride(
    JNIEnv* env,
    const std::string& domain,
    CategoryGroup group,
    std::optional<SelectedCategory> category) {
  return rules_service_->GetRuleManager()->SetBlockingCategoryOverride(
      domain, group, category);
}

std::map<std::string, SelectedCategory>
AdblockServiceBridge::GetAllBlockingCategoryOverrides(JNIEnv* env,
                                                      CategoryGroup group) {
  return rules_service_->GetRuleManager()->GetAllBlockingCategoryOverrides(
      group);
}

void AdblockServiceBridge::RemoveAllBlockingCategoryOverrides(
    JNIEnv* env,
    CategoryGroup group) {
  return rules_service_->GetRuleManager()->RemoveAllBlockingCategoryOverrides(
      group);
}

std::map<CategoryGroup, SelectedCategory>
AdblockServiceBridge::GetBlockingCategoriesForOrigin(
    JNIEnv* env,
    const url::Origin& origin) {
  std::map<CategoryGroup, SelectedCategory> result;
  std::ranges::transform(
      rules_service_->GetRuleManager()->GetBlockingCategoriesForOrigin(origin),
      std::inserter(result, result.end()), [](auto item) { return item; });
  return result;
}

void AdblockServiceBridge::EnableDocumentBlockingForCategory(
    JNIEnv* env,
    BlockingCategory category) {
  rules_service_->GetRuleManager()->EnableDocumentBlockingForCategory(category);
}

void AdblockServiceBridge::DisableDocumentBlockingForCategory(
    JNIEnv* env,
    BlockingCategory category) {
  rules_service_->GetRuleManager()->DisableDocumentBlockingForCategory(
      category);
}

BlockingCategories AdblockServiceBridge::GetDocumentBlockingCategories(
    JNIEnv* env) {
  return rules_service_->GetRuleManager()->GetDocumentBlockingCategories();
}

bool AdblockServiceBridge::SetDocumentBlockingOverride(
    JNIEnv* env,
    const std::string& domain,
    bool do_override) {
  return rules_service_->GetRuleManager()->SetDocumentBlockingOverride(
      domain, do_override
                  ? std::make_optional(
                        RuleManager::DocumentBlockingOverrideType::kPermanent)
                  : std::nullopt);
}

std::vector<std::string> AdblockServiceBridge::GetAllDocumentBlockingOVerrides(
    JNIEnv* env) {
  RuleManager::OverridesSet document_blocking_overrides =
      rules_service_->GetRuleManager()->GetAllDocumentBlockingOverrides();
  return std::vector<std::string>(document_blocking_overrides.begin(),
                                  document_blocking_overrides.end());
}

void AdblockServiceBridge::RemoveAllDocumentBlockingOverrides(JNIEnv* env) {
  rules_service_->GetRuleManager()->RemoveAllDocumentBlockingOverrides();
}

std::optional<RuleManager::DocumentBlockingOverrideType>
AdblockServiceBridge::GetDocumentBlockingOverrideForOrigin(
    JNIEnv* env,
    const url::Origin& origin) {
  return rules_service_->GetRuleManager()->GetDocumentBlockingOverrideForOrigin(
      origin);
}

void AdblockServiceBridge::EnableFirstPartyBlockingForCategory(
    JNIEnv* env,
    BlockingCategory category) {
  rules_service_->GetRuleManager()->EnableFirstPartyBlockingForCategory(
      category);
}

void AdblockServiceBridge::DisableFirstPartyBlockingForCategory(
    JNIEnv* env,
    BlockingCategory category) {
  rules_service_->GetRuleManager()->DisableFirstPartyBlockingForCategory(
      category);
}

BlockingCategories AdblockServiceBridge::GetFirstPartyBlockingCategories(
    JNIEnv* env) {
  return rules_service_->GetRuleManager()->GetFirstPartyBlockingCategories();
}

bool AdblockServiceBridge::SetFirstPartyBlockingOverride(
    JNIEnv* env,
    const std::string& domain,
    bool do_override) {
  return rules_service_->GetRuleManager()->SetFirstPartyBlockingOverride(
      domain, do_override);
}

std::vector<std::string>
AdblockServiceBridge::GetAllFirstPartyBlockingOVerrides(JNIEnv* env) {
  RuleManager::OverridesSet first_party_blocking_overrides =
      rules_service_->GetRuleManager()->GetAllFirstPartyBlockingOverrides();
  return std::vector<std::string>(first_party_blocking_overrides.begin(),
                                  first_party_blocking_overrides.end());
}

void AdblockServiceBridge::RemoveAllFirstPartyBlockingOverrides(JNIEnv* env) {
  rules_service_->GetRuleManager()->RemoveAllFirstPartyBlockingOverrides();
}

bool AdblockServiceBridge::GetFirstPartyBlockingOverrideForOrigin(
    JNIEnv* env,
    const url::Origin& origin) {
  return rules_service_->GetRuleManager()
      ->GetFirstPartyBlockingOverrideForOrigin(origin);
}

std::map<std::optional<RuleSource::Purpose>,
         std::map<std::optional<std::string>, int64_t>>
AdblockServiceBridge::GetBlockedUrlsInfo(JNIEnv* env,
                                         content::WebContents* web_contents) {
  adblock_filter::TabStateAndLogs* tab_state_and_logs =
      rules_service_->GetStateAndLogs()->GetTabHelper(web_contents);

  std::map<std::optional<RuleSource::Purpose>,
           std::map<std::optional<std::string>, int64_t>>
      result;

  if (!tab_state_and_logs) {
    result[std::nullopt][std::nullopt] = 0;
    for (RuleSource::Purpose purpose : RuleSource::Purposes::All()) {
      result[purpose][std::nullopt] = 0;
    }
    return result;
  }

  const TabStateAndLogs::TabBlockedUrlInfo& blocked_urls =
      tab_state_and_logs->GetBlockedUrlsInfo();

  result[std::nullopt][std::nullopt] = blocked_urls.total_count;
  for (const auto [purpose, count] : blocked_urls.count_per_purpose) {
    result[purpose][std::nullopt] = count;
  }

  for (const auto [purpose, urls_for_purpose] : blocked_urls.blocked_urls) {
    for (const auto& [url, info] : urls_for_purpose) {
      result[purpose][url] = info.blocked_count;
    }
  }

  return result;
}

std::string AdblockServiceBridge::GetAdAtributionDomain(
    JNIEnv* env,
    content::WebContents* web_contents) {
  adblock_filter::TabStateAndLogs* tab_state_and_logs =
      rules_service_->GetStateAndLogs()->GetTabHelper(web_contents);
  if (!tab_state_and_logs) {
    return "";
  }

  return tab_state_and_logs->GetCurrentAdLandingDomain();
}

bool AdblockServiceBridge::IsAdAttributionActive(
    JNIEnv* env,
    content::WebContents* web_contents) {
  adblock_filter::TabStateAndLogs* tab_state_and_logs =
      rules_service_->GetStateAndLogs()->GetTabHelper(web_contents);
  if (!tab_state_and_logs) {
    return false;
  }

  return tab_state_and_logs->IsOnAdLandingSite();
}

std::vector<std::string> AdblockServiceBridge::GetAllowedAdAttributionTrackers(
    JNIEnv* env,
    content::WebContents* web_contents) {
  adblock_filter::TabStateAndLogs* tab_state_and_logs =
      rules_service_->GetStateAndLogs()->GetTabHelper(web_contents);
  if (!tab_state_and_logs) {
    return std::vector<std::string>();
  }
  std::set<std::string> allowed_trackers =
      tab_state_and_logs->GetAllowedAttributionTrackers();

  return std::vector<std::string>(allowed_trackers.begin(),
                                  allowed_trackers.end());
}

bool AdblockServiceBridge::IsShowingPartnerAds(
    JNIEnv* env,
    content::WebContents* web_contents) {
  return rules_service_->HasDocumentActivationFromPartnerRule(web_contents);
}

void AdblockServiceBridge::GetStatsData(
    JNIEnv* env,
    jlong begin_time,
    jlong end_time,
    base::OnceCallback<void(const StatsData&)> callback) {
  rules_service_->GetStatsStore()->GetStatsData(
      base::Time::FromMillisecondsSinceUnixEpoch(begin_time),
      base::Time::FromMillisecondsSinceUnixEpoch(end_time),
      base::BindOnce(
          [](JNIEnv* env,
             base::OnceCallback<void(const StatsData&)> java_callback,
             std::unique_ptr<adblock_filter::StatsData> stats_data) {
            std::move(java_callback).Run(*stats_data);
          },
          env, std::move(callback)));
}

void AdblockServiceBridge::ClearStatsData(JNIEnv* env,
                                          jlong begin_time,
                                          jlong end_time) {
  rules_service_->GetStatsStore()->ClearStatsData(
      base::Time::FromMillisecondsSinceUnixEpoch(begin_time),
      base::Time::FromMillisecondsSinceUnixEpoch(end_time));
}

void AdblockServiceBridge::OnRuleServiceStateLoaded(RuleService* rule_service) {
  JNIEnv* env = base::android::AttachCurrentThread();
  rule_service->GetRuleManager()->AddObserver(this);
  rule_service->GetStateAndLogs()->AddObserver(this);

  Java_AdblockServiceBridge_onAdblockServiceLoaded(env, java_ref_);
}

void AdblockServiceBridge::OnRuleSourceUpdated(const RuleSource& rule_source) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onRuleSourceUpdated(env, java_ref_,
                                                rule_source.GetId());
}

void AdblockServiceBridge::OnRuleSourceRemoved(uint32_t source_id) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onRuleSourceDeleted(env, java_ref_, source_id);
}

void AdblockServiceBridge::OnBlockingCategoryNameChanged(
    BlockingCategory category,
    bool was_added,
    const std::optional<std::string>& name) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onBlockingCategoryNameChanged(
      env, java_ref_, category, was_added, name);
}

void AdblockServiceBridge::OnBlockingCategoryDescriptionChanged(
    BlockingCategory category,
    const std::string& description) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onBlockingCategoryDescriptionChanged(
      env, java_ref_, category, description);
}

void AdblockServiceBridge::OnGlobalBlockingCategoryChanged(
    CategoryGroup group,
    SelectedCategory category) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onGlobalBlockingCategoryChanged(env, java_ref_,
                                                            group, category);
}

void AdblockServiceBridge::OnBlockingCategoryOverrideChanged(
    CategoryGroup group,
    const std::optional<std::string_view> domain,
    std::optional<SelectedCategory> category) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onBlockingCategoryOverridesChanged(
      env, java_ref_, group,
      domain.transform([](auto& view) { return std::string(view); }), category);
}

void AdblockServiceBridge::OnDocumentBlockingCategoriesChanged(
    BlockingCategories categories) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onDocumentBlockingCategoriesChanged(env, java_ref_,
                                                                categories);
}

void AdblockServiceBridge::OnDocumentBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    std::optional<RuleManager::DocumentBlockingOverrideType> do_override) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onDocumentBlockingOverridesChanged(
      env, java_ref_,
      domain.transform([](auto& view) { return std::string(view); }),
      do_override);
}

void AdblockServiceBridge::OnFirstPartyBlockingCategoriesChanged(
    BlockingCategories categories) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onFirstPartyBlockingCategoriesChanged(
      env, java_ref_, categories);
}

void AdblockServiceBridge::OnFirstPartyBlockingOverrideChanged(
    const std::optional<std::string_view> domain,
    bool do_override) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onFirstPartyBlockingOverridesChanged(
      env, java_ref_,
      domain.transform([](auto& view) { return std::string(view); }),
      do_override);
}

void AdblockServiceBridge::OnNewBlockedUrlsReported(
    std::set<content::WebContents*> tabs_with_new_blocks) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onNewBlockedUrlsReported(
      env, java_ref_,
      std::vector<content::WebContents*>(tabs_with_new_blocks.begin(),
                                         tabs_with_new_blocks.end()));
}

void AdblockServiceBridge::OnAllowAttributionChanged(
    content::WebContents* web_contents) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onAllowAttributionChanged(env, java_ref_,
                                                      web_contents);
}

void AdblockServiceBridge::OnNewAttributionTrackerAllowed(
    std::set<content::WebContents*> tabs_with_new_attribution_trackers) {
  JNIEnv* env = base::android::AttachCurrentThread();
  Java_AdblockServiceBridge_onNewAttributionTrackerAllowed(
      env, java_ref_,
      std::vector<content::WebContents*>(
          tabs_with_new_attribution_trackers.begin(),
          tabs_with_new_attribution_trackers.end()));
}

std::map<RuleSource::Purpose, std::string>
JNI_AdblockServiceBridge_GetPurposeNames(JNIEnv* env) {
  base::NoDestructor<std::map<RuleSource::Purpose, std::string>> results([]() {
    std::map<RuleSource::Purpose, std::string> results;
    for (const auto [purpose, name] : RuleSource::GetPurposeName()) {
      results[purpose] = name;
    }
    return results;
  }());
  return *results;
}

}  // namespace adblock_filter

DEFINE_JNI_FOR_AdblockServiceBridge()
