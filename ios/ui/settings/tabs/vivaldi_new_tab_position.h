// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_SETTINGS_TABS_VIVALDI_NEW_TAB_POSITION_H_
#define IOS_UI_SETTINGS_TABS_VIVALDI_NEW_TAB_POSITION_H_

#import <Foundation/Foundation.h>

// Mirrors
// android/java/src/org/vivaldi/browser/preferences/NewTabPositionPreference.java
typedef NS_ENUM(NSInteger, VivaldiNewTabPosition) {
  VivaldiNewTabPositionAfterRelatedTab = 0,
  VivaldiNewTabPositionAfterActiveTab = 1,
  VivaldiNewTabPositionAsLastTab = 2,
  VivaldiNewTabPositionAsTabStackWithRelatedTab = 3,
};

#endif  // IOS_UI_SETTINGS_TABS_VIVALDI_NEW_TAB_POSITION_H_
