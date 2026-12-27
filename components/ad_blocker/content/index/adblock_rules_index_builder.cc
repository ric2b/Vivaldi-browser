// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/index/adblock_rules_index_builder.h"

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file.h"
#include "base/files/file_util.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/content/index/index_utils.h"
#include "components/ad_blocker/content/index/stylesheet_builder.h"
#include "components/url_pattern_index/closed_hash_map.h"
#include "components/url_pattern_index/ngram_extractor.h"
#include "components/url_pattern_index/uint64_hasher.h"
#include "content/public/browser/browser_context.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_index_generated.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_list_generated.h"

namespace adblock_filter {

namespace {

struct RuleId {
  uint32_t source_id;
  uint32_t rule_nr;
};

using RuleIdPerCategory = BlockingCategoryArray<std::optional<RuleId>>;

// The integer type used to represent N-grams.
using NGram = uint64_t;
// The hasher used for hashing N-grams.
using NGramHasher = url_pattern_index::Uint64ToUint32Hasher;
// The hash table probe sequence used both by UrlPatternIndex and its builder.
using NGramHashTableProber =
    url_pattern_index::DefaultProber<NGram, NGramHasher>;

using SourceInfoOffset = flatbuffers::Offset<flat::SourceInfo>;
using RuleIdForCategoryOffset = flatbuffers::Offset<flat::RuleIdForCategory>;
using RuleIdPerCategoryOffset = flatbuffers::Offset<flat::RuleIdPerCategory>;
using PrioritizedRuleListOffset =
    flatbuffers::Offset<flat::PrioritizedRuleList>;
using RulesMapOffset = flatbuffers::Offset<flat::RulesMap>;
using RulesIndexOffset = flatbuffers::Offset<flat::RulesIndex>;
using DefaultStylesheetForCategoryOffset =
    flatbuffers::Offset<flat::DefaultStylesheetForCategory>;

using RuleList =
    std::vector<std::pair<const flat::RequestFilterRule*, RuleIdPerCategory>>;

using MutableRulesList =
    absl::flat_hash_map<std::optional<flat::ModifierType>, RuleList>;
using SourceInfos = std::vector<SourceInfoOffset>;

using ContentInjectionTreeNodeOffset =
    flatbuffers::Offset<flat::ContentInjectionRulesTreeNode>;
using ContentInjectionRuleTreeNodes =
    std::vector<ContentInjectionTreeNodeOffset>;
using ContentInjectionRuleForDomainOffset =
    flatbuffers::Offset<flat::ContentInjectionRuleForDomain>;
using ContentInjectionRuleForDomainOffsets = flatbuffers::Offset<
    flatbuffers::Vector<ContentInjectionRuleForDomainOffset>>;

using MutableNGramMap = url_pattern_index::
    ClosedHashMap<NGram, MutableRulesList, NGramHashTableProber>;

struct SeenRuleBodies {
  std::map<const flat::CosmeticRule*, bool, ContentInjectionRuleBodyCompare>
      cosmetic_rule_bodies;
  std::map<const flat::ScriptletInjectionRule*,
           bool,
           ContentInjectionRuleBodyCompare>
      scriptlet_injection_rule_bodies;
};

using SeenRuleBodiesByCategory = BlockingCategoryArray<SeenRuleBodies>;

static_assert(RulesIndex::kNGramSize <= sizeof(NGram),
              "NGram type is too narrow.");

struct IndexBuildData {
  MutableNGramMap map;
  MutableRulesList fallback;
};

struct ContentInjectionRuleForDomainAndCategory {
  RuleId rule_id;
  bool allow;
};

using ContentInjectionRuleForDomain = BlockingCategoryArray<
    std::optional<ContentInjectionRuleForDomainAndCategory>>;

template <class T>
struct RuleType {};

template <>
struct RuleType<flat::CosmeticRule> {
  static constexpr flat::ContentInjectionRuleType value =
      flat::ContentInjectionRuleType_COSMETIC;
};

template <>
struct RuleType<flat::ScriptletInjectionRule> {
  static constexpr flat::ContentInjectionRuleType value =
      flat::ContentInjectionRuleType_SCRIPTLET_INJECTION;
};

struct ContentInjectionRuleTreeNodeContent {
  std::map<const flat::CosmeticRule*,
           ContentInjectionRuleForDomain,
           ContentInjectionRuleBodyCompare>
      rule_from_cosmetic_rule_body;
  std::map<const flat::ScriptletInjectionRule*,
           ContentInjectionRuleForDomain,
           ContentInjectionRuleBodyCompare>
      rule_from_scriptlet_injection_rule_body;

  std::map<const flat::CosmeticRule*,
           ContentInjectionRuleForDomain,
           ContentInjectionRuleBodyCompare>&
  GetMap(const flat::CosmeticRule* rule) {
    return rule_from_cosmetic_rule_body;
  }

