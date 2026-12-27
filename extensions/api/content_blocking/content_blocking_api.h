// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef EXTENSIONS_API_CONTENT_BLOCKING_CONTENT_BLOCKING_API_H_
#define EXTENSIONS_API_CONTENT_BLOCKING_CONTENT_BLOCKING_API_H_

#include <memory>

#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/content/adblock_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/ad_blocker/public/core/adblock_stats_data.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_function.h"

namespace extensions {

class ContentBlockingAPI : public BrowserContextKeyedAPI,
                           public EventRouter::Observer,
                           public adblock_filter::RuleService::Observer,
                           public adblock_filter::RuleManager::Observer,
                           public adblock_filter::StateAndLogs::Observer {
 public:
  explicit ContentBlockingAPI(content::BrowserContext* context);
  ~ContentBlockingAPI() override;

  // KeyedService implementation.
  void Shutdown() override;

  // BrowserContextKeyedAPI implementation.
  static BrowserContextKeyedAPIFactory<ContentBlockingAPI>*
  GetFactoryInstance();

  // EventRouter::Observer implementation.
  void OnListenerAdded(const EventListenerInfo& details) override;

 private:
  friend class BrowserContextKeyedAPIFactory<ContentBlockingAPI>;

  // adblock_filter::RuleService::Observer implementation.
  void OnRuleServiceStateLoaded(
      adblock_filter::RuleService* rule_service) override;

  // adblock_filter::RuleManager::Observer implementation.
  void OnBlockingCategoryNameChanged(
      adblock_filter::BlockingCategory category,
      bool was_added,
      const std::optional<std::string>& name) override;
  void OnBlockingCategoryDescriptionChanged(
      adblock_filter::BlockingCategory category,
      const std::string& description) override;
  void OnRuleSourceUpdated(
      const adblock_filter::RuleSource& rule_source) override;
  void OnRuleSourceRemoved(uint32_t rule_source_id) override;
  void OnGlobalBlockingCategoryChanged(
      adblock_filter::CategoryGroup group,
      adblock_filter::SelectedCategory category) override;
  void OnBlockingCategoryOverrideChanged(
      adblock_filter::CategoryGroup group,
      const std::optional<std::string_view> domain,
      std::optional<adblock_filter::SelectedCategory> category) override;
  void OnDocumentBlockingCategoriesChanged(
      adblock_filter::BlockingCategories categories) override;
  void OnDocumentBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
          do_override) override;
  void OnFirstPartyBlockingCategoriesChanged(
      adblock_filter::BlockingCategories categories) override;
  void OnFirstPartyBlockingOverrideChanged(
      const std::optional<std::string_view> domain,
      bool do_override) override;

  // adblock_filter::StateAndLogs::Observer implementation.
  void OnNewBlockedUrlsReported(
      std::set<content::WebContents*> tabs_with_new_blocks) override;
  virtual void OnAllowAttributionChanged(
      content::WebContents* web_contents) override;
  virtual void OnNewAttributionTrackerAllowed(
      std::set<content::WebContents*> tabs_with_new_attribution_trackers)
      override;

  const raw_ptr<content::BrowserContext> browser_context_;

  // BrowserContextKeyedAPI implementation.
  static const char* service_name() { return "contentBlockingAPI"; }

  static const bool kServiceIsNULLWhileTesting = true;
  static const bool kServiceRedirectedInIncognito = true;
};

class AdBlockFunction : public ExtensionFunction,
                        public adblock_filter::RuleService::Observer {
 public:
  AdBlockFunction() = default;

  // adblock_filter::RuleService::Observer implementation.
  void OnRuleServiceStateLoaded(
      adblock_filter::RuleService* rule_service) override;

 protected:
  ~AdBlockFunction() override;
  // Overriden from ExtensionFunction
  void OnBrowserContextShutdown() override;

  virtual ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) = 0;
  static ResponseValue ValidationFailure(AdBlockFunction* function);

 private:
  void StopObserving();
  ResponseAction Run() override;
};

