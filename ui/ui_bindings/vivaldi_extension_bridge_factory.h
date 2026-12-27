// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef VIVALDI_EXTENSION_BRIDGE_FACTORY_H_
#define VIVALDI_EXTENSION_BRIDGE_FACTORY_H_

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"

class VivaldiExtensionBridge;

// Factory for the `VivaldiExtensionBridge` KeyedService.
// During construction, it registers the Mojo binder provider for the
// passing ownership so that incoming frame-scoped and
// service-worker-scoped Mojo interface requests route to the
// `VivaldiExtensionBridge`.

class VivaldiExtensionBridgeFactory : public ProfileKeyedServiceFactory {
 public:
  static VivaldiExtensionBridge* GetForProfile(Profile* profile);
  static VivaldiExtensionBridgeFactory* GetInstance();

 private:
  friend base::NoDestructor<VivaldiExtensionBridgeFactory>;

  VivaldiExtensionBridgeFactory();
  ~VivaldiExtensionBridgeFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
};

#endif  // VIVALDI_EXTENSION_BRIDGE_FACTORY_H_
