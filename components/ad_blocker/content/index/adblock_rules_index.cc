// Copyright 2017 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/index/adblock_rules_index.h"

#include <utility>
#include <vector>

#include "adblock_rules_index.h"
#include "base/strings/string_split.h"
#include "components/ad_blocker/content/index/adblock_rule_pattern_matcher.h"
#include "components/ad_blocker/content/index/index_utils.h"
#include "components/ad_blocker/content/index/stylesheet_builder.h"
#include "components/ad_blocker/content/utils.h"
#include "components/ad_blocker/core/parser/utils.h"
#include "components/url_pattern_index/closed_hash_map.h"
#include "components/url_pattern_index/ngram_extractor.h"
#include "components/url_pattern_index/uint64_hasher.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/http/http_request_headers.h"
#include "third_party/re2/src/re2/re2.h"
#include "third_party/re2/src/re2/stringpiece.h"
#include "url/origin.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_index_generated.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_list_generated.h"

namespace adblock_filter {
namespace {
constexpr size_t kActivationOriginCacheSize = 500;
constexpr size_t kActivationUrlCacheSize = 100;

constexpr size_t kMatchedRulesOriginCacheSize = 500;
constexpr size_t kMatchedRulesUrlCacheSize = 1000;

// The integer type used to represent N-grams.
using NGram = uint64_t;
// The hasher used for hashing N-grams.
using NGramHasher = url_pattern_index::Uint64ToUint32Hasher;
// The hash table probe sequence used both by UrlPatternIndex and its builder.
using NGramHashTableProber =
    url_pattern_index::DefaultProber<NGram, NGramHasher>;

using FlatNGramIndex =
    flatbuffers::Vector<flatbuffers::Offset<flat::NGramToRules>>;

using FlatRulesByModifierList =
    flatbuffers::Vector<flatbuffers::Offset<flat::PrioritizedRuleList>>;
using FlatRuleIdList =
    flatbuffers::Vector<flatbuffers::Offset<flat::RuleIdPerCategory>>;

using FlatStringList = flatbuffers::Vector<FlatStringOffset>;

template <class T>
struct ContentInjectionIndexTraversalResult {
  std::map<const T*, BlockingCategories, ContentInjectionRuleBodyCompare>
      selected;
  std::map<const T*, BlockingCategories, ContentInjectionRuleBodyCompare>
      exceptions;
};

struct RuleAndSource {
  raw_ptr<const flat::RequestFilterRule> rule;
  scoped_refptr<const RuleBufferHolder> source_buffer;
};

using ActivationsFound = BlockingCategoryArray<
    absl::flat_hash_map<flat::ActivationType, RuleAndSource>>;

struct FoundModifiersInternal {
  struct RuleAndEffectiveness {
    RuleAndSource rule_and_source;
    // An entry is effective if it is a blocking rule or an allow rule that did
    // cancel a blocking rule
    bool is_effective;
  };
  std::map<std::string, RuleAndEffectiveness> details_for_value;
  std::optional<RuleAndSource> pass_all_rule;
  bool found_modify_rules = false;
};

using FoundModifiersByTypeInternal = BlockingCategoryArray<
    absl::flat_hash_map<flat::ModifierType, FoundModifiersInternal>>;

RequestFilterRuleStub ToRuleStub(const RuleAndSource& rule_and_source,
                                 BlockingCategory category) {
  auto convert_decision = [](flat::Decision decision) {
    switch (decision) {
      case flat::Decision_MODIFY:
        return RuleDecision::kModify;
      case flat::Decision_PASS:
        return RuleDecision::kPass;
      case flat::Decision_MODIFY_IMPORTANT:
        return RuleDecision::kModifyImportant;
      default:
        NOTREACHED();
    }
  };

  RequestFilterRuleStub rule_stub;
  rule_stub.category = category;
  rule_stub.rule_source_id = rule_and_source.source_buffer->source_id();
  const flat::RequestFilterRule* rule = rule_and_source.rule;
  rule_stub.priority = GetRulePriority(*rule);
  rule_stub.decision = convert_decision(rule->decision());
  rule_stub.modify_block = rule->options() & flat::OptionFlag_MODIFY_BLOCK;
  rule_stub.is_attribution_allow_rule =
      rule->ad_domains_and_query_triggers() != nullptr;
  rule_stub.original_rule_text = rule->original_rule_text()
                                     ? rule->original_rule_text()->string_view()
                                     : std::string_view();
  return rule_stub;
}

RulesIndex::FoundModifiers ToPublicFoundModifiers(
    FoundModifiersInternal& found_modifiers,
    BlockingCategory category) {
  RulesIndex::FoundModifiers result;

  if (found_modifiers.pass_all_rule) {
    if (found_modifiers.found_modify_rules) {
      result.pass_all_rule =
          ToRuleStub(*found_modifiers.pass_all_rule, category);
    }
  }
  for (auto& [value, details] : found_modifiers.details_for_value) {
    if (details.is_effective) {
      result.value_with_decision.insert(
          {std::move(value), ToRuleStub(details.rule_and_source, category)});
    }
  }

  return result;
}

void BuildAbpInjectionData(std::string snippets_arguments,
                           std::string scriptlet_name,
                           RulesIndex::InjectionData& injection_data) {
  if (snippets_arguments.empty()) {
    return;
  }
  DCHECK(snippets_arguments.back() == ',');
  // Remove extra comma
  snippets_arguments.pop_back();
  RulesIndex::ScriptletInjection scriptlet_injection;
  scriptlet_injection.first = std::move(scriptlet_name);
  scriptlet_injection.second.push_back(std::move(snippets_arguments));
  injection_data.scriptlet_injections.push_back(std::move(scriptlet_injection));
}

struct ContentInjectionIndexTraversalResults {
  RulesIndex::InjectionData ToInjectionData() {
    RulesIndex::InjectionData injection_data;
    StylesheetBuilder stylesheet_builder;
    for (const auto& [rule, categories] : cosmetic_rules.selected) {
      if (!categories.empty()) {
        stylesheet_builder.AddCosmeticRule(rule);
      }
    }
    injection_data.stylesheet = std::move(stylesheet_builder).GetStylesheet();

    std::string abp_snippets_main_arguments;
    std::string abp_snippets_isolated_arguments;
    for (const auto& [rule, categories] : scriptlet_injection_rules.selected) {
      if (categories.empty()) {
        continue;
      }

      for (const flat::Scriptlet* scriptlet : *rule->scriptlets()) {
        if (scriptlet->name()->string_view() == kAbpSnippetsMainScriptletName) {
          DCHECK(scriptlet->arguments()->size() == 1);
          // The ABP snippet arguments were purposefully left with a trailing
          // comma at the parsing stage. We can just concatenate them here.
          abp_snippets_main_arguments += scriptlet->arguments()->Get(0)->str();
        } else if (scriptlet->name()->string_view() ==
                   kAbpSnippetsIsolatedScriptletName) {
          DCHECK(scriptlet->arguments()->size() == 1);
          abp_snippets_isolated_arguments +=
              scriptlet->arguments()->Get(0)->str();
        } else {
          RulesIndex::ScriptletInjection scriptlet_injection;
          scriptlet_injection.first = scriptlet->name()->str();
          for (auto* argument : *(scriptlet->arguments()))
            scriptlet_injection.second.push_back(argument->str());
          injection_data.scriptlet_injections.push_back(
              std::move(scriptlet_injection));
        }
      }
    }

    BuildAbpInjectionData(std::move(abp_snippets_main_arguments),
                          kAbpSnippetsMainScriptletName, injection_data);
    BuildAbpInjectionData(std::move(abp_snippets_isolated_arguments),
                          kAbpSnippetsIsolatedScriptletName, injection_data);

    return injection_data;
  }

