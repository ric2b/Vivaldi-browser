// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "extensions/ext_data/stack_group_mapping.h"

#include <cstdlib>
#include <utility>
#include <vector>

#include "app/vivaldi_apptools.h"
#include "base/containers/flat_set.h"
#include "base/functional/bind.h"
#include "base/hash/hash.h"
#include "base/logging.h"
#include "base/memory/ptr_util.h"
#include "base/no_destructor.h"
#include "browser/features/vivaldi_features.h"
#include "browser/related_tab_strip_helper.h"
#include "chrome/browser/profiles/incognito_helpers.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/ext_data/stack_group_mapping_bridge.h"
#include "components/ext_data/tab_ext_data_impl.h"
#include "components/keyed_service/content/browser_context_dependency_manager.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "extensions/helper/ext_data_helper.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace vivaldi {
namespace {

constexpr int kGroupsCountBeforeGC = 200;

bool g_use_vivaldi_stack_mapping_for_testing = false;

int ToIntegerGroupId(tab_groups::TabGroupId group_id) {
  uint32_t hash = base::PersistentHash(group_id.ToString());
  return std::abs(static_cast<int>(hash));
}

const std::string* GetStringValue(const TabExtData* ext_data, TabExtKey key) {
  const base::Value* val = ext_data->Get(key);
  return val ? val->GetIfString() : nullptr;
}

class StackGroupMapperNotifierRouter : public StackGroupMapperNotifier {
 public:
  void NotifyExtDataChange(const TabExtData* ext_data,
                           const std::string_view& key,
                           const base::Value* value) override {
    GetMapper(ext_data)->NotifyExtDataChange(ext_data, key, value);
  }

  void NotifyExtDataDetached(const TabExtData* ext_data) override {
    GetMapper(ext_data)->NotifyExtDataDetached(ext_data);
  }

 private:
  static StackGroupMapper* GetMapper(const TabExtData* ext_data) {
    CHECK(UseVivaldiStackMapping());
    content::WebContents* web_contents =
        const_cast<TabExtData*>(ext_data)->GetWebContents();
    CHECK(web_contents);
    return StackGroupMapperFactory::GetForBrowserContext(
        web_contents->GetBrowserContext());
  }
};
}  // namespace

StackGroupMapper::StackGroupMapper(PrefService* prefs) {
  prefs_registrar_.Init(prefs);
  prefs_registrar_.Add(vivaldiprefs::kTabsStackingOpenAccordions,
                       base::BindRepeating(&StackGroupMapper::OnPrefChanged,
                                           base::Unretained(this)));
  OnPrefChanged();
}

StackGroupMapper::~StackGroupMapper() = default;

// There is no obvious and reliable mechanism how to remove the group from the
// mapper when the group disappears so far. This function iterates all the tabs
// and cleans up the ghost groups in the mapping.
// TODO: ref-count the groups and get rid of this function.
void StackGroupMapper::CollectGarbage() {
  if (inserts_ == 0) {
    return;
  }
  inserts_ = 0;
  base::flat_set<std::string> stack_ids;

  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser_window_interface) {
        TabListInterface* tab_list =
            TabListInterface::From(browser_window_interface);
        if (!tab_list) {
          return true;
        }

        for (int i = 0; i < tab_list->GetTabCount(); ++i) {
          tabs::TabInterface* tab = tab_list->GetTab(i);
          if (!tab) {
            continue;
          }

          auto* ext_data = tab->GetTabExtData();
          if (!ext_data) {
            continue;
          }

          std::optional<std::string> ext_id = ext_data->GetGroupId();
          if (!ext_id) {
            continue;
          }

          stack_ids.insert(*ext_id);
        }
        return true;
      });

  for (auto it = group_info_.begin(); it != group_info_.end();) {
    const std::string& stack_id = it->first;
    if (stack_ids.contains(stack_id)) {
      ++it;
      continue;
    }

    tab_groups::TabGroupId group_id = it->second.GetId();
    group_to_stack_.erase(group_id);
    integer_group_to_stack_.erase(ToIntegerGroupId(group_id));
    it = group_info_.erase(it);
  }
}

std::optional<int> StackGroupMapper::StackIdToGroupId(
    const std::string& uuid) const {
  auto group_info_it = group_info_.find(uuid);
  if (group_info_it == group_info_.end()) {
    return std::nullopt;
  }
  return ToIntegerGroupId(group_info_it->second.GetId());
}

TabGroupInfo & StackGroupMapper::GroupInfoEntry(const std::string& uuid) {
  auto group_info_it = group_info_.find(uuid);
  if (group_info_it != group_info_.end()) {
    return group_info_it->second;
  }

  inserts_++;

  // Run garbage collector when number of created groups is > 200.
  if (inserts_ > kGroupsCountBeforeGC) {
    CollectGarbage();
  }

  TabGroupInfo & info = group_info_[uuid];
  group_to_stack_.emplace(info.GetId(), uuid);
  integer_group_to_stack_.emplace(ToIntegerGroupId(info.GetId()), uuid);
  return info;
}

