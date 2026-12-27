// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_CONSUMER_H_
#define IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_CONSUMER_H_

#import <Foundation/Foundation.h>

#import "ios/adblocker/vivaldi_atb_blocking_option.h"
#import "ios/adblocker/vivaldi_atb_rule_source.h"

NS_ASSUME_NONNULL_BEGIN

NS_SWIFT_UI_ACTOR
@protocol VivaldiATBSettingsConsumer

- (void)setBlockingOptions:(NSArray<VivaldiATBBlockingOption*>*)options;
- (void)setCanAddBlockingLevel:(BOOL)canAdd;
- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option;
- (void)setBlockingOverrides:
    (NSDictionary<NSString*, VivaldiATBBlockingOption*>*)overrides;
- (void)setAdditionalSourceSections:
    (NSArray<VivaldiATBRuleSourceSection*>*)sections;
- (void)setRegionalSources:(NSArray<VivaldiATBRuleSource*>*)sources;
- (void)setCustomSourceSections:
    (NSArray<VivaldiATBRuleSourceSection*>*)sections;
- (void)setSourcePurposes:(NSArray<VivaldiATBRuleSourcePurposeModel*>*)purposes;
- (void)setDocumentBlockingOverrideDomains:(NSArray<NSString*>*)domains;
- (void)setSameOriginBlockingOverrideDomains:(NSArray<NSString*>*)domains;
- (void)setPartnerAdsEnabled:(BOOL)enabled;
- (void)setRuleSourceRefreshFailed:(BOOL)failed;

@end

NS_ASSUME_NONNULL_END

#endif  // IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_CONSUMER_H_
