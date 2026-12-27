// Copyright 2023-2026 Vivaldi Technologies. All rights reserved.

#import "ios/adblocker/vivaldi_atb_manager.h"

#include <limits>
#include <optional>
#include <set>
#include <variant>

#import "base/apple/foundation_util.h"
#import "base/check.h"
#import "base/i18n/case_conversion.h"
#import "base/strings/string_util.h"
#import "base/strings/sys_string_conversions.h"
#import "base/strings/utf_string_conversions.h"
#import "components/ad_blocker/core/types.h"
#import "components/ad_blocker/core/utils.h"
#import "components/ad_blocker/public/core/adblock_rule_manager.h"
#import "ios/adblocker/vivaldi_atb_local_rule_source_file_manager.h"
#import "ios/adblocker/vivaldi_atb_manager_bridge.h"
#import "ios/chrome/browser/ad_blocker/adblock_rule_service_factory.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/grit/ios_strings.h"
#import "net/base/url_util.h"
#import "ui/base/l10n/l10n_util.h"
#import "url/origin.h"
#import "vivaldi/ios/grit/vivaldi_ios_native_strings.h"

namespace {
constexpr adblock_filter::CategoryGroup kAdBlockingGroup =
    adblock_filter::CategoryGroup::kAdBlocking;

// Off has no category. Use the default preset for source settings while
// blocking is off.
adblock_filter::BlockingCategory GetGlobalOrDefaultBlockingCategory(
    adblock_filter::RuleManager* rule_manager) {
  const auto category =
      rule_manager->GetGlobalBlockingCategories()[kAdBlockingGroup]
          .blocking_category;
  if (category) {
    return *category;
  }
  return static_cast<adblock_filter::BlockingCategory>(
      VivaldiATBBlockingOption.defaultBlockingCategoryID.integerValue);
}

const adblock_filter::RuleManager::BlockingCategoryDetails* FindBlockingLevel(
    adblock_filter::RuleManager* rule_manager,
    adblock_filter::BlockingCategory category) {
  for (const auto& level :
       rule_manager->GetBlockingCategoriesDetails(kAdBlockingGroup)) {
    if (level.blocking_category == category) {
      return &level;
    }
  }
  return nullptr;
}

VivaldiATBBlockingOption* CreateBlockingOption(
    const adblock_filter::RuleManager::BlockingCategoryDetails& level) {
  return [[VivaldiATBBlockingOption alloc]
         initWithMode:VivaldiATBBlockingOptionModeCategory
           categoryID:@(static_cast<NSInteger>(level.blocking_category))
                title:base::SysUTF8ToNSString(level.name)
             subtitle:base::SysUTF8ToNSString(level.description)
      defaultCategory:level.is_default];
}

bool IsValidBlockingLevelName(
    adblock_filter::RuleManager* rule_manager,
    std::optional<adblock_filter::BlockingCategory> category,
    const std::u16string& name) {
  if (name.empty()) {
    return false;
  }

  const auto folded_name = base::i18n::FoldCase(name);
  for (const auto& level :
       rule_manager->GetBlockingCategoriesDetails(kAdBlockingGroup)) {
    if (level.blocking_category != category &&
        base::i18n::FoldCase(base::UTF8ToUTF16(level.name)) == folded_name) {
      return false;
    }
  }
  return true;
}

adblock_filter::RuleSource::CategoryWiseToggler* GetBlockingLevelSourceToggler(
    adblock_filter::RuleManager* rule_manager,
    uint32_t source_id) {
  auto* source = rule_manager->GetRuleSource(source_id);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup) {
    return nullptr;
  }

  // Partner lists use a group toggler and cannot be changed for one level.
  auto trait = source->GetTogglerTrait();
  auto* toggler =
      std::get_if<adblock_filter::RuleSource::CategoryWiseToggler*>(&trait);
  return toggler ? *toggler : nullptr;
}

std::optional<std::set<uint32_t>> ValidateBlockingLevelSources(
    adblock_filter::RuleManager* rule_manager,
    NSArray<NSNumber*>* selected_source_ids) {
  std::set<uint32_t> source_ids;
  for (NSNumber* source_id_number in selected_source_ids) {
    if (source_id_number.longLongValue < 0 ||
        source_id_number.unsignedLongLongValue >
            std::numeric_limits<uint32_t>::max()) {
      return std::nullopt;
    }
    const uint32_t source_id = source_id_number.unsignedIntValue;
    if (!GetBlockingLevelSourceToggler(rule_manager, source_id)) {
      return std::nullopt;
    }
    source_ids.insert(source_id);
  }
  return source_ids;
}

void SetBlockingLevelSources(adblock_filter::RuleManager* rule_manager,
                             adblock_filter::BlockingCategory category,
                             const std::set<uint32_t>& enabled_source_ids) {
  for (const auto& [source_id, source] : rule_manager->GetRuleSources()) {
    auto* toggler = GetBlockingLevelSourceToggler(rule_manager, source_id);
    if (!toggler) {
      continue;
    }
    if (enabled_source_ids.contains(source_id)) {
      toggler->EnableForCategory(category);
    } else {
      toggler->DisableForCategory(category);
    }
  }
}

constexpr base::FilePath::StringViewType kLocalSourcesFolder =
    FILE_PATH_LITERAL("LocalSources");

std::optional<std::string> DomainWithoutTrailingDot(NSString* domain) {
  if (!domain.length) {
    return std::nullopt;
  }

  std::string value;
  base::TrimWhitespaceASCII(base::SysNSStringToUTF8(domain),
                            base::TrimPositions::TRIM_ALL, &value);
  if (value.ends_with('.')) {
    value.pop_back();
  }
  if (value.empty()) {
    return std::nullopt;
  }
  return value;
}

std::optional<std::string> CanonicalDomain(NSString* domain) {
  const auto value = DomainWithoutTrailingDot(domain);
  if (!value) {
    return std::nullopt;
  }
  url::CanonHostInfo host_info;
  std::string canonical = net::CanonicalizeHost(*value, &host_info);
  if (!net::IsCanonicalizedHostCompliant(canonical)) {
    return std::nullopt;
  }
  return canonical;
}

void RemoveBlockingOverrides(adblock_filter::RuleManager* ruleManager,
                             std::string_view domain) {
  ruleManager->SetBlockingCategoryOverride(domain, kAdBlockingGroup,
                                           std::nullopt);
  ruleManager->SetDocumentBlockingOverride(domain, std::nullopt);
  ruleManager->SetFirstPartyBlockingOverride(domain, false);
}

adblock_filter::RuleSourceSettings RuleSourceSettingsFromModel(
    VivaldiATBRuleSourceSettings* settings) {
  return {
      .allow_abp_snippets = settings.allowABPSnippets,
      .naked_hostname_is_pure_host = settings.nakedHostnameIsPureHost,
      .use_whole_document_allow = settings.useWholeDocumentAllow,
      .pure_host_is_document_block = settings.pureHostIsDocumentBlock,
  };
}

VivaldiATBRuleSourceSettings* CreateRuleSourceSettingsModel(
    const adblock_filter::RuleSourceSettings& settings) {
  return [[VivaldiATBRuleSourceSettings alloc]
      initWithAllowABPSnippets:settings.allow_abp_snippets
       nakedHostnameIsPureHost:settings.naked_hostname_is_pure_host
         useWholeDocumentAllow:settings.use_whole_document_allow
       pureHostIsDocumentBlock:settings.pure_host_is_document_block];
}

