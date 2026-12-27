// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_activation_states_impl.h"

namespace adblock_filter {

namespace {
constexpr ActivationArray<RuleDecision> kDefaultActivationDecision{
    RuleDecision::kPass, RuleDecision::kPass, RuleDecision::kPass,
    RuleDecision::kPass, RuleDecision::kModify};
}

ActivationStatesImpl::ActivationStateImpl::ActivationStateImpl() = default;

ActivationStatesImpl::ActivationStateImpl::~ActivationStateImpl() = default;
ActivationStatesImpl::ActivationStateImpl::ActivationStateImpl(
    ActivationStateImpl&&) = default;

ActivationStatesImpl::ActivationStateImpl&
ActivationStatesImpl::ActivationStateImpl::operator=(ActivationStateImpl&&) =
    default;

const RequestFilterRuleStub*
ActivationStatesImpl::ActivationStateImpl::GetEffectiveRule() const {
  return parent_rule_ ? parent_rule_.get() : GetLocalRule();
}
const RequestFilterRuleStub*
ActivationStatesImpl::ActivationStateImpl::GetLocalRule() const {
  return local_rule_ ? &*local_rule_ : nullptr;
}

bool ActivationStatesImpl::ActivationStateImpl::IsDecision(
    RuleDecision match_decision) const {
  return GetEffectiveRule() && GetEffectiveRule()->decision == match_decision;
}

ActivationStatesImpl::ActivationStatesImpl(
    BlockingCategories for_blocking_categories,
    const RulesIndex::ActivationResults* activation_results,
    const ActivationStatesImpl* parent_activations) {
  for (BlockingCategory category : for_blocking_categories) {
    if (parent_activations &&
        !parent_activations->activation_states_[category]) {
      // A category is disabled for the parent frame, so it gets disabled for us
      continue;
    }

    auto& activation_states_for_category =
        activation_states_[category].emplace();

    if (!activation_results) {
      continue;
    }

    CHECK(activation_results->at(category));
    for (const auto [activation_type, activation_result] :
         *activation_results->at(category)) {
      if (activation_result) {
        activation_states_for_category[activation_type].set_local_rule(
            *activation_result);
      }

      const RequestFilterRuleStub* parent_activation =
          parent_activations
              ? (*parent_activations
                      ->activation_states_[category])[activation_type]
                    .GetEffectiveRule()
              : nullptr;

      if (parent_activation) {
        if (!activation_result ||
            activation_result->priority < parent_activation->priority) {
          // We keep a copy here,
          activation_states_for_category[activation_type].set_parent_rule(
              parent_activation);
        }
      }
    }
  }
}

ActivationStatesImpl::~ActivationStatesImpl() = default;
ActivationStatesImpl::ActivationStatesImpl(ActivationStatesImpl&&) = default;
ActivationStatesImpl& ActivationStatesImpl::operator=(ActivationStatesImpl&&) =
    default;

BlockingCategories ActivationStatesImpl::HasActivationDecision(
    ActivationType type,
    RuleDecision decision) const {
  BlockingCategories result;
  for (const auto [category, state] : activation_states_) {
    if (!state) {
      if (decision == kDefaultActivationDecision[type]) {
        result.Put(category);
      }
    } else if ((*state)[type].IsDecision(decision)) {
      result.Put(category);
    }
  }

  return result;
}

BlockingCategories ActivationStatesImpl::GetActiveCategories() const {
  BlockingCategories result;
  for (const auto [category, state] : activation_states_) {
    if (state && !(*state)[ActivationType::kWholeDocument].IsDecision(
                     RuleDecision::kPass)) {
      result.Put(category);
    }
  }

  return result;
}

BlockingCategoryArray<const RequestFilterRuleStub*>
ActivationStatesImpl::GetActivationRules(ActivationType type) const {
  BlockingCategoryArray<const RequestFilterRuleStub*> result;
  for (const auto [category, state] : activation_states_) {
    result[category] = state ? (*state)[type].GetEffectiveRule() : nullptr;
  }

  return result;
}

}  // namespace adblock_filter
