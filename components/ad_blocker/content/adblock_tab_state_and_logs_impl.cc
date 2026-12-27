// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_tab_state_and_logs_impl.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_navigation_tracker_impl.h"
#include "components/ad_blocker/content/adblock_state_and_logs_impl.h"
#include "components/ad_blocker/content/interstitial/document_blocked_throttle.h"
#include "components/ad_blocker/content/utils.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"

namespace adblock_filter {
namespace {
constexpr base::TimeDelta kOffSiteTimeout = base::Minutes(30);
constexpr base::TimeDelta kAdAttributionExpiration = base::Days(7);

constexpr base::TimeDelta kPopupRecordLifetime = base::Seconds(10);
}  // namespace

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabStateAndLogsImpl);

class TabStateAndLogsImpl::PotentialPopupRecord {
 public:
  PotentialPopupRecord(
      base::WeakPtr<StateAndLogsImpl> state_and_logs,
      GURL initial_url,
      BlockingCategories disable_generic_rules_for_popup_check,
      BlockingCategories disable_generic_rules_for_popunder_check,
      content::WebContents* opener,
      content::RenderFrameHost* opener_frame,
      content::WebContents* target,
      base::OnceClosure on_destruct,
      base::OnceClosure self_destruct)
      : state_and_logs_(state_and_logs),
        target_url_(initial_url),
        opener_page_url_(opener->GetPrimaryMainFrame()->GetLastCommittedURL()),
        opener_page_origin_(
            opener->GetPrimaryMainFrame()->GetLastCommittedOrigin()),
        opener_(opener->GetWeakPtr()),
        target_(target),
        disable_generic_rules_for_popup_check_(
            disable_generic_rules_for_popup_check),
        disable_generic_rules_for_popunder_check_(
            disable_generic_rules_for_popunder_check),
        self_destruct_(std::move(self_destruct)),
        on_destruct_(std::move(on_destruct)) {
    GURL opener_frame_url = opener_frame->GetLastCommittedURL();

    // uBlock does this check when a change of the potential popup URL occurs
    // instead, and retains 'about:blank' if the frame already went away. This
    // might behave slightly differently, but might be more accurate.
    while (opener_frame_url == GURL("about:blank") &&
           opener_frame->GetParent() != nullptr) {
      opener_frame = opener_frame->GetParent();
      opener_frame_url = opener_frame->GetLastCommittedURL();
    }

    // If it's the primary main frame, rely on the web page url instead.
    if (!opener_frame->IsInPrimaryMainFrame()) {
      opener_frame_origin_ = opener_frame->GetLastCommittedOrigin();
    }

    expiration_.Start(FROM_HERE, kPopupRecordLifetime,
                      base::BindOnce(&PotentialPopupRecord::SelfDestruct,
                                     base::Unretained(this)));
  }
  ~PotentialPopupRecord() { std::move(on_destruct_).Run(); }

  PotentialPopupRecord(const PotentialPopupRecord&) = delete;
  PotentialPopupRecord& operator=(const PotentialPopupRecord&) = delete;

  void UpdateTargetUrl(GURL url,
                       const ActivationStates& activations,
                       bool from_trusted_click) {
    if (close_opener_on_target_navigation_) {
      CloseOpener();
      return;
    }

    if (target_url_ == url && seen_target_navigation_) {
      // Avoid double-work
      return;
    }

    if (!seen_target_navigation_ && target_url_ != url && !from_trusted_click) {
      // We still need to do the popup check for the initial URL. It can't be
      // done on initialization, since we lack trusted click details.
      DoPopupBlocking();
    }

    seen_target_navigation_ = true;

    target_url_ = url;

    if (!from_trusted_click) {
      is_potential_popup_ = activations.GetActiveCategories();
    }

    disable_generic_rules_for_popunder_check_ =
        activations.HasActivationDecision(ActivationType::kGenericBlock,
                                          RuleDecision::kPass);

    if (is_potential_popup_.empty()) {
      return;
    }

    DoPopupBlocking();
  }