VivaldiATBRuleSourcePreview* CreateRuleSourcePreview(
    uint32_t previewSourceID,
    const adblock_filter::RuleSource& source,
    NSString* fallbackTitle,
    NSString* sourceLocation,
    NSURL* sourceURL,
    NSURL* managedFileURL,
    VivaldiATBRuleSourceSettings* settings) {
  const auto& metadata = source.GetParsedMetadata();
  if (!metadata) {
    return nil;
  }

  NSString* title = base::SysUTF8ToNSString(source.GetTitle());
  NSString* printableLocation =
      base::SysUTF8ToNSString(source.GetPrintableSourceLocation());
  if ([title isEqualToString:printableLocation]) {
    title = fallbackTitle;
  }
  NSURL* homepageURL =
      metadata->homepage ? [NSURL URLWithString:base::SysUTF8ToNSString(
                                                    metadata->homepage->spec())]
                         : nil;
  NSURL* licenseURL = metadata->license
                          ? [NSURL URLWithString:base::SysUTF8ToNSString(
                                                     metadata->license->spec())]
                          : nil;
  VivaldiATBRuleSourcePreviewParams* params =
      [[VivaldiATBRuleSourcePreviewParams alloc]
          initWithPreviewSourceID:previewSourceID
                            title:title
                   sourceLocation:sourceLocation
                         settings:settings];
  params.validRules = metadata->valid_rules;
  params.invalidRules = metadata->invalid_rules;
  params.unsupportedRules = metadata->unsupported_rules;
  params.homepageURL = homepageURL;
  params.expiresInHours =
      metadata->expires ? @(metadata->expires->InHours()) : nil;
  params.licenseURL = licenseURL;
  params.version = metadata->version ? @(*metadata->version) : nil;
  params.sourceURL = sourceURL;
  params.managedFileURL = managedFileURL;
  return [[VivaldiATBRuleSourcePreview alloc] initWithParams:params];
}

bool IsSupportedCustomRuleSourcePurpose(
    VivaldiATBRuleSourcePurposeModel* purpose) {
  if (!purpose) {
    return false;
  }
  const NSInteger identifier = purpose.identifier;
  return identifier >= VivaldiATBRuleSourcePurposePrivacy &&
         identifier <= VivaldiATBRuleSourcePurposeOther &&
         identifier != VivaldiATBRuleSourcePurposePartners;
}

adblock_filter::RuleSource* GetPreviewedRuleSource(
    adblock_filter::RuleManager* ruleManager,
    VivaldiATBRuleSourcePreview* preview,
    VivaldiATBRuleSourcePurposeModel* purpose) {
  if (!IsSupportedCustomRuleSourcePurpose(purpose)) {
    return nullptr;
  }

  adblock_filter::RuleSource* source =
      ruleManager->GetRuleSource(preview.previewSourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup ||
      source->GetPresetDetails() ||
      !source->GetEnabledForCategories().empty()) {
    return nullptr;
  }

  const auto readResult = source->GetReadResult();
  if (!readResult ||
      *readResult != adblock_filter::RuleSource::ReadResult::kSuccess ||
      !source->GetParsedMetadata()) {
    return nullptr;
  }
  return source;
}

VivaldiATBRuleSourcePurposeModel* CreatePurposeModel(
    VivaldiATBRuleSourcePurpose purpose,
    const adblock_filter::RuleSource::PurposeArray<std::string>& purposeNames) {
  const auto rawPurpose =
      static_cast<adblock_filter::RuleSource::Purpose>(purpose);
  return [[VivaldiATBRuleSourcePurposeModel alloc]
      initWithIdentifier:purpose
                   title:base::SysUTF8ToNSString(purposeNames[rawPurpose])];
}

NSComparisonResult CompareRuleSources(VivaldiATBRuleSource* first,
                                      VivaldiATBRuleSource* second) {
  if (first.sortOrder < second.sortOrder) {
    return NSOrderedAscending;
  }
  if (first.sortOrder > second.sortOrder) {
    return NSOrderedDescending;
  }
  NSComparisonResult titleOrder =
      [first.title localizedCaseInsensitiveCompare:second.title];
  if (titleOrder != NSOrderedSame) {
    return titleOrder;
  }
  if (first.sourceID < second.sourceID) {
    return NSOrderedAscending;
  }
  return first.sourceID == second.sourceID ? NSOrderedSame
                                           : NSOrderedDescending;
}

// Keep regional source ordering aligned with the desktop implementation in
// vivapp/src/components/settings/privacy/ContentBlockerSources.jsx.
NSComparisonResult CompareRegionalRuleSources(VivaldiATBRuleSource* first,
                                              VivaldiATBRuleSource* second) {
  NSString* firstDescription = first.sourceDescription.length > 0
                                   ? first.sourceDescription
                                   : first.title;
  NSString* secondDescription = second.sourceDescription.length > 0
                                    ? second.sourceDescription
                                    : second.title;
  NSComparisonResult descriptionOrder =
      [firstDescription localizedCompare:secondDescription];
  if (descriptionOrder != NSOrderedSame) {
    return descriptionOrder;
  }

  NSComparisonResult titleOrder = [first.title localizedCompare:second.title];
  if (titleOrder != NSOrderedSame) {
    return titleOrder;
  }

  if (first.sourceID < second.sourceID) {
    return NSOrderedAscending;
  }
  return first.sourceID == second.sourceID ? NSOrderedSame
                                           : NSOrderedDescending;
}

void SortRuleSources(NSMutableArray<VivaldiATBRuleSource*>* sources) {
  [sources sortUsingComparator:^NSComparisonResult(
               VivaldiATBRuleSource* first, VivaldiATBRuleSource* second) {
    return CompareRuleSources(first, second);
  }];
}

VivaldiATBRuleSourceDownloadResult DownloadResultForSource(
    const adblock_filter::RuleSource& source) {
  const auto result = source.GetDownloadResult();
  if (!result) {
    return VivaldiATBRuleSourceDownloadResultUnknown;
  }
  switch (*result) {
    case adblock_filter::RuleSource::DownloadResult::kSuccess:
      return VivaldiATBRuleSourceDownloadResultSuccess;
    case adblock_filter::RuleSource::DownloadResult::kDownloadFailed:
      return VivaldiATBRuleSourceDownloadResultDownloadFailed;
    case adblock_filter::RuleSource::DownloadResult::kReplaceFailed:
      return VivaldiATBRuleSourceDownloadResultReplaceFailed;
  }
  return VivaldiATBRuleSourceDownloadResultUnknown;
}

VivaldiATBRuleSourceReadResult ReadResultForSource(
    const adblock_filter::RuleSource& source) {
  const auto result = source.GetReadResult();
  if (!result) {
    return VivaldiATBRuleSourceReadResultUnknown;
  }
  switch (*result) {
    case adblock_filter::RuleSource::ReadResult::kSuccess:
      return VivaldiATBRuleSourceReadResultSuccess;
    case adblock_filter::RuleSource::ReadResult::kFileNotFound:
      return VivaldiATBRuleSourceReadResultFileNotFound;
    case adblock_filter::RuleSource::ReadResult::kFileReadError:
      return VivaldiATBRuleSourceReadResultFileReadError;
    case adblock_filter::RuleSource::ReadResult::kFileUnsupported:
      return VivaldiATBRuleSourceReadResultFileUnsupported;
    case adblock_filter::RuleSource::ReadResult::kFailedSavingParsedRules:
      return VivaldiATBRuleSourceReadResultFailedSavingParsedRules;
    case adblock_filter::RuleSource::ReadResult::kFileTooBig:
      return VivaldiATBRuleSourceReadResultFileTooBig;
  }
  return VivaldiATBRuleSourceReadResultUnknown;
}

