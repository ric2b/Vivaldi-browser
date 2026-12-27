// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "components/ext_data/stack_group_mapping_bridge.h"

#include "base/check.h"

namespace vivaldi {
namespace {
StackGroupMapperNotifier* g_notifier = nullptr;
}  // namespace

StackGroupMapperNotifier::~StackGroupMapperNotifier() = default;

void SetStackGroupMapperNotifier(StackGroupMapperNotifier* notifier) {
  CHECK(notifier);
  if (notifier == g_notifier) {
    // Simple CHECK(!g_notifier) would fail in tests.
    return;
  }
  CHECK(!g_notifier);
  g_notifier = notifier;
}

void NotifyStackGroupMapper(const TabExtData* ext_data,
                            const std::string_view &key,
                            const base::Value* value) {
  if (g_notifier) {
    g_notifier->NotifyExtDataChange(ext_data, key, value);
  }
}

void NotifyStackGroupMapperExtDataDetached(const TabExtData* ext_data) {
  if (g_notifier) {
    g_notifier->NotifyExtDataDetached(ext_data);
  }
}

}  // namespace vivaldi