  void UpdateOpenerUrl(GURL url,
                       url::Origin origin,
                       const ActivationStates& activations) {
    if (opener_page_url_ == url) {
      return;
    }

    opener_page_url_ = url;
    opener_page_origin_ = origin;

    is_potential_popunder_ = activations.GetActiveCategories();

    if (is_potential_popunder_->empty()) {
      return;
    }

    if (!opener_frame_origin_) {
      disable_generic_rules_for_popup_check_ =
          activations.HasActivationDecision(ActivationType::kGenericBlock,
                                            RuleDecision::kPass);
    }

    DoPopupBlocking();
  }

 private:
  void SelfDestruct() {
    expiration_.Stop();
    // Wait until whatever called us is done, in case we are still needed.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, std::move(self_destruct_));
  }

  void DoPopupBlocking() {
    if (self_destruct_.is_null()) {
      // We self-destructed as part of running an earlier popup check, so we are
      // done.
      return;
    }

    if (!state_and_logs_) {
      SelfDestruct();
      return;
    }

    if (CanFilterUrl(target_url_, true) &&
        state_and_logs_->IsPopup(
            is_potential_popup_,
            opener_frame_origin_.value_or(opener_page_origin_), target_url_,
            disable_generic_rules_for_popup_check_)) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&content::WebContents::Close, target_->GetWeakPtr()));
      // No need to self-destruct here. We'll be destroyed at the same time as
      // the target.
      expiration_.Stop();
      self_destruct_.Reset();
      return;
    }

    if (opener_ && is_potential_popunder_ &&
        CanFilterUrl(opener_page_url_, true) &&
        state_and_logs_->IsPopunder(
            *is_potential_popunder_, opener_page_url_,
            url::Origin::Create(target_url_),
            disable_generic_rules_for_popunder_check_)) {
      if (seen_target_navigation_) {
        CloseOpener();
      } else {
        // Chromium doesn't like (runs into DCHECKS) having the opener go away
        // before the target had a chance to navigate. We instead close the
        // opener as soon as the target starts navigating.
        close_opener_on_target_navigation_ = true;
      }
      return;
    }

    expiration_.Reset();
  }

  void CloseOpener() {
    if (!opener_) {
      // Already closed
      return;
    }

    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&content::WebContents::Close, opener_));
    SelfDestruct();
  }

  base::WeakPtr<StateAndLogsImpl> state_and_logs_;
  GURL target_url_;
  GURL opener_page_url_;
  url::Origin opener_page_origin_;
  std::optional<url::Origin> opener_frame_origin_;
  base::WeakPtr<content::WebContents> opener_;
  raw_ptr<content::WebContents> target_;
  bool seen_target_navigation_ = false;
  // Set to false initially as we want to wait until the navigation has started
  // to know if it's from a trusted link, before making any decision.
  BlockingCategories is_potential_popup_;
  // This gets set only once there is a url change for the opener. Until there
  // is, we assume this is not a popunder.
  std::optional<BlockingCategories> is_potential_popunder_;
  BlockingCategories disable_generic_rules_for_popup_check_;
  BlockingCategories disable_generic_rules_for_popunder_check_;
  bool close_opener_on_target_navigation_ = false;

  base::OnceClosure self_destruct_;
  base::OnceClosure on_destruct_;
  base::OneShotTimer expiration_;
};

TabStateAndLogsImpl::~TabStateAndLogsImpl() = default;

void TabStateAndLogsImpl::OnUrlBlocked(GURL url, RuleSource::Purpose purpose) {
  TabBlockedUrlInfo& blocked_urls =
      !has_ongoing_navigation_ ? blocked_urls_ : new_blocked_urls_;

  blocked_urls.total_count++;
  blocked_urls.count_per_purpose[purpose]++;
  blocked_urls.blocked_urls[purpose][url.spec()].blocked_count++;
}

