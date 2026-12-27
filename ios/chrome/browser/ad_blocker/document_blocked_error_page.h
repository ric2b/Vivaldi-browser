// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_ERROR_PAGE_H_
#define IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_ERROR_PAGE_H_

#import <Foundation/Foundation.h>

#include <cstdint>

class GURL;
namespace web {
class WebState;
}

namespace adblock_filter {

// Returns an interstitial for a document-blocking error and associates
// it with the navigation. Returns nil for unrelated errors or while
// blocker settings are loading.
NSString* GetDocumentBlockedErrorPageHTML(web::WebState* web_state,
                                          const GURL& url,
                                          NSError* error,
                                          int64_t navigation_id);

}  // namespace adblock_filter

#endif  // IOS_CHROME_BROWSER_AD_BLOCKER_DOCUMENT_BLOCKED_ERROR_PAGE_H_
