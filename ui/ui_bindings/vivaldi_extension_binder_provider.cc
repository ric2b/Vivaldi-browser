// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ui_bindings/vivaldi_extension_binder_provider.h"

#include <memory>

#include "app/vivaldi_constants.h"
#include "base/types/pass_key.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "extensions/browser/extension_mojo_binder_registry_factory.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

#include "ui/ui_bindings/interface_impl.h"

#include "ui/ui_bindings/vivaldi_ui_bindings.mojom.h"

namespace extensions {
template <>
void ExtensionMojoBinderRegistry::RegisterProvider(
    base::PassKey<VivaldiExtensionBinderProvider>,
    std::unique_ptr<ExtensionMojoBinderProvider> provider) {
  RegisterProviderImpl(std::move(provider));
}
}  // namespace extensions

namespace vivaldi {

void BindFactoryReceiverForFrame(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<mojom::Utilities> receiver) {
  // Only valid for the main frame.
  if (render_frame_host->GetParent()) {
    return;
  }
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<UtilitiesImpl>(render_frame_host), std::move(receiver));
}

} // namespace vivaldi

// static
void VivaldiExtensionBinderProvider::Register(
    content::BrowserContext* browser_context) {
  extensions::ExtensionMojoBinderRegistryFactory::GetOrCreateForBrowserContext(
      browser_context)
      ->RegisterProvider(base::PassKey<VivaldiExtensionBinderProvider>(),
                         std::make_unique<VivaldiExtensionBinderProvider>());
}

VivaldiExtensionBinderProvider::VivaldiExtensionBinderProvider()
    : ExtensionMojoBinderProvider(vivaldi::kVivaldiAppId) {}

VivaldiExtensionBinderProvider::~VivaldiExtensionBinderProvider() = default;

bool VivaldiExtensionBinderProvider::IsMojoJsEnabledForFrame() const {
  return true;
}

bool VivaldiExtensionBinderProvider::IsMojoJsEnabledForServiceWorker() const {
  // Not needed yet. See AimEligibilityExtensionBinderProvider for pattern.
  return false;
}

void VivaldiExtensionBinderProvider::PopulateFrameBinders(
    mojo::BinderMapWithContext<content::RenderFrameHost*>& binder_map,
    content::RenderFrameHost* render_frame_host,
    const extensions::Extension& extension) {
  binder_map.Add<vivaldi::mojom::Utilities>(
      base::BindRepeating(&vivaldi::BindFactoryReceiverForFrame));
}
