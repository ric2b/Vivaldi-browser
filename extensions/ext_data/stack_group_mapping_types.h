// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#ifndef EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_TYPES_H_
#define EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_TYPES_H_

#include <optional>
#include <string>
#include <vector>

#include "components/tab_groups/tab_group_color.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"

namespace vivaldi {
class TabGroupProperty {
 public:
  std::optional<std::string> GetTitle() const;
  std::optional<std::string> GetColor() const;
  tab_groups::TabGroupColorId GetChromiumColor() const;

  void SetTitle(const std::string& title);
  void SetColor(const std::string& color_name);
  void SetColor(tab_groups::TabGroupColorId color_id);
  void SetExpanded(bool b);
  bool IsExpanded() const;
  bool IsCollapsed() const { return !IsExpanded(); }
 private:
  std::optional<std::string> title_;
  std::optional<std::string> color_;
  bool expanded_ = false;
};

struct TabGroupInfo {
  TabGroupInfo();
  tab_groups::TabGroupVisualData ToVisualData() const;
  tab_groups::TabGroupId GetId() const;

  TabGroupProperty property;
private:
  tab_groups::TabGroupId id_;
};
}  // namespace vivaldi
#endif  // EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_TYPES_H_
