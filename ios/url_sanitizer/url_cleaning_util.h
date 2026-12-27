// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef IOS_URL_SANITIZER_URL_CLEANING_UTIL_H_
#define IOS_URL_SANITIZER_URL_CLEANING_UTIL_H_

#include "url/gurl.h"

class ProfileIOS;

namespace url_cleaning {

GURL CleanURL(ProfileIOS* profile, const GURL& url);

}  // namespace url_cleaning

#endif  // IOS_URL_SANITIZER_URL_CLEANING_UTIL_H_
