// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef VIVALDI_EXTENSION_AIM_ELIGIBILITY_EXTENSION_BRIDGE_H_
#define VIVALDI_EXTENSION_AIM_ELIGIBILITY_EXTENSION_BRIDGE_H_

#include "components/keyed_service/core/keyed_service.h"

class Profile;

// Profile-keyed service that manages the Vivaldi-component extension's
// integration with the browser. It owns Profile-scoped extension resources,
// such as the Mojo service worker page handler factory, and initializes
// the Mojo binder providers.
class VivaldiExtensionBridge : public KeyedService {
 public:
  explicit VivaldiExtensionBridge(Profile* profile);

  VivaldiExtensionBridge(const VivaldiExtensionBridge&) = delete;
  VivaldiExtensionBridge& operator=(const VivaldiExtensionBridge&) = delete;

  ~VivaldiExtensionBridge() override;

  // KeyedService:
  void Shutdown() override;

};

#endif  // VIVALDI_EXTENSION_AIM_ELIGIBILITY_EXTENSION_BRIDGE_H_
