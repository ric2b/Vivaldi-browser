// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_navigation_tracker_impl.h"

#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_rule_service_impl.h"
#include "components/ad_blocker/content/adblock_state_and_logs_impl.h"
#include "content/public/browser/render_frame_host.h"

namespace adblock_filter {
NAVIGATION_HANDLE_USER_DATA_KEY_IMPL(NavigationTrackerImpl);

NavigationTrackerImpl::NavigationTrackerImpl(
    content::NavigationHandle& navigation_handle,
    base::WeakPtr<StateAndLogsImpl> state_and_logs)
    : navigation_handle_(navigation_handle),
      navigation_id_(navigation_handle.GetNavigationId()),
      state_and_logs_(std::move(state_and_logs)) {
  CHECK(state_and_logs_);
  state_and_logs_->OnNavigationTrackerCreated(this);
}

NavigationTrackerImpl::~NavigationTrackerImpl() {
  // Do not use navigation_handle_ here. It is already gone.
  if (state_and_logs_) {
    state_and_logs_->OnNavigationTrackerDestroyed(this);
  }
}

void NavigationTrackerImpl::OnBlockedByRule(const RequestFilterRuleStub& stub) {
  // Only record the first source of blocking
  if (!blocked_by_rule_) {
    blocked_by_rule_ = stub;
  }
}

void NavigationTrackerImpl::Finalize() {
  // An uncommited navigation would not have a valid RenderFrameHost to use.
  CHECK(navigation_handle_->HasCommitted());
  UpdateActivationsIfNeeded();
  // Note that we may still not have completed loading the index at this stage.
  // Presumably this happens if the first page is loaded from cache.
  was_finalized_ = true;

  // Error pages should use the default activations.
  if (!navigation_handle_->IsErrorPage()) {
    DocumentState::CreateForCurrentDocument(
        navigation_handle_->GetRenderFrameHost(), std::move(activations_),
        state_and_logs_);
  }
}

std::optional<RequestFilterRuleStub> NavigationTrackerImpl::GetBlockedByRule()
    const {
  return blocked_by_rule_;
}

bool NavigationTrackerImpl::UpdateActivationsIfNeeded() {
  GURL url = navigation_handle_->GetURL();
  content::RenderFrameHost* parent_frame = navigation_handle_->GetParentFrame();

  if (determined_for_url_ == url) {
    // Our cache is current.
    return true;
  }

  // If we are shutting down, activations don't matter anymore as everything
  // will be blocked. We'll just skip populating them.
  if (!state_and_logs_) {
    return false;
  }

  std::optional<ActivationStatesImpl> activations =
      state_and_logs_->GetActivationStates(url, parent_frame);
  if (!activations) {
    // Indexes are not yet ready. This can happen when this is called as part of
    // handling navigations. In such case, we'd rather not record anything and
    // wait until it's called again as part of the actual request, which does
    // wait for the indexes to be ready.
    return false;
  }

  activations_ = std::move(*activations);
  determined_for_url_ = url;
  return true;
}

const ActivationStates& NavigationTrackerImpl::GetActivations() {
  if (was_finalized_) {
    return DocumentState::GetActivations(
        navigation_handle_->GetRenderFrameHost());
  }

  if (!UpdateActivationsIfNeeded()) {
    // Either the index hasn't yet been loaded or the service has gone away.
    // Since activations operate as modifiers for other rules and no rules can
    // be retrieved at this point, it doesn't matter what we return. Just use
    // the default.
    return RuleServiceImpl::GetDefaultActivations();
  }

  CHECK_EQ(navigation_handle_->GetURL(), determined_for_url_);
  return *activations_;
}
}  // namespace adblock_filter