VivaldiATBRuleSource* CreateRuleSourceModel(
    NSMutableDictionary<NSString*, NSString*>* previewSourceTitles,
    uint32_t sourceID,
    const adblock_filter::RuleSource& source,
    const adblock_filter::RuleSource::PurposeArray<std::string>& purposeNames,
    adblock_filter::BlockingCategory category) {
  const auto purposeType = static_cast<VivaldiATBRuleSourcePurpose>(
      static_cast<NSInteger>(source.GetPurpose()));
  const adblock_filter::RuleSource::PresetDetails* presetDetails =
      source.GetPresetDetails();
  NSString* sourceDescription = nil;
  NSNumber* matchesCurrentLocale = nil;
  NSDate* lastUpdated = nil;
  NSString* sourceLocation =
      base::SysUTF8ToNSString(source.GetPrintableSourceLocation());
  NSString* title = base::SysUTF8ToNSString(source.GetTitle());
  if ([title isEqualToString:sourceLocation]) {
    NSString* previewTitle = previewSourceTitles[sourceLocation];
    if (previewTitle) {
      title = previewTitle;
    } else if (const base::FilePath* localPath =
                   std::get_if<base::FilePath>(&source.GetLocation())) {
      title = base::apple::FilePathToNSURL(*localPath).lastPathComponent;
    }
  } else {
    [previewSourceTitles removeObjectForKey:sourceLocation];
  }
  NSString* listOrigin = sourceLocation;
  NSURL* mirroredFromURL = nil;
  NSURL* homepageURL = nil;
  NSMutableArray<NSString*>* countryCodes = [NSMutableArray array];
  NSMutableArray<NSString*>* languageCodes = [NSMutableArray array];
  NSInteger sortOrder = std::numeric_limits<NSInteger>::max();

  if (presetDetails) {
    if (const auto description = presetDetails->GetDescription()) {
      sourceDescription = base::SysUTF8ToNSString(*description);
    }
    if (const auto matches = presetDetails->GetMatchesCurrentLocale()) {
      matchesCurrentLocale = @(*matches);
    }
    for (const auto country : presetDetails->GetCountries()) {
      [countryCodes
          addObject:base::SysUTF8ToNSString(
                        adblock_filter::RuleSource::kCountryToCountryCode.at(
                            country))];
    }
    for (const auto language : presetDetails->GetLanguages()) {
      [languageCodes
          addObject:base::SysUTF8ToNSString(
                        adblock_filter::RuleSource::kLanguageToLanguageCode.at(
                            language))];
    }
    sortOrder = presetDetails->GetIndex();
  }
  if (const auto lastUpdateTime = source.GetLastUpdateTime()) {
    lastUpdated = lastUpdateTime->ToNSDate();
  }
  if (const auto& metadata = source.GetParsedMetadata()) {
    if (metadata->mirrored_from) {
      listOrigin = base::SysUTF8ToNSString(metadata->mirrored_from->spec());
      mirroredFromURL = [NSURL URLWithString:listOrigin];
    }
    if (metadata->homepage) {
      homepageURL = [NSURL
          URLWithString:base::SysUTF8ToNSString(metadata->homepage->spec())];
    }
  }

  const BOOL regional = countryCodes.count > 0 || languageCodes.count > 0;
  VivaldiATBRuleSourceListType listType = VivaldiATBRuleSourceListTypeCustom;
  if (presetDetails) {
    listType = regional ? VivaldiATBRuleSourceListTypeRegional
                        : VivaldiATBRuleSourceListTypeAdditionalBlockingOption;
  }
  VivaldiATBRuleSourceParams* params = [[VivaldiATBRuleSourceParams alloc]
      initWithSourceID:sourceID
          purposeModel:CreatePurposeModel(purposeType, purposeNames)
              listType:listType
                 title:title
        sourceLocation:sourceLocation
              settings:CreateRuleSourceSettingsModel(source.GetSettings())];
  params.listOrigin = listOrigin;
  params.mirroredFromURL = mirroredFromURL;
  params.homepageURL = homepageURL;
  params.sourceDescription = sourceDescription;
  params.matchesCurrentLocale = matchesCurrentLocale;
  params.regional = regional;
  params.countryCodes = countryCodes;
  params.languageCodes = languageCodes;
  params.lastUpdated = lastUpdated;
  params.enabled = source.GetEnabledForCategories().Has(category);
  params.preset = presetDetails != nullptr;
  params.fetching = source.IsFetching();
  params.errorLevel =
      static_cast<VivaldiATBRuleSourceErrorLevel>(source.GetErrorLevel());
  params.downloadResult = DownloadResultForSource(source);
  params.readResult = ReadResultForSource(source);
  params.sortOrder = sortOrder;
  return [[VivaldiATBRuleSource alloc] initWithParams:params];
}

NSArray<VivaldiATBRuleSource*>* RuleSourcesForListType(
    NSMutableDictionary<NSString*, NSString*>* previewSourceTitles,
    adblock_filter::RuleManager* ruleManager,
    std::optional<uint32_t> hiddenSourceID,
    VivaldiATBRuleSourceListType listType) {
  if (!ruleManager) {
    return @[];
  }

  NSMutableArray<VivaldiATBRuleSource*>* result = [NSMutableArray array];
  const auto purposeNames = adblock_filter::RuleSource::GetPurposeName();
  const auto category = GetGlobalOrDefaultBlockingCategory(ruleManager);
  for (const auto& [sourceID, source] : ruleManager->GetRuleSources()) {
    if (source.GetCategoryGroup() != kAdBlockingGroup ||
        hiddenSourceID == sourceID) {
      continue;
    }

    VivaldiATBRuleSource* model = CreateRuleSourceModel(
        previewSourceTitles, sourceID, source, purposeNames, category);
    if (model.listType == listType) {
      [result addObject:model];
    }
  }
  return [result copy];
}

NSArray<VivaldiATBRuleSourceSection*>* SectionsForListType(
    NSMutableDictionary<NSString*, NSString*>* previewSourceTitles,
    adblock_filter::RuleManager* ruleManager,
    std::optional<uint32_t> hiddenSourceID,
    VivaldiATBRuleSourceListType listType) {
  NSMutableDictionary<NSNumber*, NSMutableArray<VivaldiATBRuleSource*>*>*
      sourcesByPurpose = [NSMutableDictionary dictionary];
  for (VivaldiATBRuleSource* source in RuleSourcesForListType(
           previewSourceTitles, ruleManager, hiddenSourceID, listType)) {
    NSNumber* purposeKey = @(source.purposeModel.identifier);
    NSMutableArray<VivaldiATBRuleSource*>* sources =
        sourcesByPurpose[purposeKey];
    if (!sources) {
      sources = [NSMutableArray array];
      sourcesByPurpose[purposeKey] = sources;
    }
    [sources addObject:source];
  }

  NSMutableArray<VivaldiATBRuleSourceSection*>* sections =
      [NSMutableArray array];
  for (NSInteger rawPurpose = VivaldiATBRuleSourcePurposePrivacy;
       rawPurpose <= VivaldiATBRuleSourcePurposeOther; ++rawPurpose) {
    const auto purpose = static_cast<VivaldiATBRuleSourcePurpose>(rawPurpose);
    NSMutableArray<VivaldiATBRuleSource*>* sources =
        sourcesByPurpose[@(purpose)];
    if (!sources.count) {
      continue;
    }

    SortRuleSources(sources);
    [sections
        addObject:[[VivaldiATBRuleSourceSection alloc]
                      initWithPurposeModel:sources.firstObject.purposeModel
                                   sources:sources]];
  }
  return [sections copy];
}
}  // namespace

@interface VivaldiATBManager () <VivaldiATBConsumer> {
  std::unique_ptr<vivaldi_adblocker::VivaldiATBManagerBridge> _bridge;
  NSUInteger _previewGeneration;
  std::optional<uint32_t> _previewSourceID;
  VivaldiATBRuleSourcePreviewCompletion _previewCompletion;
  NSURL* _previewOriginalURL;
  NSURL* _previewManagedFileURL;
  NSString* _previewFallbackTitle;
  VivaldiATBRuleSourceSettings* _previewSettings;
  BOOL _deletingPreviewSource;
  NSMutableDictionary<NSString*, NSString*>* _previewSourceTitles;
  VivaldiATBLocalRuleSourceFileManager* _localRuleSourceFileManager;
}

@property(nonatomic, assign) ProfileIOS* profile;
@property(nonatomic, assign, readwrite)
    adblock_filter::RuleService* ruleService;
@property(nonatomic, assign, readwrite)
    adblock_filter::RuleManager* ruleManager;
@property(nonatomic, assign, readwrite, getter=isLoaded) BOOL loaded;

- (void)deleteLocalRuleSourceAtURL:(NSURL*)sourceURL;
- (void)startRuleSourcePreviewForURL:(NSURL*)originalURL
                      managedFileURL:(nullable NSURL*)managedFileURL
                            settings:(VivaldiATBRuleSourceSettings*)settings
                          generation:(NSUInteger)generation
                          completion:
                              (VivaldiATBRuleSourcePreviewCompletion)completion;
- (void)handleRuleSourcePreviewUpdateWithID:(uint32_t)sourceID
                                 generation:(NSUInteger)generation;
- (void)deletePendingRuleSourcePreview;
- (void)clearRuleSourcePreviewState;

@end

@implementation VivaldiATBManager

@synthesize consumer = _consumer;
@synthesize profile = _profile;
@synthesize ruleService = _ruleService;
@synthesize ruleManager = _ruleManager;
@synthesize loaded = _loaded;

#pragma mark - Initialization

