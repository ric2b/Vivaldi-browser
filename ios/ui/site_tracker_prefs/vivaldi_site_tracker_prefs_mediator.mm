// Copyright 2024 Vivaldi Technologies. All rights reserved.

#import "ios/ui/site_tracker_prefs/vivaldi_site_tracker_prefs_mediator.h"

#import "base/apple/foundation_util.h"
#import "base/strings/sys_string_conversions.h"
#import "components/ad_blocker/public/core/adblock_rule_manager.h"
#import "components/favicon/ios/web_favicon_driver.h"
#import "components/search_engines/template_url.h"
#import "components/search_engines/template_url_service.h"
#import "ios/adblocker/vivaldi_atb_manager.h"
#import "ios/chrome/browser/page_info/coordinator/page_info_site_security_mediator.h"
#import "ios/chrome/browser/page_info/ui/page_info_site_security_description.h"
#import "ios/chrome/browser/search_engines/model/template_url_service_factory.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/shared/model/web_state_list/web_state_list.h"
#import "ios/chrome/browser/shared/ui/table_view/table_view_utils.h"
#import "ios/chrome/common/ui/colors/semantic_color_names.h"
#import "ios/ui/ad_tracker_blocker/vivaldi_atb_constants.h"
#import "ios/ui/helpers/vivaldi_colors_helper.h"
#import "ios/ui/helpers/vivaldi_global_helpers.h"
#import "ios/ui/helpers/vivaldi_uiview_layout_helper.h"
#import "ios/ui/ntp/vivaldi_speed_dial_constants.h"
#import "ios/ui/site_tracker_prefs/vivaldi_site_tracker_prefs_consumer.h"
#import "ios/web/public/web_state.h"
#import "ios/web/public/web_state_observer_bridge.h"
#import "ui/base/l10n/l10n_util.h"
#import "url/origin.h"
#import "vivaldi/ios/grit/vivaldi_ios_native_strings.h"

namespace {
NSString* const kVivaldiDomain = @"vivaldi.com";

bool IsDomainOrSubdomain(const std::string& host, const std::string& domain) {
  if (host == domain) {
    return true;
  }
  // Build ".<domain>" once to avoid repeated string concatenation
  const std::string dotDomain = "." + domain;
  // If host is strictly longer than dotDomain and ends with dotDomain
  if (host.size() > dotDomain.size() &&
      host.compare(host.size() - dotDomain.size(), dotDomain.size(),
                   dotDomain) == 0) {
    return true;
  }
  return false;
}
}  // namespace

@interface VivaldiSiteTrackerPrefsMediator () <CRWWebStateObserver,
                                               VivaldiATBConsumer> {
  // The WebState this instance is observing. Will be null after
  // -webStateDestroyed: has been called.
  web::WebState* _webState;
  // Bridge to observe the web state from Objective-C.
  std::unique_ptr<web::WebStateObserverBridge> _webStateObserverBridge;
  // Close the sheet when rules finish applying after a change made here.
  BOOL _shouldDismissAfterApplyingRules;
}
@property(nonatomic, assign) Browser* browser;
@property(nonatomic, strong) VivaldiATBManager* adblockManager;

@end

@implementation VivaldiSiteTrackerPrefsMediator {
  PageInfoSiteSecurityDescription* _siteSecurityDescription;
}

- (instancetype)initWithBrowser:(Browser*)browser {
  self = [super init];
  if (self) {
    _browser = browser;
    _adblockManager = [[VivaldiATBManager alloc] initWithBrowser:_browser];
    _adblockManager.consumer = self;

    [self.consumer setActiveWebStateDomain:self.activePageDomain];
    [self setUpWebStateObserver];
    [self updateSiteSecurityDescription];
    [self updateAdsExceptionBannerItem];
  }
  return self;
}

- (void)disconnect {
  [self removeWebStateObserver];

  if (self.adblockManager) {
    self.adblockManager.consumer = nil;
    [self.adblockManager disconnect];
  }
}

- (void)dealloc {
  [self disconnect];
}

#pragma mark - Private Helpers

- (void)setUpWebStateObserver {
  if ([self activeWebState]) {
    _webState = [self activeWebState];
    _webStateObserverBridge =
        std::make_unique<web::WebStateObserverBridge>(self);
    _webState->AddObserver(_webStateObserverBridge.get());
  }
}

- (void)removeWebStateObserver {
  if (_webState && _webStateObserverBridge) {
    _webState->RemoveObserver(_webStateObserverBridge.get());
    _webStateObserverBridge.reset();
  }
  _webState = nullptr;
}

- (void)updateSiteSecurityDescription {
  _siteSecurityDescription = [self updatedSiteSecurityDescription];
  [self.consumer setPageInfoSecurityDescription:_siteSecurityDescription];
}

