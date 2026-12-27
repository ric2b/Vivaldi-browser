// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/index/stylesheet_builder.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_list_generated.h"

namespace adblock_filter {

// AdBlock Plus uses this same limit to avoid running into a chromium limitation
// regarding CSS rules maximu length.
const int kMaxSelectorsPerCssRule = 1024;

StylesheetBuilder::StylesheetBuilder() = default;
StylesheetBuilder::~StylesheetBuilder() = default;

void StylesheetBuilder::AddCosmeticRule(
    const flat::CosmeticRule* cosmetic_rule) {
  if (selector_count_ >= kMaxSelectorsPerCssRule) {
    selector_count_ = 0;
    stylesheet_ += " {display: none !important;}\n";
  } else if (selector_count_ != 0) {
    stylesheet_ += ", ";
  }
  selector_count_++;
  stylesheet_ += cosmetic_rule->selector()->str();
}

std::string StylesheetBuilder::GetStylesheet() && {
  if (selector_count_ > 0)
    stylesheet_ += " {display: none !important;}\n";

  return stylesheet_;
}
}  // namespace adblock_filter
