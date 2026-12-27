// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_STYLESHEET_BUILDER_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_STYLESHEET_BUILDER_H_

#include <string>

namespace adblock_filter {
namespace flat {
struct CosmeticRule;
}

class StylesheetBuilder {
 public:
  StylesheetBuilder();
  ~StylesheetBuilder();

  StylesheetBuilder(const StylesheetBuilder&) = delete;
  StylesheetBuilder& operator=(const StylesheetBuilder&) = delete;

  void AddCosmeticRule(const flat::CosmeticRule* cosmetic_rule);

  std::string GetStylesheet() &&;

 private:
  std::string stylesheet_;
  int selector_count_ = 0;
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_STYLESHEET_BUILDER_H_
