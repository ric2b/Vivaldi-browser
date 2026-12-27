// Copyright (c) 2013 Vivaldi Technologies AS. All rights reserved

#include <string>
#include <vector>

#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/common/importer/importer_bridge.h"
#include "components/user_data_importer/common/imported_bookmark_entry.h"

#include "app/vivaldi_resources.h"
#include "importer/chromium_importer.h"

#include "importer/import_error_utils.h"
#include "importer/viv_import_result.h"

#include "components/strings/grit/components_strings.h"
#include "ui/base/l10n/l10n_util.h"

namespace {

const char kNameKey[] = "name";
const char kTypeKey[] = "type";
const char kURLKey[] = "url";
const char kTypeFolder[] = "folder";
const char kChildrenKey[] = "children";
const char kTypeURL[] = "url";

class ChromeBookmarkReader {
 public:
  ChromeBookmarkReader() = default;
  ~ChromeBookmarkReader() = default;
  ChromeBookmarkReader(const ChromeBookmarkReader&) = delete;
  ChromeBookmarkReader& operator=(const ChromeBookmarkReader&) = delete;

  /// @return Success result if ok, Error result with message otherwise.
  ImportResult LoadFile(const base::FilePath& file);

  const std::vector<user_data_importer::ImportedBookmarkEntry>& Bookmarks()
      const {
    return bookmarks_;
  }

 private:
  void DecodeNode(const base::DictValue& dict, bool in_toolbar);

  std::vector<std::u16string> current_folder_;
  std::vector<user_data_importer::ImportedBookmarkEntry> bookmarks_;
};

ImportResult ChromeBookmarkReader::LoadFile(const base::FilePath& file) {
  base::Value root_value;
  auto result = ImportFileOperations::ParseJsonFile(
      file, &root_value, IDS_IMPORT_ERROR_BOOKMARK_FILE_NOT_FOUND,
      IDS_IMPORT_ERROR_INVALID_BOOKMARK_FILE,
      IDS_IMPORT_ERROR_INVALID_BOOKMARK_FILE);
  if (!result.has_value()) {
    return result;
  }

  base::DictValue* root_dict = root_value.GetIfDict();
  if (!root_dict)
    return import_result::Error(IDS_IMPORT_ERROR_INVALID_BOOKMARK_FILE);

  const base::DictValue* roots = root_dict->FindDict("roots");
  if (!roots)
    return import_result::Error(IDS_IMPORT_ERROR_INVALID_BOOKMARK_FILE);

  auto decode_named_folder = [&](const base::DictValue& parent,
                                 std::string_view folder_name,
                                 bool in_toolbar) -> void {
    if (const base::DictValue* dict = parent.FindDict(folder_name)) {
      DecodeNode(*dict, in_toolbar);
    }
  };

  // Decode bookmark bar content directly into the toolbar.
  if (const base::DictValue* bar = roots->FindDict("bookmark_bar")) {
    if (const base::ListValue* children = bar->FindList(kChildrenKey)) {
      const std::string* bar_name = bar->FindString(kNameKey);
      current_folder_.push_back(
          bar_name ? base::UTF8ToUTF16(*bar_name)
                   : l10n_util::GetStringUTF16(IDS_BOOKMARK_BAR_FOLDER_NAME));
      for (const auto& child_value : *children) {
        if (const base::DictValue* child = child_value.GetIfDict()) {
          DecodeNode(*child, true);
        }
      }
      current_folder_.pop_back();
    }
  }
  decode_named_folder(*roots, "other", false);

  // Opera 20+ uses a custom root.
  if (const base::DictValue* custom_root = roots->FindDict("custom_root")) {
    decode_named_folder(*custom_root, "unsorted", false);
    decode_named_folder(*custom_root, "speedDial", false);
    decode_named_folder(*custom_root, "trash", false);
    decode_named_folder(*custom_root, "userRoot", false);
  }

  return import_result::Success();
}

void ChromeBookmarkReader::DecodeNode(const base::DictValue& dict,
                                      bool in_toolbar) {
  const std::string* type_string = dict.FindString(kTypeKey);
  if (!type_string)
    return;

  bool is_folder;
  if (*type_string == kTypeURL) {
    is_folder = false;
  } else if (*type_string == kTypeFolder) {
    is_folder = true;
  } else {
    return;
  }

  const base::ListValue* children = nullptr;
  if (is_folder) {
    children = dict.FindList(kChildrenKey);
    // Skip empty folders.
    if (!children || children->empty())
      return;
  }

  const std::string* url = nullptr;
  if (!is_folder) {
    url = dict.FindString(kURLKey);
  }

  std::u16string name;
  if (const std::string* name_utf8 = dict.FindString(kNameKey)) {
    name = base::UTF8ToUTF16(*name_utf8);
  } else if (url) {
    name = base::UTF8ToUTF16(*url);
  }

  const std::string* description = dict.FindString("description");

  double created_time = 0;
  if (const std::string* s = dict.FindString("created")) {
    if (!base::StringToDouble(*s, &created_time)) {
      created_time = 0;
    }
  }

  const std::string* nickname = nullptr;
  if (dict.FindDict("meta_info")) {
    nickname = dict.FindString("Nickname");
  }

  user_data_importer::ImportedBookmarkEntry entry;
  entry.in_toolbar = in_toolbar;
  entry.is_folder = is_folder;
  entry.title = name;
  entry.nickname = nickname ? *nickname : std::string();
  entry.description = description ? *description : std::string();
  entry.path = current_folder_;
  entry.url = GURL(url ? *url : std::string());
  entry.creation_time = base::Time::FromTimeT(created_time);

  bookmarks_.push_back(entry);

  if (is_folder) {
    current_folder_.push_back(name);

    for (auto& child_value : *children) {
      if (const base::DictValue* child = child_value.GetIfDict()) {
        DecodeNode(*child, in_toolbar);
      }
    }
    current_folder_.pop_back();
  }
}

}  // namespace

ImportResult ChromiumImporter::ImportBookMarks() {
  const base::FilePath files[] = {profile_dir_.AppendASCII("Bookmarks"),
                                  profile_dir_.AppendASCII("AccountBookmarks")};

  ChromeBookmarkReader reader;
  bool found_any = false;
  for (const base::FilePath& file : files) {
    if (!base::PathExists(file)) {
      continue;
    }
    found_any = true;
    auto result = reader.LoadFile(file);
    if (!result.has_value()) {
      return result;
    }
  }

  if (!found_any) {
    return import_result::Error(IDS_IMPORT_ERROR_BOOKMARK_FILE_NOT_FOUND);
  }

  if (!reader.Bookmarks().empty() && !cancelled()) {
    const std::u16string& first_folder_name =
        bridge_->GetLocalizedString(IDS_IMPORTED_BOOKMARKS);

    bridge_->AddBookmarks(reader.Bookmarks(), first_folder_name);
  }

  return import_result::Success();
}
