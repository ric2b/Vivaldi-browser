// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ui_bindings/vivaldi_extension_bridge.h"

#include "chrome/browser/profiles/profile.h"
#include "ui/ui_bindings/vivaldi_extension_binder_provider.h"
#include "ui/ui_bindings/vivaldi_extension_bridge_factory.h"

VivaldiExtensionBridge::VivaldiExtensionBridge(Profile* profile) {
  VivaldiExtensionBinderProvider::Register(profile);
}

VivaldiExtensionBridge::~VivaldiExtensionBridge() = default;

void VivaldiExtensionBridge::Shutdown() {
}
