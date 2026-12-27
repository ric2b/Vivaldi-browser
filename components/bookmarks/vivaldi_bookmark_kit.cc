// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/bookmarks/vivaldi_bookmark_kit.h"

#include <string>

#include "base/functional/callback.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_codec.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_storage.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/browser/titled_url_index.h"
#include "ui/base/models/tree_node_iterator.h"

namespace bookmarks {

namespace {

// Copied from the Chromium BookmarkModel class (.cc) for convenience.
BookmarkNode* AsMutableNode(const BookmarkNode* node) {
  return const_cast<BookmarkNode*>(node);
}

// Helper function, extracts prefix and uniqueness number for a nickname.
// For nicknames without a dot or that don't have a valid number after it,
// this sets prefix to the original str and num to 0.
// Otherwise it will put string before last . into prefix and num
// will contain the numerical conversion of number after the dot.
void ExtractNickPrefixAndNumber(const std::string& str,
                                std::string* prefix,
                                int* num) {
  // Default prefix and number
  *prefix = str;
  *num = 0;

  // Extract prefix and number from the string
  size_t dotPos = str.find_last_of('.');
  if (dotPos != std::string::npos) {
    *prefix = str.substr(0, dotPos);
    if (!base::StringToInt(str.substr(dotPos + 1), num)) {
      // not a number. leave nickname whole, set the num to 0
      *prefix = str;
      *num = 0;
    }
  }
}

}  // namespace

// Helper to access BookmarkModel private members
class VivaldiBookmarkModelFriend {
 public:
  // Android-specific method to change meta that also affect url index
  static void SetNodeMetaInfoWithIndexChange(BookmarkModel* model,
                                             const BookmarkNode* node,
                                             const std::string& key,
                                             const std::string& value) {
    // NOTE(igor@vivaldi.com): Follow BookmarkModel::SetTitle().
    DCHECK(node);

    std::string old_value;
    node->GetMetaInfo(key, &old_value);
    if (value == old_value)
      return;

    for (BookmarkModelObserver& observer : model->observers_) {
      observer.OnWillChangeBookmarkNode(node);
    }

    if (node->is_url()) {
      model->titled_url_index_->Remove(node);
    }
    if (!value.empty()) {
      AsMutableNode(node)->SetMetaInfo(key, value);
    } else {
      AsMutableNode(node)->DeleteMetaInfo(key);
    }
    if (node->is_url()) {
      model->titled_url_index_->Add(node);
    }

    if (model->local_or_syncable_store_) {
      model->local_or_syncable_store_->ScheduleSave();
    }

    if (model->account_store_) {
      model->account_store_->ScheduleSave();
    }

    for (BookmarkModelObserver& observer : model->observers_) {
      observer.BookmarkNodeChanged(node);
    }
  }
};

}  // namespace bookmarks

namespace vivaldi_bookmark_kit {

bool ScopedBookmarkUpdateActive::active_ = false;

ScopedBookmarkUpdateActive::ScopedBookmarkUpdateActive() {
  CHECK(!active_);
  active_ = true;
}

ScopedBookmarkUpdateActive::~ScopedBookmarkUpdateActive() {
  CHECK(active_);
  active_ = false;
}

using bookmarks::VivaldiBookmarkModelFriend;

namespace {

class BookmarkModelLoadWaiter : public bookmarks::BaseBookmarkModelObserver {
 public:
  BookmarkModelLoadWaiter(bookmarks::BookmarkModel* bookmark_model,
                          RunAfterModelLoadCallback callback)
      : callback_(std::move(callback)), bookmark_model_(bookmark_model) {
    bookmark_model_->AddObserver(this);
  }
  BookmarkModelLoadWaiter(const BookmarkModelLoadWaiter&) = delete;
  BookmarkModelLoadWaiter& operator=(const BookmarkModelLoadWaiter&) = delete;

 private:
  ~BookmarkModelLoadWaiter() override {
    if (bookmark_model_) {
      bookmark_model_->RemoveObserver(this);
    }
  }

  // bookmarks::BaseBookmarkModelObserver:
  void BookmarkModelChanged() override {}

