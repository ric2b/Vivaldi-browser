// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/chrome/browser/tab_insertion/model/tab_insertion_browser_agent.h"

#import "build/blink_buildflags.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/ui/settings/tabs/vivaldi_tab_insertion.h"
#import "ios/web/public/web_state.h"
#import "url/gurl.h"

// Copy of TabInsertionBrowserAgent::InsertWebStateOpenedByDOM with
// addition of target_url used for vivaldi new tab position computation.
web::WebState* TabInsertionBrowserAgent::VivaldiInsertWebStateOpenedByDOM(
    web::WebState* parent,
    const GURL& target_url) {
  web::WebState::CreateParams create_params(browser_->GetProfile());
  create_params.created_with_opener = YES;
#if BUILDFLAG(USE_BLINK)
  create_params.opener_web_state = parent;
#endif
  std::unique_ptr<web::WebState> web_state =
      web::WebState::Create(create_params);

  web::WebState* web_state_ptr = web_state.get();
  WebStateList* web_state_list = browser_->GetWebStateList();

  // VIB-987: DOM-opened tabs should also use the "New Tab Position" setting.
  const int parent_index = web_state_list->GetIndexOfWebState(parent);
  const VivaldiTabInsertion insertion = ComputeVivaldiTabInsertion(
      web_state_list, parent_index, /*link_opened=*/true,
      target_url.is_valid() ? target_url.GetHost() : std::string());

  const bool parent_grouped =
      parent_index != WebStateList::kInvalidIndex &&
      web_state_list->GetGroupOfWebStateAt(parent_index) != nullptr;

  const int insert_index = insertion.index != VivaldiTabInsertion::kInvalidIndex
                               ? insertion.index
                               : web_state_list->count();

  WebStateList::InsertionParams params =
      WebStateList::InsertionParams::AtIndex(insert_index);
  params.Activate();
  params.WithOpener(WebStateOpener(parent));

  if (insertion.add_to_existing_stack && parent_grouped) {
    params.InGroup(web_state_list->GetGroupOfWebStateAt(parent_index));
  }

  web_state_list->InsertWebState(std::move(web_state), params);

  if (insertion.create_stack_after_inserting) {
    const int new_index = web_state_list->GetIndexOfWebState(web_state_ptr);
    const int anchor = insertion.tab_index_to_stack_with;
    if (new_index != WebStateList::kInvalidIndex && anchor >= 0 &&
        anchor < web_state_list->count()) {
      web_state_list->CreateGroup(
          {anchor, new_index},
          tab_groups::TabGroupVisualData{
              u"", TabGroup::DefaultColorForNewTabGroup(web_state_list)},
          tab_groups::TabGroupId::GenerateNew());
    }
  }
  return web_state_ptr;
}
