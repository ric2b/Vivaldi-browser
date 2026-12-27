// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef IOS_VIVALDI_UI_ACTIVITY_SERVICES_COPY_SANITIZED_LINK_ACTIVITY_H_
#define IOS_VIVALDI_UI_ACTIVITY_SERVICES_COPY_SANITIZED_LINK_ACTIVITY_H_

#import "ios/chrome/browser/sharing/ui_bundled/activity_services/activities/chrome_activity.h"

@class ShareToData;
class ProfileIOS;

// UIActivity that copies share URLs without tracking parameters
@interface CopySanitizedLinkActivity : ChromeActivity

- (instancetype)initWithDataItems:(NSArray<ShareToData*>*)dataItems
                          profile:(ProfileIOS*)profile;

@end

#endif  // IOS_VIVALDI_UI_ACTIVITY_SERVICES_COPY_SANITIZED_LINK_ACTIVITY_H_