  std::map<const flat::ScriptletInjectionRule*,
           ContentInjectionRuleForDomain,
           ContentInjectionRuleBodyCompare>&
  GetMap(const flat::ScriptletInjectionRule* rule) {
    return rule_from_scriptlet_injection_rule_body;
  }
};

struct ContentInjectionRuleTreeNode {
  std::map<std::string, ContentInjectionRuleTreeNode> subdomains;
  ContentInjectionRuleTreeNodeContent content;
};

struct RegexData {
  uint32_t associate_with_source_id;
  ContentInjectionRuleTreeNodeContent content;
};

struct ContentInjectionRuleTreeRoot {
  ContentInjectionRuleTreeNodeContent content;
  ContentInjectionRuleTreeNode hostname_tree;
  ContentInjectionRuleTreeNode entity_tree;
  std::map<std::string, RegexData> regexes;
};

// The goal of this comparator is to provide some sort of order as fast as
// possible to make inserting into a map or set fast. We don't care about
// whether the order makes any logical sense. The various parts of the rules
// are compared in an order that loosely aims to check the items that are more
// likely to be different first.
struct RequestFilterRuleCompare {
  static std::weak_ordering CompareDomainConstraintsNode(
      const flat::DomainConstraintsTree* lhs_tree,
      const flat::DomainConstraintsNode* lhs,
      const flat::DomainConstraintsTree* rhs_tree,
      const flat::DomainConstraintsNode* rhs) {
    auto type_ordering = lhs->type() <=> rhs->type();
    if (type_ordering != 0) {
      return type_ordering;
    }

    if (!lhs->first_child_node_index() && !rhs->first_child_node_index()) {
      return std::weak_ordering::equivalent;
    }

    if (!lhs->first_child_node_index()) {
      return std::weak_ordering::less;
    }

    if (!rhs->first_child_node_index()) {
      return std::weak_ordering::greater;
    }

    auto first_child_node_index_ordering =
        *lhs->first_child_node_index() <=> *rhs->first_child_node_index();
    if (first_child_node_index_ordering != 0) {
      return first_child_node_index_ordering;
    }

    auto subdomains_ordering =
        FastCompareFlatStringVector(lhs->subdomains(), rhs->subdomains());

    if (subdomains_ordering != 0) {
      return subdomains_ordering;
    }

    for (size_t i = 0; i < lhs->subdomains()->size(); i++) {
      auto child_ordering = CompareDomainConstraintsNode(
          lhs_tree, lhs_tree->nodes()->Get(*lhs->first_child_node_index() + i),
          rhs_tree, rhs_tree->nodes()->Get(*rhs->first_child_node_index() + i));

      if (child_ordering != 0) {
        return child_ordering;
      }
    }

    return std::weak_ordering::equivalent;
  }

  static std::weak_ordering CompareDomainConstraintsTree(
      const flat::DomainConstraintsTree* lhs,
      const flat::DomainConstraintsTree* rhs) {
    auto size_ordering = lhs->nodes()->size() <=> rhs->nodes()->size();
    if (size_ordering != 0)
      return size_ordering;

    auto included_regexes_ordering = FastCompareFlatStringVector(
        lhs->included_regexes(), rhs->included_regexes());
    if (included_regexes_ordering != 0) {
      return included_regexes_ordering;
    }

    auto excluded_regexes_ordering = FastCompareFlatStringVector(
        lhs->excluded_regexes(), rhs->excluded_regexes());
    if (excluded_regexes_ordering != 0) {
      return excluded_regexes_ordering;
    }

    auto hostnames_ordering = CompareDomainConstraintsNode(
        lhs, lhs->nodes()->Get(lhs->hostnames_node_index()), rhs,
        rhs->nodes()->Get(rhs->hostnames_node_index()));
    if (hostnames_ordering != 0) {
      return hostnames_ordering;
    }

    auto entities_ordering = CompareDomainConstraintsNode(
        lhs, lhs->nodes()->Get(lhs->entities_node_index()), rhs,
        rhs->nodes()->Get(rhs->entities_node_index()));
    if (entities_ordering != 0) {
      return entities_ordering;
    }
    auto type_ordering = lhs->type() <=> rhs->type();
    if (type_ordering != 0) {
      return type_ordering;
    }

    return lhs->has_exclusions() <=> rhs->has_exclusions();
  }