void TabStateAndLogsImpl::SetAdQueryTriggers(
    const GURL& ad_url,
    std::vector<std::string> triggers) {
  if (!ad_attribution_enabled_ || !has_ongoing_navigation_) {
    return;
  }

  ResetAdAttribution();
  ad_click_time_ = base::TimeTicks::Now();
  current_ad_click_domain_ = ad_url.host();
  ad_query_triggers_.swap(triggers);

  // Only the first matching ad-query-trigger rule should be used. This
  // prevents further matches to succeed.
  ad_attribution_enabled_ = false;
}

bool TabStateAndLogsImpl::IsAdAttributionEnabled() const {
  return ad_attribution_enabled_;
}

bool TabStateAndLogsImpl::PreventDocumentBlockingForAdAttribution() const {
  return !ad_query_triggers_.empty();
}

std::optional<RulesIndex::AdAttributionMatchParams>
TabStateAndLogsImpl::GetAdAttributionMatchParams() const {
  if (current_ad_landing_domain_.empty() || !is_on_ad_landing_site_) {
    return std::nullopt;
  }

  return RulesIndex::AdAttributionMatchParams{
      .ad_trigger = current_ad_trigger_,
      .ad_click_domain = current_ad_click_domain_};
}

void TabStateAndLogsImpl::OnMatchedAttributionTracker(const GURL& url) {
  if (!has_ongoing_navigation_) {
    allowed_attribution_trackers_.insert(std::string(url.spec()));
  } else {
    new_allowed_attribution_trackers_.insert(std::string(url.spec()));
  }
}

void TabStateAndLogsImpl::SetPotentialPopup(
    GURL initial_url,
    BlockingCategories initial_disable_generic_rules_for_popup_check,
    BlockingCategories initial_disable_generic_rules_for_popunder_check,
    content::WebContents* opener,
    content::RenderFrameHost* opener_frame,
    base::OnceClosure on_destruct) {
  // Unretained is OK, since we own the record and it owns the closure.
  potential_popup_record_ = std::make_unique<PotentialPopupRecord>(
      state_and_logs_, initial_url,
      initial_disable_generic_rules_for_popup_check,
      initial_disable_generic_rules_for_popunder_check, opener, opener_frame,
      web_contents(), std::move(on_destruct),
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> web_contents) {
            if (!web_contents) {
              return;
            }
            TabStateAndLogsImpl::FromWebContents(web_contents.get())
                ->potential_popup_record_.reset();
          },
          web_contents()->GetWeakPtr()));
}

void TabStateAndLogsImpl::UpdatePotentialPopup(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle->IsInMainFrame()) {
    return;
  }

  if (!potential_popup_record_ && potential_popups_.empty()) {
    // Avoid calculating activations if unnecessary.
    return;
  }

  const ActivationStates& activations =
      NavigationTrackerImpl::GetForNavigationHandle(*navigation_handle)
          ->GetActivations();

  // NOTE: The way we determine whether a click is trusted is probably not fully
  // correct. Ideally, VivaldiIsFromTrustedEvent should tell us the whole
  // picture, but there are some navigation scenarios where we just lose event
  // details too early. The code paths related to using guest view seem to
  // contribute to this issue. Testing for HasUserGesture in addition should
  // mitigate those scenarios to an extent.
  if (potential_popup_record_) {
    potential_popup_record_->UpdateTargetUrl(
        navigation_handle->GetURL(), activations,
        navigation_handle->VivaldiIsFromTrustedEvent() &&
            navigation_handle->HasUserGesture());
  }
  for (content::WebContents* potential_popup : potential_popups_) {
    TabStateAndLogsImpl::FromWebContents(potential_popup)
        ->potential_popup_record_->UpdateOpenerUrl(
            navigation_handle->GetURL(),
            url::Origin::Resolve(
                navigation_handle->GetURL(),
                navigation_handle->GetInitiatorOrigin().value_or(
                    url::Origin())),
            activations);
  }
}

