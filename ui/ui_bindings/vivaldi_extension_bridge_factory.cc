// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ui_bindings/vivaldi_extension_bridge_factory.h"

#include <memory>

#include "base/feature_list.h"
#include "chrome/browser/profiles/profile.h"
#include "ui/ui_bindings/vivaldi_extension_bridge.h"
#include "extensions/browser/extension_mojo_binder_registry_factory.h"

// static
VivaldiExtensionBridge*
VivaldiExtensionBridgeFactory::GetForProfile(Profile* profile) {
  return static_cast<VivaldiExtensionBridge*>(
      GetInstance()->GetServiceForBrowserContext(profile, true));
}

// static
VivaldiExtensionBridgeFactory* VivaldiExtensionBridgeFactory::GetInstance() {
  static base::NoDestructor<VivaldiExtensionBridgeFactory> instance;
  return instance.get();
}

VivaldiExtensionBridgeFactory::VivaldiExtensionBridgeFactory()
    : ProfileKeyedServiceFactory(
          "VivaldiExtensionBridge",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOwnInstance)
              .WithGuest(ProfileSelection::kOwnInstance)
              .Build()) {
  DependsOn(extensions::ExtensionMojoBinderRegistryFactory::GetInstance());
}

VivaldiExtensionBridgeFactory::~VivaldiExtensionBridgeFactory() =
    default;

std::unique_ptr<KeyedService>
VivaldiExtensionBridgeFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<VivaldiExtensionBridge>(
      Profile::FromBrowserContext(context));
}

bool VivaldiExtensionBridgeFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}