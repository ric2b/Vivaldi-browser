// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/adblocker/vivaldi_atb_rule_source.h"

@implementation VivaldiATBRuleSourcePurposeModel

- (instancetype)initWithIdentifier:(VivaldiATBRuleSourcePurpose)identifier
                             title:(NSString*)title {
  if ((self = [super init])) {
    _identifier = identifier;
    _title = [title copy];
  }
  return self;
}

@end

@implementation VivaldiATBRuleSourceSettings

- (instancetype)initWithAllowABPSnippets:(BOOL)allowABPSnippets
                 nakedHostnameIsPureHost:(BOOL)nakedHostnameIsPureHost
                   useWholeDocumentAllow:(BOOL)useWholeDocumentAllow
                 pureHostIsDocumentBlock:(BOOL)pureHostIsDocumentBlock {
  if ((self = [super init])) {
    _allowABPSnippets = allowABPSnippets;
    _nakedHostnameIsPureHost = nakedHostnameIsPureHost;
    _useWholeDocumentAllow = useWholeDocumentAllow;
    _pureHostIsDocumentBlock = pureHostIsDocumentBlock;
  }
  return self;
}

@end

@implementation VivaldiATBRuleSourcePreviewParams

- (instancetype)initWithPreviewSourceID:(uint32_t)previewSourceID
                                  title:(NSString*)title
                         sourceLocation:(NSString*)sourceLocation
                               settings:
                                   (VivaldiATBRuleSourceSettings*)settings {
  if ((self = [super init])) {
    _previewSourceID = previewSourceID;
    _title = [title copy];
    _sourceLocation = [sourceLocation copy];
    _settings = settings;
  }
  return self;
}

@end

@implementation VivaldiATBRuleSourcePreview

- (instancetype)initWithParams:(VivaldiATBRuleSourcePreviewParams*)params {
  if ((self = [super init])) {
    _previewSourceID = params.previewSourceID;
    _title = [params.title copy];
    _sourceLocation = [params.sourceLocation copy];
    _validRules = params.validRules;
    _invalidRules = params.invalidRules;
    _unsupportedRules = params.unsupportedRules;
    _homepageURL = [params.homepageURL copy];
    _expiresInHours = params.expiresInHours;
    _licenseURL = [params.licenseURL copy];
    _version = params.version;
    _settings = params.settings;
    _sourceURL = [params.sourceURL copy];
    _managedFileURL = [params.managedFileURL copy];
  }
  return self;
}

@end

@implementation VivaldiATBRuleSourceParams

- (instancetype)initWithSourceID:(uint32_t)sourceID
                    purposeModel:(VivaldiATBRuleSourcePurposeModel*)purposeModel
                        listType:(VivaldiATBRuleSourceListType)listType
                           title:(NSString*)title
                  sourceLocation:(NSString*)sourceLocation
                        settings:(VivaldiATBRuleSourceSettings*)settings {
  if ((self = [super init])) {
    _sourceID = sourceID;
    _purposeModel = purposeModel;
    _listType = listType;
    _title = [title copy];
    _sourceLocation = [sourceLocation copy];
    _settings = settings;
    _listOrigin = [sourceLocation copy];
    _countryCodes = @[];
    _languageCodes = @[];
    _errorLevel = VivaldiATBRuleSourceErrorLevelNone;
    _downloadResult = VivaldiATBRuleSourceDownloadResultUnknown;
    _readResult = VivaldiATBRuleSourceReadResultUnknown;
    _sortOrder = NSIntegerMax;
  }
  return self;
}

@end

@implementation VivaldiATBRuleSource

- (instancetype)initWithParams:(VivaldiATBRuleSourceParams*)params {
  if ((self = [super init])) {
    _sourceID = params.sourceID;
    _purposeModel = params.purposeModel;
    _listType = params.listType;
    _title = [params.title copy];
    _sourceLocation = [params.sourceLocation copy];
    _listOrigin = [params.listOrigin copy];
    _mirroredFromURL = [params.mirroredFromURL copy];
    _homepageURL = [params.homepageURL copy];
    _sourceDescription = [params.sourceDescription copy];
    _matchesCurrentLocale = params.matchesCurrentLocale;
    _regional = params.isRegional;
    _countryCodes = [params.countryCodes copy];
    _languageCodes = [params.languageCodes copy];
    _lastUpdated = [params.lastUpdated copy];
    _enabled = params.isEnabled;
    _preset = params.isPreset;
    _fetching = params.isFetching;
    _errorLevel = params.errorLevel;
    _downloadResult = params.downloadResult;
    _readResult = params.readResult;
    _sortOrder = params.sortOrder;
    _settings = params.settings;
  }
  return self;
}

@end

@implementation VivaldiATBRuleSourceSection

- (instancetype)initWithPurposeModel:
                    (VivaldiATBRuleSourcePurposeModel*)purposeModel
                             sources:(NSArray<VivaldiATBRuleSource*>*)sources {
  if ((self = [super init])) {
    _purposeModel = purposeModel;
    _sources = [sources copy];
  }
  return self;
}

@end
