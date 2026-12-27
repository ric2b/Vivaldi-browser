// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_STATE_AND_LOGS_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_STATE_AND_LOGS_H_

#include <set>

#include "base/observer_list_types.h"
#include "components/ad_blocker/public/content/adblock_navigation_tracker.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace adblock_filter {
class TabStateAndLogs;
class StateAndLogs {
 public:
  class Observer : public base::CheckedObserver {
   public:
    ~Observer() override;

    // Some requests have been blocked on the given tabs. Fired at most once
    // per second.
    virtual void OnNewBlockedUrlsReported(
        std::set<content::WebContents*> tabs_with_new_blocks) {}

    // The website on which ad attribution is allowed has changed for a given
    // tab. This also fires when ad attribution is enabled or disabled for this
    // tab.
    virtual void OnAllowAttributionChanged(content::WebContents* web_contents) {
    }

    // some trackers that are necessary for ad attribution have been let through
    // on the given the given tabs.
    virtual void OnNewAttributionTrackerAllowed(
        std::set<content::WebContents*> tabs_with_new_attribution_trackers) {}
  };

  virtual ~StateAndLogs();

  // Create a `TabStateAndLogs` tab helper for the given `contents` if it wasn't
  // created yet.
  virtual void CreateTabHelper(content::WebContents* contents) = 0;
  // Obtains the `TabStateAndLogs` tab helper for the given `contents`, if it
  // exists.
  virtual TabStateAndLogs* GetTabHelper(
      content::WebContents* contents) const = 0;
  // Get the adblocker state tracker for an ongoing given navigation.
  virtual NavigationTracker* GetNavigationTracker(
      content::NavigationHandle& navigation_handle) const = 0;

  virtual void AddObserver(Observer* observer) = 0;
  virtual void RemoveObserver(Observer* observer) = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CONTENT_ADBLOCK_STATE_AND_LOGS_H_