- (instancetype)initWithBrowser:(Browser*)browser {
  DCHECK(browser);
  if ((self = [super init])) {
    _profile = browser->GetProfile();
    _previewSourceTitles = [[NSMutableDictionary alloc] init];
    const base::FilePath localSourcesDirectory =
        _profile->GetStatePath()
            .Append(adblock_filter::GetAdBlockerFolderName())
            .Append(kLocalSourcesFolder);
    _localRuleSourceFileManager = [[VivaldiATBLocalRuleSourceFileManager alloc]
        initWithLocalSourcesDirectoryURL:base::apple::FilePathToNSURL(
                                             localSourcesDirectory)];
    _ruleService = adblock_filter::RuleServiceFactory::GetForProfile(_profile);
    DCHECK(_ruleService);
    _bridge = std::make_unique<vivaldi_adblocker::VivaldiATBManagerBridge>(
        self, _ruleService);
    if (_ruleService->IsLoaded()) {
      _ruleManager = _ruleService->GetRuleManager();
      _loaded = _ruleManager != nullptr;
    }
  }
  return self;
}

#pragma mark - Blocking option helpers

- (VivaldiATBBlockingOption*)offOption {
  return [[VivaldiATBBlockingOption alloc]
         initWithMode:VivaldiATBBlockingOptionModeOff
           categoryID:nil
                title:l10n_util::GetNSString(IDS_IOS_SETTING_OFF)
             subtitle:l10n_util::GetNSString(
                          IDS_VIVALDI_IOS_BLOCKING_OFF_DESCRIPTION)
      defaultCategory:NO];
}

- (VivaldiATBBlockingOption*)optionForSelectedCategory:
    (adblock_filter::SelectedCategory)selection {
  if (!selection.blocking_category || !_ruleManager) {
    return [self offOption];
  }
  const auto* level =
      FindBlockingLevel(_ruleManager, *selection.blocking_category);
  if (!level) {
    return [self offOption];
  }
  return CreateBlockingOption(*level);
}

- (std::optional<adblock_filter::SelectedCategory>)selectedCategoryForOption:
    (VivaldiATBBlockingOption*)option {
  if (!option || !_ruleManager) {
    return std::nullopt;
  }
  if (option.mode == VivaldiATBBlockingOptionModeOff) {
    return adblock_filter::SelectedCategory{};
  }
  if (!option.categoryID) {
    return std::nullopt;
  }
  auto category = static_cast<adblock_filter::BlockingCategory>(
      option.categoryID.integerValue);
  if (!FindBlockingLevel(_ruleManager, category)) {
    return std::nullopt;
  }
  return adblock_filter::SelectedCategory{category};
}

#pragma mark - Blocking settings

- (BOOL)canAddBlockingLevel {
  return _ruleManager &&
         _ruleManager->GetBlockingCategoriesDetails(kAdBlockingGroup).size() <
             adblock_filter::kAdBlockingCategories.size();
}

- (VivaldiATBBlockingLevelConfiguration*)
    blockingLevelConfigurationForCategoryID:(NSNumber*)categoryID {
  if (!_ruleManager) {
    return nil;
  }
  auto* configuration = [[VivaldiATBBlockingLevelConfiguration alloc] init];
  if (!categoryID) {
    return configuration;
  }

  const auto category =
      static_cast<adblock_filter::BlockingCategory>(categoryID.integerValue);
  const auto* level = FindBlockingLevel(_ruleManager, category);
  if (!level) {
    return nil;
  }

  configuration.categoryID = categoryID;
  configuration.name = base::SysUTF8ToNSString(level->name);
  configuration.levelDescription = base::SysUTF8ToNSString(level->description);
  configuration.defaultCategory = level->is_default;
  NSMutableArray<NSNumber*>* enabledSourceIDs = [NSMutableArray array];
  for (const auto& [sourceID, source] : _ruleManager->GetRuleSources()) {
    if (source.GetEnabledForCategories().Has(category) &&
        GetBlockingLevelSourceToggler(_ruleManager, sourceID)) {
      [enabledSourceIDs addObject:@(sourceID)];
    }
  }
  configuration.enabledSourceIDs = enabledSourceIDs;
  configuration.documentBlockingEnabled =
      _ruleManager->GetDocumentBlockingCategories().Has(category);
  configuration.sameOriginBlockingEnabled =
      _ruleManager->GetFirstPartyBlockingCategories().Has(category);
  return configuration;
}

- (BOOL)saveBlockingLevel:(VivaldiATBBlockingLevelConfiguration*)configuration {
  if (!_ruleManager || !configuration) {
    return NO;
  }
  std::optional<adblock_filter::BlockingCategory> category;
  if (configuration.categoryID) {
    category = static_cast<adblock_filter::BlockingCategory>(
        configuration.categoryID.integerValue);
  }
  const auto* existingLevel =
      category ? FindBlockingLevel(_ruleManager, *category) : nullptr;
  if (category && !existingLevel) {
    return NO;
  }
  if (!category && !self.canAddBlockingLevel) {
    return NO;
  }

  std::u16string name;
  base::TrimWhitespace(base::SysNSStringToUTF16(configuration.name),
                       base::TRIM_ALL, &name);
  if (!IsValidBlockingLevelName(_ruleManager, category, name)) {
    return NO;
  }
  const std::string levelName = base::UTF16ToUTF8(name);
  const bool isPreset = existingLevel && existingLevel->is_default;
  if (isPreset && existingLevel->name != levelName) {
    return NO;
  }

  // Reject invalid lists before making any changes to the level.
  const auto enabledSourceIDs = ValidateBlockingLevelSources(
      _ruleManager, configuration.enabledSourceIDs);
  if (!enabledSourceIDs) {
    return NO;
  }

  if (!isPreset) {
    const bool isNewLevel = !category;
    if (!_ruleManager->SetAdBlockingCategoryName(category, levelName)) {
      return NO;
    }
    if (!category) {
      // The backend appends a newly created level to its details list.
      category = _ruleManager->GetBlockingCategoriesDetails(kAdBlockingGroup)
                     .back()
                     .blocking_category;
    }
    if (!_ruleManager->SetAdBlockingCategoryDescription(
            *category,
            base::SysNSStringToUTF8(configuration.levelDescription))) {
      // Don't leave a new level behind when saving its description fails.
      if (isNewLevel) {
        NSNumber* categoryID = @(static_cast<NSInteger>(*category));
        [self deleteBlockingLevelWithCategoryID:categoryID];
      }
      return NO;
    }
  }

  SetBlockingLevelSources(_ruleManager, *category, *enabledSourceIDs);
  if (configuration.documentBlockingEnabled) {
    _ruleManager->EnableDocumentBlockingForCategory(*category);
  } else {
    _ruleManager->DisableDocumentBlockingForCategory(*category);
  }
  if (configuration.sameOriginBlockingEnabled) {
    _ruleManager->EnableFirstPartyBlockingForCategory(*category);
  } else {
    _ruleManager->DisableFirstPartyBlockingForCategory(*category);
  }
  return YES;
}

- (BOOL)deleteBlockingLevelWithCategoryID:(NSNumber*)categoryID {
  if (!_ruleManager || !categoryID) {
    return NO;
  }
  const auto category =
      static_cast<adblock_filter::BlockingCategory>(categoryID.integerValue);
  const auto* level = FindBlockingLevel(_ruleManager, category);
  if (!level || level->is_default) {
    return NO;
  }
  if (_ruleManager->GetGlobalBlockingCategories()[kAdBlockingGroup]
          .blocking_category == category) {
    return NO;
  }
  if (!_ruleManager->SetAdBlockingCategoryName(category, std::nullopt)) {
    return NO;
  }
  // Deleting the level clears site exceptions. Clear its list selections too,
  // so they cannot remain enabled for a category that no longer exists.
  SetBlockingLevelSources(_ruleManager, category, {});
  _ruleManager->DisableDocumentBlockingForCategory(category);
  _ruleManager->DisableFirstPartyBlockingForCategory(category);
  return YES;
}

- (NSArray<VivaldiATBBlockingOption*>*)blockingOptions {
  NSMutableArray<VivaldiATBBlockingOption*>* options =
      [NSMutableArray arrayWithObject:[self offOption]];
  if (!_ruleManager) {
    return [options copy];
  }
  for (const auto& details :
       _ruleManager->GetBlockingCategoriesDetails(kAdBlockingGroup)) {
    [options addObject:CreateBlockingOption(details)];
  }
  return [options copy];
}

- (VivaldiATBBlockingOption*)globalBlockingOption {
  if (!_ruleManager) {
    return [self offOption];
  }
  const auto& categories = _ruleManager->GetGlobalBlockingCategories();
  return [self optionForSelectedCategory:categories[kAdBlockingGroup]];
}

