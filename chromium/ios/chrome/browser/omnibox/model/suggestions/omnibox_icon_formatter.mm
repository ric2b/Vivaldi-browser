// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/omnibox/model/suggestions/omnibox_icon_formatter.h"

#import "base/notreached.h"
#import "components/omnibox/browser/autocomplete_match.h"
#import "components/omnibox/common/omnibox_feature_configs.h"
#import "ios/chrome/browser/net/model/crurl.h"
#import "ios/chrome/browser/omnibox/public/omnibox_util.h"
#import "ios/chrome/browser/shared/public/features/features.h"
#import "url/gurl.h"

// Vivaldi
#import "app/vivaldi_apptools.h"
#import "base/strings/sys_string_conversions.h"
#import "ios/chrome/common/ui/util/image_util.h"
#import "ios/ui/ntp/vivaldi_speed_dial_constants.h"

namespace {
const CGFloat kFaviconSize = 24;
}  // namespace
// End Vivaldi

namespace {

OmniboxSuggestionIconType IconTypeFromMatch(const AutocompleteMatch& match) {
  // Some suggestions have custom icons. Others fallback to the icon from the
  // overall match type.

  if (match.suggest_template && match.suggest_template->has_type_icon()) {
    return GetOmniboxSuggestionIconTypeForSuggestTemplateInfoIconType(
        match.suggest_template->type_icon());
  }

  if (match.IsTrendSuggestion()) {
    return OmniboxSuggestionIconType::kSearchTrend;
  }

  if (vivaldi::IsVivaldiRunning() &&
      match.type == omnibox::AutocompleteMatchType::kDirectMatch) {
    return OmniboxSuggestionIconType::kDirectMatch;
  } // End Vivaldi

  return GetOmniboxSuggestionIconTypeForAutocompleteMatchType(match.type);
}

}  // namespace

@implementation OmniboxIconFormatter

- (instancetype)initWithMatch:(const AutocompleteMatch&)match {
  OmniboxIconType iconType = OmniboxIconTypeSuggestionIcon;
  GURL imageURL = GURL();

  if (vivaldi::IsVivaldiRunning() &&
      match.type == omnibox::AutocompleteMatchType::kDirectMatch) {

    iconType = OmniboxIconTypeSuggestionIcon;
    imageURL = GURL();

    OmniboxSuggestionIconType suggestionIconType = IconTypeFromMatch(match);

    OmniboxIconFormatter* formatter =
        [self initWithIconType:iconType
            suggestionIconType:suggestionIconType
                      isAnswer:NO
                      imageURL:[[CrURL alloc] initWithGURL:imageURL]];

    NSString* localPath = base::SysUTF16ToNSString(match.local_favicon_path);
    UIImage* localFavicon = (localPath.length > 0)
        ? [UIImage imageWithContentsOfFile:localPath] : nil;

    // If localFavicon is nil, use the fallback image instead.
    UIImage* chosenImage =
        localFavicon ?: [UIImage imageNamed:vNTPSDFallbackFavicon];

    // Resize and store as directMatchFavicon.
    formatter.directMatchFavicon = ResizeImage(chosenImage,
                                               CGSizeMake(kFaviconSize,
                                                          kFaviconSize),
                                               ProjectionMode::kAspectFit);
    return formatter;
  } // End Vivaldi

  if (match.suggest_template && match.suggest_template->has_type_icon() &&
      match.suggest_template->type_icon() !=
          omnibox::SuggestTemplateInfo_IconType_ICON_TYPE_UNSPECIFIED) {
    iconType = OmniboxIconTypeSuggestionIcon;
    imageURL = GURL();
  } else if (!match.image_url.is_empty()) {
    iconType = OmniboxIconTypeImage;
    imageURL = GURL(match.image_url);
  } else if (!AutocompleteMatch::IsSearchType(match.type) &&
             !match.destination_url.is_empty()) {
    iconType = OmniboxIconTypeFavicon;
    imageURL = match.destination_url;
  } else {
    iconType = OmniboxIconTypeSuggestionIcon;
    imageURL = GURL();
  }

  OmniboxSuggestionIconType suggestionIconType = IconTypeFromMatch(match);

  return [self initWithIconType:iconType
             suggestionIconType:suggestionIconType
                       isAnswer:NO
                       imageURL:[[CrURL alloc] initWithGURL:imageURL]];
}

@end