class ContentBlockingSetAdBlockingCategoryNameFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.setAdBlockingCategoryName",
                             CONTENT_BLOCKING_SET_AD_BLOCKING_CATEGORY_NAME)
  ContentBlockingSetAdBlockingCategoryNameFunction() = default;

 private:
  ~ContentBlockingSetAdBlockingCategoryNameFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingSetAdBlockingCategoryDescriptionFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.setAdBlockingCategoryDescription",
      CONTENT_BLOCKING_SET_AD_BLOCKING_CATEGORY_DESCRIPTION)
  ContentBlockingSetAdBlockingCategoryDescriptionFunction() = default;

 private:
  ~ContentBlockingSetAdBlockingCategoryDescriptionFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetBlockingCategoriesDetailsFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getBlockingCategoriesDetails",
                             CONTENT_BLOCKING_GET_BLOCKING_CATEGORIES_DETAILS)
  ContentBlockingGetBlockingCategoriesDetailsFunction() = default;

 private:
  ~ContentBlockingGetBlockingCategoriesDetailsFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingResetBlockingCategoryPresetsFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.resetBlockingCategoryPresets",
                             CONTENT_BLOCKING_RESET_BLOCKING_CATEGORY_PRESETS)
  ContentBlockingResetBlockingCategoryPresetsFunction() = default;

 private:
  ~ContentBlockingResetBlockingCategoryPresetsFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingAddRuleSourceFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.addRuleSource",
                             CONTENT_BLOCKING_ADD_RULE_SOURCE)
  ContentBlockingAddRuleSourceFunction() = default;

 private:
  ~ContentBlockingAddRuleSourceFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingSetRuleSourceSettingsFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.setRuleSourceSettings",
                             CONTENT_BLOCKING_SET_RULE_SOURCE_SETTINGS)
  ContentBlockingSetRuleSourceSettingsFunction() = default;

 private:
  ~ContentBlockingSetRuleSourceSettingsFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingSetRuleSourcePurposeFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.setRuleSourcePurpose",
                             CONTENT_BLOCKING_SET_RULE_SOURCE_PURPOSE)
  ContentBlockingSetRuleSourcePurposeFunction() = default;

 private:
  ~ContentBlockingSetRuleSourcePurposeFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingEnableRuleSourceFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.enableRuleSource",
                             CONTENT_BLOCKING_ENABLE_RULE_SOURCE)
  ContentBlockingEnableRuleSourceFunction() = default;

 private:
  ~ContentBlockingEnableRuleSourceFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingDisableRuleSourceFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.disableRuleSource",
                             CONTENT_BLOCKING_DISABLE_RULE_SOURCE)
  ContentBlockingDisableRuleSourceFunction() = default;

 private:
  ~ContentBlockingDisableRuleSourceFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingFetchRuleSourceNowFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.fetchRuleSourceNow",
                             CONTENT_BLOCKING_FETCH_RULE_SOURCE_NOW)
  ContentBlockingFetchRuleSourceNowFunction() = default;

 private:
  ~ContentBlockingFetchRuleSourceNowFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingDeleteRuleSourceFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.deleteRuleSource",
                             CONTENT_BLOCKING_DELETE_RULE_SOURCE)
  ContentBlockingDeleteRuleSourceFunction() = default;

 private:
  ~ContentBlockingDeleteRuleSourceFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetRuleSourceFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getRuleSource",
                             CONTENT_BLOCKING_GET_RULE_SOURCE)
  ContentBlockingGetRuleSourceFunction() = default;

 private:
  ~ContentBlockingGetRuleSourceFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetRuleSourcesFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getRuleSources",
                             CONTENT_BLOCKING_GET_RULE_SOURCES)
  ContentBlockingGetRuleSourcesFunction() = default;

 private:
  ~ContentBlockingGetRuleSourcesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingSetGlobalBlockingCategoryFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.setGlobalBlockingCategory",
                             CONTENT_BLOCKING_SET_GLOBAL_BLOCKING_CATEGORY)
  ContentBlockingSetGlobalBlockingCategoryFunction() = default;

 private:
  ~ContentBlockingSetGlobalBlockingCategoryFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetGlobalBlockingCategoriesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getGlobalBlockingCategories",
                             CONTENT_BLOCKING_GET_GLOBAL_BLOCKING_CATEGORIES)
  ContentBlockingGetGlobalBlockingCategoriesFunction() = default;

 private:
  ~ContentBlockingGetGlobalBlockingCategoriesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingOverrideBlockingCategoryForDomainFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.overrideBlockingCategoryForDomain",
      CONTENT_BLOCKING_OVERRIDE_BLOCKING_CATEGORY_FOR_DOMAIN)
  ContentBlockingOverrideBlockingCategoryForDomainFunction() = default;

 private:
  ~ContentBlockingOverrideBlockingCategoryForDomainFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetEffectiveBlockingCategoriesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getEffectiveBlockingCategories",
                             CONTENT_BLOCKING_GET_EFFECTIVE_BLOCKING_CATEGORIES)
  ContentBlockingGetEffectiveBlockingCategoriesFunction() = default;

 private:
  ~ContentBlockingGetEffectiveBlockingCategoriesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAllBlockingCategoryOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getAllBlockingCategoryOverrides",
      CONTENT_BLOCKING_GET_ALL_BLOCKING_CATEGORY_OVERRIDES)
  ContentBlockingGetAllBlockingCategoryOverridesFunction() = default;

 private:
  ~ContentBlockingGetAllBlockingCategoryOverridesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingRemoveAllBlockingCategoryOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.removeAllBlockingCategoryOverrides",
      CONTENT_BLOCKING_REMOVE_ALL_BLOCKING_CATEGORY_OVERRIDES)
  ContentBlockingRemoveAllBlockingCategoryOverridesFunction() = default;

 private:
  ~ContentBlockingRemoveAllBlockingCategoryOverridesFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingEnableDocumentBlockingForCategoryFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.enableDocumentBlockingForCategory",
      CONTENT_BLOCKING_ENABLE_DOCUMENT_BLOCKING_FOR_CATEGORY)
  ContentBlockingEnableDocumentBlockingForCategoryFunction() = default;

 private:
  ~ContentBlockingEnableDocumentBlockingForCategoryFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingDisableDocumentBlockingForCategoryFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.disableDocumentBlockingForCategory",
      CONTENT_BLOCKING_DISABLE_DOCUMENT_BLOCKING_FOR_CATEGORY)
  ContentBlockingDisableDocumentBlockingForCategoryFunction() = default;

 private:
  ~ContentBlockingDisableDocumentBlockingForCategoryFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetDocumentBlockingCategoriesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getDocumentBlockingCategories",
                             CONTENT_BLOCKING_GET_DOCUMENT_BLOCKING_CATEGORIES)
  ContentBlockingGetDocumentBlockingCategoriesFunction() = default;

 private:
  ~ContentBlockingGetDocumentBlockingCategoriesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingOverrideDocumentBlockingForDomainFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.overrideDocumentBlockingForDomain",
      CONTENT_BLOCKING_OVERRIDE_DOCUMENT_BLOCKING_FOR_DOMAIN)
  ContentBlockingOverrideDocumentBlockingForDomainFunction() = default;

 private:
  ~ContentBlockingOverrideDocumentBlockingForDomainFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAllDocumentBlockingOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getAllDocumentBlockingOverrides",
      CONTENT_BLOCKING_GET_ALL_DOCUMENT_BLOCKING_OVERRIDES)
  ContentBlockingGetAllDocumentBlockingOverridesFunction() = default;

 private:
  ~ContentBlockingGetAllDocumentBlockingOverridesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingRemoveAllDocumentBlockingOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.removeAllDocumentBlockingOverrides",
      CONTENT_BLOCKING_REMOVE_ALL_DOCUMENT_BLOCKING_OVERRIDES)
  ContentBlockingRemoveAllDocumentBlockingOverridesFunction() = default;

 private:
  ~ContentBlockingRemoveAllDocumentBlockingOverridesFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetEffectiveDocumentBlockingOverrideFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getEffectiveDocumentBlockingOverride",
      CONTENT_BLOCKING_GET_EFFECTIVE_DOCUMENT_BLOCKING_OVERRIDE)
  ContentBlockingGetEffectiveDocumentBlockingOverrideFunction() = default;

 private:
  ~ContentBlockingGetEffectiveDocumentBlockingOverrideFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingEnableFirstPartyBlockingForCategoryFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.enableFirstPartyBlockingForCategory",
      CONTENT_BLOCKING_ENABLE_FIRST_PARTY_BLOCKING_FOR_CATEGORY)
  ContentBlockingEnableFirstPartyBlockingForCategoryFunction() = default;

 private:
  ~ContentBlockingEnableFirstPartyBlockingForCategoryFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingDisableFirstPartyBlockingForCategoryFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.disableFirstPartyBlockingForCategory",
      CONTENT_BLOCKING_DISABLE_FIRST_PARTY_BLOCKING_FOR_CATEGORY)
  ContentBlockingDisableFirstPartyBlockingForCategoryFunction() = default;

 private:
  ~ContentBlockingDisableFirstPartyBlockingForCategoryFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};
