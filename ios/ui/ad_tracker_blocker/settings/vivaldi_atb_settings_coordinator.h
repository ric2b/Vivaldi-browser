// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_COORDINATOR_H_
#define IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_COORDINATOR_H_

#import "ios/chrome/browser/shared/coordinator/chrome_coordinator/chrome_coordinator.h"

@class VivaldiATBSettingsCoordinator;

@protocol VivaldiATBSettingsCoordinatorDelegate <NSObject>
- (void)vivaldiATBSettingsCoordinatorDidFinish:
    (VivaldiATBSettingsCoordinator*)coordinator;
- (void)vivaldiATBSettingsCoordinatorWasRemoved:
    (VivaldiATBSettingsCoordinator*)coordinator;
@end

@interface VivaldiATBSettingsCoordinator : ChromeCoordinator

@property(nonatomic, weak) id<VivaldiATBSettingsCoordinatorDelegate> delegate;

@end

#endif  // IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_COORDINATOR_H_
