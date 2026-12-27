// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/utils.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "components/ad_blocker/core/adblock_rule_source_impl.h"

namespace {
constexpr base::FilePath::StringViewType kAdBlockerFolder =
    FILE_PATH_LITERAL("AdBlockRules");
}  // namespace

namespace adblock_filter {
base::FilePath::StringViewType GetAdBlockerFolderName() {
  return kAdBlockerFolder;
}

void MigrateRuleFilesFromDeprecatedFolders(
    base::FilePath adblocker_path,
    base::FilePath::StringViewType index_name,
    bool clear_compiled_rules) {
  constexpr base::FilePath::StringViewType kTrackingRulesFolder =
      FILE_PATH_LITERAL("TrackerBlocking");

  constexpr base::FilePath::StringViewType kAdBlockingRulesFolder =
      FILE_PATH_LITERAL("AdBlocking");

  for (const auto folder : {kTrackingRulesFolder, kAdBlockingRulesFolder}) {
    base::FilePath group_folder = adblocker_path.Append(folder);

    // Delete the old index. It needs to be rebuilt anyway
    DeleteFile(group_folder.Append(index_name));
    base::FileEnumerator files(group_folder, false,
                               base::FileEnumerator::FileType::FILES);

    files.ForEach(
        [&adblocker_path, clear_compiled_rules](const base::FilePath& path) {
          base::FilePath file_name = path.BaseName();
          std::string file_name_str = path.BaseName().MaybeAsASCII();
          if (file_name.empty()) {
            return;
          }

          std::string_view file_name_view(file_name_str);

          bool delete_file = clear_compiled_rules;
          if (file_name_view.ends_with(RuleSourceImpl::kDownloadedSuffix)) {
            file_name_view.remove_suffix(
                RuleSourceImpl::kDownloadedSuffix.length());
            delete_file = false;
          }

          if (file_name_view.ends_with(RuleSourceImpl::kTrackerInfosSuffix)) {
            file_name_view.remove_suffix(
                RuleSourceImpl::kTrackerInfosSuffix.length());
            delete_file = true;
          }

          while (!file_name_view.empty()) {
            if (!base::IsAsciiDigit(file_name_view.front())) {
              // We do not recognize this file. Leave it where it is.
              return;
            }

            file_name_view.remove_prefix(1);
          }

          if (delete_file) {
            base::DeleteFile(path);
          } else {
            base::Move(path, adblocker_path.Append(file_name));
          }
        });

    // The folder should be empty now, so removing it should work. If any other
    // file got placed in there, then we are happy to leave it be.
    DeleteFile(group_folder);
  }
}
}  // namespace adblock_filter
