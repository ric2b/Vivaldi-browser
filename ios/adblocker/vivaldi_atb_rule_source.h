// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_RULE_SOURCE_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_RULE_SOURCE_H_

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

// Objective-C counterpart of the backend rule-source purpose.
// Values are stable identifiers. Should maintain same order as
// backend for visual consistency.
// Must match `RuleSource::Purpose` in
// components/ad_blocker/public/core/adblock_rule_source.h. Values are converted
// by raw value.
typedef NS_ENUM(NSInteger, VivaldiATBRuleSourcePurpose) {
  VivaldiATBRuleSourcePurposePrivacy = 0,
  VivaldiATBRuleSourcePurposeAds,
  VivaldiATBRuleSourcePurposePartners,
  VivaldiATBRuleSourcePurposeSecurity,
  VivaldiATBRuleSourcePurposeAnnoyances,
  VivaldiATBRuleSourcePurposeCookies,
  VivaldiATBRuleSourcePurposeMobile,
  VivaldiATBRuleSourcePurposeSocialWidgets,
  VivaldiATBRuleSourcePurposeOther,
};

typedef NS_ENUM(NSInteger, VivaldiATBRuleSourceListType) {
  // A preset without country or language associations.
  VivaldiATBRuleSourceListTypeAdditionalBlockingOption = 0,
  // A preset associated with at least one country or language.
  VivaldiATBRuleSourceListTypeRegional,
  // A user-added source (no preset details).
  VivaldiATBRuleSourceListTypeCustom,
};

typedef NS_ENUM(NSInteger, VivaldiATBRuleSourceErrorLevel) {
  VivaldiATBRuleSourceErrorLevelNone = 0,
  VivaldiATBRuleSourceErrorLevelNotice,
  VivaldiATBRuleSourceErrorLevelWarning,
  VivaldiATBRuleSourceErrorLevelError,
};

typedef NS_ENUM(NSInteger, VivaldiATBRuleSourceDownloadResult) {
  VivaldiATBRuleSourceDownloadResultUnknown = 0,
  VivaldiATBRuleSourceDownloadResultSuccess,
  VivaldiATBRuleSourceDownloadResultDownloadFailed,
  VivaldiATBRuleSourceDownloadResultReplaceFailed,
};

typedef NS_ENUM(NSInteger, VivaldiATBRuleSourceReadResult) {
  VivaldiATBRuleSourceReadResultUnknown = 0,
  VivaldiATBRuleSourceReadResultSuccess,
  VivaldiATBRuleSourceReadResultFileNotFound,
  VivaldiATBRuleSourceReadResultFileReadError,
  VivaldiATBRuleSourceReadResultFileUnsupported,
  VivaldiATBRuleSourceReadResultFailedSavingParsedRules,
  VivaldiATBRuleSourceReadResultFileTooBig,
};

typedef NS_ENUM(NSInteger, VivaldiATBRuleSourcePreviewResult) {
  VivaldiATBRuleSourcePreviewResultSuccess = 0,
  VivaldiATBRuleSourcePreviewResultFailed,
  VivaldiATBRuleSourcePreviewResultDownloadFailed,
  VivaldiATBRuleSourcePreviewResultReplaceFailed,
  VivaldiATBRuleSourcePreviewResultFileNotFound,
  VivaldiATBRuleSourcePreviewResultFileReadError,
  VivaldiATBRuleSourcePreviewResultFileUnsupported,
  VivaldiATBRuleSourcePreviewResultFileTooBig,
  VivaldiATBRuleSourcePreviewResultFailedSavingParsedRules,
};

@interface VivaldiATBRuleSourcePurposeModel : NSObject

@property(nonatomic, assign, readonly) VivaldiATBRuleSourcePurpose identifier;
// Localized title from the backend.
@property(nonatomic, copy, readonly) NSString* title;

- (instancetype)initWithIdentifier:(VivaldiATBRuleSourcePurpose)identifier
                             title:(NSString*)title NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface VivaldiATBRuleSourceSettings : NSObject