const std::string& TabStateAndLogsImpl::GetCurrentAdLandingDomain() const {
  return current_ad_landing_domain_;
}
const std::set<std::string>&
TabStateAndLogsImpl::GetAllowedAttributionTrackers() const {
  return allowed_attribution_trackers_;
}
bool TabStateAndLogsImpl::IsOnAdLandingSite() const {
  return is_on_ad_landing_site_;
}

const TabStateAndLogs::TabBlockedUrlInfo&
TabStateAndLogsImpl::GetBlockedUrlsInfo() const {
  return blocked_urls_;
}

void TabStateAndLogsImpl::MaybeAddNavigationThrottle(
    content::NavigationThrottleRegistry& registry) const {
  if (registry.GetNavigationHandle().IsInMainFrame()) {
    registry.AddThrottle(std::make_unique<DocumentBlockedThrottle>(registry));
  }
}

TabStateAndLogsImpl::TabStateAndLogsImpl(
    content::WebContents* contents,
    base::WeakPtr<StateAndLogsImpl> state_and_logs)
    : WebContentsObserver(contents),
      WebContentsUserData<TabStateAndLogsImpl>(*contents),
      state_and_logs_(state_and_logs) {
  // We expect to have this registered for every single web content upon
  // creation, before any navigation can occur.
  CHECK(!contents->HasUncommittedNavigationInPrimaryMainFrame());
  CHECK(state_and_logs);
}

void TabStateAndLogsImpl::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  NavigationTrackerImpl::CreateForNavigationHandle(*navigation_handle,
                                                   state_and_logs_);
  // No point in calculating this in bfcache navigation as it would just be
  // thrown away
  if (!navigation_handle->IsServedFromBackForwardCache()) {
    UpdatePotentialPopup(navigation_handle);
  }

  if (navigation_handle->IsSameDocument() ||
      !navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }

  has_ongoing_navigation_ = true;

  ad_attribution_enabled_ =
      ad_attribution_enabled_ ||
      !NavigationTrackerImpl::GetForNavigationHandle(*navigation_handle)
           ->GetActivations()
           .HasActivationDecision(ActivationType::kAttributeAds,
                                  RuleDecision::kPass)
           .empty();

  // Whether the navigation was initiated by the renderer process. Examples of
  // renderer-initiated navigations include:
  //  * <a> link click
  //  * changing window.location.href
  //  * redirect via the <meta http-equiv="refresh"> tag
  //  * using window.history.pushState

  bool is_renderer_initiated_load = navigation_handle->IsRendererInitiated();
  bool is_user_gesture = navigation_handle->HasUserGesture();
  if ((navigation_handle->GetPageTransition() &
       ui::PAGE_TRANSITION_IS_REDIRECT_MASK) ||
      (is_renderer_initiated_load && !is_user_gesture)) {
    if (enable_attribution_on_redirect_ && ad_query_triggers_.empty()) {
      ad_attribution_enabled_ = true;
    }
    DoQueryTriggerCheck(navigation_handle->GetURL());
    return;
  }

  // Start recording blocked URLs from the beginning of the latest triggered
  // navigation. We might have cancelled ongoing navigations before starting
  // this one, so make sure we remove the records from any previous
  // navigation attempt.
  new_blocked_urls_ = TabBlockedUrlInfo();
  new_allowed_attribution_trackers_.clear();
  enable_attribution_on_redirect_ = false;
  ad_query_triggers_.clear();
}

void TabStateAndLogsImpl::DidRedirectNavigation(
    content::NavigationHandle* navigation_handle) {
  // It wouldn't make sense for a redirect to happen when a document is served
  // from the bf cache
  CHECK(!navigation_handle->IsServedFromBackForwardCache());
  UpdatePotentialPopup(navigation_handle);

  if (navigation_handle->IsSameDocument() ||
      !navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }

  DoQueryTriggerCheck(navigation_handle->GetURL());
}