  ContentInjectionIndexTraversalResult<flat::CosmeticRule> cosmetic_rules;
  ContentInjectionIndexTraversalResult<flat::ScriptletInjectionRule>
      scriptlet_injection_rules;
};

std::optional<uint32_t> GetSubdomainNodeIndex(
    std::string_view domain_piece,
    size_t tree_size,
    std::optional<size_t> first_child_node_index,
    const FlatStringList* subdomains) {
  if (subdomains == nullptr || subdomains->size() == 0)
    return std::nullopt;

  CHECK(first_child_node_index);

  // If the `subdomains` list is short, then the simple strategy is usually
  // faster.
  constexpr size_t kSmallSubdomainListSize = 5;
  if (subdomains->size() <= kSmallSubdomainListSize) {
    for (auto subdomain = subdomains->begin(); subdomain != subdomains->end();
         subdomain++) {
      if (subdomain->string_view() == domain_piece) {
        CHECK((subdomain - subdomains->begin()) + *first_child_node_index <
              tree_size);

        return (subdomain - subdomains->begin()) + *first_child_node_index;
      }
    }
    return std::nullopt;
  }

  auto compare = [](const flatbuffers::String* lhs,
                    const std::string_view& rhs) {
    std::string lhs_str = lhs->str();
    return std::lexicographical_compare(lhs_str.begin(), lhs_str.end(),
                                        rhs.begin(), rhs.end());
  };

  const auto& subdomain = std::lower_bound(
      subdomains->begin(), subdomains->end(), domain_piece, compare);
  if (subdomain == subdomains->end())
    return std::nullopt;

  std::string subdomain_str = subdomain->str();
  if (!std::equal(subdomain_str.begin(), subdomain_str.end(),
                  domain_piece.begin(), domain_piece.end()))
    return std::nullopt;

  CHECK((subdomain - subdomains->begin()) + *first_child_node_index <
        tree_size);

  return (subdomain - subdomains->begin()) + *first_child_node_index;
}

bool DoesRulePartyMatch(const flat::RequestFilterRule& rule,
                        const RulesIndex::BaseQuery& query) {
  switch (rule.party()) {
    case flat::Party_ALL:
      return true;
    case flat::Party_FIRST:
      return !query.IsThirdParty();
    case flat::Party_THIRD:
      return query.IsThirdParty();
    case flat::Party_STRICT_FIRST:
      return !query.IsStrictThirdParty();
    case flat::Party_STRICT_THIRD:
      return query.IsStrictThirdParty();
    case flat::Party_FIRST_AND_STRICT_THIRD:
      return !query.IsThirdParty() && query.IsStrictThirdParty();
  }
}

// Returns whether the request resource matches resource flags of the specified
// filtering `rule`.
bool DoesRuleResourceMatch(const flat::RequestFilterRule& rule,
                           flat::ResourceType resource_type) {
  DCHECK(resource_type != flat::ResourceType_NONE);

  return resource_type == flat::ResourceType_ANY ||
         (rule.resource_types() & resource_type);
}

bool DoesRuleMethodMatch(const flat::RequestFilterRule& rule,
                         std::string_view method) {
  if (method == "") {
    return true;
  } else if (method == net::HttpRequestHeaders::kConnectMethod) {
    return rule.methods() & flat::Method_CONNECT;
  } else if (method == net::HttpRequestHeaders::kDeleteMethod) {
    return rule.methods() & flat::Method_DELETE;
  } else if (method == net::HttpRequestHeaders::kGetMethod) {
    return rule.methods() & flat::Method_GET;
  } else if (method == net::HttpRequestHeaders::kHeadMethod) {
    return rule.methods() & flat::Method_HEAD;
  } else if (method == net::HttpRequestHeaders::kOptionsMethod) {
    return rule.methods() & flat::Method_OPTIONS;
  } else if (method == net::HttpRequestHeaders::kPatchMethod) {
    return rule.methods() & flat::Method_PATCH;
  } else if (method == net::HttpRequestHeaders::kPostMethod) {
    return rule.methods() & flat::Method_POST;
  } else if (method == net::HttpRequestHeaders::kPutMethod) {
    return rule.methods() & flat::Method_PUT;
  } else
    return rule.methods() & flat::Method_OTHER;
}

bool DoesUrlMatchRulePattern(const RuleAndSource& rule_and_source,
                             const RulePatternMatcher::UrlInfo& url,
                             bool must_intersect_host) {
  const flat::RequestFilterRule& rule = *rule_and_source.rule;
  if (rule.host() && rule.host()->size()) {
    std::string_view host = url.spec().substr(url.host().begin, url.host().len);
    if (!base::EndsWith(host, rule.host()->str()))
      return false;
    host.remove_suffix(rule.host()->size());
    if (!host.empty() && host.back() != '.')
      return false;
    // This satisfies the condition. We don't need to test it again in pattern
    // matching.
    must_intersect_host = false;
  }

  if (rule.pattern_type() == flat::PatternType_REGEXP) {
    if (must_intersect_host) {
      // Finding out whether a regex matches on the host is tricky, and there
      // are few enough regex rules that we might be able to get away without
      // handling this case.
      return false;
    }
    std::string_view text =
        ((rule.options() & flat::OptionFlag_IS_CASE_SENSITIVE) != 0)
            ? url.spec()
            : url.fold_case_spec();

    return RE2::PartialMatch(
        re2::StringPiece(text.data(), text.size()),
        rule_and_source.source_buffer->GetRegexForPattern(rule.pattern()));
  } else {
    return RulePatternMatcher(rule).MatchesUrl(url, must_intersect_host);
  }
}

// Returns whether the `origin` matches the domain constraints of the `rule`. To
// match a generic constraint, the origin must not match any excluded domain. To
// match a specific constraint (which has some included domains), the origin
// must match one of the included domains.
//
// If `disable_generic_rules` is set, this function will always return false for
// generic rules if they are regular modify rules. Allow rules and important
// rules are always evaluated.
bool DoesOriginMatchFromDomainConstraints(const url::Origin& origin,
                                          const RuleAndSource& rule_and_source,
                                          bool disable_generic_rules) {
  const bool is_generic =
      IsGeneric(*rule_and_source.rule->from_domain_constraints());
  if (disable_generic_rules && is_generic &&
      rule_and_source.rule->decision() == flat::Decision_MODIFY)
    return false;

  // Unique `origin` matches lists of exception domains only.
  if (origin.opaque())
    return is_generic;

  const flat::DomainConstraintsTree* domain_constraints_tree =
      rule_and_source.rule->from_domain_constraints();

  const size_t registry_length =
      net::registry_controlled_domains::GetCanonicalHostRegistry(
          origin.host(),
          net::registry_controlled_domains::INCLUDE_UNKNOWN_REGISTRIES,
          net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)
          .transform(&std::string_view::size)
          .value_or(0);

  const flat::DomainConstraintsNode* hostname_node =
      domain_constraints_tree->nodes()->Get(
          domain_constraints_tree->hostnames_node_index());
  const flat::DomainConstraintsNode* entity_node = nullptr;

  size_t seen_length = 0;
  enum { kIncluded, kExcluded, kNoMatch } match = kNoMatch;

  auto labels = base::SplitStringPiece(
      origin.host(), ".", base::WhitespaceHandling::KEEP_WHITESPACE,
      base::SplitResult::SPLIT_WANT_ALL);

  for (std::string_view& label : base::Reversed(labels)) {
    if (hostname_node) {
      std::optional<uint32_t> subdomain_node_index = GetSubdomainNodeIndex(
          label, domain_constraints_tree->nodes()->size(),
          hostname_node->first_child_node_index(), hostname_node->subdomains());
      hostname_node =
          subdomain_node_index
              ? domain_constraints_tree->nodes()->Get(*subdomain_node_index)
              : nullptr;
    }
    if (entity_node) {
      std::optional<uint32_t> subdomain_node_index = GetSubdomainNodeIndex(
          label, domain_constraints_tree->nodes()->size(),
          entity_node->first_child_node_index(), entity_node->subdomains());
      entity_node =
          subdomain_node_index
              ? domain_constraints_tree->nodes()->Get(*subdomain_node_index)
              : nullptr;
    }

    if (!hostname_node && !entity_node && seen_length >= registry_length + 1) {
      // No match
      break;
    }

    if (hostname_node) {
      if (hostname_node->type() == flat::DomainConstraintNodeType_INCLUDED) {
        match = kIncluded;
      } else if (hostname_node->type() ==
                 flat::DomainConstraintNodeType_EXCLUDED) {
        match = kExcluded;
        break;
      }
    }

    if (entity_node) {
      if (entity_node->type() == flat::DomainConstraintNodeType_INCLUDED) {
        match = kIncluded;
      } else if (entity_node->type() ==
                 flat::DomainConstraintNodeType_EXCLUDED) {
        match = kExcluded;
        break;
      }
    }

    seen_length += label.length() + 1;
    if (seen_length == registry_length + 1) {
      entity_node = domain_constraints_tree->nodes()->Get(
          domain_constraints_tree->entities_node_index());
    }
  }

  if (match == kExcluded) {
    return false;
  }

  if (domain_constraints_tree->excluded_regexes()) {
    for (auto* regex : *domain_constraints_tree->excluded_regexes()) {
      if (RE2::PartialMatch(
              re2::StringPiece(origin.host().data(), origin.host().size()),
              rule_and_source.source_buffer->GetRegexForPattern(regex))) {
        return false;
      }
    }
  }

  if (match == kIncluded || (is_generic && match == kNoMatch)) {
    return true;
  }

  if (domain_constraints_tree->included_regexes()) {
    for (auto* regex : *domain_constraints_tree->included_regexes()) {
      if (RE2::PartialMatch(
              re2::StringPiece(origin.host().data(), origin.host().size()),
              rule_and_source.source_buffer->GetRegexForPattern(regex))) {
        return true;
      }
    }
  }

  return false;
}

bool DoesMatchAdAttributionParams(
    const RulesIndex::AdAttributionMatchParams& params,
    std::string_view tracker_url_spec,
    std::string_view ad_domain_and_query_trigger) {
  size_t separator = ad_domain_and_query_trigger.find_first_of('|');
  CHECK(separator != std::string_view::npos);

  if (ad_domain_and_query_trigger.substr(separator + 1) != params.ad_trigger) {
    return false;
  }

  std::string_view match_domain =
      ad_domain_and_query_trigger.substr(0, separator);

  if (match_domain.back() == '.') {
    match_domain.remove_suffix(1);
  }

  std::string_view ad_click_domain(params.ad_click_domain);
  if (ad_click_domain.back() == '.') {
    ad_click_domain.remove_suffix(1);
  }

  if (!ad_click_domain.ends_with(match_domain)) {
    return false;
  }

  ad_click_domain.remove_suffix(match_domain.size());
  return ad_click_domain.empty() || ad_click_domain.back() == '.';
}

RuleAndSource GetRequestFilterRuleAndSourceFromId(
    const RulesIndex::IndexRulesSources& rule_sources,
    const flat::RuleIdForCategory& rule_id) {
  scoped_refptr<RuleBufferHolder> rule_buffer =
      rule_sources.at(rule_id.source_id()).rules_buffer;
  return RuleAndSource{
      rule_buffer->rules_list()->request_filter_rules_list()->Get(
          rule_id.rule_nr()),
      std::move(rule_buffer)};
}

const flat::CosmeticRule* GetCosmeticRuleFromId(
    const RulesIndex::IndexRulesSources& rule_sources,
    const flat::RuleIdForCategory& rule_id) {
  scoped_refptr<RuleBufferHolder> rule_buffer =
      rule_sources.at(rule_id.source_id()).rules_buffer;
  return rule_buffer->rules_list()->cosmetic_rules_list()->Get(
      rule_id.rule_nr());
}

const flat::ScriptletInjectionRule* GetScriptletInjectionRuleFromId(
    const RulesIndex::IndexRulesSources& rule_sources,
    const flat::RuleIdForCategory& rule_id) {
  scoped_refptr<RuleBufferHolder> rule_buffer =
      rule_sources.at(rule_id.source_id()).rules_buffer;
  return rule_buffer->rules_list()->scriptlet_injection_rules_list()->Get(
      rule_id.rule_nr());
}

bool AddActivationsFromRule(ActivationsFound& activations,
                            BlockingCategory category,
                            RuleAndSource rule_and_source) {
  bool result = false;
  for (uint8_t i = 1; i < flat::ActivationType_ANY; i <<= 1) {
    if ((rule_and_source.rule->activation_types() & i) == 0)
      continue;

    auto& existing = activations[category][flat::ActivationType(i)];

    if (existing.rule && GetRulePriority(*existing.rule) >
                             GetRulePriority(*rule_and_source.rule)) {
      continue;
    }

    existing = rule_and_source;
    result = true;
  }

  return result;
}

BlockingCategory FromFlatCategory(flat::BlockingCategory category) {
  switch (category) {
    case flat::BlockingCategory_SECURITY:
      return BlockingCategory::kSecurity;
    case flat::BlockingCategory_INTERNAL:
      return BlockingCategory::kInternal;
    case flat::BlockingCategory_AD_BLOCKING_1:
      return BlockingCategory::kAdBlocking1;
    case flat::BlockingCategory_AD_BLOCKING_2:
      return BlockingCategory::kAdBlocking2;
    case flat::BlockingCategory_AD_BLOCKING_3:
      return BlockingCategory::kAdBlocking3;
    case flat::BlockingCategory_AD_BLOCKING_4:
      return BlockingCategory::kAdBlocking4;
    case flat::BlockingCategory_AD_BLOCKING_5:
      return BlockingCategory::kAdBlocking5;
    case flat::BlockingCategory_AD_BLOCKING_6:
      return BlockingCategory::kAdBlocking6;
    case flat::BlockingCategory_AD_BLOCKING_7:
      return BlockingCategory::kAdBlocking7;
    case flat::BlockingCategory_AD_BLOCKING_8:
      return BlockingCategory::kAdBlocking8;
    case flat::BlockingCategory_AD_BLOCKING_9:
      return BlockingCategory::kAdBlocking9;
    case flat::BlockingCategory_AD_BLOCKING_10:
      return BlockingCategory::kAdBlocking10;
    case flat::BlockingCategory_AD_BLOCKING_11:
      return BlockingCategory::kAdBlocking11;
    case flat::BlockingCategory_AD_BLOCKING_12:
      return BlockingCategory::kAdBlocking12;
    case flat::BlockingCategory_AD_BLOCKING_13:
      return BlockingCategory::kAdBlocking13;
    default:
      NOTREACHED();
  }
}

void GetActivationsFromCandidates(
    const FlatRuleIdList* sorted_candidates,
    const RulesIndex::IndexRulesSources& rule_sources,
    const RulePatternMatcher::UrlInfo& url,
    const RulesIndex::BaseQuery& query,
    BlockingCategories for_blocking_categories,
    ActivationsFound* activations) {
  for (const flat::RuleIdPerCategory* rule_id_per_category :
       *sorted_candidates) {
    for (const flat::RuleIdForCategory* rule_id_for_category :
         *rule_id_per_category->per_category()) {
      BlockingCategory category =
          FromFlatCategory(rule_id_for_category->category());
      if (!for_blocking_categories.Has(category)) {
        continue;
      }

      RuleAndSource rule_and_source = GetRequestFilterRuleAndSourceFromId(
          rule_sources, *rule_id_for_category);
      const flat::RequestFilterRule& rule = *rule_and_source.rule;

      ActivationsFound modified_activations = *activations;
      // Avoid expensive tests if the rule wouldn't change anything.
      if (!AddActivationsFromRule(modified_activations, category,
                                  rule_and_source)) {
        continue;
      }

      if (!DoesRulePartyMatch(rule, query)) {
        continue;
      }

      if (!DoesOriginMatchFromDomainConstraints(query.GetOrigin(),
                                                rule_and_source, false)) {
        continue;
      }

      if (!DoesUrlMatchRulePattern(rule_and_source, url, false)) {
        continue;
      }

      std::swap(*activations, modified_activations);
    }
  }
  return;
}

// `sorted_candidates` is sorted by GetRulePriority. This returns the first
// matching rule in `sorted_candidates` or null if no rule matches.
void FindMatchAmongCandidates(
    const FlatRuleIdList* sorted_candidates,
    const RulesIndex::IndexRulesSources& rule_sources,
    const RulePatternMatcher::UrlInfo& url,
    const RulesIndex::RequestQuery& query,
    BlockingCategories for_blocking_categories,
    bool must_intersect_host,
    bool allow_documents_for_ad_attribution,
    flat::ResourceType resource_type,
    const std::optional<RulesIndex::AdAttributionMatchParams>&
        ad_attribution_match_params,
    BlockingCategoryArray<std::optional<RuleAndSource>>&
        found_rule_and_source) {
  for (const flat::RuleIdPerCategory* rule_id_per_category :
       *sorted_candidates) {
    BlockingCategories categories_to_remove;
    for (const flat::RuleIdForCategory* rule_id_for_category :
         *rule_id_per_category->per_category()) {
      BlockingCategory category =
          FromFlatCategory(rule_id_for_category->category());
      if (!for_blocking_categories.Has(category)) {
        continue;
      }

      RuleAndSource rule_and_source = GetRequestFilterRuleAndSourceFromId(
          rule_sources, *rule_id_for_category);
      const flat::RequestFilterRule& rule = *rule_and_source.rule;
      if (found_rule_and_source[category] &&
          GetRulePriority(*found_rule_and_source[category]->rule) >=
              GetRulePriority(*rule_and_source.rule)) {
        categories_to_remove.Put(category);
        continue;
      }

      if (!DoesRuleResourceMatch(rule, resource_type)) {
        continue;
      }

      if (!DoesRulePartyMatch(rule, query)) {
        continue;
      }

      if (!DoesRuleMethodMatch(rule, query.GetMethod())) {
        continue;
      }

      if (!DoesOriginMatchFromDomainConstraints(
              query.GetOrigin(), rule_and_source,
              query.WantsDisableGenericRules().Has(category))) {
        continue;
      }

      if (!DoesUrlMatchRulePattern(rule_and_source, url, must_intersect_host)) {
        continue;
      }

      if (rule.options() & flat::OptionFlag_FOR_AD_QUERY_TRIGGER &&
          !allow_documents_for_ad_attribution) {
        continue;
      }

      if (rule.ad_domains_and_query_triggers()) {
        if (!ad_attribution_match_params) {
          continue;
        }

        bool query_and_trigger_match = false;
        for (const auto* ad_domain_and_query_trigger :
             *rule.ad_domains_and_query_triggers()) {
          query_and_trigger_match = DoesMatchAdAttributionParams(
              *ad_attribution_match_params, url.fold_case_spec(),
              ad_domain_and_query_trigger->string_view());
          if (query_and_trigger_match) {
            break;
          }
        }

        if (!query_and_trigger_match) {
          continue;
        }
      }

      found_rule_and_source[category] = rule_and_source;
    }

    for_blocking_categories.RemoveAll(categories_to_remove);

    if (for_blocking_categories.empty()) {
      return;
    }
  }
}

// `sorted_candidates` is sorted with by GetRulePriority. The modifier value
// of matching rules are stored in `result` based on modifier type. For a
// given modifier value, only the rule with highest priority is stored for a
// given modifier value gets stored. If a pass all rule is encountered, it is
// stored separately and no further tule gets entered for that type.
void FindModifierRulesMatchesCandidates(
    const FlatRuleIdList* sorted_candidates_list,
    const RulesIndex::IndexRulesSources& rule_sources,
    const RulePatternMatcher::UrlInfo& url,
    const RulesIndex::RequestQuery& query,
    BlockingCategories for_blocking_categories,
    flat::ResourceType resource_type,
    FoundModifiersByTypeInternal& result) {
  const FlatRuleIdList* sorted_candidates = sorted_candidates_list;

  for (const flat::RuleIdPerCategory* rule_id_per_category :
       *sorted_candidates) {
    BlockingCategories removed_categories;
    for (const flat::RuleIdForCategory* rule_id_for_category :
         *rule_id_per_category->per_category()) {
      BlockingCategory category =
          FromFlatCategory(rule_id_for_category->category());
      if (!for_blocking_categories.Has(category)) {
        continue;
      }

      RuleAndSource rule_and_source = GetRequestFilterRuleAndSourceFromId(
          rule_sources, *rule_id_for_category);
      const flat::RequestFilterRule& rule = *rule_and_source.rule;

      CHECK(rule.modifier());

      FoundModifiersInternal& found = result[category][*rule.modifier()];
      if (rule.decision() == flat::Decision_MODIFY) {
        found.found_modify_rules = true;
      }
      if (found.pass_all_rule &&
          rule_and_source.rule->decision() <= flat::Decision_PASS) {
        removed_categories.Put(category);
        break;
      }

      if (!IsFullModifierPassRule(rule)) {
        for (const auto* modifer_value : *rule.modifier_values()) {
          auto existing = found.details_for_value.find(modifer_value->str());
          if (existing != found.details_for_value.end() &&
              GetRulePriority(*existing->second.rule_and_source.rule) >
                  GetRulePriority(*rule_and_source.rule)) {
            if (rule_and_source.rule->decision() != flat::Decision_PASS) {
              existing->second.is_effective = true;
            }
            continue;
          }
        }
      }

      if (found.pass_all_rule &&
          rule_and_source.rule->decision() != flat::Decision_MODIFY_IMPORTANT) {
        continue;
      }

      if (!DoesRuleMethodMatch(rule, query.GetMethod())) {
        continue;
      }

      if (!DoesRuleResourceMatch(rule, resource_type)) {
        continue;
      }

      if (!DoesRulePartyMatch(rule, query)) {
        continue;
      }

      if (!DoesOriginMatchFromDomainConstraints(
              query.GetOrigin(), rule_and_source,
              query.WantsDisableGenericRules().Has(category))) {
        continue;
      }

      if (!DoesUrlMatchRulePattern(rule_and_source, url, false)) {
        continue;
      }

      if (IsFullModifierPassRule(rule)) {
        found.pass_all_rule = rule_and_source;
        std::erase_if(
            found.details_for_value, [](const auto& details_for_value) {
              return details_for_value.second.rule_and_source.rule
                         ->decision() != flat::Decision_MODIFY_IMPORTANT;
            });
      } else {
        for (const auto* modifier_value : *rule.modifier_values()) {
          found.details_for_value[modifier_value->str()] = {
              .rule_and_source = rule_and_source,
              .is_effective =
                  rule_and_source.rule->decision() != flat::Decision_PASS};
        }
      }
    }

    for_blocking_categories.RemoveAll(removed_categories);
    if (for_blocking_categories.empty()) {
      return;
    }
  }
}

void FindMatchingRuleInMap(
    std::string_view url_spec,
    const flat::RulesMap* const rule_map,
    base::FunctionRef<void(const FlatRulesByModifierList*)> callback) {
  const FlatNGramIndex* hash_table = rule_map->ngram_index();
  const flat::NGramToRules* empty_slot = rule_map->ngram_index_empty_slot();
  DCHECK_NE(hash_table, nullptr);

  NGramHashTableProber prober;

  auto ngrams = url_pattern_index::CreateNGramExtractor<
      RulesIndex::kNGramSize, uint64_t,
      url_pattern_index::NGramCaseExtraction::kCaseSensitive>(
      url_spec, [](char) { return false; });

  for (uint64_t ngram : ngrams) {
    const uint32_t slot_index = prober.FindSlot(
        ngram, hash_table->size(),
        [hash_table, empty_slot](NGram ngram, uint32_t slot_index) {
          const flat::NGramToRules* entry = hash_table->Get(slot_index);
          DCHECK_NE(entry, nullptr);
          return entry == empty_slot || entry->ngram() == ngram;
        });
    DCHECK_LT(slot_index, hash_table->size());

    const flat::NGramToRules* entry = hash_table->Get(slot_index);
    if (entry == empty_slot)
      continue;
    callback(entry->rules_by_modifier());
  }

  if (rule_map->fallback_rules_by_modifier()->size() != 0) {
    callback(rule_map->fallback_rules_by_modifier());
  }
}

void GetSelectorsForDomain(
    BlockingCategories for_categories,
    BlockingCategories skip_cosmetic_rules,
    const RulesIndex::IndexRulesSources& rules_sources,
    ContentInjectionIndexTraversalResults* results,
    const flatbuffers::Vector<
        flatbuffers::Offset<flat::ContentInjectionRuleForDomain>>&
        rules_for_domains) {
  for (const auto* rules_for_domain : rules_for_domains) {
    for (const flat::ContentInjectionRuleForDomainAndCategory*
             rules_for_domain_and_category :
         *rules_for_domain->per_category()) {
      BlockingCategory category = FromFlatCategory(
          rules_for_domain_and_category->rule_id()->category());
      if (!for_categories.Has(category)) {
        continue;
      }

      switch (rules_for_domain_and_category->rule_type()) {
        case flat::ContentInjectionRuleType_COSMETIC: {
          if (skip_cosmetic_rules.Has(category)) {
            continue;
          }
          const flat::CosmeticRule* rule = GetCosmeticRuleFromId(
              rules_sources, *rules_for_domain_and_category->rule_id());
          if (rules_for_domain_and_category->allow()) {
            results->cosmetic_rules.selected[rule].Remove(category);
            results->cosmetic_rules.exceptions[rule].Put(category);
          } else {
            DCHECK(!results->cosmetic_rules.exceptions.contains(rule) ||
                   !results->cosmetic_rules.exceptions[rule].Has(category));
            results->cosmetic_rules.selected[rule].Put(category);
          }
          break;
        }
        case flat::ContentInjectionRuleType_SCRIPTLET_INJECTION: {
          const flat::ScriptletInjectionRule* rule =
              GetScriptletInjectionRuleFromId(
                  rules_sources, *rules_for_domain_and_category->rule_id());
          if (rules_for_domain_and_category->allow()) {
            results->scriptlet_injection_rules.selected[rule].Remove(category);
            results->scriptlet_injection_rules.exceptions[rule].Put(category);
          } else {
            DCHECK(
                !results->scriptlet_injection_rules.exceptions.contains(rule) ||
                !results->scriptlet_injection_rules.exceptions[rule].Has(
                    category));
            results->scriptlet_injection_rules.selected[rule].Put(category);
          }
          break;
        }
      }
    }
  }
}
}  // namespace

// static
std::optional<RulesIndex> RulesIndex::CreateInstance(
    IndexRulesSources rules_sources,
    std::string rules_index_buffer) {
  const flat::RulesIndex* const rules_index =
      flat::GetRulesIndex(rules_index_buffer.data());

  // Check that the index we got matches the rules for which it was built.
  for (const auto* info : *rules_index->sources_info()) {
    auto rule_source = rules_sources.find(info->id());
    if (rule_source == rules_sources.end()) {
      return std::nullopt;
    }
    if (rule_source->second.rules_buffer->checksum() !=
        info->checksum()->str()) {
      return std::nullopt;
    }
    if (ToFlatBlockingCategories(rule_source->second.enabled_for_categories) !=
        info->enabled_for_categories()) {
      return std::nullopt;
    }
  }

  return RulesIndex(std::move(rules_sources), std::move(rules_index_buffer),
                    rules_index);
}

RulesIndex::RulesIndex(IndexRulesSources rules_sources,
                       std::string rules_index_buffer,
                       const flat::RulesIndex* const rules_index)
    : index_rule_sources_(std::move(rules_sources)),
      rules_index_buffer_(std::move(rules_index_buffer)),
      rules_index_(rules_index),
      activations_cache_(kActivationOriginCacheSize),
      matched_rules_cache_(kMatchedRulesOriginCacheSize) {}

RulesIndex::~RulesIndex() = default;

RulesIndex::RulesIndex(RulesIndex&&) = default;
RulesIndex& RulesIndex::operator=(RulesIndex&&) = default;

const RulesIndex::ActivationResults& RulesIndex::FindActivations(
    BlockingCategories for_blocking_categories,
    const BaseQuery& query) const {
  auto origin_hit = activations_cache_.Get(query.GetOrigin());
  if (origin_hit == activations_cache_.end()) {
    origin_hit = activations_cache_.Put(
        query.GetOrigin(), ActivationForURLs(kActivationUrlCacheSize));
  }

  auto url_hit = origin_hit->second.Get(query.GetUrl());
  if (url_hit != origin_hit->second.end()) {
    BlockingCategories found_categories;
    for (BlockingCategory category : for_blocking_categories) {
      if (url_hit->second[category]) {
        found_categories.Put(category);
      }
    }
    for_blocking_categories.RemoveAll(found_categories);
  } else {
    url_hit = origin_hit->second.Put(query.GetUrl(), ActivationResults{});
  }

  if (for_blocking_categories.empty()) {
    return url_hit->second;
  }

  ActivationsFound activations;

  CHECK(CanFilterUrl(query.GetUrl(), false));

  RulePatternMatcher::UrlInfo url_info(query.GetUrl());

  auto handle_matches =
      [this, &activations, &url_info, &query,
       for_blocking_categories](const FlatRulesByModifierList* rule_list) {
        // This is used for activations. All rules are expected to be grouped
        // together, regardless of modifier.
        CHECK(rule_list->size() == 1);

        GetActivationsFromCandidates(rule_list->Get(0)->rules(),
                                     index_rule_sources_, url_info, query,
                                     for_blocking_categories, &activations);
      };

  FindMatchingRuleInMap(url_info.fold_case_spec(),
                        rules_index_->activation_rules_map(), handle_matches);

  auto convert_activation_type = [](flat::ActivationType activation_type) {
    switch (activation_type) {
      case flat::ActivationType_DOCUMENT:
        return ActivationType::kWholeDocument;
      case flat::ActivationType_SPECIFIC_HIDE:
        return ActivationType::kSpecificHide;
      case flat::ActivationType_GENERIC_BLOCK:
        return ActivationType::kGenericBlock;
      case flat::ActivationType_GENERIC_HIDE:
        return ActivationType::kGenericHide;
      case flat::ActivationType_ATTRIBUTE_ADS:
        return ActivationType::kAttributeAds;
      default:
        NOTREACHED();
    }
  };

  for (BlockingCategory category : for_blocking_categories) {
    ActivationResultForCategory& result_for_category =
        url_hit->second[category].emplace();

    for (const auto& [activation_type, activation] : activations[category]) {
      result_for_category[convert_activation_type(activation_type)] =
          ToRuleStub(activation, category);
    }
  }

  return url_hit->second;
}

const std::optional<RequestFilterRuleStub>&
RulesIndex::FindMatchingBlockingRule(
    BlockingCategories for_blocking_categories,
    const RequestQuery& query,
    bool must_intersect_host,
    ResourceType resource_type,
    bool allow_documents_for_ad_attribution,
    std::optional<AdAttributionMatchParams> ad_attribution_match_params) const {
  static const std::optional<RequestFilterRuleStub> kEmpty;
  if (for_blocking_categories.empty()) {
    return kEmpty;
  }

  CHECK(CanFilterUrl(query.GetUrl(),
                     resource_type == ResourceType::kPopup ||
                         resource_type == ResourceType::kPopunder));

  RequestFlagsCacheKey flags_key{
      .disable_generic_rules = query.WantsDisableGenericRules(),
      .must_intersect_host = must_intersect_host,
      .method = std::string(query.GetMethod()),
      .resource_type = resource_type,
      .attribution_match_params = std::move(ad_attribution_match_params)};

  auto origin_hit = matched_rules_cache_.Get(query.GetOrigin());
  if (origin_hit == matched_rules_cache_.end()) {
    origin_hit = matched_rules_cache_.Put(
        query.GetOrigin(), MatchedRulesForUrl(kMatchedRulesUrlCacheSize));
  }
  auto url_hit = origin_hit->second.Get(query.GetUrl());
  if (url_hit == origin_hit->second.end()) {
    url_hit = origin_hit->second.Put(query.GetUrl(), MatchedRulesForFlags{});
  }

  auto cache_hit = url_hit->second.find(flags_key);
  if (cache_hit == url_hit->second.end()) {
    cache_hit = url_hit->second
                    .try_emplace(std::move(flags_key), MatchedRulesCacheItem{})
                    .first;
  }

  BlockingCategories found_categories;
  for (BlockingCategory category : for_blocking_categories) {
    if (cache_hit->second.blocking_rule[category]) {
      found_categories.Put(category);
    }
  }
  BlockingCategories for_blocking_categories_lookup = for_blocking_categories;
  for_blocking_categories_lookup.RemoveAll(found_categories);

  if (!for_blocking_categories_lookup.empty()) {
    RulePatternMatcher::UrlInfo url_info(query.GetUrl());

    flat::ResourceType flat_resource_type = ToFlatResourceType(resource_type);

    BlockingCategoryArray<std::optional<RuleAndSource>> found_rule_and_source;
    auto handle_matches =
        [this, &found_rule_and_source, &url_info, must_intersect_host,
         allow_documents_for_ad_attribution, &query,
         for_blocking_categories_lookup, flat_resource_type,
         &cache_hit](const FlatRulesByModifierList* rule_list) {
          // This is used for request blocking. All rules are expected to be
          // grouped together, regardless of modifier.
          CHECK(rule_list->size() == 1);
          FindMatchAmongCandidates(
              rule_list->Get(0)->rules(), index_rule_sources_, url_info, query,
              for_blocking_categories_lookup, must_intersect_host,
              allow_documents_for_ad_attribution, flat_resource_type,
              cache_hit->first.attribution_match_params, found_rule_and_source);
        };

    FindMatchingRuleInMap(url_info.fold_case_spec(),
                          rules_index_->before_request_map(), handle_matches);

    for (BlockingCategory category : for_blocking_categories_lookup) {
      cache_hit->second.blocking_rule[category].emplace();
      if (found_rule_and_source[category]) {
        *cache_hit->second.blocking_rule[category] =
            ToRuleStub(*found_rule_and_source[category], category);
      }
    }
  }

  std::optional<std::pair<BlockingCategory, RulePriority>> result;
  for (BlockingCategory category : for_blocking_categories) {
    // The lookup code should have ensured that the result is now in the cache
    CHECK(cache_hit->second.blocking_rule[category]);
    const std::optional<RequestFilterRuleStub>& result_for_category =
        *cache_hit->second.blocking_rule[category];
    if (!result_for_category) {
      continue;
    }
    if (!result) {
      // Start with the first useful category we meet as the result.
      result = {category, result_for_category->priority};
      continue;
    }
    switch (result_for_category->priority) {
      case RulePriority::kModify:
        // Allow rules are overriden by block rules in other categories.
        if (result->second != RulePriority::kModifyImportant) {
          result = {category, result_for_category->priority};
        }
        break;
      case RulePriority::kPass:
        // Pass rules don't have priority over anything. We already selected a
        // pass rule if it was the first category we met.
        break;
      case RulePriority::kPassAll:
        NOTREACHED() << "Only modifier rules can be pass all";
      case RulePriority::kPassAdAttribution:
        if (result->second == RulePriority::kPass) {
          result = {category, result_for_category->priority};
        }
        break;
      case RulePriority::kModifyImportant:
        result = {category, result_for_category->priority};
    }
  }

  return result ? *cache_hit->second.blocking_rule[result->first] : kEmpty;
}

const BlockingCategoryArray<RulesIndex::FoundModifiersByType>&
RulesIndex::FindMatchingModifierRules(
    ModifierCategory category,
    BlockingCategories for_blocking_categories,
    const RequestQuery& query,
    std::optional<ResourceType> resource_type) const {
  CHECK(CanFilterUrl(query.GetUrl(),
                     resource_type == ResourceType::kPopup ||
                         resource_type == ResourceType::kPopunder));

  RequestFlagsCacheKey flags_key{
      .disable_generic_rules = query.WantsDisableGenericRules(),
      .method = std::string(query.GetMethod()),
      .resource_type = resource_type,
      .attribution_match_params = std::nullopt};

  auto origin_hit = matched_rules_cache_.Get(query.GetOrigin());
  if (origin_hit == matched_rules_cache_.end()) {
    origin_hit = matched_rules_cache_.Put(
        query.GetOrigin(), MatchedRulesForUrl(kMatchedRulesUrlCacheSize));
  }
  auto url_hit = origin_hit->second.Get(query.GetUrl());
  if (url_hit == origin_hit->second.end()) {
    url_hit = origin_hit->second.Put(query.GetUrl(), MatchedRulesForFlags{});
  }

  auto cache_hit = url_hit->second.find(flags_key);
  if (cache_hit == url_hit->second.end()) {
    cache_hit = url_hit->second
                    .try_emplace(std::move(flags_key), MatchedRulesCacheItem{})
                    .first;
  }

  BlockingCategories found_categories;
  for (BlockingCategory blocking_category : for_blocking_categories) {
    if (cache_hit->second.categories_in_cache[blocking_category].Has(
            category)) {
      found_categories.Put(blocking_category);
    }
  }

  BlockingCategories for_blocking_categories_lookup = for_blocking_categories;
  for_blocking_categories_lookup.RemoveAll(found_categories);

  if (for_blocking_categories_lookup.empty()) {
    return cache_hit->second.modifiers;
  }

  const flat::RulesMap* rule_map = [this, category]() {
    switch (category) {
      case ModifierCategory::kBlockedRequest:
        return rules_index_->blocked_request_modifiers();
      case ModifierCategory::kAllowedRequest:
        return rules_index_->allowed_request_modifiers();
      case ModifierCategory::kHeadersReceived:
        return rules_index_->headers_received_map();
    }
  }();

  FoundModifiersByTypeInternal found_modifiers_by_type;
  RulePatternMatcher::UrlInfo url_info(query.GetUrl());

  flat::ResourceType flat_resource_type =
      resource_type ? ToFlatResourceType(*resource_type)
                    : flat::ResourceType_ANY;

  auto handle_matches = [this, &found_modifiers_by_type, &url_info, &query,
                         for_blocking_categories, flat_resource_type](
                            const FlatRulesByModifierList* rule_list) {
    for (const flat::PrioritizedRuleList* sorted_candidates_list : *rule_list) {
      FindModifierRulesMatchesCandidates(
          sorted_candidates_list->rules(), index_rule_sources_, url_info, query,
          for_blocking_categories, flat_resource_type, found_modifiers_by_type);
    }
  };

  FindMatchingRuleInMap(url_info.fold_case_spec(), rule_map, handle_matches);

  auto convert_modifier_type = [](flat::ModifierType modifier_type) {
    switch (modifier_type) {
      case flat::ModifierType_REDIRECT:
        return ModifierType::kRedirect;
      case flat::ModifierType_CSP:
        return ModifierType::kCsp;
      case flat::ModifierType_AD_QUERY_TRIGGER:
        return ModifierType::kAdQueryTrigger;
      default:
        NOTREACHED();
    }
  };

  for (BlockingCategory blocking_category : for_blocking_categories) {
    cache_hit->second.categories_in_cache[blocking_category].Put(category);
    for (auto& [modifier_type, found_modifiers] :
         found_modifiers_by_type[blocking_category]) {
      cache_hit->second
          .modifiers[blocking_category][convert_modifier_type(modifier_type)] =
          ToPublicFoundModifiers(found_modifiers, blocking_category);
    }
  }

  return cache_hit->second.modifiers;
}

std::string RulesIndex::GetDefaultStylesheet(
    BlockingCategories for_categories) const {
  std::string result = "";

  for (const flat::DefaultStylesheetForCategory* stylesheet_for_category :
       *rules_index_->default_stylesheet_per_category()) {
    if (for_categories.Has(
            FromFlatCategory(stylesheet_for_category->category()))) {
      result += stylesheet_for_category->stylesheet()->c_str();
    }
  }

  return result;
}

RulesIndex::InjectionData::InjectionData() = default;
RulesIndex::InjectionData::InjectionData(InjectionData&& other) = default;
RulesIndex::InjectionData::~InjectionData() = default;
RulesIndex::InjectionData& RulesIndex::InjectionData::operator=(
    InjectionData&& other) = default;

RulesIndex::InjectionData RulesIndex::GetInjectionDataForOrigin(
    const url::Origin& origin,
    BlockingCategories for_blocking_categories,
    BlockingCategories disable_specific_cosmetic_rules,
    BlockingCategories disable_generic_cosmetic_rules) const {
  ContentInjectionIndexTraversalResults results;

  if (for_blocking_categories.empty()) {
    return results.ToInjectionData();
  }

  const flat::ContentInjectionRulesTreeRoot* tree =
      rules_index_->content_injection_rules_tree();

  for (const auto* rules_for_domain : *tree->rules()) {
    for (const flat::ContentInjectionRuleForDomainAndCategory*
             rules_for_domain_and_category :
         *rules_for_domain->per_category()) {
      BlockingCategory category = FromFlatCategory(
          rules_for_domain_and_category->rule_id()->category());
      if (!for_blocking_categories.Has(category)) {
        continue;
      }
      switch (rules_for_domain_and_category->rule_type()) {
        case flat::ContentInjectionRuleType_COSMETIC: {
          const flat::CosmeticRule* rule = GetCosmeticRuleFromId(
              index_rule_sources_, *rules_for_domain_and_category->rule_id());
          if (rules_for_domain_and_category->allow())
            results.cosmetic_rules.exceptions[rule].Put(category);
          else if (!disable_generic_cosmetic_rules.Has(category))
            results.cosmetic_rules.selected[rule].Put(category);
          break;
        }
        case flat::ContentInjectionRuleType_SCRIPTLET_INJECTION: {
          const flat::ScriptletInjectionRule* rule =
              GetScriptletInjectionRuleFromId(
                  index_rule_sources_,
                  *rules_for_domain_and_category->rule_id());
          CHECK(rules_for_domain_and_category->allow());
          results.scriptlet_injection_rules.exceptions[rule].Put(category);
          break;
        }
      }
    }
  }

  if (origin.host().empty())
    return results.ToInjectionData();

  // Note that disable_specific_cosmetic hide does not apply to scriptlets in
  // the uBlock implementatio, so we still retrieve those.

  const size_t registry_length =
      net::registry_controlled_domains::GetCanonicalHostRegistry(
          origin.host(),
          net::registry_controlled_domains::INCLUDE_UNKNOWN_REGISTRIES,
          net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)
          .transform(&std::string_view::size)
          .value_or(0);
  const flat::ContentInjectionRulesTreeNode* hostname_node =
      tree->nodes()->Get(tree->hostnames_index());
  const flat::ContentInjectionRulesTreeNode* entity_node = nullptr;
  size_t seen_length = 0;

  auto labels = base::SplitStringPiece(
      origin.host(), ".", base::WhitespaceHandling::KEEP_WHITESPACE,
      base::SplitResult::SPLIT_WANT_ALL);

  for (std::string_view& label : base::Reversed(labels)) {
    if (hostname_node) {
      std::optional<uint32_t> subdomain_node_index = GetSubdomainNodeIndex(
          label, tree->nodes()->size(), hostname_node->first_child_node_index(),
          hostname_node->subdomains());
      hostname_node = subdomain_node_index
                          ? tree->nodes()->Get(*subdomain_node_index)
                          : nullptr;
    }
    if (entity_node) {
      std::optional<uint32_t> subdomain_node_index = GetSubdomainNodeIndex(
          label, tree->nodes()->size(), entity_node->first_child_node_index(),
          entity_node->subdomains());
      entity_node = subdomain_node_index
                        ? tree->nodes()->Get(*subdomain_node_index)
                        : nullptr;
    }

    if (hostname_node) {
      GetSelectorsForDomain(
          for_blocking_categories, disable_specific_cosmetic_rules,
          index_rule_sources_, &results, *hostname_node->rules());
    }

    if (entity_node) {
      GetSelectorsForDomain(
          for_blocking_categories, disable_specific_cosmetic_rules,
          index_rule_sources_, &results, *entity_node->rules());
    }

    seen_length += label.length() + 1;
    if (seen_length == registry_length + 1) {
      entity_node = tree->nodes()->Get(tree->entities_index());
    }
  }

  for (auto* regex : *tree->regexes()) {
    // Use the rule buffer from the first rule using this regex to cache it.
    // There will in most cases only be one anyway.
    CHECK_GT(regex->rules()->size(), 0ull);
    const RuleBufferHolder& rule_buffer =
        *index_rule_sources_.at(regex->associate_with_source_id()).rules_buffer;

    if (RE2::PartialMatch(
            re2::StringPiece(origin.host().data(), origin.host().size()),
            rule_buffer.GetRegexForPattern(regex->regex()))) {
      GetSelectorsForDomain(disable_specific_cosmetic_rules,
                            for_blocking_categories, index_rule_sources_,
                            &results, *regex->rules());
    }
  }

  return results.ToInjectionData();
}

RulesIndex::BaseQuery::~BaseQuery() = default;
RulesIndex::RequestQuery::~RequestQuery() = default;
}  // namespace adblock_filter
