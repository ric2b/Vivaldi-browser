// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/index/index_utils.h"

#include "base/hash/hash.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_index_generated.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_list_generated.h"

namespace {
// Increment this whenever an incompatible change is made to
// adblock_rules_list.fbs or to the parser
constexpr int kRulesListFormatVersion = 17;

// Increment this whenever an incompatible change is made to
// adblock_rules_index.fbs
constexpr int kIndexFormatVersion = 9;
}  // namespace

namespace adblock_filter {

std::string GetIndexVersionHeader() {
  return base::StringPrintf("---------Version=%d", kIndexFormatVersion);
}

std::string GetRulesListVersionHeader() {
  return base::StringPrintf("---------Version=%d", kRulesListFormatVersion);
}

std::string CalculateBufferChecksum(base::span<const uint8_t> data) {
  return base::NumberToString(base::PersistentHash(data));
}

int SizePrioritizedStringCompare(std::string_view lhs, std::string_view rhs) {
  if (lhs.size() != rhs.size())
    return lhs.size() > rhs.size() ? -1 : 1;
  return lhs.compare(rhs);
}

std::string_view ToStringPiece(const flatbuffers::String* string) {
  DCHECK(string);
  return std::string_view(string->c_str(), string->size());
}

RulePriority GetRulePriority(const flat::RequestFilterRule& rule) {
  switch (rule.decision()) {
    case flat::Decision_MODIFY:
      return RulePriority::kModify;
    case flat::Decision_PASS:
      if (rule.ad_domains_and_query_triggers()) {
        return RulePriority::kPassAdAttribution;
      }
      if (IsFullModifierPassRule(rule)) {
        return RulePriority::kPassAll;
      }
      return RulePriority::kPass;
    case flat::Decision_MODIFY_IMPORTANT:
      return RulePriority::kModifyImportant;
  }
}

bool IsFullModifierPassRule(const flat::RequestFilterRule& rule) {
  return rule.decision() == flat::Decision_PASS && rule.modifier() &&
         !rule.modifier_values();
}

bool IsGeneric(const flat::DomainConstraintsTree& tree) {
  return tree.type() != flat::DomainConstraintNodeType_NONE;
}

bool ContentInjectionRuleBodyCompare::operator()(
    const flat::CosmeticRule* lhs,
    const flat::CosmeticRule* rhs) const {
  CHECK(lhs);
  CHECK(rhs);
  return FastCompareFlatString(lhs->selector(), rhs->selector()) < 0;
}

// The goal of this comparator is to provide some sort of order as fast as
// possible to make inserting into a map or set fast. We don't care about
// whether the order makes any logical sense.
bool ContentInjectionRuleBodyCompare::operator()(
    const flat::ScriptletInjectionRule* lhs,
    const flat::ScriptletInjectionRule* rhs) const {
  CHECK(lhs);
  CHECK(rhs);

  auto* lhs_scriptlets = lhs->scriptlets();
  auto* rhs_scriptlets = rhs->scriptlets();

  if (lhs_scriptlets->size() != rhs_scriptlets->size()) {
    return lhs_scriptlets->size() < rhs_scriptlets->size();
  }

  for (auto lhs_it = lhs_scriptlets->begin(), rhs_it = rhs_scriptlets->begin();
       lhs_it != lhs_scriptlets->end(); lhs_it++, rhs_it++) {
    auto args_ordering =
        FastCompareFlatStringVector(lhs_it->arguments(), rhs_it->arguments());

    if (args_ordering != 0) {
      return args_ordering < 0;
    }

    // If we get this far, all arguments match.
    // We compare the scriptlet name last, since rules will use only a few
    // different scriptlets, so we are guaranteed to have many matches.
    auto name_ordering = FastCompareFlatString(lhs_it->name(), rhs_it->name());

    if (name_ordering != 0) {
      return name_ordering < 0;
    }
  }

  return false;
}

std::weak_ordering FastCompareFlatString(const flatbuffers::String* lhs,
                                         const flatbuffers::String* rhs) {
  if (!rhs && !lhs) {
    return std::weak_ordering::equivalent;
  }

  if (!rhs) {
    return std::weak_ordering::less;
  }

  if (!lhs) {
    return std::weak_ordering::greater;
  }

  // Check sizes first to avoid a full comparison. We don't care if the ordering
  // makes sense as much as it being fast.
  if (lhs->size() < rhs->size()) {
    return std::weak_ordering::less;
  }

  if (lhs->size() > rhs->size()) {
    return std::weak_ordering::greater;
  }

  return std::lexicographical_compare_three_way(lhs->begin(), lhs->end(),
                                                rhs->begin(), rhs->end());
}

std::weak_ordering FastCompareFlatStringVector(
    const flatbuffers::Vector<flatbuffers::Offset<flatbuffers::String>>* lhs,
    const flatbuffers::Vector<flatbuffers::Offset<flatbuffers::String>>* rhs) {
  if (!rhs && !lhs) {
    return std::weak_ordering::equivalent;
  }

  if (!rhs) {
    return std::weak_ordering::less;
  }

  if (!lhs) {
    return std::weak_ordering::greater;
  }

  // Check sizes first to avoid a full comparison. We don't care if the ordering
  // makes sense as much as it being fast.
  if (lhs->size() < rhs->size()) {
    return std::weak_ordering::less;
  }

  if (lhs->size() > rhs->size()) {
    return std::weak_ordering::greater;
  }

  return std::lexicographical_compare_three_way(lhs->begin(), lhs->end(),
                                                rhs->begin(), rhs->end(),
                                                FastCompareFlatString);
}

flat::BlockingCategory ToFlatBlockingCategory(BlockingCategory category) {
  switch (category) {
    case BlockingCategory::kSecurity:
      return flat::BlockingCategory_SECURITY;
    case BlockingCategory::kInternal:
      return flat::BlockingCategory_INTERNAL;
    case BlockingCategory::kAdBlocking1:
      return flat::BlockingCategory_AD_BLOCKING_1;
    case BlockingCategory::kAdBlocking2:
      return flat::BlockingCategory_AD_BLOCKING_2;
    case BlockingCategory::kAdBlocking3:
      return flat::BlockingCategory_AD_BLOCKING_3;
    case BlockingCategory::kAdBlocking4:
      return flat::BlockingCategory_AD_BLOCKING_4;
    case BlockingCategory::kAdBlocking5:
      return flat::BlockingCategory_AD_BLOCKING_5;
    case BlockingCategory::kAdBlocking6:
      return flat::BlockingCategory_AD_BLOCKING_6;
    case BlockingCategory::kAdBlocking7:
      return flat::BlockingCategory_AD_BLOCKING_7;
    case BlockingCategory::kAdBlocking8:
      return flat::BlockingCategory_AD_BLOCKING_8;
    case BlockingCategory::kAdBlocking9:
      return flat::BlockingCategory_AD_BLOCKING_9;
    case BlockingCategory::kAdBlocking10:
      return flat::BlockingCategory_AD_BLOCKING_10;
    case BlockingCategory::kAdBlocking11:
      return flat::BlockingCategory_AD_BLOCKING_11;
    case BlockingCategory::kAdBlocking12:
      return flat::BlockingCategory_AD_BLOCKING_12;
    case BlockingCategory::kAdBlocking13:
      return flat::BlockingCategory_AD_BLOCKING_13;
  }
}

uint8_t ToFlatBlockingCategories(BlockingCategories categories) {
  uint8_t result = 0;
  for (BlockingCategory category : categories) {
    result |= ToFlatBlockingCategory(category);
  }
  return result;
}

}  // namespace adblock_filter
