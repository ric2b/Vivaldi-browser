// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_WEBSTORE_VIVALDI_WEBSTORE_URLS_H_
#define COMPONENTS_WEBSTORE_VIVALDI_WEBSTORE_URLS_H_

#include "url/gurl.h"
#include "url/url_constants.h"

namespace vivaldi {

// Header-only so that content/browser can use it without depending on chrome/.
inline bool IsChromeWebStoreUrl(const GURL& url) {
  if (!url.SchemeIs(url::kHttpsScheme)) {
    return false;
  }
  if (url.host() == "chromewebstore.google.com") {
    return true;
  }
  // The legacy host serves other things too, so check the path.
  return url.host() == "chrome.google.com" &&
         url.path().starts_with("/webstore");
}

}  // namespace vivaldi

#endif  // COMPONENTS_WEBSTORE_VIVALDI_WEBSTORE_URLS_H_
