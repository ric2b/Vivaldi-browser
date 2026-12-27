// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#ifndef NATIVE_WEB_THEME_OBSERVER_H_
#define NATIVE_WEB_THEME_OBSERVER_H_

#include <memory>
#include <optional>

#include "base/memory/raw_ptr.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/webui/flags/flags_state.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "third_party/blink/public/mojom/css/preferred_color_scheme.mojom-shared.h"
#include "ui/native_theme/native_theme.h"

class Profile;
namespace content {
class BrowserContext;
class WebContents;
}  // namespace content
namespace flags_ui {
class FlagsStorage;
}  // namespace flags_ui

namespace vivaldi {

// The darkness key exported by each profile's own UI context into its own
// store; private profiles use a dedicated key so they never clobber the
// normal profile's value.
const char* ThemeIsDarkPref(const Profile* profile);

// Website color scheme (prefers-color-scheme) resolved from this profile's
// settings: manual Light/Dark wins, "Auto" follows the theme in use. An
// empty result means "Auto" with no darkness export in this store yet (the
// hub has not run there); callers must leave their computed scheme alone.
std::optional<ui::NativeTheme::PreferredColorScheme>
ResolveWebColorSchemeForProfile(const Profile* profile);

// The same value as the mojom type used by web preferences.
blink::mojom::PreferredColorScheme ToMojomPreferredColorScheme(
    ui::NativeTheme::PreferredColorScheme scheme);

// Fork point: Follow theme makes the Vivaldi theme win over color mode.
blink::mojom::PreferredColorScheme OverrideWebColorScheme(
    content::WebContents* web_contents,
    blink::mojom::PreferredColorScheme computed);

class NativeWebThemeObserver : public extensions::BrowserContextKeyedAPI {
 public:
  enum PreferredColorScheme {
    Auto = 0,
    Light,
    Dark,
  };

  explicit NativeWebThemeObserver(content::BrowserContext* context);

  NativeWebThemeObserver(const NativeWebThemeObserver&) = delete;
  NativeWebThemeObserver& operator=(const NativeWebThemeObserver&) = delete;

  ~NativeWebThemeObserver() override;

  // The private profile must get its own instance: it resolves the website
  // color scheme from its own theme's exported darkness.
  static const bool kServiceHasOwnInstanceInIncognito = true;
  static extensions::BrowserContextKeyedAPIFactory<NativeWebThemeObserver>*
  GetFactoryInstance();

 private:
  void UpdateWebTheme();
  void OnForceDarkThemeChange();
  void OnAboutFlagsStorageRecieved(
      std::unique_ptr<flags_ui::FlagsStorage> storage,
      flags_ui::FlagAccess access);

  friend class extensions::BrowserContextKeyedAPIFactory<
      NativeWebThemeObserver>;

  // BrowserContextKeyedAPI implementation.
  static const char* service_name() { return "NativeWebThemeObserver"; }
  static const bool kServiceIsNULLWhileTesting = true;

  raw_ptr<Profile> profile_;
  PrefChangeRegistrar local_state_change_registrar;
  PrefChangeRegistrar pref_change_registrar;
  std::unique_ptr<flags_ui::FlagsStorage> flags_storage_;
};

}  // namespace vivaldi

#endif  // NATIVE_WEB_THEME_OBSERVER_H_
