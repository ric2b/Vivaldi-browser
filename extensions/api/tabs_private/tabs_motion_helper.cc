// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "extensions/api/tabs_private/tabs_motion_helper.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/uuid.h"
#include "browser/related_tab_strip_helper.h"
#include "browser/tab_probe.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller_list.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/ext_data/tab_ext_data.h"
#include "components/sessions/content/session_tab_helper.h"

using namespace ::vivaldi::tab_probe;

namespace vivaldi {
namespace {
// No-reparent is also reparent. Setting it invalid means we are certain at the
// moment, the reparent_id should be none.
static constexpr const char* kLeft = "left";
static constexpr const char* kRight = "right";
static constexpr const char* kFirst = "first";
static constexpr const char* kLast = "last";

std::string GenId() {
  return base::Uuid::GenerateRandomV4().AsLowercaseString();
}

TabStripModel* GetTabStripForWindowId(int window_id) {
  if (window_id == -1)
    return nullptr;
  for (extensions::WindowController* window :
       *extensions::WindowControllerList::GetInstance()) {
    if (window->GetWindowId() == window_id) {
      BrowserWindowInterface* browser = window->GetBrowser();
      return browser->tab_strip_model();
    }
  }
  return nullptr;
}

int GetWindowIdForTabStrip(TabStripModel *tab_strip) {
  if (!tab_strip) {
    return SessionID::InvalidValue().id();
  }
  for (extensions::WindowController* window :
       *extensions::WindowControllerList::GetInstance()) {
    BrowserWindowInterface* browser = window->GetBrowser();
    if (!browser) {
      continue;
    }
    if (browser->GetTabStripModel() == tab_strip) {
      return window->GetWindowId();
    }
  }
  return SessionID::InvalidValue().id();
}

void LogLines(const std::vector<std::string>& lines, const char* prefix) {
  for (const std::string& line : lines) {
    LOG(INFO) << prefix << line;
  }
}

// Find first tab not included in moving_tabs.
std::optional<::vivaldi::TabProbe> JumpOver(
    int index,
    TabStripModel* tab_strip,
    const absl::flat_hash_set<std::string>& moving_tabs) {
  if (!tab_strip)
    return std::nullopt;

  auto next_probe = tab_probe::TabLookupNoPanels(index, tab_strip);
  while (next_probe) {
    std::optional<std::string> ext_id = tab_probe::GetExtId(*next_probe);
    if (!ext_id) {
      return std::nullopt;
    }

    if (!moving_tabs.contains(*ext_id)) {
      return next_probe;
    }

    next_probe = tab_probe::TabLookupNoPanels(next_probe->index + 1, tab_strip);
  }
  return std::nullopt;
}

TabProbe CreateOrphan(TabStripModel *tab_strip) {
  CHECK(tab_strip->count() == 0);
  ::vivaldi::TabProbe probe;
  probe.index = 0;
  probe.tab_strip_model = tab_strip;
  return probe;
}

template<typename T>
std::string IdToString(std::optional<T> id) {
  if (!id) {
    return "undefined";
  }
  return base::NumberToString(static_cast<int64_t>(*id));
}
}  // namespace

TabsMotionHelper::TabsMotionHelper(const LocalParams &local)
    : local_(local) {}

std::optional<std::string> TabsMotionHelper::CheckGroupChange() {
  if (IsStep() && Has(TabMotionTweaks::kStripDown) && !GetTabProbes().empty()) {
    std::optional<std::string> group = tab_probe::GetGroupId(GetTabProbes()[0]);

    if (group && SuggestGroup() != group) {
      return "can't change group";
    }
  }

  if (Has(TabMotionTweaks::kStripDown)) {
    if (!GetTargetProbe()) {
      return "strip-down requires tab target";
    }

    if (!tab_probe::GetGroupId(*GetTargetProbe())) {
      return "strip-down requires target probe stacked";
    }

    if (Has(TabMotionTweaks::kOn)) {
      return "invalid tweaks combination (strip-down, on)";
    }
  }

  if (!Has(TabMotionTweaks::kDetached) && IsLinearStrip() && common_group_ &&
      SuggestGroup()) {
    return "can't join accordion groups";
  }

  return std::nullopt;
}

TabsMotionHelper::OptProbeOrError TabsMotionHelper::HandleMoveLeftRight(
    bool reverse) const {
  std::optional<::vivaldi::TabProbe> probe;

  ::vivaldi::TabProbe moving_probe;
  if (reverse) {
    moving_probe = GetTabProbes().front();
  } else {
    moving_probe = GetTabProbes().back();
  }

  probe = tab_probe::GetNext(moving_probe, reverse);

  if (!probe)
    return std::nullopt;

  if (tab_probe::GetGroupId(moving_probe)) {
    if (!tab_probe::GetGroupId(*probe)) {
      return base::unexpected("can't move left/right out of the group");
    }
  }

  if (tab_probe::GetGroupId(*probe) != tab_probe::GetGroupId(moving_probe)) {
    return tab_probe::GetLastInGroup(*probe, reverse);
  }
  return probe;
}

TabStripModel* TabsMotionHelper::SuggestTabStrip(std::string *error) const {
  TabStripModel *tab_strip = nullptr;
  if (local_.window_id) {
    if (local_.workspace_id) {
      *error = "ambiguous windowId and workspaceId parameters";
      return nullptr;
    }
    tab_strip = GetTabStripFromLocalWindowId();
    if (!tab_strip) {
      *error = "invalid windowId (A)";
      return nullptr;
    }
    return tab_strip;
  }

  if (local_.workspace_id) {
    BrowserWindowInterface* browser = FindWorkspace(*local_.workspace_id);
    if (!browser) {
      *error = "invalid workspaceId (B)";
      return nullptr;
    }
    return browser->tab_strip_model();
  }

  auto &probes = GetTabProbes();
  if (probes.empty()) {
    *error = "no tabs to move";
    return nullptr;
  }

  tab_strip = probes[0].tab_strip_model;
  if (!tab_strip) {
    *error = "unknown error";
  }

  return tab_strip;
}

TabStripModel* TabsMotionHelper::GetTabStripFromLocalWindowId() const {
  if (!tab_strip_cache_) {
    if (local_.window_id) {
      tab_strip_cache_ = GetTabStripForWindowId(*local_.window_id);
    } else {
      tab_strip_cache_ = nullptr;
    }
  }
  return tab_strip_cache_.value();
}

TabsMotionHelper::OptProbeOrError TabsMotionHelper::HandleLastInWindow() const {
  if (!local_.window_id) {
    return base::unexpected("windowId must be defined while using the index");
  }

  TabStripModel* tab_strip = GetTabStripFromLocalWindowId();
  std::string error;
  auto last = tab_probe::GetLastInTabStrip(tab_strip);
  if (!last) {
    return base::unexpected("unknown error");
  }

  return *last;
}

TabsMotionHelper::OptProbeOrError TabsMotionHelper::HandleMoveFirstLast(
    bool reverse) const {
  if (tab_probe::GetGroupId(GetTabProbes().front()) &&
      !Has(TabMotionTweaks::kUngroup)) {
    return tab_probe::GetLastInGroup(GetTabProbes().front(), reverse);
  } else {
    if (local_.window_id) {
      TabStripModel *tab_strip = GetTabStripFromLocalWindowId();
      if (!tab_strip) {
        return base::unexpected("invalid windowId");
      }
      if (tab_strip->count() == 0) {
        return CreateOrphan(tab_strip);
      }
      double workspace_id = tab_strip->GetActiveWorkspace();
      return tab_probe::GetLastInWorkspace(tab_strip, workspace_id, reverse);
    }

    if (local_.workspace_id) {
      TabStripModel *tab_strip = nullptr;
      if (*local_.workspace_id == 0) {
        tab_strip = GetExpandedProbes()[0].tab_strip_model;
        CHECK(tab_strip);
        double active_workspace = tab_strip->GetActiveWorkspace();
        if (active_workspace == 0) {
          return base::unexpected("no active workspace");
        }
        for (auto probe: GetExpandedProbes()) {
          if (tab_probe::GetWorkspaceId(probe) != active_workspace) {
            // Moving the tab to the window containing the active workspace.
            // If the workspace is inactive, its tabs may reside in any window,
            // which merely acts as a container for them and the window is
            // basically random. In this case, moving the tab to that random
            // window would serve no purpose, and woudl be confusing.
            return base::unexpected("can move from the active workspace only");
          }
        }
      } else {
        BrowserWindowInterface* window =
            tab_probe::FindWorkspace(*local_.workspace_id);
        if (!window) {
          return base::unexpected("invalid workspaceId (A)");
        }
        tab_strip = window->GetTabStripModel();
      }
      if (!tab_strip) {
        return base::unexpected("invalid workspaceId (B)");
      }
      if (tab_strip->count() == 0) {
        return CreateOrphan(tab_strip);
      }
      return tab_probe::GetLastInWorkspace(tab_strip, *local_.workspace_id,
                                           reverse);
    }

    return tab_probe::GetLastInWorkspace(GetTabProbes().front(), reverse);
  }
}

TabsMotionHelper::TargetType TabsMotionHelper::GetTargetType() const {
  if (!target_type_cache_) {
    target_type_cache_ = TargetType::kDefault;
    if (local_.is_target_index()) {
      auto target = std::get<TabIndex>(local_.target);
      if (target.index == -1) {
        target_type_cache_ = TargetType::kLastInWindow;
      }
    } else if (local_.is_target_string()) {
      auto target = std::get<std::string>(local_.target);
      if (target == kLeft) {
        target_type_cache_ = TargetType::kLeft;
      } else if (target == kRight) {
        target_type_cache_ = TargetType::kRight;
      } else if (target == kFirst) {
        target_type_cache_ = TargetType::kFirst;
      } else if (target == kLast) {
        target_type_cache_ = TargetType::kLast;
      }
    }
  }
  return *target_type_cache_;
}

TabsMotionHelper::OptProbeOrError TabsMotionHelper::RecognizeSpecialTarget()
    const {
  if (GetTabProbes().empty()) {
    return std::nullopt;
  }

  switch (GetTargetType()) {
    case TargetType::kLeft:
      return HandleMoveLeftRight(true);
    case TargetType::kRight:
      return HandleMoveLeftRight(false);
    case TargetType::kFirst:
      return HandleMoveFirstLast(true);
    case TargetType::kLast:
      return HandleMoveFirstLast(false);
    case TargetType::kLastInWindow:
      return HandleLastInWindow();
    default:
      return std::nullopt;
  }
}

bool TabsMotionHelper::IsBelow() const {
  if (force_below_) {
    return force_below_;
  }

  switch (GetTargetType()) {
    case TargetType::kLeft:
    case TargetType::kFirst:
      return false;
    case TargetType::kLastInWindow:
    case TargetType::kLast:
    case TargetType::kRight:
      return true;
    case TargetType::kDefault:
      return Has(TabMotionTweaks::kBelow);
  }
}

bool TabsMotionHelper::IsLinearStrip() const {
  return Has(TabMotionTweaks::kStripAccordion) ||
         Has(TabMotionTweaks::kStripNoStacks);
}

bool TabsMotionHelper::IsStep() const {
  switch (GetTargetType()) {
    case TargetType::kLeft:
    case TargetType::kRight:
      return true;
    default:
      return false;
  }
}

TabsMotionHelper::ProbeOrError TabsMotionHelper::ResolveTargetByIndex(
    int index,
    bool* force_below) const {
  CHECK(force_below);
  absl::flat_hash_set<std::string> moving_tabs;
  for (auto& probe : GetExpandedProbes()) {
    // Collect all the moving tabs to be able to calculate the target tab
    // properly.
    auto id = tab_probe::GetExtId(probe);
    if (id) {
      moving_tabs.insert(*id);
    }
  }

  std::string error;
  TabStripModel* tab_strip = SuggestTabStrip(&error);
  if (!tab_strip) {
    return base::unexpected(error);
  }

  if (tab_strip->count() == 0) {
    return CreateOrphan(tab_strip);
  }

  auto probe = JumpOver(0, tab_strip, moving_tabs);
  if (!probe) {
    return base::unexpected("invalid index");
  }

  for (int i = 0; i < index; ++i) {
    if (i == index - 1) {
      // The target is the end of the tab-strip. The only way how to address
      // this position is below the last tab. (can't use above)
      *force_below = true;
      break;
    }

    probe = JumpOver(probe->index + 1, tab_strip, moving_tabs);
    if (!probe) {
      return base::unexpected("invalid index");
    }
  }

  return *probe;
}

TabsMotionHelper::ProbeOrError TabsMotionHelper::ResolveTarget(
    bool* is_group,
    bool* force_below) const {
  CHECK(is_group);

  OptProbeOrError target_or_error = RecognizeSpecialTarget();

  // Now, target_or_error cout be either:
  // error - something went wornk, so we return the error result
  // value - the target was specified properly, we return the value
  // std::nullopt - this is not a special target, continue evaluating.
  if (!target_or_error.has_value()) {
    // Error case
    return base::unexpected(target_or_error.error());
  }
  if (target_or_error.value()) {
    return *target_or_error.value();
  }  // Else std::nullopt means no special target.

  std::optional<::vivaldi::TabProbe> target;

  // This code must set the target tab. If IsBelow() returns true, the tabs will
  // be moved below this tab; otherwise, they will be moved above it.
  switch (local_.GetType()) {
    case LocalParams::TargetType::kIndex: {
      return ResolveTargetByIndex(std::get<TabIndex>(local_.target).index,
                                  force_below);
    }
    case LocalParams::TargetType::kTabId: {
      const int tab_id = std::get<int>(local_.target);
      if (tab_id == -1) {
        // The target is a workspace. But the tab at the last position in the
        // given worksapce.
        if (!local_.workspace_id) {
          return base::unexpected("unknown workspaceId");
        }
        const double workspace_id = *local_.workspace_id;
        BrowserWindowInterface* browser = FindWorkspace(*local_.workspace_id);
        if (!browser) {
          return base::unexpected("invalid workspaceId");
        }
        target = GetLastInWorkspace(browser->GetTabStripModel(), workspace_id);
      } else {
        target = ResolveTab(tab_id);
      }
      break;
    }
    case LocalParams::TargetType::kExtId: {
      target =
          ResolveTabByExtId(std::get<std::string>(local_.target), is_group);
      break;
    }

    case LocalParams::TargetType::kInvalid:
      return base::unexpected("fatal");
  }

  if (!target) {
    return base::unexpected("can't resolve target");
  }

  // Dragging a tab in the upper tab-strip (kStripUp), not dropping to another
  // tab or a group.
  // In this case, if the target is a member of a group, we must translate the
  // target to the group as we need the tab to be landed after or before this
  // group, so we don't care.
  if (!Has(TabMotionTweaks::kOn) && Has(TabMotionTweaks::kStripUp) &&
      !*is_group && tab_probe::GetGroupId(*target)) {
    target = GetLastInGroup(*target, true);
    *is_group = true;
  }

  if (*is_group && IsBelow()) {
    // Below the group means below its last tab.
    // So, above the tab after the last tab in the group.
    target = tab_probe::GetLastInGroup(*target);
  }
  CHECK(target.has_value());
  return *target;
}

std::optional<std::string> TabsMotionHelper::RecognizeTarget() {
  bool is_group = false;
  // Find the target tab.
  ProbeOrError target_or_error = ResolveTarget(&is_group, &force_below_);
  if (!target_or_error.has_value()) {
    return target_or_error.error();
  }

  target_probe_ = target_or_error.value();
  CHECK(target_probe_.has_value());

  if (!target_probe_->contents) {
    // The contents is null in case of empty workspace (or even empty tab-strip)
    target_index_ = 0;
    raw_target_index_ = 0;
    return std::nullopt;
  }

  // The target was ext_id which was a group/stack.
  if (is_group) {
    if (Has(TabMotionTweaks::kOn)) {
      target_group_ = std::get<std::string>(local_.target);
    }

    target_index_ = target_probe_->index;

    if (IsBelow()) {
      target_index_++;
    }

    raw_target_index_ = target_index_;

    std::pair<int, int> up_down = CountBeforeAndAfter();
    if (up_down.first > 0 && up_down.second == 0) {
      target_index_--;
    }

    return ChooseTargetWindowAndTabStrip();
  }

  if (!Has(TabMotionTweaks::kOn)) {
    // test: MoveStripDown
    target_group_ = tab_probe::GetGroupId(*target_probe_);
  }

  if (std::optional<std::string> err = ChooseTargetWindowAndTabStrip())
    return err;

  target_index_ = target_probe_->index;

  if (IsBelow() && Has(TabMotionTweaks::kCollapsedAbove)) {
    // Dropping a tab below the collapsed node. We must skip the whole tree.
    target_index_ = related_tabs::GetLastInTree(*target_probe_);
  }

  if (IsBelow() && !Has(TabMotionTweaks::kOn)) {
    target_index_++;
  }

  CHECK(target_index_ >= 0);
  raw_target_index_ = target_index_;

  // Calculate how many tabs are moving from above and under the target index.
  std::pair<int, int> up_down = CountBeforeAndAfter();

  if (Has(TabMotionTweaks::kOn) && !target_group_) {
    CHECK(target_probe_.has_value());
    if (up_down.second > 0) {
      target_index_++;
    }
    if (Has(TabMotionTweaks::kAbove)) {
      target_index_--;
    }
  } else {
    if (up_down.first > 0 && up_down.second == 0) {
      target_index_--;
    }
  }

  if (!tab_probe::IsPinned(GetExpandedProbes()[0])) {
    // Can't move unpinned to pinned. Shift the target index to the first
    // unpined.
    std::optional<TabProbe> probe =
        TabLookup(target_index_, GetTargetTabStrip());
    while (probe && tab_probe::IsPinned(*probe)) {
      probe = TabLookup(++target_index_, GetTargetTabStrip());
    }
  }

  UpdateTargetIndexByTweaks();
  return std::nullopt;
}  // TabsMotionHelper::RecognizeTarget

void TabsMotionHelper::UpdateTargetIndexByTweaks() {
  if (Has(TabMotionTweaks::kCreateNewGroup)) {
    std::optional<TabProbe> probe =
        tab_probe::TabLookup(target_index_, GetTargetTabStrip());
    if (!probe)
      return;
    std::optional<std::string> group_id = tab_probe::GetGroupId(*probe);
    if (!group_id)
      return;
    std::pair<int, int> range =
        tab_probe::GetGroupRange(probe->tab_strip_model, *group_id);
    if (range.first == -1)
      return;
    // FIXME: select a tab from a stack + tab outside of the stack and create a
    // stack from those tabs => the index is wrong. It is difficult to figure
    // out why. This is an edge case, but would be nice to have it fixed.
    target_index_ = range.second;
  }
}

TabProbe TabsMotionHelper::GetLast() const {
  size_t size = GetExpandedProbes().size();
  CHECK(size > 0);
  return GetExpandedProbes()[size - 1];
}

std::optional<std::string> TabsMotionHelper::UpdateGroupsCount() {
  auto& expanded_probes = GetExpandedProbes();
  for (BrowserWindowInterface* temp_browser : GetAllBrowserWindowInterfaces()) {
    TabStripModel* tab_strip = temp_browser->GetTabStripModel();
    if (!tab_strip)
      continue;

    for (tabs::TabInterface* tab : *tab_strip) {
      content::WebContents* contents = tab->GetContents();

      auto group_id = TabExtData::Get(contents)->GetGroupId();

      if (!group_id)
        continue;

      int tab_id = sessions::SessionTabHelper::IdForTab(contents).id();

      auto it = std::find_if(
          expanded_probes.begin(), expanded_probes.end(),
          [tab_id](const TabProbe& probe) { return probe.tab_id == tab_id; });

      if (it != expanded_probes.end()) {
        groups_expanded_count_[*group_id]++;
      }

      groups_count_[*group_id]++;
    }
  }
  return std::nullopt;
}

bool TabsMotionHelper::IsEntireGroupMoving(const std::string& groupId) const {
  auto total_it = groups_count_.find(groupId);
  if (total_it == groups_count_.end())
    return false;

  if (total_it->second <= 1)  // 1 can't be entire group
    return false;

  auto expanded_it = groups_expanded_count_.find(groupId);
  if (expanded_it == groups_expanded_count_.end())
    return false;

  return total_it->second == expanded_it->second;
}

int TabsMotionHelper::GetGroupsCount(const std::string& group_ext_id) const {
  auto it = groups_count_.find(group_ext_id);
  if (it == groups_count_.end())
    return 0;
  return it->second;
}

int TabsMotionHelper::GetGroupsExpandedCount(
    const std::string& group_ext_id) const {
  auto it = groups_expanded_count_.find(group_ext_id);
  if (it == groups_expanded_count_.end())
    return 0;
  return it->second;
}

const std::optional<std::string>& TabsMotionHelper::SuggestGroup() const {
  CHECK(group_cache_valid_);
  return group_cache_;
}

// Set suggested group to the target ext_data. It also sets kGroupColor anb
// kFixedGroupTitle according to the group state.
void TabsMotionHelper::ConfigureGroup(const vivaldi::TabProbe& probe) const {
  TabExtData* ext_data = TabExtData::Get(probe.contents);

  CHECK(ext_data);

  std::optional<std::string> group = SuggestGroup();
  if (!group) {
    ext_data->Ungroup();
    return;
  }

  TabExtData* source = nullptr;
  if (group_sample_) {
    source = TabExtData::Get(group_sample_->contents);
  }

  if (source) {
    ext_data->JoinGroup(*source);
  } else {
    ext_data->SetUnsafe(::vivaldi::TabExtKey::kGroupId_,
                        base::Value(std::string(*group)));
  }
}

std::optional<std::string> TabsMotionHelper::RecognizeTargetGroup() {
  if (group_cache_valid_) {
    return std::nullopt;
  }
  group_cache_valid_ = true;

  if (Has(TabMotionTweaks::kCreateNewGroup)) {
    group_cache_ = GenId();
    new_group_ = true;
    return std::nullopt;
  }

  group_cache_ = SuggestGroupInternal();
  if (!group_cache_ && Has(TabMotionTweaks::kCreateGroup)) {
    group_cache_ = GenId();
    new_group_ = true;
    return std::nullopt;
  }

  if (!group_cache_) {
    return std::nullopt;
  }

  // We need a sample tab from the group.
  bool is_group = false;
  group_sample_ = ResolveTabByExtId(*group_cache_, &is_group);
  if (!is_group) {
    group_sample_ = std::nullopt;
  }
  return std::nullopt;
}

std::optional<std::string> TabsMotionHelper::GetNewGroupId() const {
  if (new_group_)
    return SuggestGroup();
  return std::nullopt;
}

// Pinned groups are headache. We must ensure the pinned tabs cannot be added to
// unpinned groups, and vice versa.
std::optional<std::string> TabsMotionHelper::HandlePinning() {
  if (group_cache_valid_ || new_group_ || !group_cache_)
    return std::nullopt;

  if (tab_probe::IsPinnedGroup(GetTargetTabStrip(), *group_cache_)) {
    if (!moving_pinned_) {
      group_cache_ = std::nullopt;
    }
  } else {
    if (moving_pinned_) {
      group_cache_ = std::nullopt;
    }
  }
  return std::nullopt;
}

// The tabs are ready to move. Now we need to decide, into what group.
std::optional<std::string> TabsMotionHelper::SuggestGroupInternal() const {
  if (Has(TabMotionTweaks::kUngroup)) {
    return std::nullopt;
  }
  if (GetTargetType() == TargetType::kLast ||
      GetTargetType() == TargetType::kFirst) {
    return tab_probe::GetGroupId(GetTabProbes().front());
  }
  if (target_group_ && Has(TabMotionTweaks::kOn)) {
    return target_group_;
  }
  if (!Has(TabMotionTweaks::kOn) && Has(TabMotionTweaks::kStripUp)) {
    // The user is dropping the tab in between another two tabs in the upper
    // tab-strip. This operation will never put the tab into a group.
    return std::nullopt;
  }

  if (IsStep() && Has(TabMotionTweaks::kStripUp)) {
    return std::nullopt;
  }

  TabExtData* ext_data_above = GetExtDataClassRelative(-1);
  std::string ext_id_above;
  std::optional<std::string> group_above;
  if (ext_data_above) {
    ext_id_above = ext_data_above->GetExtId();
    group_above = ext_data_above->GetGroupId();
  }
  TabExtData* ext_data_below = GetExtDataClassRelative(0);
  std::optional<std::string> group_below;
  if (ext_data_below) {
    group_below = ext_data_below->GetGroupId();
  }

  // Above and below the target is the same group, we set this group. No
  // discussion! Prevents group inconsistency.
  // THINK TWICE BEFORE CHANGING THIS!
  if (group_above && group_above == group_below) {
    return group_above;
  }

  if (IsLinearStrip()) {
    return std::nullopt;
  }

  auto group = tab_probe::GetGroupId(GetExpandedProbes());
  // ...if all the dragged tabs have the same group.
  if (group && (group_above != group_below)) {
    // Dragging entire group in between 2 another groups.
    return group;
  }

  return target_group_;
}

bool TabsMotionHelper::IsVoidMotion() {
  // Detect when the entire group is moving just next to itself. So, it does not
  // move. This prevents useless callback while dragging the group-tab over the
  // tab-bar.
  //
  // If all the moving tabs are within one group, common_group would be this
  // group.

  if (!common_group_)
    return false;

  auto* ext_data_above = GetExtDataClassRelative(-1);
  auto* ext_data_below = GetExtDataClassRelative(0);
  TabExtData* temp = nullptr;

  if (ext_data_above && ext_data_above->GetGroupId() == common_group_)
    temp = ext_data_above;
  if (ext_data_below && ext_data_below->GetGroupId() == common_group_)
    temp = ext_data_below;
  if (GetGroupsCount(*common_group_) !=
      static_cast<int>(GetExpandedProbes().size()))
    temp = nullptr;

  bool has_explicit = false;
  std::optional<double> explicit_workspace_id =
      local_.workspace_id;
  if (explicit_workspace_id) {
    has_explicit = true;
    if (*explicit_workspace_id == 0) {
      explicit_workspace_id = std::nullopt;
    }
  }

  if (temp && has_explicit && temp->GetWorkspaceId() != explicit_workspace_id)
    temp = nullptr;

  if (temp) {
    return true;
  }

  return false;
}

// How the target window is chosen:
// - If the target is a tab, the window containing the target tab is chosen.
// - If workspaceId is defined, the window containing the workspace is chosen.
// - If the target is an index, the windowId argument is used. If windowId
//   is not defined, the window of the first moving tab is used.
//
// If windowId is defined, but a previous rule selected a different window,
// or the rules contradict each other, an "ambiguous windowId" error is
// returned.
std::optional<std::string> TabsMotionHelper::ChooseTargetWindowAndTabStrip() {
  const double target_workspace_id =
      local_.workspace_id.value_or(0);
  BrowserWindowInterface* browser = FindWorkspace(target_workspace_id);

  CHECK(target_probe_);
  window_id_ = GetWindowIdForTabStrip(target_probe_->tab_strip_model);

  if (target_workspace_id != 0 && browser &&
      browser->GetTabStripModel() != GetTargetTabStrip()) {
    // The tab is requested to be moved to a workspace, but the workspace is
    // in a different window than the target tab.
    return "ambiguous windowId";
  }

  if (window_id_ == SessionID::InvalidValue().id()) {
    return "unknown target browser window";
  }

  return std::nullopt;
}

const std::vector<vivaldi::TabProbe>& TabsMotionHelper::GetTabProbes() const {
  return tab_probes_;
}

const std::vector<vivaldi::TabProbe>& TabsMotionHelper::GetExpandedProbes()
    const {
  return expanded_tab_probes_;
}

bool TabsMotionHelper::Has(TabMotionTweaks tweak) const {
  return std::find(local_.tweaks.begin(), local_.tweaks.end(), tweak) !=
         local_.tweaks.end();
}

std::optional<double> TabsMotionHelper::GetTargetWorkspaceId() const {
  if (local_.workspace_id) {
    if (*local_.workspace_id == 0)
      return std::nullopt;
    return local_.workspace_id;
  }

  double workspace_id = GetTargetTabStrip()->GetActiveWorkspace();
  if (workspace_id == 0)
    return std::nullopt;
  return workspace_id;
}

int TabsMotionHelper::GetTargetIndex() const {
  return target_index_;
}

int TabsMotionHelper::GetWindowId() const {
  return window_id_;
}

TabStripModel* TabsMotionHelper::GetTargetTabStrip() const {
  CHECK(target_probe_);
  return target_probe_->tab_strip_model;
}

std::optional<std::string> TabsMotionHelper::SuggestReparentId(int fix) {
  // Moving last tab in the tree under itself does not change the tab position,
  // but it changes its parent.
  // TODO: Consider an edge case when the tabs are not a sequence. In this case,
  // changing parent could break the tree.
  if (MovingOverSelf() && !Has(TabMotionTweaks::kOn)) {
    vivaldi::TabProbe last = GetLast();
    std::optional<TabProbe> next_probe = GetNext(last);
    if (next_probe) {
      return GetParentExtId(*next_probe);
    }
    return std::nullopt;
  }

  if (Has(TabMotionTweaks::kOn) && !target_group_) {
    return tab_probe::GetExtId(*target_probe_);
  }

  if (moves_.empty()) {
    return std::nullopt;
  }

  TabStripModel* current_tab_strip_model =
      GetTabStripForWindowId(GetWindowId());

  if (!current_tab_strip_model) {
    return std::nullopt;
  }

  const int target_index = GetTargetIndex();

  // The tabs are going to land in betweend those 2.
  std::optional<TabProbe> before =
      TabLookup(target_index + fix, current_tab_strip_model);
  std::optional<TabProbe> after =
      TabLookup(target_index + 1 + fix, current_tab_strip_model);

  if (!before) {          // Cannot resolve 'before' tab
    return std::nullopt;  // or handle appropriately
  }

  if (Has(TabMotionTweaks::kCollapsedAbove)) {
    // Dropping a tab after a collapsed node should never fall into the node.
    // NOTE: Edge case, the after-tab can be a perent of the collapset root
    // node. If it is a member of the group, we must handle it as if it had no
    // parent. Test: TabsMotionHelperTest.CollapsedAboveGroupSplitsTree
    if (after && !tab_probe::GetGroupId(*after)) {
      return tab_probe::GetParentExtId(*after);
    }
  } else if (after && tab_probe::GetParentExtId(*after) ==
                          tab_probe::GetExtId(*before)) {
    return tab_probe::GetExtId(*before);
  } else {
    return tab_probe::GetParentExtId(*before);
  }
  return std::nullopt;
}

std::optional<std::string> TabsMotionHelper::GetReparentId() const {
  return reparent_id_;
}

bool TabsMotionHelper::ShouldReparent() const {
  if (Has(TabMotionTweaks::kDoNotReparent)) {
    // This tweak is typically used while dragging the tab in the tab-bar.
    return false;
  }
  return true;
}

TabExtData* TabsMotionHelper::GetExtDataClassRelative(int offset) const {
  if (target_index_ == -1) {
    return nullptr;
  }

  std::optional<TabProbe> info =
      TabLookup(raw_target_index_ + offset, GetTargetTabStrip());
  if (!info) {
    return nullptr;
  }

  return TabExtData::Get(info->contents);
}

std::optional<std::string> TabsMotionHelper::TweaksConsistencyCheck() {
  if (Has(TabMotionTweaks::kBelow) && Has(TabMotionTweaks::kAbove))
    return "Only one of below/above tweak is allowed.";

  return std::nullopt;
}

std::pair<int, int> TabsMotionHelper::CountBeforeAndAfter() {
  auto res = std::make_pair(0, 0);

  for (auto& tab_info : expanded_tab_probes_) {
    // Ignore the tabs from the different tabstrips.
    if (tab_info.tab_strip_model != GetTargetTabStrip())
      continue;

    if (tab_info.index < GetTargetIndex()) {
      res.first++;
    } else {
      res.second++;
    }
  }

  return res;
}

std::optional<std::string> TabsMotionHelper::TakeMovingTabsFromParam() {
  absl::flat_hash_set<int> tab_set;
  absl::flat_hash_set<std::string> ext_set;

  tab_set =
      absl::flat_hash_set<int>(local_.tab_ids.begin(), local_.tab_ids.end());
  ext_set = absl::flat_hash_set<std::string>(local_.tab_ext_ids.begin(),
                                             local_.tab_ext_ids.end());

  tab_probes_ = ResolveTabs(tab_set, ext_set);

  if (tab_probes_.empty()) {
    return "nothing is moving";
  }

  if (Has(TabMotionTweaks::kExpandRelated)) {
    std::optional<std::string> error;
    expanded_tab_probes_ = related_tabs::Expand(tab_probes_, &error);
    if (error) {
      return error;
    }
  } else {
    expanded_tab_probes_ = tab_probes_;
  }

  if (expanded_tab_probes_.empty()) {
    return "tabs expand to nothing";
  }

  std::pair<int, int> pinned_unpinned =
      related_tabs::CountPinned(expanded_tab_probes_);

  if (pinned_unpinned.first && pinned_unpinned.second) {
    return "can't move pinned and unpinned tabs together";
  }

  if (pinned_unpinned.first)
    moving_pinned_ = true;

  return std::nullopt;
}

const std::vector<TabsMotionHelper::Move>& TabsMotionHelper::GetMoves() const {
  return moves_;
}

const TabsMotionHelper::Move& TabsMotionHelper::GetFirstMove() const {
  CHECK(!moves_.empty());
  return moves_[0];
}

// Moving tab_probes to the given index and the window. The function creates a
// list of moves to get the tabs in to the target state.
std::optional<std::string> TabsMotionHelper::CreateMoves() {
  auto& items = GetExpandedProbes();

  if (IsVoidMotion() || items.empty()) {
    return std::nullopt;
  }

  moves_.reserve(items.size());

  // Now, we have a list of tabs (Item's) and we have all the information we
  // need to actually move the tabs.
  std::vector<::vivaldi::TabProbe> same_left;
  std::vector<::vivaldi::TabProbe> same_right;
  std::vector<::vivaldi::TabProbe> cross;

  same_left.reserve(items.size());
  same_right.reserve(items.size());
  cross.reserve(items.size());

  int insert_index = GetTargetIndex();

  // Split the tabs to 3 groups. Tha tabs moving before/after the target index
  // and the tabs moving to the different window.
  for (const auto& it : items) {
    int src_window_id =
        extensions::ExtensionTabUtil::GetWindowIdOfTab(it.contents);
    if (src_window_id != GetWindowId()) {
      cross.push_back(it);
    } else if (it.index < insert_index) {
      same_left.push_back(it);
    } else {
      same_right.push_back(it);
    }
  }

  int fix = 0;
  if (!same_right.empty()) {
    fix = -1;
  }

  const int insert_index_orig = insert_index;
  for (const auto& it : same_right) {
    moves_.push_back({it.tab_id, insert_index, it.contents});
    ++insert_index;
  }

  if (!same_right.empty())
    insert_index = insert_index_orig - 1;

  // The tabs in 'same_left' are moved from left to right. When these moves are
  // executed by TabsPrivateMoveFunction::MoveTab (it behaves the same way as
  // chrome.tabs.move() while moving a single tab. The related logic was
  // actually taken from there), specifying the same 'insert_index' for all of
  // them results in preserving their original relative order. This is due to
  // the internal mechanics of how MoveTab reorders tabs when multiple
  // operations target the same index, effectively "slotting" them into place
  // without reversing their sequence.
  for (const auto& it : same_left) {
    moves_.push_back({it.tab_id, insert_index, it.contents});
  }

  for (const auto& it : cross) {
    moves_.push_back({it.tab_id, insert_index, it.contents});
    ++insert_index;
  }

  reparent_id_ = SuggestReparentId(fix);

  if (reparent_id_ && !moves_.empty()) {
    content::WebContents* first_tab_contents = moves_[0].contents;
    ::vivaldi::TabExtData* first_tab_ext = TabExtData::Get(first_tab_contents);
    if (*reparent_id_ == first_tab_ext->GetExtId()) {
      // Handle glitch in topological sort, prevents an infinite loop in
      // recursion. Note, the algorithm works over the topologivally sorted
      // tree, but it must handle the cases, when the tree is not sorted!
      // Unsorted tree is actually a valid state, as there are many
      // possible tab manipulations and not all of them are related-tabs
      // friendly.
      reparent_id_ = first_tab_ext->GetParentExtId();
    } else if (*reparent_id_ == first_tab_ext->GetExtId()) {
      // This should never happen, but we are not crashing, right?
      LOG(WARNING) << "potential paretn-child loop detected"
                   << reparent_id_.value_or("n/a");
      reparent_id_ = std::nullopt;
    }
  }

  return std::nullopt;
}  // TabsMotionHelper::CreateMovesInternal

// Finds the common group for a list of tabs.
std::optional<std::string> TabsMotionHelper::UpdateCommonGroup() {
  CHECK(!common_group_);
  common_group_ = tab_probe::IdentifyGroup(GetExpandedProbes());
  return std::nullopt;
}

std::optional<TabProbe> TabsMotionHelper::GetTargetProbe() const {
  return target_probe_;
}

bool TabsMotionHelper::MovingOverSelf() const {
  if (GetExpandedProbes().empty())
    return false;
  std::optional<vivaldi::TabProbe> target =
      tab_probe::TabLookup(target_index_, GetTargetTabStrip());
  if (!target)
    return false;
  size_t size = GetExpandedProbes().size();
  return GetExpandedProbes()[size - 1].contents == target->contents;
}

TabsMotionHelper::Expected TabsMotionHelper::Create(const LocalParams& local,
                                                    bool verbose) {
  std::unique_ptr<TabsMotionHelper> helper(
      new TabsMotionHelper(std::move(local)));
  using InitFunction = std::optional<std::string> (TabsMotionHelper::*)();
  constexpr InitFunction init_functions[] = {
      &TabsMotionHelper::TweaksConsistencyCheck,
      &TabsMotionHelper::TakeMovingTabsFromParam,
      &TabsMotionHelper::RecognizeTarget,
      &TabsMotionHelper::UpdateGroupsCount,
      &TabsMotionHelper::UpdateCommonGroup,
      &TabsMotionHelper::CreateMoves,
      &TabsMotionHelper::RecognizeTargetGroup,
      &TabsMotionHelper::HandlePinning,
      &TabsMotionHelper::CheckGroupChange,
  };

  std::optional<std::string> err;
  for (InitFunction fn : init_functions) {
    err = (helper.get()->*fn)();
    if (err) {
      break;
    }
  }

  if (err) {
    if (verbose) {
      return base::unexpected(Error{
          .error_message = *err,
          .diagnostics = helper->GetDiagnostics(),
      });
    }

    return base::unexpected(Error{
        .error_message = *err,
    });
  }

  return std::move(helper);
}

TabsMotionHelper::Diagnostics TabsMotionHelper::GetDiagnostics() const {
  std::vector<std::string> lines;

  if (local_.debug) {
    lines.emplace_back("MotionDebug >>>> : " + *local_.debug);
  }

  if (local_.is_target_integer()) {
    lines.emplace_back("TARGET: " +
                       base::NumberToString(std::get<int>(local_.target)));
  } else if (local_.is_target_string()) {
    lines.emplace_back("TARGET: " + std::get<std::string>(local_.target));
  } else {
    lines.emplace_back("TARGET: n/a");
  }

  lines.emplace_back("TARGET index=" + base::NumberToString(target_index_));

  const auto& moves = GetMoves();
  int first_index = moves.empty() ? -1 : moves[0].insert_index;

  std::string target_ext_id = "-";
  if (GetTargetProbe()) {
    target_ext_id = tab_probe::GetExtId(*GetTargetProbe()).value_or("-");
  }

  lines.emplace_back("TARGET_TAB=" + target_ext_id);
  lines.emplace_back("TARGET_WINDOW_ID=" + base::NumberToString(GetWindowId()) +
                     " local=" + IdToString(local_.window_id));
  lines.emplace_back("REPARENT_ID=" + GetReparentId().value_or("-"));

  // We want Dump to work even in case of error.
  if (target_probe_) {
    lines.emplace_back(
        "TARGET_WORKSPACE=" + IdToString(GetTargetWorkspaceId()) +
        " local=" + IdToString(local_.workspace_id));

    lines.emplace_back("MOVING_OVER_SELF=" +
                       std::string(MovingOverSelf() ? "true" : "false"));

    lines.emplace_back("MOVES count=" + base::NumberToString(moves.size()) +
                       " first_index=" + base::NumberToString(first_index));

    if (target_group_) {
      lines.emplace_back("TARGET_IS_GROUP: " + *target_group_);
    }

    if (common_group_) {
      lines.emplace_back("COMMON_GROUP: " + *common_group_);
    }

    if (group_cache_valid_) {
      lines.emplace_back("SUGGESTED_GROUP: " + SuggestGroup().value_or("-"));
    }
  } else {
    lines.emplace_back("TAB_STRIP=n/a");
  }

  for (int i = 0; i <= static_cast<int>(TabMotionTweaks::kMaxValue); ++i) {
    TabMotionTweaks tweak = static_cast<TabMotionTweaks>(i);
    const std::string tweak_str =
        extensions::vivaldi::tabs_private::ToString(tweak);

    if (Has(tweak)) {
      lines.emplace_back("TWEAK *: " + tweak_str);
    } else {
      lines.emplace_back("TWEAK -: " + tweak_str);
    }
  }
  return lines;
}

void TabsMotionHelper::Dump(const TabsMotionHelper::Error& error) {
  LOG(INFO) << "--- TabsMotionHelper::DumpParams BEGIN ---";
  LOG(INFO) << ">>> ERROR: " << error.error_message;
  LogLines(error.diagnostics, " ");
  LOG(INFO) << "--- TabsMotionHelper::DumpParams END ---";
}

// For debugging only.
void TabsMotionHelper::Dump(const TabsMotionHelper::Diagnostics& lines) {
  if (lines.empty())
    return;
  LOG(INFO) << "--- TabsMotionHelper::DumpParams BEGIN ---";
  LogLines(lines, " ");
  LOG(INFO) << "--- TabsMotionHelper::DumpParams END ---";
}

}  // namespace vivaldi
