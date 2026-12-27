// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved.

#include "browser/menus/vivaldi_bookmark_context_menu.h"

#include "app/vivaldi_resources.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "browser/menus/vivaldi_menu_enums.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/vivaldi_bookmark_kit.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/prefs/pref_service.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/gfx/color_utils.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/controls/menu/menu_item_view.h"
#include "ui/views/controls/menu/submenu_view.h"
#include "ui/vivaldi_context_menu.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace vivaldi {

namespace {
// Owned by the active menu api instance. Always present while a menu is open.
static const BookmarkMenuContainer* container;
// Index of active menu bar element.
static unsigned int current_index = 0;

using MenuIdToNodeMap = std::map<int, const bookmarks::BookmarkNode*>;
static int NextMenuId = 0;

MenuIdToNodeMap& GetMenuIdToBookmarkMap() {
  static base::NoDestructor<MenuIdToNodeMap> menu_id_to_bookmark_map;

  return *menu_id_to_bookmark_map;
}

SkColor TextColorForMenu(views::MenuItemView* menu, views::Widget* widget) {
  if (widget && widget->GetNativeTheme()) {
    return widget->GetColorProvider()->GetColor(ui::kColorMenuItemForeground);
  } else {
    return SK_ColorBLACK;
  }
}
}  // namespace

void BuildBookmarkContextMenu(Profile* profile,
                              ui::SimpleMenuModel* menu_model) {
  const auto incognito_mode_availability =
      IncognitoModePrefs::GetAvailability(profile);
  menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_OPEN_NEW_TAB,
                                  IDS_VIV_BOOKMARK_BAR_OPEN_NEW_TAB);
  if (!profile->GetPrefs()->GetBoolean(
          vivaldiprefs::kTabsOpenNewInBackground)) {
    menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_OPEN_BACKGROUND_TAB,
                                    IDS_VIV_BOOKMARK_BAR_OPEN_BACKGROUND_TAB);
  }
  menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_OPEN_CURRENT_TAB,
                                  IDS_VIV_BOOKMARK_BAR_OPEN_CURRENT_TAB);
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  if (incognito_mode_availability !=
      policy::IncognitoModeAvailability::kForced) {
    menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_OPEN_NEW_WINDOW,
                                    IDS_VIV_BOOKMARK_BAR_OPEN_NEW_WINDOW);
  }
  if (incognito_mode_availability !=
      policy::IncognitoModeAvailability::kDisabled) {
    menu_model->AddItemWithStringId(
        IDC_VIV_BOOKMARK_BAR_OPEN_NEW_PRIVATE_WINDOW,
        IDS_VIV_BOOKMARK_BAR_OPEN_NEW_PRIVATE_WINDOW);
  }
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_ADD_ACTIVE_TAB,
                                  IDS_VIV_BOOKMARK_ADD_ACTIVE_TAB);
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model->AddItemWithStringId(IDC_BOOKMARK_BAR_ADD_NEW_BOOKMARK,
                                  IDS_VIV_BOOKMARK_BAR_NEW_BOOKMARK);
  menu_model->AddItemWithStringId(IDC_BOOKMARK_BAR_NEW_FOLDER,
                                  IDS_VIV_BOOKMARK_BAR_NEW_FOLDER);
  if (container->sort_field == BookmarkSorter::FIELD_NONE) {
    menu_model->AddItemWithStringId(IDC_VIV_BOOKMARK_BAR_NEW_SEPARATOR,
                                    IDS_VIV_BOOKMARK_BAR_NEW_SEPARATOR);
  }
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model->AddItemWithStringId(IDC_BOOKMARK_BAR_EDIT,
                                  IDS_VIV_BOOKMARK_BAR_EDIT);
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model->AddItemWithStringId(IDC_CUT, IDS_VIV_BOOKMARK_BAR_CUT);
  menu_model->AddItemWithStringId(IDC_COPY, IDS_VIV_BOOKMARK_BAR_COPY);
  menu_model->AddItemWithStringId(IDC_PASTE, IDS_VIV_BOOKMARK_BAR_PASTE);
  menu_model->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model->AddItemWithStringId(IDC_BOOKMARK_BAR_REMOVE,
                                  IDS_VIV_BOOKMARK_BAR_REMOVE);
}

