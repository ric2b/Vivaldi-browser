// Copyright 2023-2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_H_

#import <Foundation/Foundation.h>

#import "ios/adblocker/vivaldi_atb_blocking_option.h"
#import "ios/adblocker/vivaldi_atb_consumer.h"
#import "ios/adblocker/vivaldi_atb_rule_source.h"
#import "ios/chrome/browser/shared/model/browser/browser.h"

NS_ASSUME_NONNULL_BEGIN

typedef void (^VivaldiATBRuleSourcePreviewCompletion)(
    VivaldiATBRuleSourcePreview* _Nullable preview,
    VivaldiATBRuleSourcePreviewResult result);

// Connects the ad blocker UI to the backend.
@interface VivaldiATBManager : NSObject

@property(nonatomic, weak) id<VivaldiATBConsumer> consumer;

@property(nonatomic, assign, readonly) adblock_filter::RuleService* ruleService;
@property(nonatomic, assign, readonly) adblock_filter::RuleManager* ruleManager;
@property(nonatomic, assign, readonly, getter=isLoaded) BOOL loaded;

// Blocking options - Off comes first, followed by the backend
// categories, including user-defined levels.
@property(nonatomic, copy, readonly)
    NSArray<VivaldiATBBlockingOption*>* blockingOptions;
@property(nonatomic, assign, readonly) BOOL canAddBlockingLevel;
@property(nonatomic, strong, readonly)
    VivaldiATBBlockingOption* globalBlockingOption;
// Domain-specific blocking options, keyed by domain.
@property(nonatomic, copy, readonly)
    NSDictionary<NSString*, VivaldiATBBlockingOption*>* blockingOverrides;
@property(nonatomic, copy, readonly)
    NSArray<NSString*>* documentBlockingOverrideDomains;
@property(nonatomic, copy, readonly)
    NSArray<NSString*>* sameOriginBlockingOverrideDomains;
@property(nonatomic, assign, getter=isPartnerAdsEnabled) BOOL partnerAdsEnabled;
@property(nonatomic, assign, readonly, getter=isApplyingRules)
    BOOL applyingRules;

// Purposes supported for custom sources, in backend order.
@property(nonatomic, copy, readonly)
    NSArray<VivaldiATBRuleSourcePurposeModel*>* ruleSourcePurposes;
// Empty purpose groups are omitted from source sections.
@property(nonatomic, copy, readonly)
    NSArray<VivaldiATBRuleSourceSection*>* additionalRuleSourceSections;
// Sources matching the user's locale appear first.
@property(nonatomic, copy, readonly)
    NSArray<VivaldiATBRuleSource*>* regionalRuleSources;
@property(nonatomic, copy, readonly)
    NSArray<VivaldiATBRuleSourceSection*>* customRuleSourceSections;

- (instancetype)initWithBrowser:(Browser*)browser NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)disconnect;

// Falls back to the global option when the domain has no override.
- (VivaldiATBBlockingOption*)blockingOptionForDomain:(NSString*)domain;
- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option;
// Returns NO for an invalid domain.
- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain;
- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain;
// When editing, `originalDomain` is the domain currently stored by the backend.
- (BOOL)saveBlockingExceptionForDomain:(NSString*)domain
                        originalDomain:(nullable NSString*)originalDomain
                                option:(VivaldiATBBlockingOption*)option
               documentBlockingEnabled:(BOOL)documentBlockingEnabled
             sameOriginBlockingEnabled:(BOOL)sameOriginBlockingEnabled;
- (void)removeBlockingOverrideForDomain:(NSString*)domain;
- (void)removeAllBlockingOverrides;
- (void)setRuleSourceWithID:(uint32_t)sourceID enabled:(BOOL)enabled;
// Returns NO if the source does not exist.
- (BOOL)refreshRuleSourceWithID:(uint32_t)sourceID;
// Adds a disabled source and waits for its backend metadata before previewing.
- (void)previewRuleSourceAtURL:(NSURL*)URL
                      settings:(VivaldiATBRuleSourceSettings*)settings
                    completion:
                        (VivaldiATBRuleSourcePreviewCompletion)completion;
// Imports the source disabled; the level editor enables it when saving.
- (BOOL)addRuleSourceFromPreview:(VivaldiATBRuleSourcePreview*)preview
                         purpose:(VivaldiATBRuleSourcePurposeModel*)purpose;
- (BOOL)replaceCustomRuleSourceWithID:(uint32_t)sourceID
                          fromPreview:(VivaldiATBRuleSourcePreview*)preview
                              purpose:
                                  (VivaldiATBRuleSourcePurposeModel*)purpose;
// Removes staged data for a cancelled import.
- (void)discardRuleSourcePreview:(VivaldiATBRuleSourcePreview*)preview;
- (void)cancelRuleSourcePreview;
- (BOOL)setPurpose:(VivaldiATBRuleSourcePurposeModel*)purpose
    forCustomRuleSourceWithID:(uint32_t)sourceID;
- (BOOL)setSettings:(VivaldiATBRuleSourceSettings*)settings
    forCustomRuleSourceWithID:(uint32_t)sourceID;
// Preset sources cannot be removed.
- (BOOL)removeCustomRuleSourceWithID:(uint32_t)sourceID;
- (BOOL)resetBlockingCategoryPresetsForCategoryID:(NSNumber*)categoryID;
// A nil ID creates a new level draft with all lists and blocking options off.
- (nullable VivaldiATBBlockingLevelConfiguration*)
    blockingLevelConfigurationForCategoryID:(nullable NSNumber*)categoryID;
// Saves the blocking level and its settings.
- (BOOL)saveBlockingLevel:(VivaldiATBBlockingLevelConfiguration*)configuration;
// The globally selected level and presets cannot be deleted.
- (BOOL)deleteBlockingLevelWithCategoryID:(NSNumber*)categoryID;

@end

NS_ASSUME_NONNULL_END

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_MANAGER_H_
