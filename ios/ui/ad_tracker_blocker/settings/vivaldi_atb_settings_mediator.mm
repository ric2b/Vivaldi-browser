// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/ui/ad_tracker_blocker/settings/vivaldi_atb_settings_mediator.h"

#import "ios/adblocker/vivaldi_atb_consumer.h"
#import "ios/adblocker/vivaldi_atb_manager.h"
#import "ios/ui/ad_tracker_blocker/settings/vivaldi_atb_settings_consumer.h"

@interface VivaldiATBSettingsMediator () <VivaldiATBConsumer>
@property(nonatomic, strong) VivaldiATBManager* manager;
@end

@implementation VivaldiATBSettingsMediator

- (instancetype)initWithBrowser:(Browser*)browser {
  if ((self = [super init])) {
    _manager = [[VivaldiATBManager alloc] initWithBrowser:browser];
    _manager.consumer = self;
  }
  return self;
}

- (void)setConsumer:(id<VivaldiATBSettingsConsumer>)consumer {
  _consumer = consumer;
  [self updateConsumer];
}

- (void)disconnect {
  self.manager.consumer = nil;
  [self.manager disconnect];
  self.manager = nil;
  self.consumer = nil;
}

- (void)updateConsumer {
  if (!self.consumer || !self.manager.isLoaded) {
    return;
  }
  [self.consumer setBlockingOptions:self.manager.blockingOptions];
  [self.consumer setCanAddBlockingLevel:self.manager.canAddBlockingLevel];
  [self.consumer setGlobalBlockingOption:self.manager.globalBlockingOption];
  [self.consumer setBlockingOverrides:self.manager.blockingOverrides];
  [self.consumer
      setAdditionalSourceSections:self.manager.additionalRuleSourceSections];
  [self.consumer setRegionalSources:self.manager.regionalRuleSources];
  [self.consumer setCustomSourceSections:self.manager.customRuleSourceSections];
  [self.consumer setSourcePurposes:self.manager.ruleSourcePurposes];
  [self.consumer
      setDocumentBlockingOverrideDomains:self.manager
                                             .documentBlockingOverrideDomains];
  [self.consumer setSameOriginBlockingOverrideDomains:
                     self.manager.sameOriginBlockingOverrideDomains];
  [self.consumer setPartnerAdsEnabled:self.manager.isPartnerAdsEnabled];
}

#pragma mark - VivaldiATBSettingsViewDelegate

- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option {
  [self.manager setGlobalBlockingOption:option];
  [self updateConsumer];
}

- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain {
  const BOOL updated = [self.manager setBlockingOption:option forDomain:domain];
  if (updated) {
    [self updateConsumer];
  }
  return updated;
}

- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  const BOOL updated = [self.manager setDocumentBlockingEnabled:enabled
                                                      forDomain:domain];
  if (updated) {
    [self updateConsumer];
  }
  return updated;
}

- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  const BOOL updated = [self.manager setSameOriginBlockingEnabled:enabled
                                                        forDomain:domain];
  if (updated) {
    [self updateConsumer];
  }
  return updated;
}

- (BOOL)saveBlockingExceptionForDomain:(NSString*)domain
                        originalDomain:(NSString*)originalDomain
                                option:(VivaldiATBBlockingOption*)option
               documentBlockingEnabled:(BOOL)documentBlockingEnabled
             sameOriginBlockingEnabled:(BOOL)sameOriginBlockingEnabled {
  const BOOL saved =
      [self.manager saveBlockingExceptionForDomain:domain
                                    originalDomain:originalDomain
                                            option:option
                           documentBlockingEnabled:documentBlockingEnabled
                         sameOriginBlockingEnabled:sameOriginBlockingEnabled];
  if (saved) {
    [self updateConsumer];
  }
  return saved;
}

- (void)removeBlockingOverrideForDomain:(NSString*)domain {
  [self.manager removeBlockingOverrideForDomain:domain];
  [self updateConsumer];
}

- (void)removeAllBlockingOverrides {
  [self.manager removeAllBlockingOverrides];
  [self updateConsumer];
}

- (void)setRuleSourceWithID:(uint32_t)sourceID enabled:(BOOL)enabled {
  [self.manager setRuleSourceWithID:sourceID enabled:enabled];
  [self updateConsumer];
}

- (void)setPartnerAdsEnabled:(BOOL)enabled {
  self.manager.partnerAdsEnabled = enabled;
  [self updateConsumer];
}

- (void)previewRuleSourceAtURL:(NSURL*)URL
                      settings:(VivaldiATBRuleSourceSettings*)settings
                    completion:(void (^)(VivaldiATBRuleSourcePreview* _Nullable,
                                         VivaldiATBRuleSourcePreviewResult))
                                   completion {
  [self.manager previewRuleSourceAtURL:URL
                              settings:settings
                            completion:completion];
}