void MoveToTrash(bookmarks::BookmarkModel* model, int64_t id) {
  const bookmarks::BookmarkNode* node =
      bookmarks::GetBookmarkNodeByID(model, id);
  if (node && model->trash_node()) {
    model->Move(node, model->trash_node(), 0);
  }
}

void ExecuteBookmarkContextMenuCommand(BrowserWindowInterface* browser,
                                       bookmarks::BookmarkModel* model,
                                       int64_t bookmark_id,
                                       int menu_id) {
  switch (menu_id) {
    case IDC_VIV_BOOKMARK_BAR_OPEN_CURRENT_TAB:
    case IDC_VIV_BOOKMARK_BAR_OPEN_NEW_TAB:
    case IDC_VIV_BOOKMARK_BAR_OPEN_BACKGROUND_TAB:
    case IDC_VIV_BOOKMARK_BAR_OPEN_NEW_WINDOW:
    case IDC_VIV_BOOKMARK_BAR_OPEN_NEW_PRIVATE_WINDOW:
    case IDC_VIV_BOOKMARK_BAR_ADD_ACTIVE_TAB:
    case IDC_BOOKMARK_BAR_ADD_NEW_BOOKMARK:
    case IDC_BOOKMARK_BAR_NEW_FOLDER:
    case IDC_VIV_BOOKMARK_BAR_NEW_SEPARATOR:
    case IDC_BOOKMARK_BAR_EDIT:
    case IDC_CUT:
    case IDC_COPY:
    case IDC_PASTE:
      container->delegate->OnBookmarkAction(bookmark_id, menu_id);
      break;
    case IDC_BOOKMARK_BAR_REMOVE:
      // Handle locally so we can use chrome's code to keep menu open.
      MoveToTrash(model, bookmark_id);
      break;
  }
}

void ExecuteBookmarkMenuCommand(BrowserWindowInterface* browser,
                                int menu_id,
                                int64_t bookmark_id,
                                int mouse_event_flags) {
  if (IsVivaldiMenuItem(menu_id)) {
    // Currently, and probably forever, we only have one specific menu item so
    // no more tests.
    container->delegate->OnBookmarkAction(
        GetMenuIdToBookmarkMap()[menu_id]->id(),
        IDC_VIV_BOOKMARK_BAR_ADD_ACTIVE_TAB);
  } else if (bookmark_id != -1) {
    container->delegate->OnOpenBookmark(bookmark_id, mouse_event_flags);
  }
}

void HandleHoverUrl(BrowserWindowInterface* browser, const std::string& url) {
  container->delegate->OnHover(url);
}

void HandleStartDrag(int64_t id) {
  container->delegate->OnStartDrag(id);
}

const bookmarks::BookmarkNode* GetNodeByFolder(
    bookmarks::BookmarkModel* model,
    const BookmarkParentFolder& folder) {
  const bookmarks::BookmarkNode* node = folder.as_non_permanent_folder();
  if (!node) {
    std::optional<BookmarkParentFolder::PermanentFolderType> type =
        folder.as_permanent_folder();
    if (type.has_value()) {
      switch (type.value()) {
        case BookmarkParentFolder::PermanentFolderType::kBookmarkBarNode:
          node = model->bookmark_bar_node();
          break;
        case BookmarkParentFolder::PermanentFolderType::kOtherNode:
          node = model->other_node();
          break;
        case BookmarkParentFolder::PermanentFolderType::kMobileNode:
          node = model->mobile_node();
          break;
        case BookmarkParentFolder::PermanentFolderType::kTrash:
          node = model->trash_node();
          break;
        case BookmarkParentFolder::PermanentFolderType::kManagedNode:
          // Not used
          break;
      }
    }
  }
  return node;
}

void HandleOpenMenu(bookmarks::BookmarkModel* model,
                    const BookmarkParentFolder& folder) {
  const bookmarks::BookmarkNode* node = GetNodeByFolder(model, folder);
  if (!node) {
    return;
  }
  int64_t id = node->id();
  for (const ::vivaldi::BookmarkMenuContainerEntry& e : container->siblings) {
    if (e.id == id) {
      container->delegate->OnOpenMenu(id);
      break;
    }
  }
}

