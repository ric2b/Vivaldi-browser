// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_UTILS_H_
#define COMPONENTS_AD_BLOCKER_CORE_UTILS_H_

#include "base/files/file_path.h"

namespace adblock_filter {
base::FilePath::StringViewType GetAdBlockerFolderName();

void MigrateRuleFilesFromDeprecatedFolders(
    base::FilePath adblocker_path,
    base::FilePath::StringViewType index_name,
    bool clear_compiled_rules);
}  // namespace adblock_filter
#endif  // COMPONENTS_AD_BLOCKER_CORE_UTILS_H_