- (VivaldiATBBlockingOption*)blockingOptionForDomain:(NSString*)domain {
  if (!_ruleManager) {
    return self.globalBlockingOption;
  }
  const auto canonicalDomain = CanonicalDomain(domain);
  if (!canonicalDomain) {
    return self.globalBlockingOption;
  }
  const GURL url("http://" + *canonicalDomain);
  if (!url.is_valid() || !url.has_host()) {
    return self.globalBlockingOption;
  }

  const auto categories =
      _ruleManager->GetBlockingCategoriesForOrigin(url::Origin::Create(url));
  return [self optionForSelectedCategory:categories[kAdBlockingGroup]];
}

- (NSDictionary<NSString*, VivaldiATBBlockingOption*>*)blockingOverrides {
  NSMutableDictionary<NSString*, VivaldiATBBlockingOption*>* result =
      [NSMutableDictionary dictionary];
  if (!_ruleManager) {
    return [result copy];
  }
  for (const auto& [domain, category] :
       _ruleManager->GetAllBlockingCategoryOverrides(kAdBlockingGroup)) {
    result[base::SysUTF8ToNSString(domain)] =
        [self optionForSelectedCategory:category];
  }
  return [result copy];
}

- (NSArray<NSString*>*)documentBlockingOverrideDomains {
  NSMutableArray<NSString*>* domains = [NSMutableArray array];
  if (_ruleManager) {
    for (const std::string& domain :
         _ruleManager->GetAllDocumentBlockingOverrides()) {
      [domains addObject:base::SysUTF8ToNSString(domain)];
    }
  }
  return [domains copy];
}

- (NSArray<NSString*>*)sameOriginBlockingOverrideDomains {
  NSMutableArray<NSString*>* domains = [NSMutableArray array];
  if (_ruleManager) {
    for (const std::string& domain :
         _ruleManager->GetAllFirstPartyBlockingOverrides()) {
      [domains addObject:base::SysUTF8ToNSString(domain)];
    }
  }
  return [domains copy];
}

- (BOOL)isPartnerAdsEnabled {
  if (!_ruleManager) {
    return NO;
  }
  const auto category = GetGlobalOrDefaultBlockingCategory(_ruleManager);
  for (const auto& [sourceID, source] : _ruleManager->GetRuleSources()) {
    if (source.GetCategoryGroup() == kAdBlockingGroup &&
        source.GetPurpose() == adblock_filter::RuleSource::Purpose::kPartners &&
        source.GetEnabledForCategories().Has(category)) {
      return YES;
    }
  }
  return NO;
}

- (void)setPartnerAdsEnabled:(BOOL)enabled {
  if (!_ruleManager) {
    return;
  }
  for (const auto& [sourceID, source] : _ruleManager->GetRuleSources()) {
    if (source.GetCategoryGroup() == kAdBlockingGroup &&
        source.GetPurpose() == adblock_filter::RuleSource::Purpose::kPartners) {
      [self setRuleSourceWithID:sourceID enabled:enabled];
    }
  }
}

- (void)setGlobalBlockingOption:(VivaldiATBBlockingOption*)option {
  if (!_ruleManager) {
    return;
  }
  auto selection = [self selectedCategoryForOption:option];
  if (!selection) {
    return;
  }
  _ruleManager->SetGlobalBlockingCategory(kAdBlockingGroup, *selection);
}

- (BOOL)setBlockingOption:(VivaldiATBBlockingOption*)option
                forDomain:(NSString*)domain {
  if (!_ruleManager) {
    return NO;
  }
  auto selection = [self selectedCategoryForOption:option];
  if (!selection) {
    return NO;
  }
  const auto canonicalDomain = CanonicalDomain(domain);
  return canonicalDomain && _ruleManager->SetBlockingCategoryOverride(
                                *canonicalDomain, kAdBlockingGroup, selection);
}

- (BOOL)setDocumentBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  if (!_ruleManager) {
    return NO;
  }
  const auto canonicalDomain = CanonicalDomain(domain);
  if (!canonicalDomain) {
    return NO;
  }
  std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
      documentOverride;
  if (!enabled) {
    documentOverride =
        adblock_filter::RuleManager::DocumentBlockingOverrideType::kPermanent;
  }
  return _ruleManager->SetDocumentBlockingOverride(*canonicalDomain,
                                                   documentOverride);
}

- (BOOL)setSameOriginBlockingEnabled:(BOOL)enabled forDomain:(NSString*)domain {
  const auto canonicalDomain = CanonicalDomain(domain);
  return _ruleManager && canonicalDomain &&
         _ruleManager->SetFirstPartyBlockingOverride(*canonicalDomain,
                                                     !enabled);
}

- (BOOL)saveBlockingExceptionForDomain:(NSString*)domain
                        originalDomain:(NSString*)originalDomain
                                option:(VivaldiATBBlockingOption*)option
               documentBlockingEnabled:(BOOL)documentBlockingEnabled
             sameOriginBlockingEnabled:(BOOL)sameOriginBlockingEnabled {
  if (!_ruleManager) {
    return NO;
  }
  const auto canonicalDomain = CanonicalDomain(domain);
  const auto selection = [self selectedCategoryForOption:option];
  if (!canonicalDomain || !selection) {
    return NO;
  }

  std::optional<adblock_filter::RuleManager::DocumentBlockingOverrideType>
      documentOverride;
  if (!documentBlockingEnabled) {
    documentOverride =
        adblock_filter::RuleManager::DocumentBlockingOverrideType::kPermanent;
  }
  if (!_ruleManager->SetBlockingCategoryOverride(*canonicalDomain,
                                                 kAdBlockingGroup, selection) ||
      !_ruleManager->SetDocumentBlockingOverride(*canonicalDomain,
                                                 documentOverride) ||
      !_ruleManager->SetFirstPartyBlockingOverride(
          *canonicalDomain, !sameOriginBlockingEnabled)) {
    return NO;
  }

  if (originalDomain) {
    const auto storedOriginalDomain = DomainWithoutTrailingDot(originalDomain);
    const auto canonicalOriginalDomain = CanonicalDomain(originalDomain);
    if (storedOriginalDomain && *storedOriginalDomain != *canonicalDomain) {
      RemoveBlockingOverrides(_ruleManager, *storedOriginalDomain);
    }
    if (storedOriginalDomain && canonicalOriginalDomain &&
        *canonicalOriginalDomain != *storedOriginalDomain &&
        *canonicalOriginalDomain != *canonicalDomain) {
      RemoveBlockingOverrides(_ruleManager, *canonicalOriginalDomain);
    }
  }
  return YES;
}

- (void)removeBlockingOverrideForDomain:(NSString*)domain {
  if (!_ruleManager) {
    return;
  }
  const auto storedDomain = DomainWithoutTrailingDot(domain);
  const auto canonicalDomain = CanonicalDomain(domain);
  if (!storedDomain) {
    return;
  }
  RemoveBlockingOverrides(_ruleManager, *storedDomain);
  if (canonicalDomain && *canonicalDomain != *storedDomain) {
    RemoveBlockingOverrides(_ruleManager, *canonicalDomain);
  }
}

- (void)removeAllBlockingOverrides {
  if (!_ruleManager) {
    return;
  }
  _ruleManager->RemoveAllBlockingCategoryOverrides(kAdBlockingGroup);
  _ruleManager->RemoveAllDocumentBlockingOverrides();
  _ruleManager->RemoveAllFirstPartyBlockingOverrides();
}

#pragma mark - Rule sources

- (void)deleteLocalRuleSourceAtURL:(NSURL*)sourceURL {
  if (!sourceURL) {
    return;
  }
  VivaldiATBLocalRuleSourceFileManager* fileManager =
      _localRuleSourceFileManager;
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    [fileManager deleteSourceAtURL:sourceURL];
  });
}

- (NSArray<VivaldiATBRuleSourcePurposeModel*>*)ruleSourcePurposes {
  NSMutableArray<VivaldiATBRuleSourcePurposeModel*>* purposes =
      [NSMutableArray array];
  const auto purposeNames = adblock_filter::RuleSource::GetPurposeName();
  for (NSInteger rawPurpose = VivaldiATBRuleSourcePurposePrivacy;
       rawPurpose <= VivaldiATBRuleSourcePurposeOther; ++rawPurpose) {
    const auto purpose = static_cast<VivaldiATBRuleSourcePurpose>(rawPurpose);
    VivaldiATBRuleSourcePurposeModel* model =
        CreatePurposeModel(purpose, purposeNames);
    if (IsSupportedCustomRuleSourcePurpose(model)) {
      [purposes addObject:model];
    }
  }
  return [purposes copy];
}

