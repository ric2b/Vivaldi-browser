// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/public/content/android/adblock_types_android.h"

#include "base/android/jni_string.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/jni_zero/jni_zero.h"
#include "url/android/gurl_android.h"

// Must come after all headers that specialize FromJniType() / ToJniType().
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/BlockingCategoryDetails_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/NativeEnums_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/ParsedMetadata_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/PresetDetails_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/RuleSourceSettings_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/RuleSource_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/SelectedCategory_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/StatsData_jni.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/StatsEntry_jni.h"

namespace adblock_filter {

namespace {
std::map<RuleSource::Purpose, int64_t> ConvertStatsCounts(
    RuleSource::PurposeArray<int64_t> counts) {
  std::map<RuleSource::Purpose, int64_t> java_counts;
  for (const auto [purpose, count] : counts) {
    java_counts[purpose] = count;
  }

  return java_counts;
}
}  // namespace

jni_zero::ScopedJavaLocalRef<jobject> StringToBitSet(JNIEnv* env,
                                                     std::string str) {
  return Java_NativeEnums_createBitSet(env, str);
}

std::vector<int> GetBitsetInts(JNIEnv* env,
                               const jni_zero::JavaRef<jobject>& bitset) {
  return Java_NativeEnums_getBitsetInts(env, bitset);
}

SelectedCategory FromJavaSelectedCategory(
    JNIEnv* env,
    const jni_zero::JavaRef<jobject>& selected_category) {
  return SelectedCategory{
      .blocking_category =
          Java_SelectedCategory_getBlockingCategory(env, selected_category)};
}
jni_zero::ScopedJavaLocalRef<jobject> ToJavaSelectedCategory(
    JNIEnv* env,
    const SelectedCategory& selected_category) {
  return SelectedCategoryJni::New(env, selected_category.blocking_category);
}

RuleSourceSettings FromJavaRuleSourceSettings(
    JNIEnv* env,
    const jni_zero::JavaRef<jobject>& rule_sourcesettings) {
  return RuleSourceSettings(
      Java_RuleSourceSettings_getAllowAbpSnippets(env, rule_sourcesettings),
      Java_RuleSourceSettings_getNakedHostnameIsPureHost(env,
                                                         rule_sourcesettings),
      Java_RuleSourceSettings_getUseWholeDocumentAllow(env,
                                                       rule_sourcesettings),
      Java_RuleSourceSettings_getPureHostIsDocumentBlock(env,
                                                         rule_sourcesettings));
}
jni_zero::ScopedJavaLocalRef<jobject> ToJavaRuleSourceSettings(
    JNIEnv* env,
    const RuleSourceSettings& rule_sourcesettings) {
  return RuleSourceSettingsJni::New(
      env, rule_sourcesettings.allow_abp_snippets,
      rule_sourcesettings.naked_hostname_is_pure_host,
      rule_sourcesettings.use_whole_document_allow,
      rule_sourcesettings.pure_host_is_document_block);
}

jni_zero::ScopedJavaLocalRef<jobject> ToJavaBlockingCategoryDetails(
    JNIEnv* env,
    const RuleManager::BlockingCategoryDetails& blocking_category_details) {
  return BlockingCategoryDetailsJni::New(
      env, blocking_category_details.blocking_category,
      blocking_category_details.name, blocking_category_details.description,
      blocking_category_details.is_default);
}

jni_zero::ScopedJavaLocalRef<jobject> ToJavaRuleSource(
    JNIEnv* env,
    const RuleSource& rule_source) {
  jni_zero::ScopedJavaGlobalRef<JPresetDetails> j_preset_details = nullptr;
  const RuleSource::PresetDetails* preset_details =
      rule_source.GetPresetDetails();
  if (preset_details) {
    j_preset_details.Reset(PresetDetailsJni::New(
        env, preset_details->HasToggleGroup(), preset_details->GetDescription(),
        preset_details->GetCountries(), preset_details->GetLanguages(),
        preset_details->GetOtherPurposes(), preset_details->GetIndex(),
        preset_details->GetMatchesCurrentLocale()));
  }

  jni_zero::ScopedJavaGlobalRef<JParsedMetadata> j_parsed_metadata = nullptr;
  const std::optional<ParsedMetadata>& parsed_metadata =
      rule_source.GetParsedMetadata();
  if (parsed_metadata) {
    j_parsed_metadata.Reset(ParsedMetadataJni::New(
        env, parsed_metadata->mirrored_from, parsed_metadata->homepage,
        parsed_metadata->license,
        parsed_metadata->expires.transform(
            [](const base::TimeDelta& t) { return t.InHours(); }),
        parsed_metadata->version, parsed_metadata->valid_rules,
        parsed_metadata->unsupported_rules, parsed_metadata->invalid_rules));
  }

  return RuleSourceJni::New(
      env, rule_source.GetId(), rule_source.GetPrintableSourceLocation(),
      rule_source.GetSettings(), rule_source.GetCategoryGroup(),
      rule_source.GetEnabledForCategories(), rule_source.GetPurpose(),
      rule_source.GetTitle(), j_parsed_metadata, j_preset_details,
      rule_source.GetLastUpdateTime().transform(
          [](const base::Time& t) { return t.InMillisecondsSinceUnixEpoch(); }),
      rule_source.GetDownloadResult(), rule_source.GetReadResult(),
      rule_source.GetErrorLevel(), rule_source.IsFetching());
}

jni_zero::ScopedJavaLocalRef<jobject> ToJavaStatsEntry(
    JNIEnv* env,
    const StatsData::Entry stats_entry) {
  return StatsEntryJni::New(env, stats_entry.total_count, stats_entry.host,
                            ConvertStatsCounts(stats_entry.counts));
}

jni_zero::ScopedJavaLocalRef<jobject> ToJavaStatsData(
    JNIEnv* env,
    const StatsData& stats_data) {
  return StatsDataJni::New(
      env, stats_data.ReportingStart().InMillisecondsFSinceUnixEpoch(),
      stats_data.ForDomainEntries(), stats_data.HostEntries(),
      ConvertStatsCounts(stats_data.TotalRequestsBlocked()));
}

}  // namespace adblock_filter
