// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
//
// Based on code that is:
//
// Copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_OMNIBOX_VIVALDI_OMNIBOX_NAVIGATION_OBSERVER_H_
#define COMPONENTS_OMNIBOX_VIVALDI_OMNIBOX_NAVIGATION_OBSERVER_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "content/public/browser/web_contents_observer.h"

class Profile;

namespace content {
class WebContents;
class NavigationHandle;
}

// Monitors omnibox navigation to update shortcuts database upon success.
// Self-destructs upon DidFinishNavigation or WebContentsDestroyed.
class VivaldiOmniboxNavigationObserver : public content::WebContentsObserver {
 public:
  static void Create(int64_t navigation_id,
                     Profile* profile,
                     content::WebContents* web_contents,
                     const std::u16string& text,
                     const AutocompleteMatch& match);

  // content::WebContentsObserver
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void WebContentsDestroyed() override;

 private:
  VivaldiOmniboxNavigationObserver(int64_t navigation_id,
                                   Profile* profile,
                                   content::WebContents* web_contents,
                                   const std::u16string& text,
                                   const AutocompleteMatch& match);

  const int64_t navigation_id_;
  const std::u16string text_;
  const AutocompleteMatch match_;
  const raw_ptr<Profile> profile_;
};

#endif  // COMPONENTS_OMNIBOX_VIVALDI_OMNIBOX_NAVIGATION_OBSERVER_H_
