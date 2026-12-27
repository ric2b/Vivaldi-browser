// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/android/extensions/extension_actions_bridge.h"

#include <memory>
#include <variant>

#include "base/android/jni_string.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "ui/events/android/key_event_android.h"

// Vivaldi
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_util.h"

// Must come after all headers that specialize FromJniType() / ToJniType().
#include "chrome/browser/ui/android/extensions/jni_headers/ExtensionAction_jni.h"
#include "chrome/browser/ui/android/extensions/jni_headers/ExtensionActionsBridge_jni.h"

namespace extensions {

ExtensionActionsBridge::ExtensionActionsBridge(
    BrowserWindowInterface* browser,
    const base::android::JavaRef<jobject>& java_object)
    : browser_(browser),
      profile_(browser->GetProfile()),
      java_object_(java_object) {}

ExtensionActionsBridge::~ExtensionActionsBridge() = default;

void ExtensionActionsBridge::Destroy(JNIEnv* env) {
  delete this;
}

static int64_t JNI_ExtensionActionsBridge_Init(
    JNIEnv* env,
    const base::android::JavaRef<jobject>& java_object,
    int64_t j_browser_window_interface) {
  BrowserWindowInterface* browser =
      reinterpret_cast<BrowserWindowInterface*>(j_browser_window_interface);
  return reinterpret_cast<int64_t>(
      new ExtensionActionsBridge(browser, java_object));
}


// Vivaldi VAB-13631
static std::vector<std::string>
JNI_ExtensionActionsBridge_GetExtensionIdsAllowedInPrivateTabs(JNIEnv* env,
                                                           Profile* profile) {
  std::vector<std::string> ids;
  // Prefs and the registry live on the original profile.
  Profile* original_profile = profile->GetOriginalProfile();
  ExtensionRegistry* registry = ExtensionRegistry::Get(original_profile);
  ExtensionPrefs* prefs = ExtensionPrefs::Get(original_profile);
  if (!registry || !prefs) {
    return ids;
  }
  for (const auto& extension : registry->enabled_extensions()) {
    if (util::CanBeIncognitoEnabled(extension.get()) &&
        prefs->IsIncognitoEnabled(extension->id())) {
      ids.push_back(extension->id());
    }
  }
  return ids;
}

}  // namespace extensions

DEFINE_JNI(ExtensionAction)
DEFINE_JNI(ExtensionActionsBridge)
