// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_VIEW_DELEGATE_H_
#define IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_VIEW_DELEGATE_H_

#import <Foundation/Foundation.h>

#import "ios/adblocker/vivaldi_atb_blocking_option.h"
#import "ios/adblocker/vivaldi_atb_rule_source.h"

NS_ASSUME_NONNULL_BEGIN

NS_SWIFT_UI_ACTOR
@protocol VivaldiATBSettingsViewDelegate

- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option;
- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain;
- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
- (BOOL)saveBlockingExceptionForDomain:(NSString*)domain
                        originalDomain:(nullable NSString*)originalDomain
                                option:(VivaldiATBBlockingOption*)option
               documentBlockingEnabled:(BOOL)documentBlockingEnabled
             sameOriginBlockingEnabled:(BOOL)sameOriginBlockingEnabled;
- (void)removeBlockingOverrideForDomain:(NSString*)domain;
- (void)removeAllBlockingOverrides;
- (void)setRuleSourceWithID:(uint32_t)sourceID enabled:(BOOL)enabled;
- (void)setPartnerAdsEnabled:(BOOL)enabled;
- (void)previewRuleSourceAtURL:(NSURL*)URL
                      settings:(VivaldiATBRuleSourceSettings*)settings
                    completion:
                        (void (^)(VivaldiATBRuleSourcePreview* _Nullable,
                                  VivaldiATBRuleSourcePreviewResult))completion;
- (BOOL)addRuleSourceFromPreview:(VivaldiATBRuleSourcePreview*)preview
                         purpose:(VivaldiATBRuleSourcePurposeModel*)purpose;
- (BOOL)replaceCustomRuleSourceWithID:(uint32_t)sourceID
                          fromPreview:(VivaldiATBRuleSourcePreview*)preview
                              purpose:
                                  (VivaldiATBRuleSourcePurposeModel*)purpose;
- (void)discardRuleSourcePreview:(VivaldiATBRuleSourcePreview*)preview;
- (void)cancelRuleSourcePreview;
- (BOOL)setPurpose:(VivaldiATBRuleSourcePurposeModel*)purpose
    forCustomRuleSourceWithID:(uint32_t)sourceID;
- (BOOL)setSettings:(VivaldiATBRuleSourceSettings*)settings
    forCustomRuleSourceWithID:(uint32_t)sourceID;
- (void)removeCustomRuleSourceWithID:(uint32_t)sourceID;
- (void)refreshRuleSourceWithID:(uint32_t)sourceID;
- (BOOL)resetBlockingCategoryPresetsForCategoryID:(NSNumber*)categoryID;
- (nullable VivaldiATBBlockingLevelConfiguration*)
    blockingLevelConfigurationForCategoryID:(nullable NSNumber*)categoryID;
- (BOOL)saveBlockingLevel:(VivaldiATBBlockingLevelConfiguration*)configuration;
- (BOOL)deleteBlockingLevelWithCategoryID:(NSNumber*)categoryID;

@end

NS_ASSUME_NONNULL_END

#endif  // IOS_UI_AD_TRACKER_BLOCKER_SETTINGS_VIVALDI_ATB_SETTINGS_VIEW_DELEGATE_H_
