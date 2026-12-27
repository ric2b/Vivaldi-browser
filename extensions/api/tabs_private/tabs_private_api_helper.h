// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef EXTENSIONS_API_TABS_PRIVATE_TABS_PRIVATE_API_HELPER_H_
#define EXTENSIONS_API_TABS_PRIVATE_TABS_PRIVATE_API_HELPER_H_

#include <optional>
#include <string>

class ExtensionFunction;

namespace extensions {

bool VivaldiMoveTab(int tab_id,
                    int new_index,
                    const std::optional<int>& window_id,
                    ExtensionFunction* fn,
                    std::string* error);

}  // namespace extensions

#endif  // EXTENSIONS_API_TABS_PRIVATE_TABS_PRIVATE_API_HELPER_H_
