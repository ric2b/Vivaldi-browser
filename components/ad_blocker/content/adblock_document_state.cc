// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_rule_service_impl.h"
#include "components/ad_blocker/content/utils.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"

namespace adblock_filter {
namespace {
const ActivationStatesImpl& GetDefaultActivations(
    content::RenderFrameHost* rfh) {
  return rfh->GetParent() ? DocumentState::GetActivations(rfh->GetParent())
                          : RuleServiceImpl::GetDefaultActivations();
}
}  // namespace

DOCUMENT_USER_DATA_KEY_IMPL(DocumentState);

DocumentState::DocumentState(content::RenderFrameHost* rfh,
                             std::optional<ActivationStatesImpl> activations,
                             base::WeakPtr<StateAndLogsImpl> state_and_logs)
    : content::DocumentUserData<DocumentState>(rfh),
      activations_(std::move(activations)),
      state_and_logs_(std::move(state_and_logs)) {}

DocumentState::~DocumentState() = default;

/* static */
const ActivationStatesImpl& DocumentState::GetActivations(
    content::RenderFrameHost* rfh) {
  if (!rfh) {
    // Convenience. If the calling code doesn't actually have a frame to work
    // with, it'll want the default activations
    return RuleServiceImpl::GetDefaultActivations();
  }

  DocumentState* state = GetForCurrentDocument(rfh);
  if (!state) {
    // This can happen for documents for which no navigation occured, and no
    // request resulted in trying to filter the URL. Error document also without
    // a state set. We just use their parent activations if any, otherwise
    // fallback to the default.
    CHECK(!CanFilterUrl(rfh->GetLastCommittedURL(), false) ||
          rfh->IsErrorDocument());
    return GetDefaultActivations(rfh);
  }

  if (!state->activations_) {
    // If we are shutting down, activations don't matter anymore as everything
    // will be blocked. We'll just skip populating them.
    if (!state->state_and_logs_) {
      return GetDefaultActivations(rfh);
    }

    state->activations_ = state->state_and_logs_->GetActivationStates(
        state->render_frame_host().GetLastCommittedURL(),
        state->render_frame_host().GetParent());

    if (!state->activations_) {
      return GetDefaultActivations(rfh);
    }
  }
  return *state->activations_;
}
}  // namespace adblock_filter