tab_groups::TabGroupId StackGroupMapper::GetOrCreateTabGroupId(
    const std::string& uuid) {

  return GroupInfoEntry(uuid).GetId();
}

std::optional<std::string> StackGroupMapper::GetStackId(
    tab_groups::TabGroupId group_id) const {
  auto group_to_stack_it = group_to_stack_.find(group_id);
  if (group_to_stack_it == group_to_stack_.end()) {
    return std::nullopt;
  }

  return group_to_stack_it->second;
}

std::optional<std::string> StackGroupMapper::GetStackId(int group_id) const {
  auto integer_group_to_stack_it = integer_group_to_stack_.find(group_id);
  if (integer_group_to_stack_it == integer_group_to_stack_.end()) {
    return std::nullopt;
  }

  return integer_group_to_stack_it->second;
}

std::optional<TabGroupInfo> StackGroupMapper::GetGroupInfo(int group_id) const {
  std::optional<std::string> uuid = GetStackId(group_id);
  if (!uuid)
    return std::nullopt;

  auto it = group_info_.find(*uuid);
  if (it == group_info_.end())
    return std::nullopt;
  return it->second;
}

std::optional<TabGroupInfo> StackGroupMapper::GetGroupInfo(
    tab_groups::TabGroupId group_id) const {
  std::optional<std::string> uuid = GetStackId(group_id);
  if (!uuid)
    return std::nullopt;

  auto it = group_info_.find(*uuid);
  if (it == group_info_.end())
    return std::nullopt;
  return it->second;
}

void StackGroupMapper::UpdateExtDataKey(const std::string& group_id,
                                        const TabExtData* ext_data) {
  TabGroupInfo& entry = GroupInfoEntry(group_id);
  if (const std::string* s =
          GetStringValue(ext_data, TabExtKey::kFixedGroupTitle)) {
    entry.property.SetTitle(*s);
  }

  if (const std::string* s = GetStringValue(ext_data, TabExtKey::kGroupColor)) {
    entry.property.SetColor(*s);
  }
}

void StackGroupMapper::NotifyExtDataDetached(const TabExtData* ext_data) {
  // The tab was deleted, we must run GC next time before we read the state of
  // the groups. (inserts_ must be > 0)
  inserts_ = std::max(1, inserts_);
}

void StackGroupMapper::NotifyExtDataChange(const TabExtData* ext_data,
                                           const std::string_view& str_key,
                                           const base::Value *val) {
  CHECK(UseVivaldiStackMapping());
  TabExtKey key =
      vivaldi::StringToTabExtKey(str_key).value_or(TabExtKey::kUndefined);

  if (key == TabExtKey::kUndefined) {
    return;
  }

  if (!val) {
    if (key == TabExtKey::kGroupId_) {
      // The group was removed. We need to GC  before we can get result for
      // chrome.tabGroups.get().
      inserts_ = std::max(1, inserts_);
    }
    return;
  }

  std::optional<std::string> group_id = ext_data->GetGroupId();
  if (!group_id) {
    if (key == TabExtKey::kGroupId_) {
      // This can typically happen during restore, when keys like "groupColor"
      // are set before the actual groupId. If this happens, we need to create
      // or update the mapping when the groupId is actually set.
      const std::string* s = val->GetIfString();
      if (!s) {
        return;
      }

      GetOrCreateTabGroupId(*s);
      UpdateExtDataKey(*s, ext_data);
    }
    return;
  }

  // Ensure all the mappins are in place.
  TabGroupInfo & entry = GroupInfoEntry(*group_id);

  const std::string* s = val->GetIfString();
  if (!s) {
    return;
  }

  switch (key) {
    case TabExtKey::kFixedGroupTitle:
      entry.property.SetTitle(*s);
      break;
    case TabExtKey::kGroupColor:
      entry.property.SetColor(*s);
      break;
    default:
      break;
  }
}

std::vector<tab_groups::TabGroupId> StackGroupMapper::GetGroupsInTabStrip(
    TabStripModel* tab_strip) const {
  base::flat_set<tab_groups::TabGroupId> result;
  for (tabs::TabInterface* tab : *tab_strip) {
    auto* ext_data = tab->GetTabExtData();
    if (!ext_data) {
      continue;
    }

    std::optional<std::string> stack_id = ext_data->GetGroupId();
    if (!stack_id) {
      continue;
    }

    auto it = group_info_.find(*stack_id);
    if (it == group_info_.end()) {
      continue;
    }

    result.insert(it->second.GetId());
  }

  return std::vector<tab_groups::TabGroupId>(result.begin(), result.end());
}

