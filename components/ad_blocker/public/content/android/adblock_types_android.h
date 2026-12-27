// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ANDROID_ADBLOCK_CONVERTERS_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ANDROID_ADBLOCK_CONVERTERS_H_

#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/ad_blocker/public/core/adblock_rule_source.h"
#include "components/ad_blocker/public/core/adblock_stats_data.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/jni_zero/jni_zero.h"

#if BUILDFLAG(IS_ANDROID)

namespace adblock_filter {
jni_zero::ScopedJavaLocalRef<jobject> StringToBitSet(JNIEnv* env,
                                                     std::string str);

template <typename E, E MinEnumValue, E MaxEnumValue>
jni_zero::ScopedJavaLocalRef<jobject> ToBitSet(
    JNIEnv* env,
    base::EnumSet<E, MinEnumValue, MaxEnumValue> enum_set) {
  return StringToBitSet(env, enum_set.ToString());
}

std::vector<int> GetBitsetInts(JNIEnv* env,
                               const jni_zero::JavaRef<jobject>& bitset);

template <typename E, E MinEnumValue, E MaxEnumValue>
void FromBitSet(JNIEnv* env,
                const jni_zero::JavaRef<jobject>& bitset,
                base::EnumSet<E, MinEnumValue, MaxEnumValue>& result) {
  result.Clear();
  std::vector<int> ints = GetBitsetInts(env, bitset);
  for (int i : ints) {
    result.Put(static_cast<E>(i));
  }
}

SelectedCategory FromJavaSelectedCategory(
    JNIEnv* env,
    const jni_zero::JavaRef<jobject>& selected_category);
jni_zero::ScopedJavaLocalRef<jobject> ToJavaSelectedCategory(
    JNIEnv* env,
    const SelectedCategory& selected_category);

RuleSourceSettings FromJavaRuleSourceSettings(
    JNIEnv* env,
    const jni_zero::JavaRef<jobject>& rule_source_settings);
jni_zero::ScopedJavaLocalRef<jobject> ToJavaRuleSourceSettings(
    JNIEnv* env,
    const RuleSourceSettings& rule_source_settings);

jni_zero::ScopedJavaLocalRef<jobject> ToJavaBlockingCategoryDetails(
    JNIEnv* env,
    const RuleManager::BlockingCategoryDetails& blocking_category_details);

jni_zero::ScopedJavaLocalRef<jobject> ToJavaRuleSource(
    JNIEnv* env,
    const RuleSource& rule_source);

jni_zero::ScopedJavaLocalRef<jobject> ToJavaStatsEntry(
    JNIEnv* env,
    const StatsData::Entry stats_entry);

jni_zero::ScopedJavaLocalRef<jobject> ToJavaStatsData(
    JNIEnv* env,
    const StatsData& stats_data);
}  // namespace adblock_filter

// @JniType conversion function.
namespace jni_zero {

template <>
inline adblock_filter::BlockingCategory
FromJniType<adblock_filter::BlockingCategory>(JNIEnv* env,
                                              const JavaRef<jobject>& val) {
  return static_cast<adblock_filter::BlockingCategory>(
      FromJavaInteger(env, val));
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<adblock_filter::BlockingCategory>(
    JNIEnv* env,
    const adblock_filter::BlockingCategory& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

template <>
inline adblock_filter::CategoryGroup FromJniType<adblock_filter::CategoryGroup>(
    JNIEnv* env,
    const JavaRef<jobject>& val) {
  return static_cast<adblock_filter::CategoryGroup>(FromJavaInteger(env, val));
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<adblock_filter::CategoryGroup>(
    JNIEnv* env,
    const adblock_filter::CategoryGroup& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

template <>
inline adblock_filter::RuleSource::Purpose
FromJniType<adblock_filter::RuleSource::Purpose>(JNIEnv* env,
                                                 const JavaRef<jobject>& val) {
  return static_cast<adblock_filter::RuleSource::Purpose>(
      FromJavaInteger(env, val));
}

template <>
inline ScopedJavaLocalRef<jobject>
ToJniType<adblock_filter::RuleSource::Purpose>(
    JNIEnv* env,
    const adblock_filter::RuleSource::Purpose& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

template <>
inline ScopedJavaLocalRef<jobject>
ToJniType<adblock_filter::RuleSource::DownloadResult>(
    JNIEnv* env,
    const adblock_filter::RuleSource::DownloadResult& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

template <>
inline ScopedJavaLocalRef<jobject>
ToJniType<adblock_filter::RuleSource::ReadResult>(
    JNIEnv* env,
    const adblock_filter::RuleSource::ReadResult& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

template <>
inline ScopedJavaLocalRef<jobject>
ToJniType<adblock_filter::RuleManager::DocumentBlockingOverrideType>(
    JNIEnv* env,
    const adblock_filter::RuleManager::DocumentBlockingOverrideType& val) {
  return ToJavaInteger(env, std::to_underlying(val));
}

inline ScopedJavaLocalRef<jobject> ToJniType(
    JNIEnv* env,
    const adblock_filter::RuleSource::Countries& countries) {
  return adblock_filter::ToBitSet(env, countries);
}

inline ScopedJavaLocalRef<jobject> ToJniType(
    JNIEnv* env,
    const adblock_filter::RuleSource::Languages& languages) {
  return adblock_filter::ToBitSet(env, languages);
}

inline ScopedJavaLocalRef<jobject> ToJniType(
    JNIEnv* env,
    const adblock_filter::RuleSource::Purposes& purposes) {
  return adblock_filter::ToBitSet(env, purposes);
}

template <>
inline adblock_filter::BlockingCategories
FromJniType<adblock_filter::BlockingCategories>(
    JNIEnv* env,
    const JavaRef<jobject>& blocking_categories) {
  adblock_filter::BlockingCategories result;
  adblock_filter::FromBitSet(env, blocking_categories, result);
  return result;
}
template <>
inline ScopedJavaLocalRef<jobject> ToJniType(
    JNIEnv* env,
    const adblock_filter::BlockingCategories& blocking_categories) {
  return adblock_filter::ToBitSet(env, blocking_categories);
}

template <>
inline adblock_filter::SelectedCategory
FromJniType<adblock_filter::SelectedCategory>(
    JNIEnv* env,
    const JavaRef<jobject>& selected_category) {
  return adblock_filter::FromJavaSelectedCategory(env, selected_category);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::SelectedCategory& selected_category) {
  return adblock_filter::ToJavaSelectedCategory(env, selected_category);
}

template <>
inline adblock_filter::RuleSourceSettings
FromJniType<adblock_filter::RuleSourceSettings>(
    JNIEnv* env,
    const JavaRef<jobject>& rule_source_settings) {
  return adblock_filter::FromJavaRuleSourceSettings(env, rule_source_settings);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::RuleSourceSettings& rule_source_settings) {
  return adblock_filter::ToJavaRuleSourceSettings(env, rule_source_settings);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::RuleManager::BlockingCategoryDetails&
        blocking_category_details) {
  return adblock_filter::ToJavaBlockingCategoryDetails(
      env, blocking_category_details);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::RuleSource& rule_source) {
  return ToJavaRuleSource(env, rule_source);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::StatsData::Entry& stats_entry) {
  return ToJavaStatsEntry(env, stats_entry);
}

template <>
inline ScopedJavaLocalRef<jobject> ToJniType<>(
    JNIEnv* env,
    const adblock_filter::StatsData& stats_data) {
  return ToJavaStatsData(env, stats_data);
}
}  // namespace jni_zero
#endif

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ANDROID_ADBLOCK_CONVERTERS_H_
