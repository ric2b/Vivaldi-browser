// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#ifndef COMPONENTS_EXT_DATA_STACK_GROUP_MAPPING_BRIDGE_H_
#define COMPONENTS_EXT_DATA_STACK_GROUP_MAPPING_BRIDGE_H_

#include <string_view>

#include "base/component_export.h"

namespace base {
class Value;
}

namespace vivaldi {

class TabExtData;

class COMPONENT_EXPORT(STACK_GROUP_MAPPING_BRIDGE) StackGroupMapperNotifier {
 public:
  virtual ~StackGroupMapperNotifier();

  // If value == nullptr, the key was deleted.
  virtual void NotifyExtDataChange(const TabExtData* ext_data,
                                   const std::string_view &key,
                                   const base::Value *value) = 0;

  // Detached from the tab - typically the tab was closed.
  virtual void NotifyExtDataDetached(const TabExtData* ext_data) = 0;
};

COMPONENT_EXPORT(STACK_GROUP_MAPPING_BRIDGE)
void SetStackGroupMapperNotifier(StackGroupMapperNotifier* notifier);

COMPONENT_EXPORT(STACK_GROUP_MAPPING_BRIDGE)
void NotifyStackGroupMapper(const TabExtData* ext_data,
                            const std::string_view &key,
                            const base::Value* value);


COMPONENT_EXPORT(STACK_GROUP_MAPPING_BRIDGE)
void NotifyStackGroupMapperExtDataDetached(const TabExtData* ext_data);

}  // namespace vivaldi

#endif  // COMPONENTS_EXT_DATA_STACK_GROUP_MAPPING_BRIDGE_H_
