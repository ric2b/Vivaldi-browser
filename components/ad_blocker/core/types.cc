// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/types.h"

namespace adblock_filter {

BlockingCategories ToBlockingCategories(
    SelectedCategories selected_categories) {
  BlockingCategories result;
  for (auto [group, selected_category] : selected_categories) {
    if (selected_category.blocking_category) {
      CHECK(kCategoryGroups[group].Has(*selected_category.blocking_category));
      result.Put(*selected_category.blocking_category);
    }
  }
  return result;
}
}  // namespace adblock_filter
