// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "extensions/common/features/permission_feature.h"

#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"

#if defined(VIVALDI_BUILD)
#include "app/vivaldi_apptools.h"
#include "extensions/common/permissions/permissions_info.h"
#endif  // VIVALDI_BUILD

namespace extensions {

Feature::Availability PermissionFeature::IsAvailableToContextImpl(
    const Extension* extension,
    mojom::ContextType context,
    const GURL& url,
    Feature::Platform platform,
    int context_id,
    bool check_developer_mode,
    const ContextData& context_data,
    DelegatedAvailabilityCheckHandler delegated_handler) const {
  Availability availability = SimpleFeature::IsAvailableToContextImpl(
      extension, context, url, platform, context_id, check_developer_mode,
      context_data, delegated_handler);
  if (!availability.is_available())
    return availability;

  // Our permission features are always compiled in, but the matching
  // APIPermissionInfos are only registered when the Vivaldi extension APIs are
  // built, which they are not on Android. HasAPIPermission() below CHECKs on
  // an unregistered permission, so treat it as simply not granted.
  if (extension && vivaldi::IsVivaldiRunning() &&
      !PermissionsInfo::GetInstance()->GetByName(name())) {
    return CreateAvailability(AvailabilityResult::kNotPresent,
                              extension->GetType());
  }

  if (extension && !extension->permissions_data()->HasAPIPermission(name())) {
    return CreateAvailability(AvailabilityResult::kNotPresent,
                              extension->GetType());
  }

  return CreateAvailability(AvailabilityResult::kIsAvailable);
}

}  // namespace extensions