@property(nonatomic, assign, readonly) BOOL allowABPSnippets;
@property(nonatomic, assign, readonly) BOOL nakedHostnameIsPureHost;
@property(nonatomic, assign, readonly) BOOL useWholeDocumentAllow;
@property(nonatomic, assign, readonly) BOOL pureHostIsDocumentBlock;

- (instancetype)initWithAllowABPSnippets:(BOOL)allowABPSnippets
                 nakedHostnameIsPureHost:(BOOL)nakedHostnameIsPureHost
                   useWholeDocumentAllow:(BOOL)useWholeDocumentAllow
                 pureHostIsDocumentBlock:(BOOL)pureHostIsDocumentBlock
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface VivaldiATBRuleSourcePreviewParams : NSObject

@property(nonatomic, assign, readonly) uint32_t previewSourceID;
@property(nonatomic, copy, readonly) NSString* title;
@property(nonatomic, copy, readonly) NSString* sourceLocation;
@property(nonatomic, strong, readonly) VivaldiATBRuleSourceSettings* settings;

@property(nonatomic, assign) NSInteger validRules;
@property(nonatomic, assign) NSInteger invalidRules;
@property(nonatomic, assign) NSInteger unsupportedRules;
@property(nonatomic, copy, nullable) NSURL* homepageURL;
@property(nonatomic, strong, nullable) NSNumber* expiresInHours;
@property(nonatomic, copy, nullable) NSURL* licenseURL;
@property(nonatomic, strong, nullable) NSNumber* version;
// Remote URL, or nil for a local file.
@property(nonatomic, copy, nullable) NSURL* sourceURL;
// Backend-managed local copy used for the preview and eventual source.
@property(nonatomic, copy, nullable) NSURL* managedFileURL;

- (instancetype)initWithPreviewSourceID:(uint32_t)previewSourceID
                                  title:(NSString*)title
                         sourceLocation:(NSString*)sourceLocation
                               settings:(VivaldiATBRuleSourceSettings*)settings
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

// Source details shown before import.
@interface VivaldiATBRuleSourcePreview : NSObject

// Identifier of the disabled rule source used to create the preview.
@property(nonatomic, assign, readonly) uint32_t previewSourceID;
@property(nonatomic, copy, readonly) NSString* title;
@property(nonatomic, copy, readonly) NSString* sourceLocation;
@property(nonatomic, assign, readonly) NSInteger validRules;
@property(nonatomic, assign, readonly) NSInteger invalidRules;
@property(nonatomic, assign, readonly) NSInteger unsupportedRules;
@property(nonatomic, copy, readonly, nullable) NSURL* homepageURL;
@property(nonatomic, strong, readonly, nullable) NSNumber* expiresInHours;
@property(nonatomic, copy, readonly, nullable) NSURL* licenseURL;
@property(nonatomic, strong, readonly, nullable) NSNumber* version;
@property(nonatomic, strong, readonly) VivaldiATBRuleSourceSettings* settings;
@property(nonatomic, copy, readonly, nullable) NSURL* sourceURL;
@property(nonatomic, copy, readonly, nullable) NSURL* managedFileURL;

- (instancetype)initWithParams:(VivaldiATBRuleSourcePreviewParams*)params
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface VivaldiATBRuleSourceParams : NSObject

@property(nonatomic, assign, readonly) uint32_t sourceID;
@property(nonatomic, strong, readonly)
    VivaldiATBRuleSourcePurposeModel* purposeModel;
@property(nonatomic, assign, readonly) VivaldiATBRuleSourceListType listType;
@property(nonatomic, copy, readonly) NSString* title;
@property(nonatomic, copy, readonly) NSString* sourceLocation;
@property(nonatomic, strong, readonly) VivaldiATBRuleSourceSettings* settings;

