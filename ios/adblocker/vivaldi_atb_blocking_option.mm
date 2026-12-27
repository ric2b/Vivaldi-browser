// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/adblocker/vivaldi_atb_blocking_option.h"

#import "components/ad_blocker/public/core/adblock_types.h"

@implementation VivaldiATBBlockingOption

// Must be synced with the backend's default blocking category.
// `kDefaultGlobalBLockingCategories` from file:
// components/ad_blocker/core/adblock_rule_manager_impl.h
+ (NSNumber*)defaultBlockingCategoryID {
  return
      @(static_cast<NSInteger>(adblock_filter::BlockingCategory::kAdBlocking1));
}

- (instancetype)initWithMode:(VivaldiATBBlockingOptionMode)mode
                  categoryID:(NSNumber*)categoryID
                       title:(NSString*)title
                    subtitle:(NSString*)subtitle
             defaultCategory:(BOOL)defaultCategory {
  NSParameterAssert(mode == VivaldiATBBlockingOptionModeOff ||
                    mode == VivaldiATBBlockingOptionModeCategory);
  NSParameterAssert(mode == VivaldiATBBlockingOptionModeOff
                        ? categoryID == nil
                        : categoryID != nil);
  if ((self = [super init])) {
    _mode = mode;
    _categoryID = [categoryID copy];
    _title = [title copy];
    _subtitle = [subtitle copy];
    _defaultCategory = defaultCategory;
    switch (mode) {
      case VivaldiATBBlockingOptionModeOff:
        _identifier = @"off";
        break;
      case VivaldiATBBlockingOptionModeCategory:
        _identifier = [NSString stringWithFormat:@"category-%@", categoryID];
        break;
    }
  }
  return self;
}

- (BOOL)isEqual:(id)object {
  if (object == self) {
    return YES;
  }
  if (![object isKindOfClass:[VivaldiATBBlockingOption class]]) {
    return NO;
  }
  return [self isEqualToBlockingOption:object];
}

- (BOOL)isAggressive {
  return self.mode == VivaldiATBBlockingOptionModeCategory &&
         self.categoryID.integerValue ==
             static_cast<NSInteger>(
                 adblock_filter::BlockingCategory::kAdBlocking3);
}

- (BOOL)isEqualToBlockingOption:(VivaldiATBBlockingOption*)other {
  if (!other) {
    return NO;
  }
  return self.mode == other.mode &&
         ((self.categoryID == other.categoryID) ||
          [self.categoryID isEqualToNumber:other.categoryID]);
}

- (NSUInteger)hash {
  return self.identifier.hash;
}

@end

@implementation VivaldiATBBlockingLevelConfiguration
- (instancetype)init {
  if ((self = [super init])) {
    _name = @"";
    _levelDescription = @"";
    _enabledSourceIDs = @[];
  }
  return self;
}
@end
