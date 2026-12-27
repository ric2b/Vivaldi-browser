// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/content/adblock_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/ad_blocker/public/core/adblock_stats_data.h"
#include "third_party/jni_zero/jni_zero.h"
#include "url/origin.h"
#include "vivaldi/components/ad_blocker/public/content/android/adblock_jni_headers/AdblockServiceBridge_shared_jni.h"

#ifndef BROWSER_AD_BLOCKER_ANDROID_ADBLOCK_SERVICE_ANDROID_H_
#define BROWSER_AD_BLOCKER_ANDROID_ADBLOCK_SERVICE_ANDROID_H_

namespace content {
class WebContents;
}

namespace adblock_filter {

class AdblockServiceBridge : public RuleService::Observer,
                             public RuleManager::Observer,
                             public StateAndLogs::Observer {
 public:
  AdblockServiceBridge(RuleService* rules_service);
  ~AdblockServiceBridge() override;
  AdblockServiceBridge(const AdblockServiceBridge&) = delete;
  AdblockServiceBridge& operator=(const AdblockServiceBridge&) = delete;

  jni_zero::ScopedJavaLocalRef<JAdblockServiceBridge> GetJavaObject();

  void SetAdBlockingCategoryName(
      JNIEnv* env,
      std::optional<BlockingCategory> blocking_category,
      std::optional<std::string> name);

  void SetAdBlockingCategoryDescription(JNIEnv* env,
                                        BlockingCategory blocking_category,
                                        std::string description);

  std::vector<RuleManager::BlockingCategoryDetails> GetBlockingCategoryDetails(
      JNIEnv* env,
      CategoryGroup group);

  void ResetBlockingCategoryPresets(JNIEnv* env,
                                    BlockingCategory blocking_category,
                                    bool disable_custom_sources);

  std::optional<int64_t> AddRuleSource(
      JNIEnv* env,
      const std::string& location,
      bool location_is_file,
      const std::optional<BlockingCategory>& enable_for_category,
      const std::optional<RuleSourceSettings>& settings,
      const std::optional<RuleSource::Purpose>& purpose);

  void DeleteRuleSource(JNIEnv* env, jlong source_id);

  std::map<int64_t, const RuleSource&> GetRuleSources(JNIEnv* env);

  const RuleSource* GetRuleSource(JNIEnv* env, jlong source_id);

  void FetchRuleSourceNow(JNIEnv* env, jlong source_id);

  void SetRuleSourcePurpose(JNIEnv* env,
                            jlong source_id,
                            RuleSource::Purpose purpose);

  void SetRuleSourceSettings(JNIEnv* env,
                             jlong source_id,
                             RuleSourceSettings settings);

  void EnableRuleSource(JNIEnv* env,
                        jlong source_id,
                        std::optional<BlockingCategory> blocking_category);

  void DisableRuleSource(JNIEnv* env,
                         jlong source_id,
                         std::optional<BlockingCategory> blocking_category);

  void SetGlobalBlockingCategory(JNIEnv* env,
                                 CategoryGroup group,
                                 SelectedCategory category);

  std::map<CategoryGroup, SelectedCategory> GetGlobalBlockingCategories(
      JNIEnv* env);

  bool SetBlockingCategoryOverride(JNIEnv* env,
                                   const std::string& domain,
                                   CategoryGroup group,
                                   std::optional<SelectedCategory> category);

  std::map<std::string, SelectedCategory> GetAllBlockingCategoryOverrides(
      JNIEnv* env,
      CategoryGroup group);

  void RemoveAllBlockingCategoryOverrides(JNIEnv* env, CategoryGroup group);

  std::map<CategoryGroup, SelectedCategory> GetBlockingCategoriesForOrigin(
      JNIEnv* env,
      const url::Origin& origin);

  void EnableDocumentBlockingForCategory(JNIEnv* env,
                                         BlockingCategory category);

  void DisableDocumentBlockingForCategory(JNIEnv* env,
                                          BlockingCategory category);

  BlockingCategories GetDocumentBlockingCategories(JNIEnv* env);

  bool SetDocumentBlockingOverride(JNIEnv* env,
                                   const std::string& domain,
                                   bool do_override);

  std::vector<std::string> GetAllDocumentBlockingOVerrides(JNIEnv* env);

  void RemoveAllDocumentBlockingOverrides(JNIEnv* env);

  std::optional<RuleManager::DocumentBlockingOverrideType>
  GetDocumentBlockingOverrideForOrigin(JNIEnv* env, const url::Origin& origin);

  void EnableFirstPartyBlockingForCategory(JNIEnv* env,
                                           BlockingCategory category);

  void DisableFirstPartyBlockingForCategory(JNIEnv* env,
                                            BlockingCategory category);

  BlockingCategories GetFirstPartyBlockingCategories(JNIEnv* env);

  bool SetFirstPartyBlockingOverride(JNIEnv* env,
                                     const std::string& domain,
                                     bool do_override);

  std::vector<std::string> GetAllFirstPartyBlockingOVerrides(JNIEnv* env);

  void RemoveAllFirstPartyBlockingOverrides(JNIEnv* env);

  bool GetFirstPartyBlockingOverrideForOrigin(JNIEnv* env,
                                              const url::Origin& origin);

  std::map<std::optional<RuleSource::Purpose>,
           std::map<std::optional<std::string>, int64_t>>
  GetBlockedUrlsInfo(JNIEnv* env, content::WebContents* web_contents);

  std::string GetAdAtributionDomain(JNIEnv* env,
                                    content::WebContents* web_contents);

  bool IsAdAttributionActive(JNIEnv* env, content::WebContents* web_contents);

  std::vector<std::string> GetAllowedAdAttributionTrackers(
      JNIEnv* env,
      content::WebContents* web_contents);

  bool IsShowingPartnerAds(JNIEnv* env, content::WebContents* web_contents);

  void GetStatsData(JNIEnv* env,
                    jlong begin_time,
                    jlong end_time,
                    base::OnceCallback<void(const StatsData&)>);

  void ClearStatsData(JNIEnv* env, jlong begin_time, jlong end_time);

  // Implementing RuleService::Observer
  void OnRuleServiceStateLoaded(RuleService* rule_service) override;

  // Implementing RuleManager::Observer
  void OnRuleSourceUpdated(const RuleSource& rule_source) override;
  void OnRuleSourceRemoved(uint32_t source_id) override;
  void OnBlockingCategoryNameChanged(
      BlockingCategory category,
      bool was_added,
      const std::optional<std::string>& name) override;
  void OnBlockingCategoryDescriptionChanged(
      BlockingCategory category,
      const std::string& description) override;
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

  // Implementing StateAndLogs::Observer
  void OnNewBlockedUrlsReported(
      std::set<content::WebContents*> tabs_with_new_blocks) override;
  void OnAllowAttributionChanged(content::WebContents* web_contents) override;
  void OnNewAttributionTrackerAllowed(
      std::set<content::WebContents*> tabs_with_new_attribution_trackers)
      override;

 private:
  raw_ptr<RuleService> rules_service_ = nullptr;
  base::android::ScopedJavaGlobalRef<JAdblockServiceBridge> java_ref_;
};
}  // namespace adblock_filter

#endif  // BROWSER_AD_BLOCKER_ANDROID_ADBLOCK_SERVICE_ANDROID_H_