void TabStateAndLogsImpl::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->HasCommitted() && !navigation_handle->IsErrorPage() &&
      !navigation_handle->IsServedFromBackForwardCache()) {
    // Run this one more time, in case this class was only instanciated very
    // late during navigation.
    UpdatePotentialPopup(navigation_handle);
  }

  if (navigation_handle->HasCommitted()) {
    NavigationTrackerImpl::GetForNavigationHandle(*navigation_handle)
        ->Finalize();
  }

  if (navigation_handle->IsSameDocument() ||
      !navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }

  has_ongoing_navigation_ = false;

  if (!navigation_handle->HasCommitted()) {
    return;
  }

  enable_attribution_on_redirect_ = ad_attribution_enabled_;
  ad_attribution_enabled_ =
      !DocumentState::GetActivations(navigation_handle->GetRenderFrameHost())
           .HasActivationDecision(ActivationType::kAttributeAds,
                                  RuleDecision::kPass)
           .empty();

  if (!current_ad_landing_domain_.empty()) {
    if (current_ad_landing_domain_ ==
        net::registry_controlled_domains::GetDomainAndRegistry(
            navigation_handle->GetURL(),
            net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)) {
      SetIsOnAdLandingSite(true);
      last_attributed_navigation_ = base::TimeTicks::Now();
    } else if (last_attributed_navigation_ + kOffSiteTimeout >
               base::TimeTicks::Now()) {
      SetIsOnAdLandingSite(false);
      last_attributed_navigation_ = base::TimeTicks::Now();
    } else {
      ResetAdAttribution();
    }
  }

  blocked_urls_ = std::move(new_blocked_urls_);
  allowed_attribution_trackers_.swap(new_allowed_attribution_trackers_);
}

void TabStateAndLogsImpl::DidOpenRequestedURL(
    content::WebContents* new_contents,
    content::RenderFrameHost* source_render_frame_host,
    const GURL& url,
    const content::Referrer& referrer,
    WindowOpenDisposition disposition,
    ui::PageTransition transition,
    bool started_from_context_menu,
    bool renderer_initiated) {
  if (disposition != WindowOpenDisposition::SINGLETON_TAB &&
      disposition != WindowOpenDisposition::NEW_FOREGROUND_TAB &&
      disposition != WindowOpenDisposition::NEW_BACKGROUND_TAB &&
      disposition != WindowOpenDisposition::NEW_POPUP &&
      disposition != WindowOpenDisposition::NEW_WINDOW &&
      disposition != WindowOpenDisposition::OFF_THE_RECORD) {
    return;  // We didn't actually open a new window or tab.
  }

  TabStateAndLogsImpl::CreateForWebContents(new_contents, state_and_logs_);
  auto* new_tab_helper = TabStateAndLogsImpl::FromWebContents(new_contents);

  new_tab_helper->ad_attribution_enabled_ = ad_attribution_enabled_;

  if (!current_ad_landing_domain_.empty() &&
      current_ad_landing_domain_ ==
          net::registry_controlled_domains::GetDomainAndRegistry(
              url,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)) {
    new_tab_helper->current_ad_click_domain_ = current_ad_click_domain_;
    new_tab_helper->ad_click_time_ = ad_click_time_;
    new_tab_helper->current_ad_trigger_ = current_ad_trigger_;
    new_tab_helper->current_ad_landing_domain_ = current_ad_landing_domain_;
    new_tab_helper->is_on_ad_landing_site_ = true;
    new_tab_helper->last_attributed_navigation_ = base::TimeTicks::Now();
    new_tab_helper->ad_attribution_expiration_.Start(
        FROM_HERE,
        base::TimeTicks::Now() - ad_click_time_ + kAdAttributionExpiration,
        base::BindOnce(&TabStateAndLogsImpl::ResetAdAttribution,
                       base::Unretained(new_tab_helper)));

    if (state_and_logs_) {
      state_and_logs_->OnAllowAttributionChanged(new_contents);
    }
  }

  if (web_contents()->GetPrimaryMainFrame()->GetLastCommittedURL() ==
          GURL("about:newtab") ||
      !renderer_initiated || started_from_context_menu) {
    return;
  }

  std::optional<ActivationStatesImpl> target_activations;
  BlockingCategories initial_disable_generic_rules_for_popup_check;
  if (state_and_logs_) {
    if (state_and_logs_->IsServiceLoaded()) {
      const ActivationStates& opener_activations =
          DocumentState::GetActivations(source_render_frame_host);
      if (opener_activations.GetActiveCategories().empty()) {
        return;
      }
      initial_disable_generic_rules_for_popup_check =
          opener_activations.HasActivationDecision(
              ActivationType::kGenericBlock, RuleDecision::kPass);
    }

    // If the service is already destroyed, then the popup will be closed by
    // the popup detection logic anyway. Proceed as normal here.
    target_activations = state_and_logs_->GetActivationStates(url, nullptr);
  }

  BlockingCategories initial_disable_generic_rules_for_popunder_check;
  if (target_activations) {
    if (target_activations->GetActiveCategories().empty()) {
      return;
    }
    initial_disable_generic_rules_for_popunder_check =
        target_activations->HasActivationDecision(ActivationType::kGenericBlock,
                                                  RuleDecision::kPass);
  }

  potential_popups_.insert(new_contents);
  new_tab_helper->SetPotentialPopup(
      url, initial_disable_generic_rules_for_popup_check,
      initial_disable_generic_rules_for_popunder_check, web_contents(),
      source_render_frame_host,
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> web_contents,
             content::WebContents* potential_popup) {
            if (!web_contents) {
              return;
            }
            TabStateAndLogsImpl::FromWebContents(web_contents.get())
                ->potential_popups_.erase(potential_popup);
          },
          web_contents()->GetWeakPtr(), new_contents));
}

