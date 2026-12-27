// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.
//
#include "extensions/helper/ext_data_helper.h"
// Vivaldi VAB-12623: iterate tabs via the cross-platform TabListInterface
// instead of the desktop-only TabStripModel.
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "components/ext_data/tab_ext_data.h"
#include "components/tabs/public/tab_interface.h"

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"

namespace vivaldi {
namespace ext_data_helper {
void SetGroupExtData(const std::string& group_id,
                     TabExtKey key,
                     const std::optional<std::string>& value) {
  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    TabListInterface* tab_list = TabListInterface::From(browser);
    if (!tab_list)
      continue;
    for (int i = 0; i < tab_list->GetTabCount(); ++i) {
      tabs::TabInterface* tab = tab_list->GetTab(i);
      content::WebContents* contents = tab->GetContents();

      if (group_id != TabExtData::Get(contents)->GetGroupId())
        continue;

      auto* ext = TabExtData::Get(contents);
      if (value) {
        ext->SetUnsafe(key, base::Value(std::string(*value)));
      } else {
        ext->Remove(key);
      }
    }
  }
}

void SetGroupTitle(const std::string& group_id,
                   const std::optional<std::string>& title) {
  SetGroupExtData(group_id, TabExtKey::kFixedGroupTitle, title);
}

void SetGroupColor(const std::string& group_id,
                   const std::optional<std::string>& color) {
  SetGroupExtData(group_id, TabExtKey::kGroupColor, color);
}
}  // namespace ext_data_helper
}  // namespace vivaldi
