//
// Copyright (c) 2016 Vivaldi Technologies AS. All rights reserved.
//

#include "chrome/browser/ui/tabs/tab_model.h"
#include "components/extensions/vivaldi_panel_utils.h"

#include "components/ext_data/tab_ext_data.h"

namespace tabs {
bool TabModel::IsVivaldiPanel() const {
  if (!is_vivaldi_panel_cache_) {
    is_vivaldi_panel_cache_ = !!vivaldi::GetVivPanelId(contents_.get());
  }

  return *is_vivaldi_panel_cache_;
}

::vivaldi::TabExtData * TabModel::GetTabExtData() const {
  if (!::vivaldi::TabExtData::Has(contents_.get()))
    return nullptr;

  return ::vivaldi::TabExtData::Get(contents_.get());
}

}  // namespace tabs