void StackGroupMapper::UpdateGroupProperty(const std::string& uuid,
                                           const TabGroupProperty& property) {
  vivaldi::related_tabs::VivaldiSanitizerGuard guard;
  guard.InsertAll();

  if (property.GetTitle()) {
    ext_data_helper::SetGroupTitle(uuid, property.GetTitle());
  }
  if (property.GetColor()) {
    ext_data_helper::SetGroupColor(uuid, property.GetColor());
  }
  // The list of expanded stacks lives in the
  // vivaldiprefs::kTabsStackingOpenAccordions preference, changing it notifies
  // OnPrefChanged() which updates the expanded flags in group_info_.
  SetStackExpanded(uuid, property.IsExpanded());
}

bool StackGroupMapper::IsValidGroupId(int group_id) {
  CollectGarbage();
  return GetStackId(group_id).has_value();
}

StackGroupMapperFactory* StackGroupMapperFactory::GetInstance() {
  return base::Singleton<StackGroupMapperFactory>::get();
}

StackGroupMapper* StackGroupMapperFactory::GetForBrowserContext(
    content::BrowserContext* context) {
  // Ensure nobody uses the mapper if disabled.
  CHECK(UseVivaldiStackMapping() || g_use_vivaldi_stack_mapping_for_testing);
  return static_cast<StackGroupMapper*>(
      GetInstance()->GetServiceForBrowserContext(context, true));
}

StackGroupMapperFactory::StackGroupMapperFactory()
    : BrowserContextKeyedServiceFactory(
          "StackGroupMapper",
          BrowserContextDependencyManager::GetInstance()) {
  static base::NoDestructor<StackGroupMapperNotifierRouter> notifier;
  if (UseVivaldiStackMapping()) {
    SetStackGroupMapperNotifier(notifier.get());
  }
}

StackGroupMapperFactory::~StackGroupMapperFactory() = default;

std::unique_ptr<KeyedService>
StackGroupMapperFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  CHECK(context);
  return base::WrapUnique(
      new StackGroupMapper(static_cast<Profile*>(context)->GetPrefs()));
}

bool StackGroupMapperFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

base::flat_set<std::string> StackGroupMapper::GetExpandedStacks() {
  // Reads expanded stacks from "vivaldi.tabs.stacking.open_accordions"
  // prefs where we store it in JS.
  const base::Value* pref_value = GetOpenAccordionsPrefValue();
  if (!pref_value) {
    return base::flat_set<std::string>();
  }

  base::flat_set<std::string> expanded_stacks;
  for (const base::Value& v : pref_value->GetList()) {
    const std::string* s = v.GetIfString();
    if (s) {
      expanded_stacks.insert(*s);
    }
  }
  return expanded_stacks;
}

const base::Value* StackGroupMapper::GetOpenAccordionsPrefValue() const {
  const PrefService* prefs = prefs_registrar_.prefs();
  if (!prefs) {
    return nullptr;
  }

  const PrefService::Preference* pref =
      prefs->FindPreference(vivaldiprefs::kTabsStackingOpenAccordions);
  if (!pref || !pref->GetValue() || !pref->GetValue()->is_list()) {
    return nullptr;
  }

  return pref->GetValue();
}

void StackGroupMapper::SetStackExpanded(const std::string& stack_id,
                                        bool expanded) {
  const base::Value* pref_value = GetOpenAccordionsPrefValue();
  if (!pref_value) {
    return;
  }

  base::ListValue open_accordions = pref_value->GetList().Clone();
  if (open_accordions.contains(stack_id) == expanded) {
    // The stack is already in the requested state.
    return;
  }

  if (expanded) {
    open_accordions.Append(stack_id);
  } else {
    open_accordions.EraseValue(base::Value(stack_id));
  }

  prefs_registrar_.prefs()->Set(vivaldiprefs::kTabsStackingOpenAccordions,
                                base::Value(std::move(open_accordions)));
}

content::BrowserContext* StackGroupMapperFactory::GetBrowserContextToUse(
    content::BrowserContext* context) const {
  return GetBrowserContextRedirectedInIncognito(context);
}

void StackGroupMapper::OnPrefChanged() {
  // Remove old expanded flags
  for (const auto& s : expanded_stacks_) {
    auto it = group_info_.find(s);
    if (it == group_info_.end()) {
      continue;
    }
    it->second.property.SetExpanded(false);
  }
  expanded_stacks_ = GetExpandedStacks();
  // Set new expanded flags
  for (const auto& s : expanded_stacks_) {
    GroupInfoEntry(s).property.SetExpanded(true);
  }
}

bool UseVivaldiStackMapping() {
  if (!vivaldi::IsVivaldiRunning()) {
    return false;
  }

  return base::FeatureList::IsEnabled(::vivaldi_features::kVivaldiStackMapping);
}

void UseVivaldiStackMappingForTesting() {
  g_use_vivaldi_stack_mapping_for_testing = true;
}
}  // namespace vivaldi