  static std::weak_ordering CompareRequestFilterRule(
      const flat::RequestFilterRule* lhs,
      const flat::RequestFilterRule* rhs) {
    // In order to speed up comparison as much as possible, we want to return as
    // soon as we find a single difference.
    auto pattern_ordering =
        FastCompareFlatString(lhs->pattern(), rhs->pattern());
    if (pattern_ordering != 0) {
      return pattern_ordering;
    }

    auto host_ordering = FastCompareFlatString(lhs->host(), rhs->host());
    if (host_ordering != 0) {
      return host_ordering;
    }

    auto anchor_ordering = lhs->anchor_type() <=> rhs->anchor_type();
    if (anchor_ordering != 0) {
      return anchor_ordering;
    }

    auto domain_tree_ordering = CompareDomainConstraintsTree(
        lhs->from_domain_constraints(), rhs->from_domain_constraints());
    if (domain_tree_ordering != 0) {
      return domain_tree_ordering;
    }

    auto decision_ordering = lhs->decision() <=> rhs->decision();
    if (decision_ordering != 0) {
      return decision_ordering;
    }

    auto options_ordering = lhs->options() <=> rhs->options();
    if (options_ordering != 0) {
      return options_ordering;
    }

    auto resource_types_ordering =
        lhs->resource_types() <=> rhs->resource_types();
    if (resource_types_ordering != 0) {
      return resource_types_ordering;
    }

    auto activation_types_ordering =
        lhs->activation_types() <=> rhs->activation_types();
    if (activation_types_ordering != 0) {
      return activation_types_ordering;
    }

    auto pattern_type_ordering = lhs->pattern_type() <=> rhs->pattern_type();
    if (pattern_type_ordering != 0) {
      return pattern_type_ordering;
    }

    auto modifier_ordering = lhs->modifier() <=> rhs->modifier();
    if (modifier_ordering != 0) {
      return modifier_ordering;
    }

    auto modifier_values_ordering = FastCompareFlatStringVector(
        lhs->modifier_values(), rhs->modifier_values());
    if (modifier_values_ordering != 0) {
      return modifier_values_ordering;
    }

    return FastCompareFlatStringVector(lhs->ad_domains_and_query_triggers(),
                                       rhs->ad_domains_and_query_triggers());
  }

