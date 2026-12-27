// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/enum_array.h"
#include "base/containers/enum_set.h"
#include "base/containers/lru_cache.h"
#include "components/ad_blocker/content/index/rule_buffer_holder.h"
#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace content {
class RenderFrameHost;
}

namespace url {
class Origin;
}

namespace adblock_filter {
namespace flat {
struct RulesIndex;
}

class RulesIndex {
 public:
  struct IndexRulesSource {
    scoped_refptr<RuleBufferHolder> rules_buffer;
    BlockingCategories enabled_for_categories;
  };

  using IndexRulesSources = absl::flat_hash_map<uint32_t, IndexRulesSource>;

  class BaseQuery {
   public:
    virtual ~BaseQuery();

    virtual const GURL& GetUrl() const = 0;
    virtual const url::Origin& GetOrigin() const = 0;

    virtual bool IsThirdParty() const = 0;
    virtual bool IsStrictThirdParty() const = 0;
  };

  class RequestQuery : public virtual BaseQuery {
   public:
    virtual ~RequestQuery();

    virtual std::string_view GetMethod() const = 0;
    virtual BlockingCategories WantsDisableGenericRules() const = 0;
  };

  struct AdAttributionMatchParams {
    std::string ad_trigger;
    std::string ad_click_domain;

    auto operator<=>(const AdAttributionMatchParams&) const = default;
  };

  static constexpr size_t kNGramSize = 5;

  using ActivationResultForCategory =
      ActivationArray<std::optional<RequestFilterRuleStub>>;
  using ActivationResults =
      BlockingCategoryArray<std::optional<ActivationResultForCategory>>;

  using ScriptletInjection = std::pair<std::string, std::vector<std::string>>;

  enum class ModifierCategory {
    kMin,
    kBlockedRequest = kMin,
    kAllowedRequest,
    kHeadersReceived,
    kMax = kHeadersReceived
  };

  struct FoundModifiers {
    std::map<std::string, RequestFilterRuleStub> value_with_decision;
    std::optional<RequestFilterRuleStub> pass_all_rule;
  };

  using FoundModifiersByType = base::EnumArray<FoundModifiers,
                                               ModifierType,
                                               ModifierType::kFirst,
                                               ModifierType::kLast>;

  struct InjectionData {
    InjectionData();
    InjectionData(InjectionData&& other);
    ~InjectionData();
    InjectionData& operator=(InjectionData&& other);

    std::string stylesheet;
    std::vector<ScriptletInjection> scriptlet_injections;
  };

  static std::optional<RulesIndex> CreateInstance(
      IndexRulesSources index_rule_sources,
      std::string rules_index_buffer);

  ~RulesIndex();
  RulesIndex(RulesIndex&&);
  RulesIndex& operator=(RulesIndex&&);

  const ActivationResults& FindActivations(
      BlockingCategories for_blocking_categories,
      const BaseQuery& query) const;

  // Finds an allow or block rule which matches the request. If rules are found
  // for more than one of the categories, then the categories providing blocking
  // rules win, if there are any. In either case, the rule with the highest
  // priority out of the winning categories is returned and
  // `for_blocking_categries` is modified to reflect which categories had a say
  const std::optional<RequestFilterRuleStub>& FindMatchingBlockingRule(
      BlockingCategories for_blocking_categories,
      const RequestQuery& query,
      bool must_intersect_host,
      ResourceType resource_type,
      bool allow_documents_for_ad_attribution,
      std::optional<AdAttributionMatchParams> ad_attribution_match_params)
      const;

  const BlockingCategoryArray<FoundModifiersByType>& FindMatchingModifierRules(
      ModifierCategory category,
      BlockingCategories for_blocking_categories,
      const RequestQuery& query,
      std::optional<ResourceType> resource_type) const;

  std::string GetDefaultStylesheet(
      BlockingCategories for_blocking_categories) const;

  InjectionData GetInjectionDataForOrigin(
      const url::Origin& origin,
      BlockingCategories for_blocking_categories,
      BlockingCategories disable_specific_cosmetic_rules,
      BlockingCategories disable_generic_cosmetic_rules) const;

 private:
  RulesIndex(IndexRulesSources index_rule_sources,
             std::string rules_index_buffer,
             const flat::RulesIndex* const rules_index);

  using ActivationForURLs = base::LRUCache<GURL, ActivationResults>;

  struct RequestFlagsCacheKey {
    BlockingCategories disable_generic_rules;
    bool must_intersect_host = false;
    std::string method;
    std::optional<ResourceType> resource_type;

    std::optional<AdAttributionMatchParams> attribution_match_params;

    auto operator<=>(const RequestFlagsCacheKey&) const = default;
  };

  struct MatchedRulesCacheItem {
    // These two optionals have different semantics. The outer one tells whether
    // we have a cache item. The inner one is part of the cache item itself. If
    // the outer one is nullopt, we do not have data for a corresponding request
    // in the cache (we likely only have a modifier match so far). If the second
    // one is nullopt, we have data, but we know no rule is matching it.
    BlockingCategoryArray<std::optional<std::optional<RequestFilterRuleStub>>>
        blocking_rule;
    BlockingCategoryArray<base::EnumSet<ModifierCategory,
                                        ModifierCategory::kMin,
                                        ModifierCategory::kMax>>
        categories_in_cache;
    BlockingCategoryArray<FoundModifiersByType> modifiers;
  };

  // Even if we don't need ordering, we use a flat_map here since we expect
  // there will be few entries and it isn't clear how to implement absl::hash
  // for private structs
  using MatchedRulesForFlags =
      std::map<RequestFlagsCacheKey, MatchedRulesCacheItem>;
  using MatchedRulesForUrl = base::LRUCache<GURL, MatchedRulesForFlags>;

  IndexRulesSources index_rule_sources_;
  std::string rules_index_buffer_;
  raw_ptr<const flat::RulesIndex> rules_index_;

  mutable base::LRUCache<url::Origin, ActivationForURLs> activations_cache_;
  mutable base::LRUCache<url::Origin, MatchedRulesForUrl> matched_rules_cache_;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_H_
