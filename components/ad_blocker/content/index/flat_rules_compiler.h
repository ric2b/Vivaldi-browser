// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_FLAT_RULES_COMPILER_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_FLAT_RULES_COMPILER_H_

#include "base/files/file_path.h"
#include "components/ad_blocker/core/parser/adblock_rule_parser.h"
#include "components/ad_blocker/core/parser/parse_result.h"

namespace adblock_filter {
std::optional<std::string> CompileFlatRules(
    const ParseResult& parse_result,
    const RuleParser::RuleSourceSettingsImpl& source_settings,
    const base::FilePath& output_path);
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_FLAT_RULES_COMPILER_H_
