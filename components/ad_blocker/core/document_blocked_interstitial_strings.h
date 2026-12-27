// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef COMPONENTS_AD_BLOCKER_CORE_DOCUMENT_BLOCKED_INTERSTITIAL_STRINGS_H_
#define COMPONENTS_AD_BLOCKER_CORE_DOCUMENT_BLOCKED_INTERSTITIAL_STRINGS_H_

#include "base/values.h"

class GURL;

namespace adblock_filter {

void PopulateDocumentBlockedInterstitialStrings(
    const GURL& request_url,
    base::DictValue& load_time_data);

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CORE_DOCUMENT_BLOCKED_INTERSTITIAL_STRINGS_H_
