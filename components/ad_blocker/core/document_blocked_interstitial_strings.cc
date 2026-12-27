// Copyright 2026 Vivaldi Technologies. All rights reserved.

#include "components/ad_blocker/core/document_blocked_interstitial_strings.h"

#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"
#include "vivaldi/app/grit/vivaldi_native_strings.h"

namespace adblock_filter {

void PopulateDocumentBlockedInterstitialStrings(
    const GURL& request_url,
    base::DictValue& load_time_data) {
  load_time_data.Set("tabTitle",
                     l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_TAB_TITLE));
  load_time_data.Set(
      "ruleListCaption",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_RULE_LIST_CAPTION));
  load_time_data.Set(
      "ruleDetailsCaption",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_RULE_DETAILS_CAPTION));
  load_time_data.Set("requestUrl", request_url.possibly_invalid_spec());
  load_time_data.Set(
      "urlShowDetails",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_URL_SHOW_DETAILS));
  load_time_data.Set(
      "urlHideDetails",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_URL_HIDE_DETAILS));
  load_time_data.Set(
      "requestUrlWithoutParameters",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_URL_WITHOUT_PARAMETERS));
  load_time_data.Set(
      "permanentOverrideText",
      l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_PERMANENT_OVERRIDE));
  load_time_data.Set("proceedButtonText",
                     l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_PROCEED));
  load_time_data.Set("primaryButtonText",
                     l10n_util::GetStringUTF16(IDS_DOCUMENT_BLOCKED_GO_BACK));
}

}  // namespace adblock_filter
