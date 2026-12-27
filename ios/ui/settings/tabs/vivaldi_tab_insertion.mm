// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/ui/settings/tabs/vivaldi_tab_insertion.h"

#import "components/prefs/pref_service.h"
#import "ios/chrome/browser/shared/model/application_context/application_context.h"
#import "ios/chrome/browser/shared/model/web_state_list/web_state_list.h"
#import "ios/ui/settings/tabs/vivaldi_new_tab_position.h"
#import "ios/web/public/web_state.h"
#import "prefs/ios/vivaldi_ios_pref_names.h"

VivaldiTabInsertion ComputeVivaldiTabInsertion(
    WebStateList* web_state_list,
    int opener_tab_index,
    bool link_opened,
    const std::string& new_tab_host) {
  VivaldiTabInsertion result;
  if (!web_state_list) {
    return result;
  }

  const int count = web_state_list->count();
  const int active_index = opener_tab_index;
  const bool has_valid_active = active_index >= 0 && active_index < count;

  const VivaldiNewTabPosition position = static_cast<VivaldiNewTabPosition>(
      GetApplicationContext()->GetLocalState()->GetInteger(
          vivaldiprefs::kVivaldiNewTabPosition));

  switch (position) {
    case VivaldiNewTabPositionAsLastTab:
      result.index = count;
      break;

    case VivaldiNewTabPositionAfterActiveTab:
      result.index = has_valid_active ? active_index + 1 : count;
      break;

    case VivaldiNewTabPositionAfterRelatedTab: {
      // Find the end of the run of tabs that match the new tab host.
      int related_index = active_index;
      if (has_valid_active && !new_tab_host.empty()) {
        int i = active_index;
        while (i < count &&
               web_state_list->GetWebStateAt(i)->GetVisibleURL().GetHost() ==
                   new_tab_host) {
          i++;
        }
        related_index = i;
      }
      if (related_index == active_index) {
        // No related tab found, if link-opened put next to active tab,
        // else put on the end.
        if (link_opened && has_valid_active) {
          result.index = active_index + 1;
        } else {
          result.index = count;
        }
      } else {
        // Related tab found, set as index
        result.index = related_index;
      }
      break;
    }

    case VivaldiNewTabPositionAsTabStackWithRelatedTab: {
      const bool same_host = has_valid_active && !new_tab_host.empty() &&
                             web_state_list->GetWebStateAt(active_index)
                                     ->GetVisibleURL()
                                     .GetHost() == new_tab_host;

      // Pinned tabs must never be stacked
      const bool opener_tab_pinned =
          has_valid_active && web_state_list->IsWebStatePinnedAt(active_index);
      if (opener_tab_pinned) {
        result.index = active_index + 1;
        break;
      }

      if ((!link_opened && !same_host) || !has_valid_active) {
        // No related tab to stack with, put on the end.
        result.index = count;
        break;
      }

      if (web_state_list->GetGroupOfWebStateAt(active_index) != nullptr) {
        // Add to the active tab's existing stack.
        result.add_to_existing_stack = true;
      } else {
        // Create a new stack with the active tab and the new tab.
        result.index = active_index + 1;
        result.create_stack_after_inserting = true;
        result.tab_index_to_stack_with = active_index;
      }
      break;
    }
  }

  // Make sure the computed index is not in the pinned section at the front.
  const int pinned_count = web_state_list->pinned_tabs_count();
  if (result.index != VivaldiTabInsertion::kInvalidIndex &&
      result.index < pinned_count) {
    result.index = pinned_count;
  }

  return result;
}

VivaldiTabInsertion ComputeVivaldiTabInsertion(
    WebStateList* web_state_list,
    bool link_opened,
    const std::string& new_tab_host) {
  if (!web_state_list) {
    return VivaldiTabInsertion();
  }
  return ComputeVivaldiTabInsertion(web_state_list,
                                    web_state_list->active_index(), link_opened,
                                    new_tab_host);
}