@property(nonatomic, copy) NSString* listOrigin;
@property(nonatomic, copy, nullable) NSURL* mirroredFromURL;
@property(nonatomic, copy, nullable) NSURL* homepageURL;
@property(nonatomic, copy, nullable) NSString* sourceDescription;
@property(nonatomic, strong, nullable) NSNumber* matchesCurrentLocale;
@property(nonatomic, assign, getter=isRegional) BOOL regional;
@property(nonatomic, copy) NSArray<NSString*>* countryCodes;
@property(nonatomic, copy) NSArray<NSString*>* languageCodes;
@property(nonatomic, copy, nullable) NSDate* lastUpdated;
@property(nonatomic, assign, getter=isEnabled) BOOL enabled;
@property(nonatomic, assign, getter=isPreset) BOOL preset;
@property(nonatomic, assign, getter=isFetching) BOOL fetching;
@property(nonatomic, assign) VivaldiATBRuleSourceErrorLevel errorLevel;
@property(nonatomic, assign) VivaldiATBRuleSourceDownloadResult downloadResult;
@property(nonatomic, assign) VivaldiATBRuleSourceReadResult readResult;
@property(nonatomic, assign) NSInteger sortOrder;

- (instancetype)initWithSourceID:(uint32_t)sourceID
                    purposeModel:(VivaldiATBRuleSourcePurposeModel*)purposeModel
                        listType:(VivaldiATBRuleSourceListType)listType
                           title:(NSString*)title
                  sourceLocation:(NSString*)sourceLocation
                        settings:(VivaldiATBRuleSourceSettings*)settings
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

// Immutable rule-source model used by SwiftUI.
@interface VivaldiATBRuleSource : NSObject

@property(nonatomic, assign, readonly) uint32_t sourceID;
@property(nonatomic, strong, readonly)
    VivaldiATBRuleSourcePurposeModel* purposeModel;
@property(nonatomic, assign, readonly) VivaldiATBRuleSourceListType listType;
@property(nonatomic, copy, readonly) NSString* title;
// The configured download URL or local-file path.
@property(nonatomic, copy, readonly) NSString* sourceLocation;
// The URL for mirrored presets, or sourceLocation otherwise. This is
// the value presented by the "Copy List Origin" action.
@property(nonatomic, copy, readonly) NSString* listOrigin;
// Original URL from the list metadata.
@property(nonatomic, copy, readonly, nullable) NSURL* mirroredFromURL;
// Website from the list metadata.
@property(nonatomic, copy, readonly, nullable) NSURL* homepageURL;
@property(nonatomic, copy, readonly, nullable) NSString* sourceDescription;
@property(nonatomic, strong, readonly, nullable) NSNumber* matchesCurrentLocale;
// True for presets associated with at least one country or language.
@property(nonatomic, assign, readonly, getter=isRegional) BOOL regional;
@property(nonatomic, copy, readonly) NSArray<NSString*>* countryCodes;
@property(nonatomic, copy, readonly) NSArray<NSString*>* languageCodes;
// The last successful fetch/update time, or nil if the source has never
// updated successfully.
@property(nonatomic, copy, readonly, nullable) NSDate* lastUpdated;
@property(nonatomic, assign, readonly, getter=isEnabled) BOOL enabled;
@property(nonatomic, assign, readonly, getter=isPreset) BOOL preset;
@property(nonatomic, assign, readonly, getter=isFetching) BOOL fetching;
@property(nonatomic, assign, readonly)
    VivaldiATBRuleSourceErrorLevel errorLevel;
@property(nonatomic, assign, readonly)
    VivaldiATBRuleSourceDownloadResult downloadResult;
@property(nonatomic, assign, readonly)
    VivaldiATBRuleSourceReadResult readResult;
// Backend-provided order for preset sources. Custom sources sort last.
@property(nonatomic, assign, readonly) NSInteger sortOrder;
@property(nonatomic, strong, readonly) VivaldiATBRuleSourceSettings* settings;

- (instancetype)initWithParams:(VivaldiATBRuleSourceParams*)params
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface VivaldiATBRuleSourceSection : NSObject

@property(nonatomic, strong, readonly)
    VivaldiATBRuleSourcePurposeModel* purposeModel;
@property(nonatomic, copy, readonly) NSArray<VivaldiATBRuleSource*>* sources;

- (instancetype)initWithPurposeModel:
                    (VivaldiATBRuleSourcePurposeModel*)purposeModel
                             sources:(NSArray<VivaldiATBRuleSource*>*)sources
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_RULE_SOURCE_H_