- (BOOL)addRuleSourceFromPreview:(VivaldiATBRuleSourcePreview*)preview
                         purpose:(VivaldiATBRuleSourcePurposeModel*)purpose {
  BOOL added = [self.manager addRuleSourceFromPreview:preview purpose:purpose];
  [self updateConsumer];
  return added;
}

- (BOOL)replaceCustomRuleSourceWithID:(uint32_t)sourceID
                          fromPreview:(VivaldiATBRuleSourcePreview*)preview
                              purpose:
                                  (VivaldiATBRuleSourcePurposeModel*)purpose {
  BOOL replaced = [self.manager replaceCustomRuleSourceWithID:sourceID
                                                  fromPreview:preview
                                                      purpose:purpose];
  [self updateConsumer];
  return replaced;
}

- (void)discardRuleSourcePreview:(VivaldiATBRuleSourcePreview*)preview {
  [self.manager discardRuleSourcePreview:preview];
}

- (void)cancelRuleSourcePreview {
  [self.manager cancelRuleSourcePreview];
}

- (BOOL)setPurpose:(VivaldiATBRuleSourcePurposeModel*)purpose
    forCustomRuleSourceWithID:(uint32_t)sourceID {
  BOOL updated = [self.manager setPurpose:purpose
                forCustomRuleSourceWithID:sourceID];
  if (updated) {
    [self updateConsumer];
  }
  return updated;
}

- (BOOL)setSettings:(VivaldiATBRuleSourceSettings*)settings
    forCustomRuleSourceWithID:(uint32_t)sourceID {
  BOOL updated = [self.manager setSettings:settings
                 forCustomRuleSourceWithID:sourceID];
  if (updated) {
    [self updateConsumer];
  }
  return updated;
}

- (void)removeCustomRuleSourceWithID:(uint32_t)sourceID {
  [self.manager removeCustomRuleSourceWithID:sourceID];
  [self updateConsumer];
}

- (void)refreshRuleSourceWithID:(uint32_t)sourceID {
  [self.manager refreshRuleSourceWithID:sourceID];
  [self updateConsumer];
}

- (BOOL)resetBlockingCategoryPresetsForCategoryID:(NSNumber*)categoryID {
  BOOL restored =
      [self.manager resetBlockingCategoryPresetsForCategoryID:categoryID];
  [self updateConsumer];
  return restored;
}

#pragma mark - VivaldiATBConsumer

- (VivaldiATBBlockingLevelConfiguration*)
    blockingLevelConfigurationForCategoryID:(NSNumber*)categoryID {
  return [self.manager blockingLevelConfigurationForCategoryID:categoryID];
}

- (BOOL)saveBlockingLevel:(VivaldiATBBlockingLevelConfiguration*)configuration {
  BOOL saved = [self.manager saveBlockingLevel:configuration];
  [self updateConsumer];
  return saved;
}

- (BOOL)deleteBlockingLevelWithCategoryID:(NSNumber*)categoryID {
  BOOL deleted = [self.manager deleteBlockingLevelWithCategoryID:categoryID];
  [self updateConsumer];
  return deleted;
}

- (void)blockingCategoryNameDidChange:(adblock_filter::BlockingCategory)category
                             wasAdded:(BOOL)wasAdded
                                 name:(NSString*)name {
  [self updateConsumer];
}

- (void)blockingCategoryDescriptionDidChange:
            (adblock_filter::BlockingCategory)category
                                 description:(NSString*)description {
  [self updateConsumer];
}

- (void)ruleServiceStateDidLoad {
  [self updateConsumer];
}

- (void)ruleSourceDidUpdate:(uint32_t)sourceID {
  [self updateConsumer];
}

- (void)ruleSourceDidRemove:(uint32_t)sourceID {
  [self updateConsumer];
}

- (void)ruleSourceRefreshDidFail:(uint32_t)sourceID {
  [self.consumer setRuleSourceRefreshFailed:YES];
}

- (void)globalBlockingCategoryDidChange:(adblock_filter::CategoryGroup)group
                               category:
                                   (adblock_filter::SelectedCategory)category {
  if (group == adblock_filter::CategoryGroup::kAdBlocking) {
    [self updateConsumer];
  }
}

- (void)blockingCategoryOverrideDidChange:(adblock_filter::CategoryGroup)group
                                   domain:(NSString*)domain
                                 category:(std::optional<
                                              adblock_filter::SelectedCategory>)
                                              category {
  if (group == adblock_filter::CategoryGroup::kAdBlocking) {
    [self updateConsumer];
  }
}

- (void)documentBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  [self updateConsumer];
}

- (void)documentBlockingOverrideDidChange:(NSString*)domain
                                     type:(std::optional<
                                              adblock_filter::RuleManager::
                                                  DocumentBlockingOverrideType>)
                                              type {
  [self updateConsumer];
}

- (void)firstPartyBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  [self updateConsumer];
}

- (void)firstPartyBlockingOverrideDidChange:(NSString*)domain
                                 overridden:(BOOL)overridden {
  [self updateConsumer];
}

@end