- (PageInfoSiteSecurityDescription*)updatedSiteSecurityDescription {
  web::WebState* webState =
      self.browser->GetWebStateList()->GetActiveWebState();
  return [PageInfoSiteSecurityMediator configurationForWebState:webState];
}

// Returns the favicon for the page
- (UIImage*)favicon {
  favicon::FaviconDriver* faviconDriver =
      favicon::WebFaviconDriver::FromWebState([self activeWebState]);
  UIImage* fallbackFavicon = [UIImage imageNamed:vNTPSDFallbackFavicon];
  if (faviconDriver && faviconDriver->FaviconIsValid()) {
    gfx::Image favicon = faviconDriver->GetFavicon();
    if (!favicon.IsEmpty()) {
      return favicon.ToUIImage();
    } else {
      return fallbackFavicon;
    }
  } else {
    return fallbackFavicon;
  }
}

- (web::WebState*)activeWebState {
  return self.browser->GetWebStateList()->GetActiveWebState();
}

- (NSString*)activePageDomain {
  return [VivaldiGlobalHelpers hostOfURLString:self.activePageURLString];
}

- (NSString*)activePageURLString {
  return base::SysUTF8ToNSString(self.activeWebState->GetVisibleURL().spec());
}

- (VivaldiATBBlockingOption*)blockingOptionForActivePage {
  return [self.adblockManager blockingOptionForDomain:self.activePageDomain];
}

- (VivaldiATBBlockingOption*)defaultBlockingOption {
  return self.adblockManager.globalBlockingOption;
}

- (BOOL)isRulesApplying {
  if (!self.adblockManager)
    return NO;
  return self.adblockManager.isApplyingRules;
}

- (BOOL)adsExceptionsEnabled {
  if (!self.adblockManager)
    return NO;
  if (self.blockingOptionForActivePage.mode ==
      VivaldiATBBlockingOptionModeOff) {
    return NO;
  }
  GURL visibleURL = self.activeWebState->GetVisibleURL();
  // If visited page is a vivaldi.com page then do not show the exception
  // block.
  std::string host = visibleURL.GetHost();
  const std::string vivaldiDomain = base::SysNSStringToUTF8(kVivaldiDomain);
  if (IsDomainOrSubdomain(host, vivaldiDomain)) {
    return NO;
  }
  return self.adblockManager.ruleService->IsPartnerListAllowedDocument(
      visibleURL);
}

- (NSString*)adsExceptionsMessage {
  TemplateURLService* templateURLService =
      ios::TemplateURLServiceFactory::GetForProfile(_browser->GetProfile());
  if (!templateURLService) {
    return l10n_util::GetNSString(
        IDS_IOS_VIVALDI_AD_AND_TRACKER_BLOCKER_AD_EXCEPTIONS_EXPANDED_DESCRIPTION_GENERIC);
  }
  GURL visibleURL = self.activeWebState->GetVisibleURL();
  std::string host = visibleURL.GetHost();
  TemplateURL* templateURL =
      templateURLService->GetTemplateURLForHost(visibleURL.GetHost());
  if (!templateURL) {
    return l10n_util::GetNSString(
        IDS_IOS_VIVALDI_AD_AND_TRACKER_BLOCKER_AD_EXCEPTIONS_EXPANDED_DESCRIPTION_GENERIC);
  }
  return l10n_util::GetNSStringF(
      IDS_IOS_VIVALDI_AD_AND_TRACKER_BLOCKER_AD_EXCEPTIONS_EXPANDED_DESCRIPTION,
      templateURL->short_name());
}

- (void)updateAdsExceptionBannerItem {
  if ([self adsExceptionsEnabled] && [[self adsExceptionsMessage] length] > 0) {
    [self.consumer setAdsExceptionEnabled:YES
                                  message:[self adsExceptionsMessage]];
  } else {
    [self.consumer setAdsExceptionEnabled:NO message:nil];
  }
}

- (void)updateConsumer {
  [self.consumer setBlockingOptions:self.adblockManager.blockingOptions];
  [self.consumer setGlobalBlockingOption:[self defaultBlockingOption]];
  [self.consumer setBlockingOptionForDomain:self.blockingOptionForActivePage];
  [self updateBlockingOptionControls];
  [self.consumer setRulesGroupApplying:[self isRulesApplying]];
  [self.consumer setActiveWebStateFavicon:[self favicon]];
  [self updateSiteSecurityDescription];
  [self updateAdsExceptionBannerItem];
}

