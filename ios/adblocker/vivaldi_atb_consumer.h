// Copyright 2022 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_CONSUMER_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_CONSUMER_H_

#import <Foundation/Foundation.h>

#import "components/ad_blocker/public/core/adblock_rule_manager.h"
#import "components/ad_blocker/public/ios/adblock_rule_service.h"

/// Receives ad blocker backend changes needed by the UI. All callbacks are
/// optional, so each screen can implement only the ones it uses.
@protocol VivaldiATBConsumer <NSObject>

#pragma mark - Ad blocker backend observer methods

@optional
- (void)ruleServiceStateDidLoad;
- (void)rulesListDidStartApplying;
- (void)rulesListDidEndApplying;
- (void)
    rulesDidOrganizeForCategory:(adblock_filter::BlockingCategory)category
                         result:
                             (adblock_filter::RuleService::RulesOrganizerResult)
                                 result;
- (void)ruleSourceDidUpdate:(uint32_t)sourceID;
- (void)ruleSourceDidRemove:(uint32_t)sourceID;
- (void)ruleSourceRefreshDidFail:(uint32_t)sourceID;
- (void)blockingCategoryNameDidChange:(adblock_filter::BlockingCategory)category
                             wasAdded:(BOOL)wasAdded
                                 name:(NSString*)name;
- (void)blockingCategoryDescriptionDidChange:
            (adblock_filter::BlockingCategory)category
                                 description:(NSString*)description;
- (void)globalBlockingCategoryDidChange:(adblock_filter::CategoryGroup)group
                               category:
                                   (adblock_filter::SelectedCategory)category;
- (void)blockingCategoryOverrideDidChange:(adblock_filter::CategoryGroup)group
                                   domain:(NSString*)domain
                                 category:(std::optional<
                                              adblock_filter::SelectedCategory>)
                                              category;
- (void)documentBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories;
- (void)documentBlockingOverrideDidChange:(NSString*)domain
                                     type:(std::optional<
                                              adblock_filter::RuleManager::
                                                  DocumentBlockingOverrideType>)
                                              type;
- (void)firstPartyBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories;
- (void)firstPartyBlockingOverrideDidChange:(NSString*)domain
                                 overridden:(BOOL)overridden;

@end

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_CONSUMER_H_
