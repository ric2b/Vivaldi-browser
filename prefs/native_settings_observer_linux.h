// Copyright (c) 2015 Vivaldi Technologies

#ifndef PREFS_NATIVE_SETTINGS_OBSERVER_LINUX_H_
#define PREFS_NATIVE_SETTINGS_OBSERVER_LINUX_H_

#include "base/callback_list.h"
#include "prefs/native_settings_observer.h"

class Profile;

namespace vivaldi {

class NativeSettingsObserverLinux : public NativeSettingsObserver {
 public:
  explicit NativeSettingsObserverLinux(Profile* profile);
  ~NativeSettingsObserverLinux() override = default;

 private:
  // Writes vivaldi.system.desktop_theme_color from the OS color scheme. The
  // settings provider is used rather than ui::NativeTheme, which we overwrite
  // with the website color scheme preference.
  void UpdateDesktopThemeColor();

  void OnOsSettingsChanged(bool force_notify);

  base::CallbackListSubscription os_settings_subscription_;
};

}  // namespace vivaldi

#endif  // PREFS_NATIVE_SETTINGS_OBSERVER_LINUX_H_
