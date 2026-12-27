// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#ifndef EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_H_
#define EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_H_

#include "build/build_config.h"
#include "extensions/buildflags/buildflags.h"

#if !BUILDFLAG(ENABLE_EXTENSIONS)
#error This header should not be included on systems without extensions.
#endif

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/memory/singleton.h"
#include "base/values.h"
#include "components/ext_data/stack_group_mapping_bridge.h"
#include "components/keyed_service/content/browser_context_keyed_service_factory.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/tab_groups/tab_group_color.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "extensions/ext_data/stack_group_mapping_types.h"

class TabStripModel;

namespace vivaldi {

class TabExtData;

class StackGroupMapper : public KeyedService {
 public:
  StackGroupMapper(const StackGroupMapper&) = delete;
  StackGroupMapper& operator=(const StackGroupMapper&) = delete;
  ~StackGroupMapper() override;

  tab_groups::TabGroupId GetOrCreateTabGroupId(const std::string& stack_id);
  std::optional<int> StackIdToGroupId(const std::string& stack_id) const;
  std::optional<std::string> GetStackId(tab_groups::TabGroupId group_id) const;
  std::optional<std::string> GetStackId(int group_id) const;
  std::optional<TabGroupInfo> GetGroupInfo(int group_id) const;
  std::optional<TabGroupInfo> GetGroupInfo(
      tab_groups::TabGroupId group_id) const;
  std::vector<tab_groups::TabGroupId> GetGroupsInTabStrip(
      TabStripModel* tab_strip) const;
  void UpdateGroupProperty(const std::string& uuid,
                           const TabGroupProperty& property);
  void NotifyExtDataChange(const TabExtData* ext_data,
                           const std::string_view& key,
                           const base::Value* val);
  void NotifyExtDataDetached(const TabExtData* ext_data);
  void CollectGarbage();
  bool IsValidGroupId(int group_id);

 private:
  TabGroupInfo& GroupInfoEntry(const std::string& stack_id);
  explicit StackGroupMapper(PrefService* prefs);
  friend class StackGroupMapperFactory;
  void UpdateExtDataKey(const std::string& group_id,
                        const TabExtData* ext_data);
  void OnPrefChanged();
  base::flat_set<std::string> GetExpandedStacks();
  // Returns "vivaldi.tabs.stacking.open_accordions" which holds the list of
  // expanded stack ids, or nullptr if the preference is not available.
  const base::Value* GetOpenAccordionsPrefValue() const;
  // Adds/removes |stack_id| to/from the list of expanded stacks kept in the
  // kOpenAccordionsPref preference.
  void SetStackExpanded(const std::string& stack_id, bool expanded);

  base::flat_map<tab_groups::TabGroupId, std::string> group_to_stack_;
  base::flat_map<int, std::string> integer_group_to_stack_;
  base::flat_map<std::string, TabGroupInfo> group_info_;
  base::flat_set<std::string> expanded_stacks_;
  PrefChangeRegistrar prefs_registrar_;

  // If this number is high, check the mappings and remove any groups that no
  // longer exist in the tab strips (call CollectGarbage()).
  int inserts_ = 0;
};

class StackGroupMapperFactory : public BrowserContextKeyedServiceFactory {
 public:
  static StackGroupMapper* GetForBrowserContext(
      content::BrowserContext* context);
  static StackGroupMapperFactory* GetInstance();

 private:
  friend struct base::DefaultSingletonTraits<StackGroupMapperFactory>;

  StackGroupMapperFactory();
  ~StackGroupMapperFactory() override;

  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  content::BrowserContext* GetBrowserContextToUse(
      content::BrowserContext* context) const override;
};

bool UseVivaldiStackMapping();
void UseVivaldiStackMappingForTesting();
}  // namespace vivaldi

#endif  // EXTENSIONS_EXT_DATA_STACK_GROUP_MAPPING_H_
