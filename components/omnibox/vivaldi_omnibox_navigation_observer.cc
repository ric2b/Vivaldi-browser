// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
//
// Based on code that is:
//
// Copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
// More specifically: chrome_omnibox_navigation_observer.cc

#include "vivaldi_omnibox_navigation_observer.h"

#include <string>

#include "chrome/browser/autocomplete/shortcuts_backend_factory.h"
#include "chrome/browser/intranet_redirect_detector.h"
#include "components/omnibox/browser/shortcuts_backend.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/http/http_response_headers.h"

namespace {
// HTTP 2xx, 401, and 407 all indicate that the target address exists.
bool ResponseCodeIndicatesSuccess(int response_code) {
  return ((response_code / 100) == 2) || (response_code == 401) ||
         (response_code == 407);
}

// Returns true if |final_url| doesn't represent an ISP hijack of
// |original_url|, based on the IntranetRedirectDetector's RedirectOrigin().
bool IsValidNavigation(const GURL& original_url, const GURL& final_url) {
  const GURL& redirect_url(IntranetRedirectDetector::RedirectOrigin());
  return !redirect_url.is_valid() ||
         net::registry_controlled_domains::SameDomainOrHost(
             original_url, final_url,
             net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES) ||
         !net::registry_controlled_domains::SameDomainOrHost(
             final_url, redirect_url,
             net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES);
}

}  // namespace

VivaldiOmniboxNavigationObserver::VivaldiOmniboxNavigationObserver(
    int64_t navigation_id,
    Profile* profile,
    content::WebContents* web_contents,
    const std::u16string& text,
    const AutocompleteMatch& match)
    : content::WebContentsObserver(web_contents),
      navigation_id_(navigation_id),
      text_(text),
      match_(match),
      profile_(profile) {}

// content::WebContentsObserver
void VivaldiOmniboxNavigationObserver::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->GetNavigationId() != navigation_id_) {
    return;
  }

  std::unique_ptr<VivaldiOmniboxNavigationObserver> self_deleter(this);

  // This is the navigation we've started ourselves in the primary main frame
  // of the WebContents.
  DCHECK(navigation_handle->IsInPrimaryMainFrame());

  // Ignore navigations which didn't commit, or committed a page which bypassed
  // the network (e.g. about:blank).
  if (!navigation_handle->HasCommitted() ||
      !navigation_handle->GetResponseHeaders()) {
    return;
  }

  // We can get only get virtual URL from the WebContents for now. This is
  // correct here (as we are processing a committed primary main frame
  // navigation), but we should consider adding a way to get virtual URL
  // directly from NavigationHandle.
  if (ResponseCodeIndicatesSuccess(
          navigation_handle->GetResponseHeaders()->response_code()) &&
      IsValidNavigation(match_.destination_url,
                        navigation_handle->GetWebContents()->GetVisibleURL())) {
    auto shortcuts_backend = ShortcutsBackendFactory::GetForProfile(profile_);

    if (shortcuts_backend) {
      shortcuts_backend->AddOrUpdateShortcut(text_, match_);
    }
  }
}

void VivaldiOmniboxNavigationObserver::WebContentsDestroyed() {
  delete this;
}

void VivaldiOmniboxNavigationObserver::Create(
    int64_t navigation_id,
    Profile* profile,
    content::WebContents* web_contents,
    const std::u16string& text,
    const AutocompleteMatch& match) {
  new VivaldiOmniboxNavigationObserver(navigation_id, profile, web_contents,
                                       text, match);
}
