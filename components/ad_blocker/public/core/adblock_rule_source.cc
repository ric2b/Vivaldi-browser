// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/public/core/adblock_rule_source.h"
#include "base/no_destructor.h"
#include "ui/base/l10n/l10n_util.h"
#include "vivaldi/app/grit/vivaldi_native_strings.h"

namespace adblock_filter {
namespace {
constexpr RuleSource::PurposeArray<int> kPurposeNames(
    IDS_VIVALDI_ADBLOCKER_PURPOSE_PRIVACY,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_ADS,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_PARTNERS,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_SECURITY,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_ANNOYANCES,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_COOKIES,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_MOBILE,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_SOCIAL_WIDGETS,
    IDS_VIVALDI_ADBLOCKER_PURPOSE_OTHER);
}

RuleSource::PresetDetails::~PresetDetails() = default;
RuleSource::CategoryWiseToggler::~CategoryWiseToggler() = default;
RuleSource::GroupWiseToggler::~GroupWiseToggler() = default;
RuleSource::~RuleSource() = default;

/*static*/ RuleSource::PurposeArray<std::string> RuleSource::GetPurposeName() {
  base::NoDestructor<PurposeArray<std::string>> localized_purpose_names([]() {
    PurposeArray<std::string> localized_purpose_names;
    for (auto [purpose, name] : kPurposeNames) {
      localized_purpose_names[purpose] = l10n_util::GetStringUTF8(name);
    }
    return localized_purpose_names;
  }());

  return *localized_purpose_names;
}
}  // namespace adblock_filter