- (NSArray<VivaldiATBRuleSourceSection*>*)additionalRuleSourceSections {
  NSMutableArray<VivaldiATBRuleSourceSection*>* sections =
      [NSMutableArray array];
  for (VivaldiATBRuleSourceSection* section in SectionsForListType(
           _previewSourceTitles, _ruleManager, _previewSourceID,
           VivaldiATBRuleSourceListTypeAdditionalBlockingOption)) {
    if (section.purposeModel.identifier !=
        VivaldiATBRuleSourcePurposePartners) {
      [sections addObject:section];
    }
  }
  return [sections copy];
}

- (NSArray<VivaldiATBRuleSource*>*)regionalRuleSources {
  NSMutableArray<VivaldiATBRuleSource*>* regionalSources =
      [RuleSourcesForListType(
          _previewSourceTitles, _ruleManager, _previewSourceID,
          VivaldiATBRuleSourceListTypeRegional) mutableCopy];

  [regionalSources
      sortUsingComparator:^NSComparisonResult(VivaldiATBRuleSource* first,
                                              VivaldiATBRuleSource* second) {
        const BOOL firstMatches = first.matchesCurrentLocale.boolValue;
        const BOOL secondMatches = second.matchesCurrentLocale.boolValue;
        if (firstMatches != secondMatches) {
          return firstMatches ? NSOrderedAscending : NSOrderedDescending;
        }
        return CompareRegionalRuleSources(first, second);
      }];
  return [regionalSources copy];
}

- (NSArray<VivaldiATBRuleSourceSection*>*)customRuleSourceSections {
  return SectionsForListType(_previewSourceTitles, _ruleManager,
                             _previewSourceID,
                             VivaldiATBRuleSourceListTypeCustom);
}

- (void)setRuleSourceWithID:(uint32_t)sourceID enabled:(BOOL)enabled {
  if (!_ruleManager) {
    return;
  }
  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup) {
    return;
  }
  const auto category = GetGlobalOrDefaultBlockingCategory(_ruleManager);
  if (source->GetEnabledForCategories().Has(category) == enabled) {
    return;
  }

  auto toggler = source->GetTogglerTrait();
  if (auto* categoryToggler =
          std::get_if<adblock_filter::RuleSource::CategoryWiseToggler*>(
              &toggler)) {
    if (enabled) {
      (*categoryToggler)->EnableForCategory(category);
    } else {
      (*categoryToggler)->DisableForCategory(category);
    }
    return;
  }

  auto* groupToggler =
      std::get<adblock_filter::RuleSource::GroupWiseToggler*>(toggler);
  if (enabled) {
    groupToggler->Enable();
  } else {
    groupToggler->Disable();
  }
}

- (BOOL)refreshRuleSourceWithID:(uint32_t)sourceID {
  if (!_ruleManager) {
    return NO;
  }
  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup) {
    return NO;
  }
  const base::FilePath* localPath =
      std::get_if<base::FilePath>(&source->GetLocation());
  if (!localPath) {
    source->Fetch();
    return YES;
  }

  const base::FilePath managedPath = *localPath;
  NSURL* managedURL = base::apple::FilePathToNSURL(managedPath);

  __weak __typeof(self) weakSelf = self;
  VivaldiATBLocalRuleSourceFileManager* fileManager =
      _localRuleSourceFileManager;
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    @autoreleasepool {
      const BOOL refreshed = [fileManager refreshSourceAtURL:managedURL];

      dispatch_async(dispatch_get_main_queue(), ^{
        __strong __typeof(weakSelf) strongSelf = weakSelf;
        if (!strongSelf || !strongSelf->_ruleManager) {
          return;
        }
        adblock_filter::RuleSource* currentSource =
            strongSelf->_ruleManager->GetRuleSource(sourceID);
        if (!currentSource) {
          [strongSelf deleteLocalRuleSourceAtURL:managedURL];
          return;
        }
        if (!refreshed) {
          if ([strongSelf->_consumer
                  respondsToSelector:@selector(ruleSourceRefreshDidFail:)]) {
            [strongSelf->_consumer ruleSourceRefreshDidFail:sourceID];
          }
          return;
        }
        currentSource->Fetch();
      });
    }
  });
  return YES;
}

#pragma mark - Rule source previews

- (void)previewRuleSourceAtURL:(NSURL*)URL
                      settings:(VivaldiATBRuleSourceSettings*)settings
                    completion:
                        (VivaldiATBRuleSourcePreviewCompletion)completion {
  if (!URL || !settings) {
    completion(nil, VivaldiATBRuleSourcePreviewResultFailed);
    return;
  }

  [self cancelRuleSourcePreview];
  const NSUInteger previewGeneration = _previewGeneration;

  if (!URL.isFileURL) {
    GURL sourceURL(base::SysNSStringToUTF8(URL.absoluteString));
    if (!sourceURL.is_valid() || !sourceURL.SchemeIsHTTPOrHTTPS()) {
      completion(nil, VivaldiATBRuleSourcePreviewResultFailed);
      return;
    }
    [self startRuleSourcePreviewForURL:URL
                        managedFileURL:nil
                              settings:settings
                            generation:previewGeneration
                            completion:completion];
    return;
  }

  if ([URL.pathExtension caseInsensitiveCompare:@"txt"] != NSOrderedSame) {
    completion(nil, VivaldiATBRuleSourcePreviewResultFileUnsupported);
    return;
  }

  __weak __typeof(self) weakSelf = self;
  NSURL* originalURL = [URL copy];
  VivaldiATBLocalRuleSourceFileManager* fileManager =
      _localRuleSourceFileManager;

  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    @autoreleasepool {
      NSURL* managedURL = [fileManager stageSourceAtURL:originalURL];

      dispatch_async(dispatch_get_main_queue(), ^{
        __strong __typeof(weakSelf) strongSelf = weakSelf;
        if (!strongSelf ||
            previewGeneration != strongSelf->_previewGeneration) {
          if (managedURL) {
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
              [fileManager deleteSourceAtURL:managedURL];
            });
          }
          return;
        }
        if (!managedURL) {
          completion(nil, VivaldiATBRuleSourcePreviewResultFileReadError);
          return;
        }
        [strongSelf startRuleSourcePreviewForURL:originalURL
                                  managedFileURL:managedURL
                                        settings:settings
                                      generation:previewGeneration
                                      completion:completion];
      });
    }
  });
}

- (void)startRuleSourcePreviewForURL:(NSURL*)originalURL
                      managedFileURL:(NSURL*)managedFileURL
                            settings:(VivaldiATBRuleSourceSettings*)settings
                          generation:(NSUInteger)generation
                          completion:(VivaldiATBRuleSourcePreviewCompletion)
                                         completion {
  if (!_ruleManager || generation != _previewGeneration) {
    if (managedFileURL) {
      [self deleteLocalRuleSourceAtURL:managedFileURL];
    }
    if (generation == _previewGeneration) {
      completion(nil, VivaldiATBRuleSourcePreviewResultFailed);
    }
    return;
  }

  adblock_filter::RuleSource::Location location =
      managedFileURL
          ? adblock_filter::RuleSource::Location(
                base::apple::NSURLToFilePath(managedFileURL))
          : adblock_filter::RuleSource::Location(
                GURL(base::SysNSStringToUTF8(originalURL.absoluteString)));
  auto result = _ruleManager->AddRulesSource(
      std::move(location), RuleSourceSettingsFromModel(settings),
      adblock_filter::RuleSource::Purpose::kOther, std::nullopt);
  if (!result.has_value()) {
    if (managedFileURL) {
      [self deleteLocalRuleSourceAtURL:managedFileURL];
    }
    completion(nil, VivaldiATBRuleSourcePreviewResultFailed);
    return;
  }

  _previewSourceID = result.value();
  _previewCompletion = [completion copy];
  _previewOriginalURL = [originalURL copy];
  _previewManagedFileURL = [managedFileURL copy];
  _previewFallbackTitle = [originalURL.lastPathComponent copy];
  if (!_previewFallbackTitle.length) {
    _previewFallbackTitle = [originalURL.absoluteString copy];
  }
  _previewSettings = settings;
}

