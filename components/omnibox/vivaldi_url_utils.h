// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_OMNIBOX_VIVALDI_URL_UTILS_H_
#define COMPONENTS_OMNIBOX_VIVALDI_URL_UTILS_H_

#include "url/gurl.h"

class Profile;

GURL CopyUrlWithoutParameters(Profile* profile, const GURL& gurl);
#endif  // COMPONENTS_OMNIBOX_VIVALDI_URL_UTILS_H_