const bookmarks::BookmarkNode* GetNodeByPosition(
    bookmarks::BookmarkModel* model,
    const gfx::Point& screen_point,
    int* start_index,
    gfx::Rect* rect) {
  unsigned int i = 0;
  for (const ::vivaldi::BookmarkMenuContainerEntry& e : container->siblings) {
    if (e.rect.Contains(screen_point)) {
      current_index = i;
      *rect = e.rect;
      *start_index = e.offset;
      return bookmarks::GetBookmarkNodeByID(model, e.id);
    }
    i++;
  }
  return nullptr;
}

const bookmarks::BookmarkNode* GetNextNode(bookmarks::BookmarkModel* model,
                                           bool next,
                                           int* start_index,
                                           gfx::Rect* rect) {
  if (container->siblings.size() <= 1) {
    return nullptr;
  }
  if (next) {
    current_index++;
    if (current_index >= container->siblings.size()) {
      current_index = 0;
    }
  } else {
    if (current_index == 0) {
      current_index = container->siblings.size() - 1;
    } else {
      current_index--;
    }
  }
  const ::vivaldi::BookmarkMenuContainerEntry& e =
      container->siblings.at(current_index);
  *rect = e.rect;
  *start_index = e.offset;
  return bookmarks::GetBookmarkNodeByID(model, e.id);
}

void SetBookmarkContainer(const BookmarkMenuContainer* new_container,
                          int new_current_index) {
  container = new_container;
  current_index = new_current_index;
  NextMenuId = 0;
  GetMenuIdToBookmarkMap().clear();
}

void SortBookmarkNodes(const bookmarks::BookmarkNode* parent,
                       std::vector<bookmarks::BookmarkNode*>& nodes) {
  nodes.reserve(parent->children().size());
  for (auto& it : parent->children()) {
    nodes.push_back(const_cast<bookmarks::BookmarkNode*>(it.get()));
  }
  bool folder_group =
      (current_index >= 0 && current_index < container->siblings.size())
          ? container->siblings[current_index].folder_group
          : false;
  BookmarkSorter sorter(container->sort_field, container->sort_order,
                        folder_group);
  sorter.sort(nodes);
}

void AddExtraBookmarkMenuItems(Profile* profile,
                               views::MenuItemView* menu,
                               size_t menu_index,
                               const bookmarks::BookmarkNode* parent,
                               bool on_top) {
  BookmarkMenuContainer::Edge edge =
      on_top ? BookmarkMenuContainer::Above : BookmarkMenuContainer::Below;
  if (edge == container->edge) {
    if (edge == BookmarkMenuContainer::Below) {
      AddSeparator(menu, menu_index);
      menu_index += 1;
    }
    menu->AddMenuItemAt(
        menu_index, NextMenuId,
        l10n_util::GetStringUTF16(IDS_VIV_BOOKMARK_ADD_ACTIVE_TAB),
        std::u16string(), std::u16string(), ui::ImageModel(), ui::ImageModel(),
        views::MenuItemView::Type::kNormal, ui::NORMAL_SEPARATOR);
    GetMenuIdToBookmarkMap()[NextMenuId] = parent;
    NextMenuId++;
    menu_index += 1;

    if (edge == BookmarkMenuContainer::Above) {
      AddSeparator(menu, menu_index);
      menu_index += 1;
    }
  }
  // Add an extra separator if requsted by the api setup code.
  if (edge == BookmarkMenuContainer::Below) {
    for (const ::vivaldi::BookmarkMenuContainerEntry& e : container->siblings) {
      if (e.id == parent->id()) {
        if (e.tweak_separator) {
          AddSeparator(menu, menu_index);
        }
        break;
      }
    }
  }
}

bool IsVivaldiMenuItem(int id) {
  return GetMenuIdToBookmarkMap()[id] != nullptr;
}

bool AddIfSeparator(const bookmarks::BookmarkNode* node,
                    views::MenuItemView* menu,
                    size_t menu_index) {
  if (vivaldi_bookmark_kit::IsSeparator(node)) {
    if (container->sort_field == BookmarkSorter::FIELD_NONE) {
      AddSeparator(menu, menu_index);
    }
    return true;
  }
  return false;
}

void AddSeparator(views::MenuItemView* menu, size_t menu_index) {
  menu->AddMenuItemAt(menu_index, 0, std::u16string(), std::u16string(),
                      std::u16string(), ui::ImageModel(), ui::ImageModel(),
                      views::MenuItemView::Type::kSeparator,
                      ui::NORMAL_SEPARATOR);
}

