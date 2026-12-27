// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_TYPES_H_
#define COMPONENTS_AD_BLOCKER_CORE_TYPES_H_

#include "base/containers/enum_set.h"
#include "components/ad_blocker/public/core/adblock_types.h"

namespace adblock_filter {

using CategoryGroups =
    base::EnumSet<CategoryGroup, CategoryGroup::kFirst, CategoryGroup::kLast>;

inline constexpr BlockingCategories kSecurityCategories =
    BlockingCategories::FromRange(BlockingCategory::kSecurityFirst,
                                  BlockingCategory::kSecurityLast);

inline constexpr BlockingCategories kInternalCategories =
    BlockingCategories::FromRange(BlockingCategory::kInternalFirst,
                                  BlockingCategory::kInternalLast);

inline constexpr BlockingCategories kAdBlockingCategories =
    BlockingCategories::FromRange(BlockingCategory::kAdBlockingFirst,
                                  BlockingCategory::kAdBlockingLast);

inline constexpr CategoryGroupArray<BlockingCategories> kCategoryGroups(
    kSecurityCategories,
    kInternalCategories,
    kAdBlockingCategories);

BlockingCategories ToBlockingCategories(SelectedCategories selected_categories);

}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_CORE_TYPES_H_