class ContentBlockingGetFirstPartyBlockingCategoriesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getFirstPartyBlockingCategories",
      CONTENT_BLOCKING_GET_FIRST_PARTY_BLOCKING_CATEGORIES)
  ContentBlockingGetFirstPartyBlockingCategoriesFunction() = default;

 private:
  ~ContentBlockingGetFirstPartyBlockingCategoriesFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingOverrideFirstPartyBlockingForDomainFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.overrideFirstPartyBlockingForDomain",
      CONTENT_BLOCKING_OVERRIDE_FIRST_PARTY_BLOCKING_FOR_DOMAIN)
  ContentBlockingOverrideFirstPartyBlockingForDomainFunction() = default;

 private:
  ~ContentBlockingOverrideFirstPartyBlockingForDomainFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAllFirstPartyBlockingOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getAllFirstPartyBlockingOverrides",
      CONTENT_BLOCKING_GET_ALL_FIRST_PARTY_BLOCKING_OVERRIDES)
  ContentBlockingGetAllFirstPartyBlockingOverridesFunction() = default;

 private:
  ~ContentBlockingGetAllFirstPartyBlockingOverridesFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingRemoveAllFirstPartyBlockingOverridesFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.removeAllFirstPartyBlockingOverrides",
      CONTENT_BLOCKING_REMOVE_ALL_FIRST_PARTY_BLOCKING_OVERRIDES)
  ContentBlockingRemoveAllFirstPartyBlockingOverridesFunction() = default;

 private:
  ~ContentBlockingRemoveAllFirstPartyBlockingOverridesFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetEffectiveFirstPartyBlockingOverrideFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getEffectiveFirstPartyBlockingOverride",
      CONTENT_BLOCKING_GET_EFFECTIVE_FIRST_PARTY_BLOCKING_OVERRIDE)
  ContentBlockingGetEffectiveFirstPartyBlockingOverrideFunction() = default;

 private:
  ~ContentBlockingGetEffectiveFirstPartyBlockingOverrideFunction() override =
      default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetBlockedUrlsInfoFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getBlockedUrlsInfo",
                             CONTENT_BLOCKING_GET_BLOCKED_URLS_INFO)
  ContentBlockingGetBlockedUrlsInfoFunction() = default;

 private:
  ~ContentBlockingGetBlockedUrlsInfoFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAdBlockingStatsFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getAdBlockingStats",
                             CONTENT_BLOCKING_GET_AD_BLOCKING_STATS)
  ContentBlockingGetAdBlockingStatsFunction() = default;

 private:
  ~ContentBlockingGetAdBlockingStatsFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;

  void OnStatsDataLoaded(std::unique_ptr<adblock_filter::StatsData> data);
};

class ContentBlockingClearAdBlockingStatsFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.clearAdBlockingStats",
                             CONTENT_BLOCKING_CLEAR_AD_BLOCKING_STATS)
  ContentBlockingClearAdBlockingStatsFunction() = default;

 private:
  ~ContentBlockingClearAdBlockingStatsFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingIsExemptByPartnerURLFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.isExemptByPartnerURL",
                             CONTENT_BLOCKING_IS_EXEMPT_BY_PARTNER_URL)
  ContentBlockingIsExemptByPartnerURLFunction() = default;

 private:
  ~ContentBlockingIsExemptByPartnerURLFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAdAttributionDomainFunction : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getAdAttributionDomain",
                             CONTENT_BLOCKING_GET_AD_ATTRIBUTION_DOMAIN)
  ContentBlockingGetAdAttributionDomainFunction() = default;

 private:
  ~ContentBlockingGetAdAttributionDomainFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetAdAttributionAllowedTrackersFunction
    : public AdBlockFunction {
 public:
  DECLARE_EXTENSION_FUNCTION(
      "contentBlocking.getAdAttributionAllowedTrackers",
      CONTENT_BLOCKING_GET_AD_ATTRIBUTION_ALLOWED_TRACKERS)
  ContentBlockingGetAdAttributionAllowedTrackersFunction() = default;

 private:
  ~ContentBlockingGetAdAttributionAllowedTrackersFunction() override = default;
  // AdBlockFunction:
  ResponseAction RunWithService(
      adblock_filter::RuleService* rules_service) override;
};

class ContentBlockingGetPurposeNamesFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contentBlocking.getPurposeNames",
                             CONTENT_BLOCKING_GET_PURPOSE_NAMES)
  ContentBlockingGetPurposeNamesFunction() = default;

 private:
  ~ContentBlockingGetPurposeNamesFunction() override = default;
  // AdBlockFunction:
  ResponseAction Run() override;
};
}  // namespace extensions

#endif  // EXTENSIONS_API_CONTENT_BLOCKING_CONTENT_BLOCKING_API_H_
