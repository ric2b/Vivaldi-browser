// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "base/strings/utf_string_conversions.h"

#include "extensions/ext_data/stack_group_mapping_types.h"

namespace vivaldi {
namespace {

struct VivaldiTabColors {
  const char* vivaldi_color;
  const char* chromium_color;
  tab_groups::TabGroupColorId color_id;
};

constexpr VivaldiTabColors kVivaldiColorList[] = {
    {"color1", "grey", tab_groups::TabGroupColorId::kGrey},
    {"color2", "blue", tab_groups::TabGroupColorId::kBlue},
    {"color3", "red", tab_groups::TabGroupColorId::kRed},
    {"color4", "yellow", tab_groups::TabGroupColorId::kYellow},
    {"color5", "green", tab_groups::TabGroupColorId::kGreen},
    {"color6", "pink", tab_groups::TabGroupColorId::kPink},
    {"color7", "purple", tab_groups::TabGroupColorId::kPurple},
    {"color8", "cyan", tab_groups::TabGroupColorId::kCyan},
    {"color9", "orange", tab_groups::TabGroupColorId::kOrange}};

}  // namespace

void TabGroupProperty::SetColor(tab_groups::TabGroupColorId color_id) {
  for (const auto& color : kVivaldiColorList) {
    if (color.color_id == color_id) {
      color_ = color.vivaldi_color;
    }
  }
}

void TabGroupProperty::SetColor(const std::string& color_name) {
  for (const auto& color : kVivaldiColorList) {
    if (color_name == color.chromium_color ||
        color_name == color.vivaldi_color) {
      color_ = color.vivaldi_color;
      return;
    }
  }
}

std::optional<std::string> TabGroupProperty::GetColor() const {
  return color_;
}

tab_groups::TabGroupColorId TabGroupProperty::GetChromiumColor() const {
  if (color_) {
    for (const auto& color : kVivaldiColorList) {
      if (color_ == color.vivaldi_color) {
        return color.color_id;
      }
    }
  }
  return tab_groups::TabGroupColorId::kGrey;
}

std::optional<std::string> TabGroupProperty::GetTitle() const {
  return title_;
}

void TabGroupProperty::SetTitle(const std::string& title) {
  title_ = title;
}

TabGroupInfo::TabGroupInfo() : id_(tab_groups::TabGroupId::GenerateNew()) {}

tab_groups::TabGroupVisualData TabGroupInfo::ToVisualData() const {
  std::u16string title;
  if (property.GetTitle()) {
    title = base::UTF8ToUTF16(*property.GetTitle());
  }
  return tab_groups::TabGroupVisualData(title, property.GetChromiumColor(),
                                        property.IsCollapsed());
}

tab_groups::TabGroupId TabGroupInfo::GetId() const {
  return id_;
}

void TabGroupProperty::SetExpanded(bool b) {
  expanded_ = b;
}

bool TabGroupProperty::IsExpanded() const {
  return expanded_;
}

}  // namespace vivaldi
