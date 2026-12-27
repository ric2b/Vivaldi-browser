// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_STATE_AND_LOGS_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_STATE_AND_LOGS_IMPL_H_

#include <set>
#include <string>
#include <vector>

#include "base/observer_list.h"
#include "base/timer/timer.h"
#include "components/ad_blocker/content/adblock_activation_states_impl.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/public/content/adblock_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace adblock_filter {
class RuleServiceImpl;
class TabStateAndLogsImpl;
class NavigationTrackerImpl;

class StateAndLogsImpl : public StateAndLogs {
 public:
  StateAndLogsImpl(RuleServiceImpl* rules_service);
  ~StateAndLogsImpl() override;
  StateAndLogsImpl(const StateAndLogsImpl&) = delete;
  StateAndLogsImpl& operator=(const StateAndLogsImpl&) = delete;

  std::optional<ActivationStatesImpl> GetActivationStates(
      const GURL& url,
      content::RenderFrameHost* parent_frame);

  bool IsAdAttributionEnabled(content::RenderFrameHost* frame) const;
  bool PreventDocumentBlockingForAdAttribution(
      content::RenderFrameHost* frame) const;
  std::optional<RulesIndex::AdAttributionMatchParams>
  GetAdAttributionMatchParams(content::RenderFrameHost* frame) const;

  void OnUrlBlocked(uint32_t source_id,
                    url::Origin origin,
                    GURL url,
                    content::RenderFrameHost* frame);
  void OnTabRemoved(content::WebContents* contents);
  void OnAllowAttributionChanged(content::WebContents* contents);
  void OnMatchedAttributionTracker(content::RenderFrameHost* frame,
                                   const GURL& url);

  void SetTabAdQueryTriggers(const GURL& ad_url,
                             std::vector<std::string> ad_query_triggers,
                             content::RenderFrameHost* frame);

  bool IsPopup(BlockingCategories for_blocking_categories,
               url::Origin opener_frame_url,
               GURL target_url,
               BlockingCategories disable_generic_rules);
  bool IsPopunder(BlockingCategories for_blocking_categories,
                  GURL opener_url,
                  url::Origin target_origin,
                  BlockingCategories disable_generic_rules);
  bool IsServiceLoaded();

  void OnNavigationTrackerCreated(NavigationTrackerImpl* tracker);
  void OnNavigationTrackerDestroyed(NavigationTrackerImpl* tracker);
  NavigationTrackerImpl* GetNavigationTrackerFromNavigationId(
      int64_t navigation_id) const;

  // StateAndLogs implementation
  void CreateTabHelper(content::WebContents* contents) override;
  TabStateAndLogs* GetTabHelper(content::WebContents* contents) const override;
  NavigationTracker* GetNavigationTracker(
      content::NavigationHandle& navigation_handle) const override;

  void AddObserver(Observer* observer) override;
  void RemoveObserver(Observer* observer) override;

 private:
  void PrepareNewNotifications();
  void SendNotifications();

  raw_ptr<RuleServiceImpl> rules_service_;

  std::set<content::WebContents*> tabs_with_new_blocks_;
  std::set<content::WebContents*> tabs_with_new_attribution_trackers_;

  absl::flat_hash_map<int64_t, raw_ptr<NavigationTrackerImpl>>
      navigation_trackers_;

  base::Time last_notification_time_;
  base::OneShotTimer next_notification_timer_;

  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<StateAndLogsImpl> weak_factory_{this};
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_STATE_AND_LOGS_IMPL_H_