  void BookmarkModelLoaded(bool ids_reassigned) override {
    bookmark_model_->RemoveObserver(this);
    RunAfterModelLoadCallback callback = std::move(callback_);
    const raw_ptr<bookmarks::BookmarkModel> model = std::move(bookmark_model_);
    delete this;
    std::move(callback).Run(model);
  }

  void BookmarkModelBeingDeleted() override {
    // The model can be deleted before AfterBookmarkModelLoaded is called.
    // Ensure that we do not leak this and prevent AfterBookmarkModelLoaded from
    // being called.
    RunAfterModelLoadCallback callback = std::move(callback_);
    delete this;
    LOG(ERROR) << "Model was deleted";
    std::move(callback).Run(nullptr);
  }

  RunAfterModelLoadCallback callback_;
  const raw_ptr<bookmarks::BookmarkModel> bookmark_model_;
};

// Struct holding std::string constants with names that we use to get/set values
// from bookmark meta data. This avoids running string destructors at shutdown.
struct VivaldiMetaNames {
  // meta data keys
  const std::string speeddial = "Speeddial";
  const std::string bookmarkbar = "Bookmarkbar";
  const std::string nickname = "Nickname";
  const std::string description = "Description";
  const std::string partner = "Partner";
  const std::string removed_partner_list = "RemovedPartnerList";
  const std::string removed_partner = "RemovedPartner";
  const std::string thumbnail = "Thumbnail";
  const std::string theme_color = "ThemeColor";
  const std::string display_url = "DisplayURL";