- (void)updateBlockingOptionControls {
  using RuleManager = adblock_filter::RuleManager;
  RuleManager* ruleManager = self.adblockManager.ruleManager;
  web::WebState* webState = [self activeWebState];
  NSNumber* categoryID = self.blockingOptionForActivePage.categoryID;
  if (!ruleManager || !webState || !categoryID) {
    [self.consumer setDocumentBlockingAvailable:NO enabled:NO editable:NO];
    [self.consumer setSameOriginBlockingAvailable:NO enabled:NO];
    return;
  }

  const auto category =
      static_cast<adblock_filter::BlockingCategory>(categoryID.integerValue);
  const url::Origin origin = url::Origin::Create(webState->GetVisibleURL());

  const BOOL documentAvailable =
      ruleManager->GetDocumentBlockingCategories().Has(category);
  const auto documentOverride =
      ruleManager->GetDocumentBlockingOverrideForOrigin(origin);
  const BOOL documentEnabled =
      documentAvailable && !documentOverride.has_value();
  // The backend expires temporary exceptions; it cannot remove them manually.
  const BOOL documentEditable =
      documentOverride != RuleManager::DocumentBlockingOverrideType::kTemporary;
  [self.consumer setDocumentBlockingAvailable:documentAvailable
                                      enabled:documentEnabled
                                     editable:documentEditable];

  const BOOL sameOriginAvailable =
      ruleManager->GetFirstPartyBlockingCategories().Has(category);
  const BOOL hasSameOriginException =
      ruleManager->GetFirstPartyBlockingOverrideForOrigin(origin);
  const BOOL sameOriginEnabled = sameOriginAvailable && !hasSameOriginException;
  [self.consumer setSameOriginBlockingAvailable:sameOriginAvailable
                                        enabled:sameOriginEnabled];
}

#pragma mark - Properties

- (void)setConsumer:(id<VivaldiSiteTrackerPrefsConsumer>)consumer {
  _consumer = consumer;

  // Header
  [self.consumer setActiveWebStateDomain:self.activePageDomain];
  [self.consumer setActiveWebStateFavicon:[self favicon]];

  // Tracker Blocking
  [self.consumer setBlockingOptions:self.adblockManager.blockingOptions];
  [self.consumer setBlockingOptionForDomain:self.blockingOptionForActivePage];
  [self.consumer setGlobalBlockingOption:[self defaultBlockingOption]];
  [self updateBlockingOptionControls];
  [self.consumer setRulesGroupApplying:[self isRulesApplying]];
  [self updateAdsExceptionBannerItem];

  // Site info
  [self.consumer setPageInfoSecurityDescription:_siteSecurityDescription];
}

#pragma mark : - VivaldiATBConsumer

- (void)ruleServiceStateDidLoad {
  [self updateConsumer];
}

- (void)rulesListDidStartApplying {
  [self.consumer setRulesGroupApplying:YES];
}

- (void)rulesListDidEndApplying {
  [self.consumer setRulesGroupApplying:NO];
  if (_shouldDismissAfterApplyingRules) {
    _shouldDismissAfterApplyingRules = NO;
    [self.presentationDelegate viewControllerWantsDismissal];
  }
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
  if (group != adblock_filter::CategoryGroup::kAdBlocking ||
      (domain && ![domain isEqualToString:self.activePageDomain])) {
    return;
  }
  [self updateConsumer];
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

- (void)documentBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  [self updateBlockingOptionControls];
}

- (void)documentBlockingOverrideDidChange:(NSString*)domain
                                     type:(std::optional<
                                              adblock_filter::RuleManager::
                                                  DocumentBlockingOverrideType>)
                                              type {
  [self updateBlockingOptionControls];
}

- (void)firstPartyBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  [self updateBlockingOptionControls];
}

- (void)firstPartyBlockingOverrideDidChange:(NSString*)domain
                                 overridden:(BOOL)overridden {
  [self updateBlockingOptionControls];
}

#pragma mark - VivaldiSiteTrackerPrefsViewDelegate
- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain {
  const BOOL updated = [self.adblockManager setBlockingOption:option
                                                    forDomain:domain];
  if (updated && self.adblockManager.isApplyingRules) {
    _shouldDismissAfterApplyingRules = YES;
  }
  return updated;
}

- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  const BOOL updated = [self.adblockManager setDocumentBlockingEnabled:enabled
                                                             forDomain:domain];
  if (updated && self.adblockManager.isApplyingRules) {
    _shouldDismissAfterApplyingRules = YES;
  }
  [self updateBlockingOptionControls];
  return updated;
}

- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  const BOOL updated =
      [self.adblockManager setSameOriginBlockingEnabled:enabled
                                              forDomain:domain];
  if (updated && self.adblockManager.isApplyingRules) {
    _shouldDismissAfterApplyingRules = YES;
  }
  [self updateBlockingOptionControls];
  return updated;
}

#pragma mark - CRWWebStateObserver
- (void)webState:(web::WebState*)webState
    didUpdateFaviconURLCandidates:
        (const std::vector<web::FaviconURL>&)candidates {
  DCHECK_EQ(_webState, webState);
  if (_webState) {
    [self.consumer setActiveWebStateFavicon:[self favicon]];
  }
}

- (void)webStateDestroyed:(web::WebState*)webState {
  if (_webState == webState) {
    [self removeWebStateObserver];
  }
}

@end
