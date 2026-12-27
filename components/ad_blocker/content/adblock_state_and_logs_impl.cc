// Copyright (c) 2020 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_state_and_logs_impl.h"

#include <optional>

#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_navigation_tracker_impl.h"
#include "components/ad_blocker/content/adblock_rule_service_impl.h"
#include "components/ad_blocker/content/adblock_tab_state_and_logs_impl.h"
#include "components/ad_blocker/content/simple_index_base_query.h"
#include "components/ad_blocker/content/simple_index_request_query.h"
#include "components/ad_blocker/content/utils.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/core/adblock_rule_manager.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"

namespace adblock_filter {
namespace {
constexpr int kSecondsBetweenNotifications = 1;

TabStateAndLogsImpl* GetTabHelperImpl(content::WebContents* contents) {
  return TabStateAndLogsImpl::FromWebContents(contents);
}

TabStateAndLogsImpl* GetTabHelperImpl(content::RenderFrameHost* frame) {
  return GetTabHelperImpl(content::WebContents::FromRenderFrameHost(frame));
}

}  // namespace

StateAndLogsImpl::StateAndLogsImpl(RuleServiceImpl* rules_service)
    : rules_service_(rules_service) {}

StateAndLogsImpl::~StateAndLogsImpl() = default;

void StateAndLogsImpl::OnUrlBlocked(uint32_t source_id,
                                    url::Origin origin,
                                    GURL url,
                                    content::RenderFrameHost* frame) {
  CHECK(frame);
  TabStateAndLogsImpl* tab_helper = GetTabHelperImpl(frame);
  RuleSource::Purpose purpose =
      rules_service_->GetRuleManager()->GetRuleSource(source_id)->GetPurpose();
  tab_helper->OnUrlBlocked(url, purpose);

  if (url.has_host() && !frame->GetBrowserContext()->IsOffTheRecord()) {
    rules_service_->GetStatsStoreImpl().AddEntry(url, origin.host(),
                                                 base::Time::Now(), purpose);
  }

  tabs_with_new_blocks_.insert(
      content::WebContents::FromRenderFrameHost(frame));

  PrepareNewNotifications();
}

void StateAndLogsImpl::SetTabAdQueryTriggers(
    const GURL& ad_url,
    std::vector<std::string> ad_query_triggers,
    content::RenderFrameHost* frame) {
  CHECK(frame);
  if (!frame->IsInPrimaryMainFrame() ||
      frame->GetBrowserContext()->IsOffTheRecord()) {
    return;
  }

  GetTabHelperImpl(frame)->SetAdQueryTriggers(ad_url,
                                              std::move(ad_query_triggers));
}

bool StateAndLogsImpl::IsAdAttributionEnabled(
    content::RenderFrameHost* frame) const {
  if (!frame) {
    return false;
  }

  return GetTabHelperImpl(frame)->IsAdAttributionEnabled();
}

bool StateAndLogsImpl::PreventDocumentBlockingForAdAttribution(
    content::RenderFrameHost* frame) const {
  if (!frame) {
    return false;
  }

  return GetTabHelperImpl(frame)->PreventDocumentBlockingForAdAttribution();
}

std::optional<RulesIndex::AdAttributionMatchParams>
StateAndLogsImpl::GetAdAttributionMatchParams(
    content::RenderFrameHost* frame) const {
  if (!frame || frame->GetBrowserContext()->IsOffTheRecord()) {
    return std::nullopt;
  }

  return GetTabHelperImpl(frame)->GetAdAttributionMatchParams();
}

void StateAndLogsImpl::OnMatchedAttributionTracker(
    content::RenderFrameHost* frame,
    const GURL& url) {
  CHECK(frame && !frame->GetBrowserContext()->IsOffTheRecord());
  GetTabHelperImpl(frame)->OnMatchedAttributionTracker(url);

  tabs_with_new_attribution_trackers_.insert(
      content::WebContents::FromRenderFrameHost(frame));
  PrepareNewNotifications();
}

bool StateAndLogsImpl::IsPopup(BlockingCategories for_blocking_categories,
                               url::Origin opener_frame_origin,
                               GURL target_url,
                               BlockingCategories disable_generic_rules) {
  const RulesIndex* index = rules_service_->GetRuleIndex();
  if (!index) {
    return false;
  }

  const std::optional<RequestFilterRuleStub>& rule_stub =
      index->FindMatchingBlockingRule(
          for_blocking_categories,
          SimpleIndexRequestQuery(target_url, opener_frame_origin,
                                  "" /*method*/, disable_generic_rules),
          false /*must_intersect_host*/, ResourceType::kPopup,
          false /*allow_documents_for_ad_attribution*/, std::nullopt);
  CHECK(!rule_stub || rule_stub->modify_block);

  if (!rule_stub || rule_stub->decision == RuleDecision::kPass) {
    return false;
  }

  return true;
}

bool StateAndLogsImpl::IsPopunder(BlockingCategories for_blocking_categories,
                                  GURL opener_url,
                                  url::Origin target_origin,
                                  BlockingCategories disable_generic_rules) {
  const RulesIndex* index = rules_service_->GetRuleIndex();
  if (!index) {
    return false;
  }
  SimpleIndexRequestQuery query(opener_url, target_origin, "" /*method*/,
                                disable_generic_rules);
  {
    const std::optional<RequestFilterRuleStub>& rule_stub =
        index->FindMatchingBlockingRule(
            for_blocking_categories, query, false /*must_intersect_host*/,
            ResourceType::kPopunder,
            false /*allow_documents_for_ad_attribution*/, std::nullopt);

    CHECK(!rule_stub || rule_stub->modify_block);

    if (rule_stub && rule_stub->decision != RuleDecision::kPass) {
      return true;
    }

    if (!opener_url.has_host()) {
      return false;
    }
  }

  // Matching uBlock behavior: We look for matching popup rules. If they match
  // and the match contains some of the host part of the url, consider it a
  // popunder

  {
    const std::optional<RequestFilterRuleStub>& rule_stub =
        index->FindMatchingBlockingRule(
            for_blocking_categories, query, true /*must_intersect_host*/,
            ResourceType::kPopup, false /*allow_documents_for_ad_attribution*/,
            std::nullopt);

    CHECK(!rule_stub || rule_stub->modify_block);

    if (rule_stub && rule_stub->decision != RuleDecision::kPass) {
      return true;
    }
  }

  GURL origin_only = opener_url.GetWithEmptyPath();
  if (!origin_only.is_valid()) {
    return false;
  }

  const std::optional<RequestFilterRuleStub>& rule_stub =
      index->FindMatchingBlockingRule(
          for_blocking_categories,
          SimpleIndexRequestQuery(origin_only, target_origin, "" /*method*/,
                                  disable_generic_rules),
          true /*must_intersect_host*/, ResourceType::kPopup,
          false /*allow_documents_for_ad_attribution*/, std::nullopt);

  CHECK(!rule_stub || rule_stub->modify_block);

  if (rule_stub && rule_stub->decision != RuleDecision::kPass) {
    return true;
  }
  return false;
}

bool StateAndLogsImpl::IsServiceLoaded() {
  return rules_service_->IsLoaded();
}

void StateAndLogsImpl::OnNavigationTrackerCreated(
    NavigationTrackerImpl* tracker) {
  // No entry is expected to be present for this key.
  CHECK(navigation_trackers_.insert_or_assign(tracker->navigation_id(), tracker)
            .second);
}

void StateAndLogsImpl::OnNavigationTrackerDestroyed(
    NavigationTrackerImpl* tracker) {
  navigation_trackers_.erase(tracker->navigation_id());
}

NavigationTrackerImpl* StateAndLogsImpl::GetNavigationTrackerFromNavigationId(
    int64_t navigation_id) const {
  auto tracker = navigation_trackers_.find(navigation_id);
  if (tracker == navigation_trackers_.end()) {
    return nullptr;
  }

  return tracker->second;
}

void StateAndLogsImpl::OnTabRemoved(content::WebContents* contents) {
  tabs_with_new_blocks_.erase(contents);
}

void StateAndLogsImpl::OnAllowAttributionChanged(
    content::WebContents* contents) {
  observers_.Notify(&Observer::OnAllowAttributionChanged, contents);
}

std::optional<ActivationStatesImpl> StateAndLogsImpl::GetActivationStates(
    const GURL& url,
    content::RenderFrameHost* parent_frame) {
  url::Origin parent_origin = parent_frame
                                  ? parent_frame->GetLastCommittedOrigin()
                                  : url::Origin::Create(url);
  const ActivationStatesImpl* parent_activations =
      parent_frame ? &DocumentState::GetActivations(parent_frame) : nullptr;

  const std::optional<std::string_view> browser_owned_frame_url_prefix =
      rules_service_->GetBrowserOwnedFrameUrlPrefix();
  if (browser_owned_frame_url_prefix && url.possibly_invalid_spec().starts_with(
                                            *browser_owned_frame_url_prefix)) {
    return ActivationStatesImpl(BlockingCategories{}, nullptr,
                                parent_activations);
  }

  if (!rules_service_->IsLoaded()) {
    return std::nullopt;
  }
  RuleManager* manager = rules_service_->GetRuleManager();

  if (!CanFilterUrl(url, false)) {
    return ActivationStatesImpl(
        ToBlockingCategories(manager->GetGlobalBlockingCategories()), nullptr,
        parent_activations);
  }

  const RulesIndex* index = rules_service_->GetRuleIndex();
  if (!index) {
    return std::nullopt;
  }

  BlockingCategories categories = ToBlockingCategories(
      manager->GetBlockingCategoriesForOrigin(url::Origin::Create(url)));

  return ActivationStatesImpl(
      categories,
      &index->FindActivations(categories,
                              SimpleIndexBaseQuery(url, parent_origin)),
      parent_activations);
}

void StateAndLogsImpl::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void StateAndLogsImpl::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

void StateAndLogsImpl::PrepareNewNotifications() {
  if (next_notification_timer_.IsRunning())
    return;

  base::TimeDelta time_since_last_notification =
      base::Time::Now() - last_notification_time_;
  if (time_since_last_notification >
      base::Seconds(kSecondsBetweenNotifications)) {
    SendNotifications();
    return;
  }

  next_notification_timer_.Start(
      FROM_HERE,
      base::Seconds(kSecondsBetweenNotifications) -
          time_since_last_notification,
      base::BindOnce(&StateAndLogsImpl::SendNotifications,
                     weak_factory_.GetWeakPtr()));
}

void StateAndLogsImpl::CreateTabHelper(content::WebContents* contents) {
  TabStateAndLogsImpl::CreateForWebContents(contents,
                                            weak_factory_.GetWeakPtr());
}

TabStateAndLogs* StateAndLogsImpl::GetTabHelper(
    content::WebContents* contents) const {
  return GetTabHelperImpl(contents);
}

NavigationTracker* StateAndLogsImpl::GetNavigationTracker(
    content::NavigationHandle& navigation_handle) const {
  return NavigationTrackerImpl::GetForNavigationHandle(navigation_handle);
}

void StateAndLogsImpl::SendNotifications() {
  if (!tabs_with_new_blocks_.empty()) {
    observers_.Notify(&Observer::OnNewBlockedUrlsReported,
                      tabs_with_new_blocks_);
    tabs_with_new_blocks_.clear();
  }

  if (!tabs_with_new_attribution_trackers_.empty()) {
    observers_.Notify(&Observer::OnNewAttributionTrackerAllowed,
                      tabs_with_new_attribution_trackers_);
    tabs_with_new_attribution_trackers_.clear();
  }
}

}  // namespace adblock_filter
