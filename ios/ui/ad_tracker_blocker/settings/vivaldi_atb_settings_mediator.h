// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_MEDIATOR_H_
#define IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_MEDIATOR_H_

#import <Foundation/Foundation.h>

#import "ios/ui/ad_tracker_blocker/settings/vivaldi_atb_settings_view_delegate.h"

@protocol VivaldiATBSettingsConsumer;
class Browser;

NS_ASSUME_NONNULL_BEGIN

@interface VivaldiATBSettingsMediator
    : NSObject <VivaldiATBSettingsViewDelegate>

@property(nonatomic, weak) id<VivaldiATBSettingsConsumer> consumer;

- (instancetype)initWithBrowser:(Browser*)browser NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
- (void)disconnect;

@end

NS_ASSUME_NONNULL_END

#endif  // IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_MEDIATOR_H_
