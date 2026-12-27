// Copyright 2026 Vivaldi Technologies. All rights reserved.

#ifndef IOS_ADBLOCKER_VIVALDI_ATB_LOCAL_RULE_SOURCE_FILE_MANAGER_H_
#define IOS_ADBLOCKER_VIVALDI_ATB_LOCAL_RULE_SOURCE_FILE_MANAGER_H_

#import <Foundation/Foundation.h>

// Owns the files and security-scoped bookmarks used by local rule sources.
// Methods that access the file system must be called off the main thread.
@interface VivaldiATBLocalRuleSourceFileManager : NSObject

- (instancetype)initWithLocalSourcesDirectoryURL:(NSURL*)directoryURL
    NS_DESIGNATED_INITIALIZER;

- (instancetype)init NS_UNAVAILABLE;

// Copies `sourceURL` into the managed directory and saves a bookmark to the
// original file. Returns the managed copy URL when both operations succeed.
- (NSURL*)stageSourceAtURL:(NSURL*)sourceURL;

// Updates a managed copy from the original file represented by its bookmark.
- (BOOL)refreshSourceAtURL:(NSURL*)managedSourceURL;

- (BOOL)isManagedSourceURL:(NSURL*)sourceURL;
- (void)deleteSourceAtURL:(NSURL*)sourceURL;

@end

#endif  // IOS_ADBLOCKER_VIVALDI_ATB_LOCAL_RULE_SOURCE_FILE_MANAGER_H_