views::MenuItemView* AddMenuItem(views::MenuItemView* menu,
                                 size_t /*unsigned int*/* menu_index,
                                 int id,
                                 const std::u16string& label,
                                 const ui::ImageModel& icon,
                                 views::MenuItemView::Type type) {
  views::MenuItemView* item = menu->AddMenuItemAt(
      *menu_index, id, label, std::u16string(), std::u16string(),
      ui::ImageModel(), icon, type, ui::NORMAL_SEPARATOR);
  *menu_index += 1;
  return item;
}

unsigned int GetStartIndexForBookmarks(views::MenuItemView* menu, int64_t id) {
  unsigned int menu_index = 0;
  if (menu->HasSubmenu()) {
    for (const ::vivaldi::BookmarkMenuContainerEntry& e : container->siblings) {
      if (e.id == id) {
        menu_index = e.menu_index;
        break;
      }
    }
  }
  return menu_index;
}

const gfx::Image GetBookmarkDefaultIcon() {
  if (!container) {
    // During move operations there is a chance the bookmark menu delegate
    // outlives the menu for a brief time. We reset the container when closing
    // the menu but the delegate can still access it here.
    // (VB-123142). TODO(espen). Find a way to deactivate the delegate.
    LOG(WARNING) << "Icon requested after menu has closed";
    return gfx::Image();
  }
  return container->support.icons[BookmarkSupport::kUrl];
}

const gfx::Image GetBookmarkletIcon(views::MenuItemView* menu,
                                    views::Widget* widget) {
  if (!container) {
    // During move operations there is a chance the bookmark menu delegate
    // outlives the menu for a brief time. We reset the container when closing
    // the menu but the delegate can still access it here.
    // (VB-123142). TODO(espen). Find a way to deactivate the delegate.
    LOG(WARNING) << "Icon requested after menu has closed";
    return gfx::Image();
  }
  return container->support
      .icons[color_utils::IsDark(TextColorForMenu(menu, widget))
                 ? BookmarkSupport::kBookmarklet
                 : BookmarkSupport::kBookmarkletDark];
}

ui::ImageModel GetBookmarkFolderIcon(views::MenuItemView* menu,
                                     views::Widget* widget) {
  if (!container) {
    // During move operations there is a chance the bookmark menu delegate
    // outlives the menu for a brief time. We reset the container when closing
    // the menu but the delegate can still access it here.
    // (VB-123142). TODO(espen). Find a way to deactivate the delegate.
    LOG(WARNING) << "Icon requested after menu has closed";
    return ui::ImageModel::FromImage(gfx::Image());
  }
  return ui::ImageModel::FromImage(
      container->support
          .icons[color_utils::IsDark(TextColorForMenu(menu, widget))
                     ? BookmarkSupport::kFolder
                     : BookmarkSupport::kFolderDark]);
}

ui::ImageModel GetBookmarkSpeeddialIcon(views::MenuItemView* menu,
                                        views::Widget* widget) {
  if (!container) {
    // During move operations there is a chance the bookmark menu delegate
    // outlives the menu for a brief time. We reset the container when closing
    // the menu but the delegate can still access it here.
    // (VB-123142). TODO(espen). Find a way to deactivate the delegate.
    LOG(WARNING) << "Icon requested after menu has closed";
    return ui::ImageModel::FromImage(gfx::Image());
  }
  return ui::ImageModel::FromImage(
      container->support
          .icons[color_utils::IsDark(TextColorForMenu(menu, widget))
                     ? BookmarkSupport::kSpeeddial
                     : BookmarkSupport::kSpeeddialDark]);
}

// Make an array of nodes using ids dragged from JS.
void GetDraggedNodes(
    bookmarks::BookmarkModel* model,
    std::vector<raw_ptr<const bookmarks::BookmarkNode, VectorExperimental>>&
        nodes) {
  for (auto id : container->dragged_ids) {
    const bookmarks::BookmarkNode* node =
        bookmarks::GetBookmarkNodeByID(model, id);
    if (node) {
      nodes.push_back(node);
    }
  }
}

// The profile path from where the dragged nodes came.
base::FilePath GetDraggedPath() {
  return container->dragged_path;
}

}  // namespace vivaldi
