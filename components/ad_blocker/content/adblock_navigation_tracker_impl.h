// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_NAVIGATION_TRACKER_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_NAVIGATION_TRACKER_IMPL_H_

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "components/ad_blocker/content/adblock_activation_states_impl.h"
#include "components/ad_blocker/public/content/adblock_navigation_tracker.h"
#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"
#include "content/public/browser/navigation_handle_user_data.h"

namespace adblock_filter {
class StateAndLogsImpl;

class NavigationTrackerImpl
    : public content::NavigationHandleUserData<NavigationTrackerImpl>,
      public NavigationTracker {
 public:
  ~NavigationTrackerImpl() override;

  void OnBlockedByRule(const RequestFilterRuleStub& stub);
  void Finalize();

  // Implementing NavigationTracker
  const ActivationStates& GetActivations() override;
  std::optional<RequestFilterRuleStub> GetBlockedByRule() const override;

  int64_t navigation_id() { return navigation_id_; }

 private:
  bool UpdateActivationsIfNeeded();

  friend NavigationHandleUserData;

  NavigationTrackerImpl(content::NavigationHandle& navigation_handle,
                        base::WeakPtr<StateAndLogsImpl> state_and_logs_);

  raw_ref<content::NavigationHandle> navigation_handle_;
  // We need this to be available at destruction time, when the rest of the
  // `navigation_handle_` is already gone.
  int64_t navigation_id_;
  const base::WeakPtr<StateAndLogsImpl> state_and_logs_;
  GURL determined_for_url_;
  std::optional<ActivationStatesImpl> activations_;

  bool was_finalized_ = false;

  std::optional<RequestFilterRuleStub> blocked_by_rule_;

  NAVIGATION_HANDLE_USER_DATA_KEY_DECL();
};
}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_NAVIGATION_TRACKER_IMPL_H_