void TabStateAndLogsImpl::WebContentsDestroyed() {
  if (state_and_logs_) {
    state_and_logs_->OnTabRemoved(web_contents());
  }
}

void TabStateAndLogsImpl::DoQueryTriggerCheck(const GURL& url) {
  if (!url.SchemeIsHTTPOrHTTPS() || !url.has_host())
    return;

  // Make it easy to match arguments using &name=
  std::string query("&");
  query.append(url.query());
  for (const std::string& ad_query_trigger : ad_query_triggers_) {
    if (query.find(ad_query_trigger) != std::string::npos) {
      current_ad_landing_domain_ =
          net::registry_controlled_domains::GetDomainAndRegistry(
              url,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
      if (!current_ad_landing_domain_.empty()) {
        current_ad_trigger_ = ad_query_trigger;
        last_attributed_navigation_ = base::TimeTicks::Now();
        // Unretained is safe as we own the timer and the timer owns the
        // callback.
        ad_attribution_expiration_.Start(
            FROM_HERE,
            base::TimeTicks::Now() - ad_click_time_ + kAdAttributionExpiration,
            base::BindOnce(&TabStateAndLogsImpl::ResetAdAttribution,
                           base::Unretained(this)));
        if (state_and_logs_) {
          state_and_logs_->OnAllowAttributionChanged(web_contents());
        }
      }
      return;
    }
  }
}

void TabStateAndLogsImpl::ResetAdAttribution() {
  ad_click_time_ = base::TimeTicks();
  current_ad_click_domain_.clear();
  current_ad_trigger_.clear();
  current_ad_landing_domain_.clear();
  last_attributed_navigation_ = base::TimeTicks();
  is_on_ad_landing_site_ = false;
  ad_attribution_expiration_.Stop();

  if (state_and_logs_) {
    state_and_logs_->OnAllowAttributionChanged(web_contents());
  }
}

void TabStateAndLogsImpl::SetIsOnAdLandingSite(bool is_on_ad_landing_site) {
  bool was_on_ad_landing_site = is_on_ad_landing_site_;
  is_on_ad_landing_site_ = is_on_ad_landing_site;

  if (is_on_ad_landing_site != was_on_ad_landing_site && state_and_logs_) {
    state_and_logs_->OnAllowAttributionChanged(web_contents());
  }
}

}  // namespace adblock_filter
