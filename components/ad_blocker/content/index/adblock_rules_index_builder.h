// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_BUILDER_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_BUILDER_H_

#include <string>

#include "base/files/file_path.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"

namespace adblock_filter {

std::optional<std::string> BuildAndSaveIndex(
    RulesIndex::IndexRulesSources rule_sources,
    const base::FilePath& index_path);

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_BUILDER_H_
