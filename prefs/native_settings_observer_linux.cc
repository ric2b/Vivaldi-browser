// Copyright (c) 2016 Vivaldi Technologies. All Rights Reserved.

#include "prefs/native_settings_observer_linux.h"

#include "base/functional/bind.h"
#include "ui/native_theme/native_theme.h"
#include "ui/native_theme/os_settings_provider.h"
#include "vivaldi/prefs/vivaldi_gen_pref_enums.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace vivaldi {

// static
NativeSettingsObserver* NativeSettingsObserver::Create(Profile* profile) {
  return new NativeSettingsObserverLinux(profile);
}

NativeSettingsObserverLinux::NativeSettingsObserverLinux(Profile* profile)
    : NativeSettingsObserver(profile) {
  // VB-132143: Seed from the desktop, in case it changed while Vivaldi was not
  // running, and then follow changes.
  UpdateDesktopThemeColor();
  // base::Unretained(this) is safe, the subscription dies with |this|.
  os_settings_subscription_ =
      ui::OsSettingsProvider::RegisterOsSettingsChangedCallback(
          base::BindRepeating(&NativeSettingsObserverLinux::OnOsSettingsChanged,
                              base::Unretained(this)));
}

void NativeSettingsObserverLinux::OnOsSettingsChanged(bool /* force_notify */) {
  // The flag is ignored, the current value is always read.
  UpdateDesktopThemeColor();
}

void NativeSettingsObserverLinux::UpdateDesktopThemeColor() {
  vivaldiprefs::SystemDesktopThemeColorValues theme_color =
      vivaldiprefs::SystemDesktopThemeColorValues::kLight;
  if (ui::OsSettingsProvider::Get().PreferredColorScheme() ==
      ui::NativeTheme::PreferredColorScheme::kDark) {
    theme_color = vivaldiprefs::SystemDesktopThemeColorValues::kDark;
  }
  SetPref(vivaldiprefs::kSystemDesktopThemeColor,
          static_cast<int>(theme_color));
}

}  // namespace vivaldi