- (void)handleRuleSourcePreviewUpdateWithID:(uint32_t)sourceID
                                 generation:(NSUInteger)generation {
  if (!_ruleManager || !_previewCompletion || !_previewSourceID ||
      generation != _previewGeneration || sourceID != *_previewSourceID) {
    return;
  }

  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source) {
    return;
  }

  VivaldiATBRuleSourcePreviewResult result =
      VivaldiATBRuleSourcePreviewResultFailed;
  bool finished = false;
  const auto downloadResult = source->GetDownloadResult();
  if (downloadResult) {
    switch (*downloadResult) {
      case adblock_filter::RuleSource::DownloadResult::kSuccess:
        break;
      case adblock_filter::RuleSource::DownloadResult::kDownloadFailed:
        result = VivaldiATBRuleSourcePreviewResultDownloadFailed;
        finished = true;
        break;
      case adblock_filter::RuleSource::DownloadResult::kReplaceFailed:
        result = VivaldiATBRuleSourcePreviewResultReplaceFailed;
        finished = true;
        break;
    }
  }
  if (!finished) {
    const auto readResult = source->GetReadResult();
    if (!readResult) {
      return;
    }
    finished = true;
    switch (*readResult) {
      case adblock_filter::RuleSource::ReadResult::kSuccess: {
        VivaldiATBRuleSourcePreview* preview = CreateRuleSourcePreview(
            sourceID, *source, _previewFallbackTitle,
            _previewOriginalURL.isFileURL ? _previewOriginalURL.path
                                          : _previewOriginalURL.absoluteString,
            _previewOriginalURL.isFileURL ? nil : _previewOriginalURL,
            _previewManagedFileURL, _previewSettings);
        if (preview) {
          VivaldiATBRuleSourcePreviewCompletion completion = _previewCompletion;
          _previewCompletion = nil;
          __weak __typeof(self) weakSelf = self;
          dispatch_async(dispatch_get_main_queue(), ^{
            __strong __typeof(weakSelf) strongSelf = weakSelf;
            if (!strongSelf || generation != strongSelf->_previewGeneration ||
                !strongSelf->_previewSourceID ||
                sourceID != *strongSelf->_previewSourceID) {
              return;
            }
            completion(preview, VivaldiATBRuleSourcePreviewResultSuccess);
          });
          return;
        }
        break;
      }
      case adblock_filter::RuleSource::ReadResult::kFileNotFound:
        result = VivaldiATBRuleSourcePreviewResultFileNotFound;
        break;
      case adblock_filter::RuleSource::ReadResult::kFileReadError:
        result = VivaldiATBRuleSourcePreviewResultFileReadError;
        break;
      case adblock_filter::RuleSource::ReadResult::kFileUnsupported:
        result = VivaldiATBRuleSourcePreviewResultFileUnsupported;
        break;
      case adblock_filter::RuleSource::ReadResult::kFileTooBig:
        result = VivaldiATBRuleSourcePreviewResultFileTooBig;
        break;
      case adblock_filter::RuleSource::ReadResult::kFailedSavingParsedRules:
        result = VivaldiATBRuleSourcePreviewResultFailedSavingParsedRules;
        break;
    }
  }

  if (!finished) {
    return;
  }

  VivaldiATBRuleSourcePreviewCompletion completion = _previewCompletion;
  _previewCompletion = nil;
  __weak __typeof(self) weakSelf = self;
  dispatch_async(dispatch_get_main_queue(), ^{
    __strong __typeof(weakSelf) strongSelf = weakSelf;
    if (!strongSelf || generation != strongSelf->_previewGeneration ||
        !strongSelf->_previewSourceID ||
        sourceID != *strongSelf->_previewSourceID) {
      return;
    }
    [strongSelf deletePendingRuleSourcePreview];
    completion(nil, result);
  });
}

- (void)deletePendingRuleSourcePreview {
  if (!_previewSourceID) {
    [self clearRuleSourcePreviewState];
    return;
  }

  const uint32_t sourceID = *_previewSourceID;
  NSURL* managedFileURL = _previewManagedFileURL;
  if (_ruleManager) {
    _deletingPreviewSource = YES;
    _ruleManager->DeleteRuleSource(sourceID);
    _deletingPreviewSource = NO;
  }
  [self clearRuleSourcePreviewState];
  if (managedFileURL) {
    [self deleteLocalRuleSourceAtURL:managedFileURL];
  }
}

- (void)clearRuleSourcePreviewState {
  _previewSourceID.reset();
  _previewCompletion = nil;
  _previewOriginalURL = nil;
  _previewManagedFileURL = nil;
  _previewFallbackTitle = nil;
  _previewSettings = nil;
}

- (BOOL)addRuleSourceFromPreview:(VivaldiATBRuleSourcePreview*)preview
                         purpose:(VivaldiATBRuleSourcePurposeModel*)purpose {
  if (!_ruleManager || !preview || !purpose || !_previewSourceID ||
      preview.previewSourceID != *_previewSourceID) {
    return NO;
  }

  adblock_filter::RuleSource* source =
      GetPreviewedRuleSource(_ruleManager, preview, purpose);
  if (!source) {
    return NO;
  }
  NSString* sourceLocation =
      base::SysUTF8ToNSString(source->GetPrintableSourceLocation());
  _previewSourceTitles[sourceLocation] = preview.title;
  source->SetPurpose(
      static_cast<adblock_filter::RuleSource::Purpose>(purpose.identifier));
  [self clearRuleSourcePreviewState];
  return YES;
}

- (BOOL)replaceCustomRuleSourceWithID:(uint32_t)sourceID
                          fromPreview:(VivaldiATBRuleSourcePreview*)preview
                              purpose:
                                  (VivaldiATBRuleSourcePurposeModel*)purpose {
  if (!_ruleManager || !preview || !purpose || !_previewSourceID ||
      preview.previewSourceID != *_previewSourceID ||
      preview.previewSourceID == sourceID) {
    return NO;
  }
  adblock_filter::RuleSource* sourceToReplace =
      _ruleManager->GetRuleSource(sourceID);
  adblock_filter::RuleSource* replacement =
      GetPreviewedRuleSource(_ruleManager, preview, purpose);
  auto* toggler =
      GetBlockingLevelSourceToggler(_ruleManager, preview.previewSourceID);
  if (!sourceToReplace ||
      sourceToReplace->GetCategoryGroup() != kAdBlockingGroup ||
      sourceToReplace->GetPresetDetails() || !replacement || !toggler) {
    return NO;
  }
  const auto enabledCategories = sourceToReplace->GetEnabledForCategories();
  NSString* replacementLocation =
      base::SysUTF8ToNSString(replacement->GetPrintableSourceLocation());
  _previewSourceTitles[replacementLocation] = preview.title;
  replacement->SetPurpose(
      static_cast<adblock_filter::RuleSource::Purpose>(purpose.identifier));
  // Replacing a custom list must preserve its selections in every level,
  // including levels other than the one currently shown in settings.
  for (auto category : adblock_filter::kAdBlockingCategories) {
    if (enabledCategories.Has(category)) {
      toggler->EnableForCategory(category);
    }
  }
  if (![self removeCustomRuleSourceWithID:sourceID]) {
    for (auto category : adblock_filter::kAdBlockingCategories) {
      toggler->DisableForCategory(category);
    }
    replacement->SetPurpose(adblock_filter::RuleSource::Purpose::kOther);
    [_previewSourceTitles removeObjectForKey:replacementLocation];
    return NO;
  }
  [self clearRuleSourcePreviewState];
  return YES;
}

- (void)discardRuleSourcePreview:(VivaldiATBRuleSourcePreview*)preview {
  if (_previewSourceID && preview.previewSourceID == *_previewSourceID) {
    ++_previewGeneration;
    [self deletePendingRuleSourcePreview];
  }
}

- (void)cancelRuleSourcePreview {
  ++_previewGeneration;
  [self deletePendingRuleSourcePreview];
}

#pragma mark - Custom rule sources

