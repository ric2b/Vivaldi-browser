// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_BLOCKING_OPTION_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_BLOCKING_OPTION_H_

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

// A category maps to `SelectedCategory` from
// components/ad_blocker/public/core/adblock_types.h. iOS exposes the three
// default categories plus user-defined levels.
typedef NS_ENUM(NSInteger, VivaldiATBBlockingOptionMode) {
  VivaldiATBBlockingOptionModeOff = 0,
  VivaldiATBBlockingOptionModeCategory,
};

// Backend blocking option used by the SwiftUI settings.
@interface VivaldiATBBlockingOption : NSObject

@property(class, nonatomic, strong, readonly)
    NSNumber* defaultBlockingCategoryID;

@property(nonatomic, assign, readonly) VivaldiATBBlockingOptionMode mode;
@property(nonatomic, copy, readonly, nullable) NSNumber* categoryID;
@property(nonatomic, copy, readonly) NSString* title;
@property(nonatomic, copy, readonly) NSString* subtitle;
@property(nonatomic, copy, readonly) NSString* identifier;
@property(nonatomic, assign, readonly, getter=isDefaultCategory)
    BOOL defaultCategory;
@property(nonatomic, assign, readonly, getter=isAggressive) BOOL aggressive;

- (instancetype)initWithMode:(VivaldiATBBlockingOptionMode)mode
                  categoryID:(nullable NSNumber*)categoryID
                       title:(NSString*)title
                    subtitle:(NSString*)subtitle
             defaultCategory:(BOOL)defaultCategory NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (BOOL)isEqualToBlockingOption:(VivaldiATBBlockingOption*)other;

@end

// A configuration for creating or editing one blocking level.
@interface VivaldiATBBlockingLevelConfiguration : NSObject
@property(nonatomic, copy, nullable) NSNumber* categoryID;
@property(nonatomic, copy) NSString* name;
@property(nonatomic, copy) NSString* levelDescription;
@property(nonatomic, assign, getter=isDefaultCategory) BOOL defaultCategory;
@property(nonatomic, copy) NSArray<NSNumber*>* enabledSourceIDs;
@property(nonatomic, assign) BOOL documentBlockingEnabled;
@property(nonatomic, assign) BOOL sameOriginBlockingEnabled;
@end

NS_ASSUME_NONNULL_END

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_BLOCKING_OPTION_H_
