// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "brave/components/query_filter/common/features.h"

#include "build/build_config.h"

namespace query_filter {
namespace features {

// Alias to the vivaldi-side feature so the verbatim query_filter code
// shares a single canonical flag with Vivaldi.
#if BUILDFLAG(IS_IOS)
const base::Feature& kQueryFilterComponent =
    ::vivaldi_features::kVivaldiIOSCopySanitizedLink;
#else
const base::Feature& kQueryFilterComponent =
    ::vivaldi_features::kVivaldiUseNewUrlSanitizer;
#endif

}  // namespace features
}  // namespace query_filter
