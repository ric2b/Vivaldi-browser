// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_DOCUMENT_ACTIVATIONS_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_DOCUMENT_ACTIVATIONS_H_

#include "base/memory/weak_ptr.h"
#include "components/ad_blocker/content/adblock_activation_states_impl.h"
#include "content/public/browser/document_user_data.h"

namespace content {
class NavigationHandle;
class RenderFrameHost;
}  // namespace content

namespace adblock_filter {
class StateAndLogsImpl;

class DocumentState : public content::DocumentUserData<DocumentState> {
 public:
  /*Retrieves the activations computed for a specific document. It is not legal
   * to call this before the rules service is loaded.*/
  static const ActivationStatesImpl& GetActivations(
      content::RenderFrameHost* rfh);

  ~DocumentState();

 private:
  DocumentState(content::RenderFrameHost* rfh,
                std::optional<ActivationStatesImpl> activations,
                base::WeakPtr<StateAndLogsImpl> state_and_logs);

  std::optional<ActivationStatesImpl> activations_;
  const base::WeakPtr<StateAndLogsImpl> state_and_logs_;

  friend DocumentUserData;
  DOCUMENT_USER_DATA_KEY_DECL();
};
}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_DOCUMENT_ACTIVATIONS_H_
