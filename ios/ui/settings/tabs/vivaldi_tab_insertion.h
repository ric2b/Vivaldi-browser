// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_SETTINGS_TABS_VIVALDI_TAB_INSERTION_H_
#define IOS_UI_SETTINGS_TABS_VIVALDI_TAB_INSERTION_H_

#include <string>

class WebStateList;

struct VivaldiTabInsertion {
  // Struct to hold results when computing where to insert the tab.
  static constexpr int kInvalidIndex = -1;
  int index = kInvalidIndex;
  bool add_to_existing_stack = false;
  bool create_stack_after_inserting = false;

  // The index of the tab to stack with. Only used when
  // create_stack_after_inserting is true.
  int tab_index_to_stack_with = kInvalidIndex;
};

// link_opened: true when the tab is opened via the context menu.
// new_tab_host: host being opened, used for "related tab" matching.
VivaldiTabInsertion ComputeVivaldiTabInsertion(WebStateList* web_state_list,
                                               bool link_opened,
                                               const std::string& new_tab_host);

// Same as above but with opener_tab_index instead of the active tab.
// Used for DOM-created abs.
VivaldiTabInsertion ComputeVivaldiTabInsertion(WebStateList* web_state_list,
                                               int opener_tab_index,
                                               bool link_opened,
                                               const std::string& new_tab_host);

#endif  // IOS_UI_SETTINGS_TABS_VIVALDI_TAB_INSERTION_H_