  bool operator()(const flat::RequestFilterRule* lhs,
                  const flat::RequestFilterRule* rhs) const {
    return CompareRequestFilterRule(lhs, rhs) < 0;
  }
};

using RulesIdPerCategory = std::map<const flat::RequestFilterRule*,
                                    RuleIdPerCategory,
                                    RequestFilterRuleCompare>;

std::string GetNGramSearchString(const flat::RequestFilterRule& rule) {
  if (rule.pattern_type() == flat::PatternType_REGEXP)
    return rule.ngram_search_string()->str();
  if ((rule.options() & flat::OptionFlag_IS_CASE_SENSITIVE))
    return rule.ngram_search_string()->str();
  return rule.pattern()->str();
}

void AddRuleToMap(const flat::RequestFilterRule& rule,
                  bool ignore_modifier,
                  RuleIdPerCategory rule_id_per_category,
                  IndexBuildData& build_data) {
  size_t min_list_size = std::numeric_limits<size_t>::max();
  NGram best_ngram = 0;
  std::string pattern = GetNGramSearchString(rule);
  auto ngrams = url_pattern_index::CreateNGramExtractor<
      RulesIndex::kNGramSize, NGram,
      url_pattern_index::NGramCaseExtraction::kCaseSensitive>(
      pattern, [](char c) { return c == '*' || c == '^'; });

  for (uint64_t ngram : ngrams) {
    const MutableRulesList* rules = build_data.map.Get(ngram);
    const size_t list_size = rules ? rules->size() : 0;
    if (list_size < min_list_size) {
      min_list_size = list_size;
      best_ngram = ngram;
      if (list_size == 0)
        break;
    }
  }

  // For activation rules and before request rules, there is no need to take
  // modifiers into account. Group everythin in one list.
  std::optional<flat::ModifierType> modifier;
  if (!ignore_modifier && rule.modifier())
    modifier = *rule.modifier();

  if (best_ngram) {
    build_data.map[best_ngram][modifier].push_back(
        {&rule, std::move(rule_id_per_category)});
  } else {
    build_data.fallback[modifier].push_back(
        {&rule, std::move(rule_id_per_category)});
  }
}

std::optional<flatbuffers::Offset<flatbuffers::Vector<RuleIdPerCategoryOffset>>>
BuildRulesIdPerCategory(flatbuffers::FlatBufferBuilder* builder,
                        RuleList& rule_list_with_priority) {
  std::vector<RuleIdPerCategoryOffset> rules_id_per_category_offsets;

  auto priority_comparator =
      [](const std::pair<const flat::RequestFilterRule*, RuleIdPerCategory>&
             lhs,
         const std::pair<const flat::RequestFilterRule*, RuleIdPerCategory>&
             rhs) {
        return GetRulePriority(*lhs.first) > GetRulePriority(*rhs.first);
      };

  std::sort(rule_list_with_priority.begin(), rule_list_with_priority.end(),
            priority_comparator);

  for (const auto& [rule, rule_id_per_category] : rule_list_with_priority) {
    std::vector<RuleIdForCategoryOffset> rule_id_for_category_offsets;
    for (auto category : BlockingCategories::All()) {
      const std::optional<RuleId>& rule_id = rule_id_per_category[category];
      if (!rule_id) {
        continue;
      }
      RuleIdForCategoryOffset rule_id_for_category =
          flat::CreateRuleIdForCategory(*builder,
                                        ToFlatBlockingCategory(category),
                                        rule_id->source_id, rule_id->rule_nr);
      rule_id_for_category_offsets.push_back(rule_id_for_category);
    }

    CHECK(!rule_id_for_category_offsets.empty());
    rules_id_per_category_offsets.push_back(flat::CreateRuleIdPerCategory(
        *builder, builder->CreateVector(rule_id_for_category_offsets)));
  }

  CHECK(!rules_id_per_category_offsets.empty());
  return builder->CreateVector(rules_id_per_category_offsets);
}

RulesMapOffset BuildFlatMap(flatbuffers::FlatBufferBuilder* builder,
                            IndexBuildData& build_data) {
  std::vector<flatbuffers::Offset<flat::NGramToRules>> flat_map(
      build_data.map.table_size());

  flatbuffers::Offset<flat::NGramToRules> empty_slot_offset =
      flat::CreateNGramToRules(*builder);

  for (size_t i = 0, size = build_data.map.table_size(); i != size; ++i) {
    const uint32_t entry_index = build_data.map.hash_table()[i];
    if (entry_index >= build_data.map.size()) {
      flat_map[i] = empty_slot_offset;
      continue;
    }

    const MutableNGramMap::EntryType& entry =
        build_data.map.entries()[entry_index];

    std::vector<PrioritizedRuleListOffset> rule_list_by_modifier;

    // Retrieve a mutable reference to |entry.second| and sort it in descending
    // order of priority.
    for (auto& [_, rule_list_with_priority] : build_data.map[entry.first]) {
      auto rules_offset =
          BuildRulesIdPerCategory(builder, rule_list_with_priority);
      if (rules_offset) {
        rule_list_by_modifier.push_back(
            flat::CreatePrioritizedRuleList(*builder, *rules_offset));
      }
    }

    CHECK(!rule_list_by_modifier.empty());
    auto rule_list_by_modifier_offset =
        builder->CreateVector(rule_list_by_modifier);
    flat_map[i] = flat::CreateNGramToRules(*builder, entry.first,
                                           rule_list_by_modifier_offset);
  }

  auto ngram_index_offset = builder->CreateVector(flat_map);

  std::vector<PrioritizedRuleListOffset> fallback_list_by_modifier;
  for (auto& [_, fallback_list_with_priority] : build_data.fallback) {
    auto fallback_offset =
        BuildRulesIdPerCategory(builder, fallback_list_with_priority);
    if (fallback_offset) {
      fallback_list_by_modifier.push_back(
          flat::CreatePrioritizedRuleList(*builder, *fallback_offset));
    }
  }

  auto fallback_list_by_modifier_offset =
      builder->CreateVector(fallback_list_by_modifier);

  return flat::CreateRulesMap(*builder, RulesIndex::kNGramSize,
                              ngram_index_offset, empty_slot_offset,
                              fallback_list_by_modifier_offset);
}

std::optional<std::string> SaveIndex(base::span<const uint8_t> data,
                                     const base::FilePath& index_path) {
  // If there is no loaded rule source for this group, the directory may yet
  // have to be created.
  if (!base::CreateDirectoryAndGetError(index_path.DirName(), nullptr))
    return std::nullopt;

  base::File output_file(
      index_path, base::File::FLAG_CREATE_ALWAYS | base::File::FLAG_WRITE);
  if (!output_file.IsValid())
    return std::nullopt;

  // Write the version header.
  std::string version_header = GetIndexVersionHeader();
  if (!output_file.WriteAtCurrentPosAndCheck(
          base::as_byte_span(version_header))) {
    return std::nullopt;
  }

  // Write the flatbuffer ruleset.
  if (!base::IsValueInRangeForNumericType<int>(data.size()))
    return std::nullopt;

  if (!output_file.WriteAtCurrentPosAndCheck(data)) {
    return std::nullopt;
  }

  return CalculateBufferChecksum(data);
}

template <class T>
void AddRuleToContentInjectionRulesTreeNode(
    const T* rule,
    const RuleId& rule_id,
    BlockingCategories categories,
    const flat::DomainConstraintsNode* rule_domain_constraint_node,
    ContentInjectionRuleTreeNode& node) {
  ContentInjectionRuleForDomain& entry = node.content.GetMap(rule)[rule];
  BlockingCategories categories_to_remove;
  for (BlockingCategory category : categories) {
    std::optional<ContentInjectionRuleForDomainAndCategory>& existing_rule =
        entry[category];
    // The given rule is already excluded for this domain. This has priority
    // over any subdomain inclusion and implies any subdomain exclusion.
    if (existing_rule && existing_rule->allow) {
      categories_to_remove.Put(category);
      continue;
    }

    if (rule_domain_constraint_node->type() ==
            flat::DomainConstraintNodeType_INCLUDED &&
        !existing_rule) {
      existing_rule = ContentInjectionRuleForDomainAndCategory(rule_id, false);
    }

    if (rule_domain_constraint_node->type() ==
        flat::DomainConstraintNodeType_EXCLUDED) {
      existing_rule = ContentInjectionRuleForDomainAndCategory(rule_id, true);

      CHECK(rule_domain_constraint_node->subdomains()->empty());
    }
  }

  categories.RemoveAll(categories_to_remove);

  for (auto subdomain = rule_domain_constraint_node->subdomains()->begin();
       subdomain != rule_domain_constraint_node->subdomains()->end();
       subdomain++) {
    AddRuleToContentInjectionRulesTreeNode(
        rule, rule_id, categories,
        rule->core()->domain_constraints()->nodes()->Get(
            *rule_domain_constraint_node->first_child_node_index() +
            (subdomain - rule_domain_constraint_node->subdomains()->begin())),
        node.subdomains[subdomain->c_str()]);
  }
}

template <class T>
void AddRuleToContentInjectionRulesIndex(const T* rule,
                                         const RuleId& rule_id,
                                         BlockingCategories categories,
                                         ContentInjectionRuleTreeRoot& root) {
  flat::ContentInjectionRuleType rule_type = RuleType<T>::value;

  const flat::DomainConstraintsTree* domain_constraints =
      rule->core()->domain_constraints();

  // Generic scriptlet injection rules should have been removed at parsing
  // time.
  CHECK(rule_type != flat::ContentInjectionRuleType_SCRIPTLET_INJECTION ||
        domain_constraints->type() != flat::DomainConstraintNodeType_INCLUDED);

  ContentInjectionRuleForDomain& entry = root.content.GetMap(rule)[rule];
  BlockingCategories categories_to_remove;
  for (BlockingCategory category : categories) {
    std::optional<ContentInjectionRuleForDomainAndCategory>& existing_rule =
        entry[category];

    if (existing_rule && existing_rule->allow) {
      // Generic allow overrides everything
      categories_to_remove.Put(category);
      continue;
    }

    if (IsGeneric(*domain_constraints)) {
      bool allow =
          domain_constraints->type() == flat::DomainConstraintNodeType_EXCLUDED;
      // If we have two rules for the same body, the allow rule takes
      // precedence.
      if (!existing_rule || allow) {
        existing_rule =
            ContentInjectionRuleForDomainAndCategory(rule_id, allow);
      }

      if (allow) {
        // Generic allow overrides everything
        return;
      }
    }
  }

  categories.RemoveAll(categories_to_remove);

  AddRuleToContentInjectionRulesTreeNode(
      rule, rule_id, categories,
      domain_constraints->nodes()->Get(
          domain_constraints->hostnames_node_index()),
      root.hostname_tree);
  AddRuleToContentInjectionRulesTreeNode(
      rule, rule_id, categories,
      domain_constraints->nodes()->Get(
          domain_constraints->entities_node_index()),
      root.entity_tree);

  if (domain_constraints->included_regexes()) {
    for (auto regex : *domain_constraints->included_regexes()) {
      RegexData& regex_data = root.regexes[regex->c_str()];
      regex_data.associate_with_source_id = rule_id.source_id;
      ContentInjectionRuleForDomain& regex_entry =
          regex_data.content.GetMap(rule)[rule];
      for (BlockingCategory category : categories) {
        if (regex_entry[category]) {
          continue;
        }

        regex_entry[category] =
            ContentInjectionRuleForDomainAndCategory(rule_id, false);
      }
    }
  }

  if (domain_constraints->excluded_regexes()) {
    for (auto regex : *domain_constraints->excluded_regexes()) {
      RegexData& regex_data = root.regexes[regex->c_str()];
      regex_data.associate_with_source_id = rule_id.source_id;
      ContentInjectionRuleForDomain& regex_entry =
          regex_data.content.GetMap(rule)[rule];
      for (BlockingCategory category : categories) {
        if (regex_entry[category] && regex_entry[category]->allow) {
          continue;
        }
        regex_entry[category] =
            ContentInjectionRuleForDomainAndCategory(rule_id, true);
      }
    }
  }
}

void CleanRedundantNodeContent(SeenRuleBodiesByCategory& seen_rule_bodies,
                               ContentInjectionRuleTreeNodeContent& content) {
  std::erase_if(content.rule_from_cosmetic_rule_body, [&seen_rule_bodies](
                                                          auto& rule_and_ids) {
    auto& [rule, rule_ids] = rule_and_ids;
    bool has_rules = false;
    for (auto [category, rule_id] : rule_ids) {
      if (rule_id) {
        auto inserted = seen_rule_bodies[category].cosmetic_rule_bodies.insert(
            {rule, rule_id->allow});
        if (!inserted.second) {
          if (!inserted.first->second && rule_id->allow) {
            inserted.first->second = true;
            has_rules = true;
          } else {
            rule_id.reset();
          }
        } else {
          has_rules = true;
        }
      }
    }
    return !has_rules;
  });

  std::erase_if(content.rule_from_scriptlet_injection_rule_body,
                [&seen_rule_bodies](auto& rule_and_ids) {
                  auto& [rule, rule_ids] = rule_and_ids;
                  bool has_rules = false;
                  for (auto [category, rule_id] : rule_ids) {
                    if (rule_id) {
                      auto inserted =
                          seen_rule_bodies[category]
                              .scriptlet_injection_rule_bodies.insert(
                                  {rule, rule_id->allow});
                      if (!inserted.second) {
                        if (!inserted.first->second && rule_id->allow) {
                          inserted.first->second = true;
                          has_rules = true;
                        } else {
                          rule_id.reset();
                        }
                      } else {
                        has_rules = true;
                      }
                    }
                  }
                  return !has_rules;
                });
}

/* Note that we are passing seen_rule_bodies by value. This is to ensure that
 * nodes do not get state passed from earlier siblings. */
bool CleanRedundantDescendants(SeenRuleBodiesByCategory seen_rule_bodies,
                               ContentInjectionRuleTreeNode& node) {
  CleanRedundantNodeContent(seen_rule_bodies, node.content);

  std::erase_if(node.subdomains, [&seen_rule_bodies](auto& subdomain) {
    return CleanRedundantDescendants(seen_rule_bodies, subdomain.second);
  });

  return node.content.rule_from_cosmetic_rule_body.empty() &&
         node.content.rule_from_scriptlet_injection_rule_body.empty() &&
         node.subdomains.empty();
}

void CleanRedundantNodes(ContentInjectionRuleTreeRoot& root) {
  SeenRuleBodiesByCategory seen_rule_bodies;
  CleanRedundantNodeContent(seen_rule_bodies, root.content);
  CleanRedundantDescendants(seen_rule_bodies, root.hostname_tree);
  CleanRedundantDescendants(seen_rule_bodies, root.entity_tree);
}

template <class T>
void AddRuleIdsToList(
    flatbuffers::FlatBufferBuilder* builder,
    const std::map<const T*,
                   ContentInjectionRuleForDomain,
                   ContentInjectionRuleBodyCompare>& ids_map,
    std::vector<flatbuffers::Offset<flat::ContentInjectionRuleForDomain>>&
        rules_for_domain) {
  for (const auto& [_, rules] : ids_map) {
    std::vector<
        flatbuffers::Offset<flat::ContentInjectionRuleForDomainAndCategory>>
        rules_for_domain_and_category;
    for (const auto [category, rule] : rules) {
      if (rule) {
        RuleIdForCategoryOffset rule_id_for_category =
            flat::CreateRuleIdForCategory(
                *builder, ToFlatBlockingCategory(category),
                rule->rule_id.source_id, rule->rule_id.rule_nr);
        rules_for_domain_and_category.push_back(
            flat::CreateContentInjectionRuleForDomainAndCategory(
                *builder, rule_id_for_category, RuleType<T>::value,
                rule->allow));
      }
    }

    // Should be ensured by prefious steps
    CHECK(!rules_for_domain_and_category.empty());
    rules_for_domain.push_back(flat::CreateContentInjectionRuleForDomain(
        *builder, builder->CreateVector(rules_for_domain_and_category)));
  }
}

ContentInjectionRuleForDomainOffsets BuildFlatNodeContent(
    flatbuffers::FlatBufferBuilder* builder,
    const ContentInjectionRuleTreeNodeContent content) {
  std::vector<ContentInjectionRuleForDomainOffset> rules_for_domain;

  AddRuleIdsToList(builder, content.rule_from_cosmetic_rule_body,
                   rules_for_domain);
  AddRuleIdsToList(builder, content.rule_from_scriptlet_injection_rule_body,
                   rules_for_domain);
  return builder->CreateVector(rules_for_domain);
}

void AddNodeToFlatContentInjectionRuleTree(
    flatbuffers::FlatBufferBuilder* builder,
    const ContentInjectionRuleTreeNode& node,
    std::optional<size_t> first_child_node_index,
    ContentInjectionRuleTreeNodes& nodes) {
  std::vector<flatbuffers::Offset<flatbuffers::String>> subdomains;

  DCHECK(first_child_node_index || node.subdomains.empty());

  for (const auto& subdomain : node.subdomains) {
    subdomains.push_back(builder->CreateSharedString(subdomain.first));
  }

  auto subdomains_offset = builder->CreateVector(subdomains);

  nodes.push_back(flat::CreateContentInjectionRulesTreeNode(
      *builder, BuildFlatNodeContent(builder, node.content),
      first_child_node_index, subdomains_offset));
}

std::optional<size_t> AddNodeDescendantsToFlatContentInjectionRuleTree(
    flatbuffers::FlatBufferBuilder* builder,
    const ContentInjectionRuleTreeNode& node,
    ContentInjectionRuleTreeNodes& nodes) {
  if (node.subdomains.empty()) {
    return std::nullopt;
  }

  std::map<const ContentInjectionRuleTreeNode*, std::optional<size_t>>
      first_child_node_index_for_children;
  for (const auto& [_, child] : node.subdomains) {
    first_child_node_index_for_children.insert(
        {&child, AddNodeDescendantsToFlatContentInjectionRuleTree(
                     builder, child, nodes)});
  }

  size_t first_child_node_index = nodes.size();

  for (const auto& [_, child] : node.subdomains) {
    AddNodeToFlatContentInjectionRuleTree(
        builder, child, first_child_node_index_for_children.at(&child), nodes);
  }

  return first_child_node_index;
}

size_t BuildFlatContentInjectionRuleTree(
    flatbuffers::FlatBufferBuilder* builder,
    const ContentInjectionRuleTreeNode& node,
    ContentInjectionRuleTreeNodes& nodes) {
  std::optional<size_t> first_child_node_index =
      AddNodeDescendantsToFlatContentInjectionRuleTree(builder, node, nodes);
  size_t node_index = nodes.size();
  AddNodeToFlatContentInjectionRuleTree(builder, node, first_child_node_index,
                                        nodes);
  return node_index;
}
}  // namespace

std::optional<std::string> BuildAndSaveIndex(
    RulesIndex::IndexRulesSources rule_sources,
    const base::FilePath& index_path) {
  SourceInfos source_infos;

  IndexBuildData activation_rules;
  IndexBuildData before_request;
  IndexBuildData modify_blocked_request;
  IndexBuildData modify_allowed_request;
  IndexBuildData headers_received;

  std::unique_ptr<flatbuffers::FlatBufferBuilder> builder =
      std::make_unique<flatbuffers::FlatBufferBuilder>();

  RulesIdPerCategory rules_id_per_category;

  // Generic cosmetic block rules that are not cancelled by any other rule on
  // any domain.
  BlockingCategoryArray<std::map<const flat::CosmeticRule*, RuleId,
                                 ContentInjectionRuleBodyCompare>>
      default_cosmetic_block_rules;
  // List of all rules with selectors that are potentially unblocked on some
  // domains, used to build |default_cosmetic_block_rules|.
  BlockingCategoryArray<
      std::set<const flat::CosmeticRule*, ContentInjectionRuleBodyCompare>>
      cosmetic_allow_selectors;
  ContentInjectionRuleTreeRoot content_injection_rules_tree_root;

  for (const auto& [source_id, source] : rule_sources) {
    CHECK(!source.enabled_for_categories.empty());
    source_infos.push_back(flat::CreateSourceInfo(
        *builder, source_id,
        builder->CreateString(source.rules_buffer->checksum()),
        ToFlatBlockingCategories(source.enabled_for_categories)));
    for (flatbuffers::uoffset_t i = 0;
         i <
         source.rules_buffer->rules_list()->request_filter_rules_list()->size();
         i++) {
      const flat::RequestFilterRule* rule =
          source.rules_buffer->rules_list()->request_filter_rules_list()->Get(
              i);

      RuleId rule_id = {.source_id = source_id, .rule_nr = i};

      for (auto [category, rule_id_per_category] :
           rules_id_per_category[rule]) {
        if (source.enabled_for_categories.Has(category) &&
            !rule_id_per_category) {
          rule_id_per_category = rule_id;
        }
      }
    }

    for (flatbuffers::uoffset_t i = 0;
         i < source.rules_buffer->rules_list()->cosmetic_rules_list()->size();
         i++) {
      RuleId rule_id(source_id, i);
      const auto* rule =
          source.rules_buffer->rules_list()->cosmetic_rules_list()->Get(i);

      const flat::DomainConstraintsTree* domain_constraints =
          rule->core()->domain_constraints();

      // Pure generic block rules that are not matched by any exclusion are
      // placed in the default list
      if (!domain_constraints->has_exclusions() &&
          domain_constraints->type() ==
              flat::DomainConstraintNodeType_INCLUDED) {
        for (BlockingCategory category : source.enabled_for_categories) {
          if (!cosmetic_allow_selectors[category].count(rule)) {
            default_cosmetic_block_rules[category].insert({rule, {rule_id}});
          }
        }
        continue;
      }
      AddRuleToContentInjectionRulesIndex(rule, rule_id,
                                          source.enabled_for_categories,
                                          content_injection_rules_tree_root);

      // If a rule was earlier placed in the default list, but an allow rule
      // now matches it, remove it from the list and add it to the tree. We do
      // this after adding the allow rule because currently, generic allow
      // rules only trigger pruning of matching block rules that are added
      // after themselves.
      if (domain_constraints->has_exclusions()) {
        for (BlockingCategory category : source.enabled_for_categories) {
          auto matching_block =
              default_cosmetic_block_rules[category].find(rule);
          if (matching_block != default_cosmetic_block_rules[category].end()) {
            AddRuleToContentInjectionRulesIndex(
                matching_block->first, matching_block->second, {category},
                content_injection_rules_tree_root);
            default_cosmetic_block_rules[category].erase(matching_block);
          }
          cosmetic_allow_selectors[category].insert(rule);
        }
      }
    }

    for (flatbuffers::uoffset_t i = 0;
         i < source.rules_buffer->rules_list()
                 ->scriptlet_injection_rules_list()
                 ->size();
         i++) {
      RuleId rule_id(source_id, i);
      const auto* rule = source.rules_buffer->rules_list()
                             ->scriptlet_injection_rules_list()
                             ->Get(i);
      AddRuleToContentInjectionRulesIndex(rule, rule_id,
                                          source.enabled_for_categories,
                                          content_injection_rules_tree_root);
    }
  }

  for (const auto& [source_id, source] : rule_sources) {
    for (auto* rule :
         *source.rules_buffer->rules_list()->bad_request_filter_rules_list()) {
      for (BlockingCategory category : source.enabled_for_categories) {
        rules_id_per_category[rule][category].reset();
      }
    }
  }

  for (const auto& [rule, rule_id_per_category] : rules_id_per_category) {
    if (std::ranges::none_of(
            rule_id_per_category,
            [](std::pair<BlockingCategory, std::optional<RuleId>> rule_id) {
              return rule_id.second.has_value();
            })) {
      continue;
    }
    DCHECK(rule->modifier() || rule->activation_types() != 0 ||
           (rule->options() & flat::OptionFlag_MODIFY_BLOCK));

    if (rule->activation_types() != 0)
      AddRuleToMap(*rule, true, rule_id_per_category, activation_rules);

    if (rule->options() & flat::OptionFlag_MODIFY_BLOCK) {
      CHECK(rule->resource_types() != 0);
      AddRuleToMap(*rule, true, rule_id_per_category, before_request);
    }

    if (rule->modifier()) {
      switch (*rule->modifier()) {
        case flat::ModifierType_CSP:
          AddRuleToMap(*rule, false, rule_id_per_category, headers_received);
          break;

        case flat::ModifierType_REDIRECT:
          AddRuleToMap(*rule, false, rule_id_per_category,
                       modify_blocked_request);
          break;

        case flat::ModifierType_AD_QUERY_TRIGGER:
          AddRuleToMap(*rule, false, rule_id_per_category,
                       modify_allowed_request);
      }
    }
  }

  auto source_checksums_offset =
      builder->CreateVectorOfSortedTables(&source_infos);
  RulesMapOffset activation_rules_map_offset =
      BuildFlatMap(builder.get(), activation_rules);
  RulesMapOffset before_request_map_offset =
      BuildFlatMap(builder.get(), before_request);
  RulesMapOffset modify_blocked_request_map_offset =
      BuildFlatMap(builder.get(), modify_blocked_request);
  RulesMapOffset modify_allowed_request_map_offset =
      BuildFlatMap(builder.get(), modify_allowed_request);
  RulesMapOffset headers_received_map_offset =
      BuildFlatMap(builder.get(), headers_received);

  std::vector<DefaultStylesheetForCategoryOffset> default_stylesheet_offsets;
  for (const auto [category, default_block_rules_in_category] :
       default_cosmetic_block_rules) {
    if (default_block_rules_in_category.empty()) {
      continue;
    }

    StylesheetBuilder stylesheet_builder;
    for (const auto& [cosmetic_rule, _] : default_block_rules_in_category) {
      stylesheet_builder.AddCosmeticRule(cosmetic_rule);
    }
    default_stylesheet_offsets.push_back(
        flat::CreateDefaultStylesheetForCategory(
            *builder, ToFlatBlockingCategory(category),
            builder->CreateString(
                std::move(stylesheet_builder).GetStylesheet())));
  }

  CleanRedundantNodes(content_injection_rules_tree_root);
  ContentInjectionRuleTreeNodes flat_content_injection_rules_tree_nodes;
  size_t hostnames_index = BuildFlatContentInjectionRuleTree(
      builder.get(), content_injection_rules_tree_root.hostname_tree,
      flat_content_injection_rules_tree_nodes);
  size_t entities_index = BuildFlatContentInjectionRuleTree(
      builder.get(), content_injection_rules_tree_root.entity_tree,
      flat_content_injection_rules_tree_nodes);
  CHECK(flat_content_injection_rules_tree_nodes.size() > 0);
  auto root_content_offset = BuildFlatNodeContent(
      builder.get(), content_injection_rules_tree_root.content);
  auto flat_content_injection_rule_nodes_offset =
      builder->CreateVector(flat_content_injection_rules_tree_nodes);
  std::vector<flatbuffers::Offset<flat::ContentInjectionRuleRegex>>
      flat_content_injection_rule_regexes;
  for (const auto& [regex, data] : content_injection_rules_tree_root.regexes) {
    flat_content_injection_rule_regexes.push_back(
        flat::CreateContentInjectionRuleRegex(
            *builder, builder->CreateSharedString(regex),
            data.associate_with_source_id,
            BuildFlatNodeContent(builder.get(), data.content)));
  }

  auto flat_content_injection_rules_tree =
      flat::CreateContentInjectionRulesTreeRoot(
          *builder, hostnames_index, entities_index, root_content_offset,
          flat_content_injection_rule_nodes_offset,
          builder->CreateVector(flat_content_injection_rule_regexes));

  auto rule_index_offset = flat::CreateRulesIndex(
      *builder, source_checksums_offset, activation_rules_map_offset,
      before_request_map_offset, modify_blocked_request_map_offset,
      modify_allowed_request_map_offset, headers_received_map_offset,
      builder->CreateVector(default_stylesheet_offsets),
      flat_content_injection_rules_tree);

  flat::FinishRulesIndexBuffer(*builder, rule_index_offset);

  return SaveIndex(base::span(builder->GetBufferPointer(), builder->GetSize()),
                   std::move(index_path));
}
}  // namespace adblock_filter
