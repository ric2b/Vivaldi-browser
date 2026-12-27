// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_ACTIVATION_STATE_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_ACTIVATION_STATE_IMPL_H_

#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/public/content/adblock_activation_states.h"

namespace adblock_filter {
class ActivationStatesImpl : public ActivationStates {
 public:
  class ActivationStateImpl {
   public:
    ActivationStateImpl();
    ~ActivationStateImpl();
    ActivationStateImpl(ActivationStateImpl&&);
    ActivationStateImpl& operator=(ActivationStateImpl&&);

    void set_local_rule(RequestFilterRuleStub rule) {
      local_rule_ = std::move(rule);
    }
    void set_parent_rule(const RequestFilterRuleStub* rule) {
      parent_rule_ = rule;
    }

    const RequestFilterRuleStub* GetEffectiveRule() const;
    const RequestFilterRuleStub* GetLocalRule() const;
    bool IsDecision(RuleDecision match_decision) const;

   private:
    std::optional<RequestFilterRuleStub> local_rule_;
    raw_ptr<const RequestFilterRuleStub> parent_rule_;
  };

  ActivationStatesImpl(BlockingCategories for_blocking_categories,
                       const RulesIndex::ActivationResults* activation_results,
                       const ActivationStatesImpl* parent_activations);
  ~ActivationStatesImpl() override;
  ActivationStatesImpl(ActivationStatesImpl&&);
  ActivationStatesImpl& operator=(ActivationStatesImpl&&);

  BlockingCategories HasActivationDecision(
      ActivationType type,
      RuleDecision decision) const override;
  BlockingCategories GetActiveCategories() const override;
  BlockingCategoryArray<const RequestFilterRuleStub*> GetActivationRules(
      ActivationType type) const override;

 private:
  using ActivationStateForCategory = ActivationArray<ActivationStateImpl>;

  // The optional is absent if the blocking category was inactive for the frame
  // for which the activation was calculated.
  BlockingCategoryArray<std::optional<ActivationStateForCategory>>
      activation_states_;
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_ACTIVATION_STATE_IMPL_H_
