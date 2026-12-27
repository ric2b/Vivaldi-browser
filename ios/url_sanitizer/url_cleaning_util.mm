// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "ios/url_sanitizer/url_cleaning_util.h"

#include "base/logging.h"
#include "brave/components/debounce/core/browser/debounce_service.h"
#include "brave/components/query_filter/browser/utils.h"
#include "brave/components/url_sanitizer/url_sanitizer_service.h"
#include "ios/url_sanitizer/debounce_service_factory.h"
#include "ios/url_sanitizer/query_filter_service_factory.h"
#include "ios/url_sanitizer/url_sanitizer_service_factory.h"

namespace url_cleaning {

GURL CleanURL(ProfileIOS* profile, const GURL& url) {
  if (!profile || !url.SchemeIsHTTPOrHTTPS()) {
    return url;
  }

  GURL final_url = url;

  auto* debounce_service =
      debounce::DebounceServiceFactory::GetForProfile(profile);
  if (debounce_service && !debounce_service->Debounce(url, &final_url)) {
    VLOG(1) << "URLCleaning: Unable to apply debounce rules";
  }

  query_filter::QueryFilterServiceFactory::GetForProfile(profile);
  auto filtered_url = query_filter::ApplyQueryFilter(final_url);
  if (filtered_url.has_value()) {
    final_url = filtered_url.value();
  }

  auto* sanitizer =
      url_sanitizer::URLSanitizerServiceFactory::GetForProfile(profile);
  if (sanitizer) {
    final_url = sanitizer->SanitizeURL(final_url);
  }

  return final_url;
}

}  // namespace url_cleaning
