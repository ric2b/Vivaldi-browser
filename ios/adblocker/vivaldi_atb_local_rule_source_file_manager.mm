// Copyright 2026 Vivaldi Technologies. All rights reserved.

#import "ios/adblocker/vivaldi_atb_local_rule_source_file_manager.h"

#import "base/apple/foundation_util.h"
#import "base/files/file_util.h"

namespace {

base::FilePath BookmarkPathForSourceURL(NSURL* sourceURL) {
  return base::apple::NSURLToFilePath(sourceURL).ReplaceExtension(
      FILE_PATH_LITERAL("bookmark"));
}

NSData* CreateBookmarkData(NSURL* sourceURL) {
  // Security-scoped bookmark options are not available on iOS. A minimal
  // bookmark keeps access to a file selected from Files.
  NSError* error = nil;
  NSData* bookmarkData =
      [sourceURL bookmarkDataWithOptions:NSURLBookmarkCreationMinimalBookmark
          includingResourceValuesForKeys:nil
                           relativeToURL:nil
                                   error:&error];
  return error ? nil : bookmarkData;
}

bool WriteBookmarkData(NSData* bookmarkData,
                       const base::FilePath& bookmarkPath) {
  return bookmarkData &&
         [bookmarkData writeToURL:base::apple::FilePathToNSURL(bookmarkPath)
                          options:NSDataWritingAtomic
                            error:nil];
}

bool ReplaceManagedSource(NSURL* originalURL, NSURL* managedURL) {
  // The original may be managed by a file provider and change while it is
  // being read. Coordinate the read and only replace our copy after the new
  // file is fully copied.
  __block bool replaced = false;
  NSFileCoordinator* coordinator =
      [[NSFileCoordinator alloc] initWithFilePresenter:nil];
  NSError* coordinationError = nil;
  [coordinator
      coordinateReadingItemAtURL:originalURL
                         options:NSFileCoordinatorReadingWithoutChanges
                           error:&coordinationError
                      byAccessor:^(NSURL* coordinatedURL) {
                        const base::FilePath originalPath =
                            base::apple::NSURLToFilePath(coordinatedURL);
                        const base::FilePath managedPath =
                            base::apple::NSURLToFilePath(managedURL);
                        base::FilePath temporaryPath;
                        if (!base::CreateTemporaryFileInDir(
                                managedPath.DirName(), &temporaryPath)) {
                          return;
                        }
                        if (base::CopyFile(originalPath, temporaryPath)) {
                          replaced = base::ReplaceFile(temporaryPath,
                                                       managedPath, nullptr);
                        }
                        if (!replaced) {
                          base::DeleteFile(temporaryPath);
                          return;
                        }
                      }];
  return !coordinationError && replaced;
}

}  // namespace

@interface VivaldiATBLocalRuleSourceFileManager ()

@property(nonatomic, copy) NSURL* localSourcesDirectoryURL;

@end

@implementation VivaldiATBLocalRuleSourceFileManager

- (instancetype)initWithLocalSourcesDirectoryURL:(NSURL*)directoryURL {
  if ((self = [super init])) {
    _localSourcesDirectoryURL = directoryURL;
  }
  return self;
}

- (NSURL*)stageSourceAtURL:(NSURL*)sourceURL {
  const BOOL accessing = [sourceURL startAccessingSecurityScopedResource];
  if (!accessing) {
    return nil;
  }

  NSURL* managedURL = [self.localSourcesDirectoryURL
      URLByAppendingPathComponent:[NSUUID.UUID.UUIDString
                                      stringByAppendingPathExtension:@"txt"]];
  @try {
    const base::FilePath directory =
        base::apple::NSURLToFilePath(self.localSourcesDirectoryURL);
    if (!base::CreateDirectory(directory)) {
      return nil;
    }
    if (!ReplaceManagedSource(sourceURL, managedURL)) {
      [self deleteSourceAtURL:managedURL];
      return nil;
    }
    if (!WriteBookmarkData(CreateBookmarkData(sourceURL),
                           BookmarkPathForSourceURL(managedURL))) {
      [self deleteSourceAtURL:managedURL];
      return nil;
    }
    return managedURL;
  } @finally {
    [sourceURL stopAccessingSecurityScopedResource];
  }
}

- (BOOL)refreshSourceAtURL:(NSURL*)managedSourceURL {
  const base::FilePath bookmarkPath =
      BookmarkPathForSourceURL(managedSourceURL);
  if (!base::PathExists(bookmarkPath)) {
    return NO;
  }

  NSData* bookmarkData =
      [NSData dataWithContentsOfURL:base::apple::FilePathToNSURL(bookmarkPath)];
  BOOL bookmarkIsStale = NO;
  NSError* resolutionError = nil;
  NSURLBookmarkResolutionOptions resolutionOptions =
      NSURLBookmarkResolutionWithoutUI |
      NSURLBookmarkResolutionWithoutImplicitStartAccessing;
  NSURL* originalURL = bookmarkData
                           ? [NSURL URLByResolvingBookmarkData:bookmarkData
                                                       options:resolutionOptions
                                                 relativeToURL:nil
                                           bookmarkDataIsStale:&bookmarkIsStale
                                                         error:&resolutionError]
                           : nil;
  if (!originalURL || resolutionError ||
      ![originalURL startAccessingSecurityScopedResource]) {
    return NO;
  }

  @try {
    if (bookmarkIsStale &&
        !WriteBookmarkData(CreateBookmarkData(originalURL), bookmarkPath)) {
      return NO;
    }
    return ReplaceManagedSource(originalURL, managedSourceURL);
  } @finally {
    [originalURL stopAccessingSecurityScopedResource];
  }
}

- (BOOL)isManagedSourceURL:(NSURL*)sourceURL {
  const base::FilePath directory =
      base::apple::NSURLToFilePath(self.localSourcesDirectoryURL);
  return directory.IsParent(base::apple::NSURLToFilePath(sourceURL));
}

- (void)deleteSourceAtURL:(NSURL*)sourceURL {
  if (![self isManagedSourceURL:sourceURL]) {
    return;
  }
  base::DeleteFile(base::apple::NSURLToFilePath(sourceURL));
  base::DeleteFile(BookmarkPathForSourceURL(sourceURL));
}

@end
