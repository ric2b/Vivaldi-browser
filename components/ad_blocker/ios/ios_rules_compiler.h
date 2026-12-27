// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_IOS_IOS_RULES_COMPILER_H_
#define COMPONENTS_AD_BLOCKER_IOS_IOS_RULES_COMPILER_H_

#include "base/files/file_path.h"
#include "base/values.h"
#include "components/ad_blocker/core/parser/adblock_rule_parser.h"
#include "components/ad_blocker/core/parser/parse_result.h"

namespace adblock_filter {
// Used in tests
std::string CompileIosRulesToString(
    const ParseResult& parse_result,
    const RuleParser::RuleSourceSettingsImpl& source_settings,
    bool pretty_print);

std::optional<std::string> CompileIosRules(
    const ParseResult& parse_result,
    const RuleParser::RuleSourceSettingsImpl& source_settings,
    const base::FilePath& output_path);

enum class OverrideRuleType {
  kIncludeCategory,
  kExcludeCategory,
  kDocumentBlocking,
  kFirstPartyBlocking
};
base::Value CompileOverrideRule(const absl::flat_hash_set<std::string>* domains,
                                OverrideRuleType override_type);
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_IOS_IOS_RULES_COMPILER_H_
