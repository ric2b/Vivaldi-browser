// Copyright 2024 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_VIEW_DELEGATE_H_
#define IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_VIEW_DELEGATE_H_

#import <Foundation/Foundation.h>

#import "ios/adblocker/vivaldi_atb_blocking_option.h"

@protocol VivaldiSiteTrackerPrefsViewDelegate
- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain;
- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
@end

#endif  // IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_VIEW_DELEGATE_H_