  // values stored in the node
  const std::string true_value = "true";
  const std::u16string tripple_dash = u"---";
  const std::string separator = "separator";
};

const VivaldiMetaNames& GetMetaNames() {
  static base::NoDestructor<VivaldiMetaNames> instance;
  return *instance;
}

const std::string& GetMetaString(const BookmarkNode::MetaInfoMap& meta_info_map,
                                 const std::string& key) {
  auto i = meta_info_map.find(key);
  if (i == meta_info_map.end())
    return base::EmptyString();
  return i->second;
}

const std::string& GetMetaString(const BookmarkNode* node,
                                 const std::string& key) {
  DCHECK(node);
  if (const BookmarkNode::MetaInfoMap* meta_info_map = node->GetMetaInfoMap()) {
    return GetMetaString(*meta_info_map, key);
  }
  return base::EmptyString();
}

bool GetMetaBool(const BookmarkNode* node, const std::string& key) {
  const std::string& value = GetMetaString(node, key);
  return value == GetMetaNames().true_value;
}

void SetMetaBool(BookmarkNode::MetaInfoMap* map,
                 const std::string& key,
                 bool value) {
  if (value) {
    (*map)[key] = GetMetaNames().true_value;
  } else {
    map->erase(key);
  }
}

void SetMetaString(BookmarkNode::MetaInfoMap* map,
                   const std::string& key,
                   const std::string& value) {
  if (!value.empty()) {
    (*map)[key] = value;
  } else {
    map->erase(key);
  }
}

}  // namespace

void RunAfterModelLoad(bookmarks::BookmarkModel* model,
                       RunAfterModelLoadCallback callback) {
  if (!model || model->loaded()) {
    std::move(callback).Run(model);
    return;
  }
  // waiter will be deleted after receiving BookmarkModelLoaded or
  // BookmarkModelBeingDeleted notifications.
  new BookmarkModelLoadWaiter(model, std::move(callback));
}

const std::string& ThumbnailString() {
  return GetMetaNames().thumbnail;
}

CustomMetaInfo::CustomMetaInfo() = default;
CustomMetaInfo::~CustomMetaInfo() = default;

void CustomMetaInfo::SetMap(const BookmarkNode::MetaInfoMap& map) {
  map_ = map;
}

void CustomMetaInfo::Clear() {
  map_.clear();
}

void CustomMetaInfo::SetSpeeddial(bool speeddial) {
  SetMetaBool(&map_, GetMetaNames().speeddial, speeddial);
}

void CustomMetaInfo::SetBookmarkbar(bool bookmarkbar) {
  SetMetaBool(&map_, GetMetaNames().bookmarkbar, bookmarkbar);
}

void CustomMetaInfo::SetNickname(const std::string& nickname) {
  SetMetaString(&map_, GetMetaNames().nickname, nickname);
}

void CustomMetaInfo::SetDescription(const std::string& description) {
  SetMetaString(&map_, GetMetaNames().description, description);
}

void CustomMetaInfo::SetPartner(const base::Uuid& partner) {
  SetMetaString(&map_, GetMetaNames().partner, partner.AsLowercaseString());
}

void CustomMetaInfo::SetRemovedPartnerListFolder() {
  SetMetaBool(&map_, GetMetaNames().removed_partner_list, true);
}

void CustomMetaInfo::SetRemovedPartner(const base::Uuid& partner) {
  SetMetaString(&map_, GetMetaNames().removed_partner,
                partner.AsLowercaseString());
}

void CustomMetaInfo::SetThumbnail(const std::string& thumbnail) {
  SetMetaString(&map_, GetMetaNames().thumbnail, thumbnail);
}

void CustomMetaInfo::SetDisplayUrl(const GURL& display_url) {
  SetMetaString(&map_, GetMetaNames().display_url,
                display_url.is_valid() ? display_url.spec() : "");
}

bool GetSpeeddial(const BookmarkNode* node) {
  return GetMetaBool(node, GetMetaNames().speeddial);
}

bool GetBookmarkbar(const BookmarkNode* node) {
  return GetMetaBool(node, GetMetaNames().bookmarkbar);
}

const std::string& GetNickname(const BookmarkNode* node) {
  return GetMetaString(node, GetMetaNames().nickname);
}

const std::string& GetDescription(const BookmarkNode* node) {
  return GetMetaString(node, GetMetaNames().description);
}

const std::string& GetDisplayURL(const BookmarkNode* node) {
  return GetMetaString(node, GetMetaNames().display_url);
}

SkColor GetThemeColor(const BookmarkNode* node) {
  std::string theme_color_str = GetMetaString(node, GetMetaNames().theme_color);
  if (theme_color_str.empty())
    return SK_ColorTRANSPARENT;

  SkColor theme_color;
  if (!base::StringToUint(theme_color_str, &theme_color))
    return SK_ColorTRANSPARENT;
  return theme_color;
}

std::string GetThemeColorForCSS(const BookmarkNode* node) {
  SkColor theme_color = GetThemeColor(node);
  if (theme_color == SK_ColorTRANSPARENT)
    return "";

  std::vector<uint8_t> theme_rgb;
  theme_rgb.push_back(SkColorGetR(theme_color));
  theme_rgb.push_back(SkColorGetG(theme_color));
  theme_rgb.push_back(SkColorGetB(theme_color));

  return std::string("#") + base::HexEncode(theme_rgb);
}

const base::Uuid GetPartner(const BookmarkNode::MetaInfoMap& meta_info_map) {
  base::Uuid partner_id;
  const std::string& partner_string =
      GetMetaString(meta_info_map, GetMetaNames().partner);
  if (!partner_string.empty()) {
    partner_id = base::Uuid::ParseCaseInsensitive(partner_string);
    if (!partner_id.is_valid()) {
      LOG(ERROR) << "Invalid Uuid as a partner id - " << partner_string;
    }
  }
  return partner_id;
}

const base::Uuid GetPartner(const BookmarkNode* node) {
  base::Uuid partner_id;
  const std::string& partner_string =
      GetMetaString(node, GetMetaNames().partner);
  if (!partner_string.empty()) {
    partner_id = base::Uuid::ParseCaseInsensitive(partner_string);
    if (!partner_id.is_valid()) {
      LOG(ERROR) << "Invalid Uuid as a partner id - " << partner_string;
    }
  }
  return partner_id;
}

const base::Uuid GetRemovedPartnerUuid(const BookmarkNode* node) {
  base::Uuid partner_id;
  const std::string& partner_string =
      GetMetaString(node, GetMetaNames().removed_partner);
  if (!partner_string.empty()) {
    partner_id = base::Uuid::ParseCaseInsensitive(partner_string);
    if (!partner_id.is_valid()) {
      LOG(ERROR) << "Invalid Uuid as a partner id - " << partner_string;
    }
  }
  return partner_id;
}

const std::string& GetThumbnail(const BookmarkNode* node) {
  return GetMetaString(node, GetMetaNames().thumbnail);
}

const std::string& GetThumbnail(
    const BookmarkNode::MetaInfoMap& meta_info_map) {
  return GetMetaString(meta_info_map, GetMetaNames().thumbnail);
}

bool IsSeparator(const BookmarkNode* node) {
  // TODO(espen@vivaldi.com): Add separator flag to node. Needed many places.
  return node->GetTitle() == GetMetaNames().tripple_dash &&
         GetDescription(node) == GetMetaNames().separator;
}

bool IsTrash(const BookmarkNode* node) {
  return node->type() == bookmarks::BookmarkNode::TRASH;
}

bool IsRemovedPartnerListFolder(const BookmarkNode* node) {
  return GetMetaBool(node, GetMetaNames().removed_partner_list);
}

bool IsRemovedPartnerListNode(const BookmarkNode* node) {
  return IsRemovedPartnerListFolder(node) ||
         !GetMetaString(node, GetMetaNames().removed_partner).empty();
}

bool DoesNickExists(const BookmarkModel* model,
                    const std::string& nickname,
                    const BookmarkNode* updated_node) {
  ui::TreeNodeIterator<const BookmarkNode> iterator(model->root_node());
  while (iterator.has_next()) {
    const BookmarkNode* node = iterator.Next();
    if (GetNickname(node) == nickname && node != updated_node)
      return true;
  }
  return false;
}

bool SuggestUniqueNick(const BookmarkModel* model,
                       const std::string& nickname,
                       const BookmarkNode* updated_node,
                       std::string* unique_nickname) {
  bool found =
      false;  // If we encountered the same nick, we will solve uniqueness.
  std::string nick_prefix;
  int nick_num;
  bookmarks::ExtractNickPrefixAndNumber(nickname, &nick_prefix, &nick_num);
  int nick_max = nick_num;  // will be updated to new one in case of conflict

  ui::TreeNodeIterator<const BookmarkNode> iterator(model->root_node());
  while (iterator.has_next()) {
    const BookmarkNode* node = iterator.Next();
    auto current_nick = GetNickname(node);

    // Skip if this is the updated node. This allows us to re-set the same
    // nickname without conflicts.
    if (node == updated_node) {
      continue;
    }

    if (current_nick == nickname) {
      found = true;
    }

    std::string prefix;
    int num;
    bookmarks::ExtractNickPrefixAndNumber(current_nick, &prefix, &num);

    // Nickname has the same prefix, we have to remember the numbering.
    if (prefix == nick_prefix) {
      // We add 1 here to have unique number again in case of collision.
      nick_max = std::max(nick_max, num + 1);
    }
  }

  // The nickname was not found at all?
  if (!found) {
    *unique_nickname = nickname;  // does not exist. Return verbatim.
    return false;
  } else {
    // Suggest a new unique one based on the maximum found before.
    *unique_nickname = nick_prefix + "." + std::to_string(nick_max);
    return true;
  }
}

bool SetBookmarkThumbnail(BookmarkModel* model,
                          int64_t bookmark_id,
                          const std::string& url) {
  // model should be loaded as bookmark_id comes from it.
  DCHECK(model->loaded());
  const BookmarkNode* node = bookmarks::GetBookmarkNodeByID(model, bookmark_id);
  if (!node) {
    LOG(ERROR) << "Failed to locate bookmark with id " << bookmark_id;
    return false;
  }
  if (model->is_permanent_node(node)) {
    LOG(ERROR) << "Cannot modify special bookmark " << bookmark_id;
    return false;
  }
  model->SetNodeMetaInfo(node, GetMetaNames().thumbnail, url);
  return true;
}

void RemovePartnerId(BookmarkModel* model, const BookmarkNode* node) {
  model->DeleteNodeMetaInfo(node, GetMetaNames().partner);
}

// Android and iOS specific functions
const BookmarkNode* GetStartPageNode(BookmarkModel* model) {
  if (!model)
    return nullptr;

  std::vector<const BookmarkNode*> root_nodes = GetRootNodes(model);
  if (root_nodes.empty())
    return nullptr;

  for (const BookmarkNode* root_node : root_nodes) {
    if (!root_node || root_node->children().empty())
      continue;

    const BookmarkNode* result = FindStartPageNode(root_node);
    if (result)
      return result;
  }

  return nullptr;
}

const BookmarkNode* GetOrCreateStartPageNode(BookmarkModel* model,
                                             const std::u16string& node_title) {
  const BookmarkNode* startPageNode = GetStartPageNode(model);

  if (startPageNode)
    return startPageNode;

  if (!model)
    return nullptr;

  const BookmarkNode* bookmarkBarNode = model->bookmark_bar_node();

  startPageNode = model->AddFolder(
      bookmarkBarNode, bookmarkBarNode->children().size(), node_title);
  SetNodeSpeeddial(model, startPageNode, true);

  return startPageNode;
}

bool IsURLAddedToStartPage(BookmarkModel* model, const GURL& url) {
  const BookmarkNode* start_page_node = GetStartPageNode(model);
  return IsURLAddedToNode(model, start_page_node, url);
}

bool IsURLAddedToNode(BookmarkModel* model,
                      const BookmarkNode* node,
                      const GURL& url) {
  if (!node) {
    return false;
  }
  // Get all nodes where the URL is added.
  std::vector<raw_ptr<const BookmarkNode, VectorExperimental>> nodes =
      model->GetNodesByURL(url);

  // Check if any of the found nodes have the start page node as their parent.
  for (const auto& node_ptr : nodes) {
    const BookmarkNode* added_node = node_ptr.get();
    if (added_node && added_node->parent() == node &&
        !model->client()->IsNodeManaged(added_node)) {
      return true;
    }
  }
  return false;
}

bool IsDirectChildOfRoot(BookmarkModel* model, const BookmarkNode* node) {
  if (!model || !node)
    return false;

  std::vector<const BookmarkNode*> root_nodes = GetRootNodes(model);
  if (root_nodes.empty())
    return false;

  for (const BookmarkNode* root_node : root_nodes) {
    if (!root_node || root_node->children().empty())
      continue;
    return node && node->parent() == root_node;
  }

  return false;
}

bool IsChildOfTrashNode(BookmarkModel* model, const BookmarkNode* node) {
  const BookmarkNode* trash_node = model->trash_node();

  if (!node)
    return false;

  const BookmarkNode* current = node;
  const BookmarkNode* parent = current->parent();

  while (parent != nullptr) {
    if (parent == trash_node)
      return true;

    current = parent;
    parent = current->parent();
  }

  return false;
}

std::vector<const BookmarkNode*> GetRootNodes(BookmarkModel* model) {
  std::vector<const BookmarkNode*> root_nodes;
  if (!model)
    return root_nodes;

  const BookmarkNode* bookmark_bar_node = model->bookmark_bar_node();
  if (bookmark_bar_node && !bookmark_bar_node->children().empty())
    root_nodes.push_back(bookmark_bar_node);

  const BookmarkNode* mobile_node = model->mobile_node();
  if (mobile_node && !mobile_node->children().empty())
    root_nodes.push_back(mobile_node);

  const BookmarkNode* other_node = model->other_node();
  if (other_node && !other_node->children().empty())
    root_nodes.push_back(other_node);

  return root_nodes;
}

const BookmarkNode* FindStartPageNode(const BookmarkNode* node) {
  if (!node || IsTrash(node))
    return nullptr;

  if (GetSpeeddial(node) && !IsSeparator(node)) {
    return node;
  }

  for (const auto& child : node->children()) {
    const BookmarkNode* result = FindStartPageNode(child.get());
    if (result)
      return result;
  }
  return nullptr;
}

void SetNodeNickname(BookmarkModel* model,
                     const BookmarkNode* node,
                     const std::string& nickname) {
  VivaldiBookmarkModelFriend::SetNodeMetaInfoWithIndexChange(
      model, node, GetMetaNames().nickname, nickname);
}

void SetNodeDescription(BookmarkModel* model,
                        const BookmarkNode* node,
                        const std::string& description) {
  VivaldiBookmarkModelFriend::SetNodeMetaInfoWithIndexChange(
      model, node, GetMetaNames().description, description);
}

void SetNodeDisplayURL(BookmarkModel* model,
                       const BookmarkNode* node,
                       const std::string& url) {
  VivaldiBookmarkModelFriend::SetNodeMetaInfoWithIndexChange(
      model, node, GetMetaNames().display_url, url);
}

void SetNodeSpeeddial(BookmarkModel* model,
                      const BookmarkNode* node,
                      bool speeddial) {
  // Use Chromium implementation as URL index does not depends on the speeddial
  // status.
  if (speeddial) {
    model->SetNodeMetaInfo(node, GetMetaNames().speeddial,
                           GetMetaNames().true_value);
  } else {
    model->DeleteNodeMetaInfo(node, GetMetaNames().speeddial);
  }
}

void SetNodeThumbnail(BookmarkModel* model,
                      const BookmarkNode* node,
                      const std::string& thumbnail) {
  VivaldiBookmarkModelFriend::SetNodeMetaInfoWithIndexChange(
      model, node, GetMetaNames().thumbnail, thumbnail);
}

void SetNodeThemeColor(BookmarkModel* model,
                       const BookmarkNode* node,
                       SkColor theme_color) {
  model->SetNodeMetaInfo(node, GetMetaNames().theme_color,
                         base::NumberToString(theme_color));
}

bool WriteBookmarkData(const base::DictValue& value,
                       BookmarkWriteFunc write_func,
                       BookmarkWriteFunc write_func_att) {
  static const char kNickLabel[] = "\" NICKNAME=\"";
  static const char kDescriptionLabel[] = "\" DESCRIPTION=\"";
  static const char kSpeedDialLabel[] = "\" SPEEDDIAL=\"";

  const base::DictValue* meta_info =
      value.FindDict(bookmarks::BookmarkCodec::kMetaInfo);
  if (!meta_info)
    return true;

  const std::string* nick_name = meta_info->FindString(GetMetaNames().nickname);
  const std::string* description =
      meta_info->FindString(GetMetaNames().description);
  const std::string* speed_dial =
      meta_info->FindString(GetMetaNames().speeddial);

  const auto escape_string_and_write = [&](const std::string* str,
                                           const auto label) {
    if (!str) {
      return false;
    }

    const auto escaped = base::EscapeForHTML(*str);
    std::string one_lined_escaped;
    base::ReplaceChars(escaped, "\n", "<br>", &one_lined_escaped);
    return write_func.Run(label) && write_func_att.Run(one_lined_escaped);
  };

  if (nick_name && !escape_string_and_write(nick_name, kNickLabel)) {
    return false;
  }

  if (description && !escape_string_and_write(description, kDescriptionLabel)) {
    return false;
  }

  if (speed_dial && *speed_dial == GetMetaNames().true_value &&
      (!write_func.Run(kSpeedDialLabel) ||
       !write_func_att.Run(GetMetaNames().true_value))) {
    return false;
  }

  return true;
}

void ReadBookmarkAttributes(BookmarkAttributeReadFunc GetAttribute,
                            CodePagetoUTF16Func CodePagetoUTF16,
                            std::u16string* nickname,
                            std::u16string* description,
                            bool* is_speeddial_folder) {
  static const char kNickAttrName[] = "NICKNAME";
  static const char kDescriptionAttrName[] = "DESCRIPTION";
  static const char kSpeedDialAttrName[] = "SPEEDDIAL";

  const auto unescape_string_and_write = [&](std::u16string* str,
                                             const auto label) {
    if (!str) {
      return;
    }

    std::optional<std::string> value = GetAttribute.Run(label);
    if (value) {
      CodePagetoUTF16(*value, str);
      std::u16string multi_line_escaped = *str;
      // only 'true' <br> must be replaced
      base::ReplaceSubstringsAfterOffset(&multi_line_escaped, 0, u"<br>",
                                         u"\n");
      *str = base::UnescapeForHTML(multi_line_escaped);
    }
  };

  std::optional<std::string> value;

  unescape_string_and_write(nickname, std::string_view(kNickAttrName));
  unescape_string_and_write(description,
                            std::string_view(kDescriptionAttrName));

  if (is_speeddial_folder) {
    value = GetAttribute.Run(std::string_view(kSpeedDialAttrName));
    if (value.has_value() &&
        base::EqualsCaseInsensitiveASCII(value.value(), "true"))
      *is_speeddial_folder = true;
    else
      *is_speeddial_folder = false;
  }
}

}  // namespace vivaldi_bookmark_kit
