// Copyright 2024 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_CONSUMER_H_
#define IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_CONSUMER_H_

#import <UIKit/UIKit.h>

#import "ios/adblocker/vivaldi_atb_blocking_option.h"
#import "ios/chrome/browser/page_info/ui/page_info_site_security_description.h"

NS_ASSUME_NONNULL_BEGIN

// A protocol implemented by consumers to handle changes in Site and Tracker
// Prefs page.
NS_SWIFT_UI_ACTOR
@protocol VivaldiSiteTrackerPrefsConsumer
- (void)setActiveWebStateDomain:(NSString*)domain;
- (void)setActiveWebStateFavicon:(UIImage*)favicon;
- (void)setAdsExceptionEnabled:(BOOL)enabled
                       message:(nullable NSString*)message;
- (void)setBlockingOptions:(NSArray<VivaldiATBBlockingOption*>*)options;
- (void)setBlockingOptionForDomain:(VivaldiATBBlockingOption*)option;
- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option;
- (void)setDocumentBlockingAvailable:(BOOL)available
                             enabled:(BOOL)enabled
                            editable:(BOOL)editable;
- (void)setSameOriginBlockingAvailable:(BOOL)available enabled:(BOOL)enabled;
- (void)setRulesGroupApplying:(BOOL)applying;
- (void)setPageInfoSecurityDescription:
    (PageInfoSiteSecurityDescription*)description;
@end

NS_ASSUME_NONNULL_END

#endif  // IOS_UI_SITE_TRACKER_PREFS_VIVALDI_SITE_TRACKER_PREFS_CONSUMER_H_