- (BOOL)setPurpose:(VivaldiATBRuleSourcePurposeModel*)purpose
    forCustomRuleSourceWithID:(uint32_t)sourceID {
  if (!_ruleManager || !purpose ||
      !IsSupportedCustomRuleSourcePurpose(purpose)) {
    return NO;
  }
  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup ||
      source->GetPresetDetails()) {
    return NO;
  }
  source->SetPurpose(
      static_cast<adblock_filter::RuleSource::Purpose>(purpose.identifier));
  return YES;
}

- (BOOL)setSettings:(VivaldiATBRuleSourceSettings*)settings
    forCustomRuleSourceWithID:(uint32_t)sourceID {
  if (!_ruleManager || !settings) {
    return NO;
  }
  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup ||
      source->GetPresetDetails()) {
    return NO;
  }
  source->UpdateSettings(RuleSourceSettingsFromModel(settings));
  return YES;
}

- (BOOL)removeCustomRuleSourceWithID:(uint32_t)sourceID {
  if (!_ruleManager) {
    return NO;
  }
  adblock_filter::RuleSource* source = _ruleManager->GetRuleSource(sourceID);
  if (!source || source->GetCategoryGroup() != kAdBlockingGroup ||
      source->GetPresetDetails()) {
    return NO;
  }
  NSString* sourceLocation =
      base::SysUTF8ToNSString(source->GetPrintableSourceLocation());
  NSURL* localFileURL = nil;
  if (const base::FilePath* sourcePath =
          std::get_if<base::FilePath>(&source->GetLocation())) {
    NSURL* sourceURL = base::apple::FilePathToNSURL(*sourcePath);
    if ([_localRuleSourceFileManager isManagedSourceURL:sourceURL]) {
      localFileURL = sourceURL;
    }
  }
  if (!_ruleManager->DeleteRuleSource(sourceID)) {
    return NO;
  }
  [_previewSourceTitles removeObjectForKey:sourceLocation];
  if (localFileURL) {
    [_previewSourceTitles removeObjectForKey:localFileURL.path];
    [self deleteLocalRuleSourceAtURL:localFileURL];
  }
  return YES;
}

- (BOOL)resetBlockingCategoryPresetsForCategoryID:(NSNumber*)categoryID {
  if (!_ruleManager || !categoryID) {
    return NO;
  }
  const auto category =
      static_cast<adblock_filter::BlockingCategory>(categoryID.integerValue);
  if (!FindBlockingLevel(_ruleManager, category)) {
    return NO;
  }
  return _ruleManager->ResetBlockingCategoryPresets(
      category, /*disable_custom_sources=*/true);
}

#pragma mark - State and lifecycle

- (BOOL)isApplyingRules {
  return _ruleService && _ruleService->IsLoaded() &&
         _ruleService->IsApplyingRules();
}

- (void)disconnect {
  [self cancelRuleSourcePreview];
  _bridge.reset();
  _consumer = nil;
  _ruleManager = nullptr;
  _ruleService = nullptr;
  _profile = nullptr;
  _loaded = NO;
}

#pragma mark - Backend observer forwarding

- (void)ruleServiceStateDidLoad {
  _ruleManager = _ruleService->GetRuleManager();
  _loaded = _ruleManager != nullptr;
  if ([_consumer respondsToSelector:@selector(ruleServiceStateDidLoad)]) {
    [_consumer ruleServiceStateDidLoad];
  }
}

- (void)
    rulesDidOrganizeForCategory:(adblock_filter::BlockingCategory)category
                         result:
                             (adblock_filter::RuleService::RulesOrganizerResult)
                                 result {
  if ([_consumer
          respondsToSelector:@selector(rulesDidOrganizeForCategory:result:)]) {
    [_consumer rulesDidOrganizeForCategory:category result:result];
  }
}

- (void)rulesListDidStartApplying {
  if ([_consumer respondsToSelector:@selector(rulesListDidStartApplying)]) {
    [_consumer rulesListDidStartApplying];
  }
}

- (void)rulesListDidEndApplying {
  if ([_consumer respondsToSelector:@selector(rulesListDidEndApplying)]) {
    [_consumer rulesListDidEndApplying];
  }
}

- (void)ruleSourceDidUpdate:(uint32_t)sourceID {
  if (_previewSourceID && sourceID == *_previewSourceID) {
    [self handleRuleSourcePreviewUpdateWithID:sourceID
                                   generation:_previewGeneration];
    return;
  }
  if ([_consumer respondsToSelector:@selector(ruleSourceDidUpdate:)]) {
    [_consumer ruleSourceDidUpdate:sourceID];
  }
}

- (void)ruleSourceDidRemove:(uint32_t)sourceID {
  if (_previewSourceID && sourceID == *_previewSourceID) {
    if (!_deletingPreviewSource) {
      VivaldiATBRuleSourcePreviewCompletion completion = _previewCompletion;
      NSURL* managedFileURL = _previewManagedFileURL;
      const NSUInteger removalGeneration = ++_previewGeneration;
      [self clearRuleSourcePreviewState];
      if (managedFileURL) {
        [self deleteLocalRuleSourceAtURL:managedFileURL];
      }
      if (completion) {
        __weak __typeof(self) weakSelf = self;
        dispatch_async(dispatch_get_main_queue(), ^{
          __strong __typeof(weakSelf) strongSelf = weakSelf;
          if (!strongSelf ||
              removalGeneration != strongSelf->_previewGeneration) {
            return;
          }
          completion(nil, VivaldiATBRuleSourcePreviewResultFailed);
        });
      }
    }
    return;
  }
  if ([_consumer respondsToSelector:@selector(ruleSourceDidRemove:)]) {
    [_consumer ruleSourceDidRemove:sourceID];
  }
}

- (void)blockingCategoryNameDidChange:(adblock_filter::BlockingCategory)category
                             wasAdded:(BOOL)wasAdded
                                 name:(NSString*)name {
  if ([_consumer respondsToSelector:
                     @selector(blockingCategoryNameDidChange:wasAdded:name:)]) {
    [_consumer blockingCategoryNameDidChange:category
                                    wasAdded:wasAdded
                                        name:name];
  }
}

- (void)blockingCategoryDescriptionDidChange:
            (adblock_filter::BlockingCategory)category
                                 description:(NSString*)description {
  if ([_consumer
          respondsToSelector:
              @selector(blockingCategoryDescriptionDidChange:description:)]) {
    [_consumer blockingCategoryDescriptionDidChange:category
                                        description:description];
  }
}

- (void)globalBlockingCategoryDidChange:(adblock_filter::CategoryGroup)group
                               category:
                                   (adblock_filter::SelectedCategory)category {
  if ([_consumer
          respondsToSelector:@selector(
                                 globalBlockingCategoryDidChange:category:)]) {
    [_consumer globalBlockingCategoryDidChange:group category:category];
  }
}

- (void)blockingCategoryOverrideDidChange:(adblock_filter::CategoryGroup)group
                                   domain:(NSString*)domain
                                 category:(std::optional<
                                              adblock_filter::SelectedCategory>)
                                              category {
  if ([_consumer respondsToSelector:@selector(blockingCategoryOverrideDidChange:
                                              domain:category:)]) {
    [_consumer blockingCategoryOverrideDidChange:group
                                          domain:domain
                                        category:category];
  }
}

- (void)documentBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  if ([_consumer
          respondsToSelector:@selector(documentBlockingCategoriesDidChange:)]) {
    [_consumer documentBlockingCategoriesDidChange:categories];
  }
}

- (void)documentBlockingOverrideDidChange:(NSString*)domain
                                     type:(std::optional<
                                              adblock_filter::RuleManager::
                                                  DocumentBlockingOverrideType>)
                                              type {
  if ([_consumer
          respondsToSelector:@selector(
                                 documentBlockingOverrideDidChange:type:)]) {
    [_consumer documentBlockingOverrideDidChange:domain type:type];
  }
}

- (void)firstPartyBlockingCategoriesDidChange:
    (adblock_filter::BlockingCategories)categories {
  if ([_consumer
          respondsToSelector:@selector(
                                 firstPartyBlockingCategoriesDidChange:)]) {
    [_consumer firstPartyBlockingCategoriesDidChange:categories];
  }
}

- (void)firstPartyBlockingOverrideDidChange:(NSString*)domain
                                 overridden:(BOOL)overridden {
  if ([_consumer
          respondsToSelector:
              @selector(firstPartyBlockingOverrideDidChange:overridden:)]) {
    [_consumer firstPartyBlockingOverrideDidChange:domain
                                        overridden:overridden];
  }
}

@end
