// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved.

#include "components/theme/native_web_theme_observer.h"

#include "app/vivaldi_apptools.h"
#include "base/feature_list.h"
#include "base/lazy_instance.h"
#include "base/task/sequenced_task_runner.h"
#include "browser/features/vivaldi_features.h"
#include "chrome/browser/about_flags.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/webui/flags/flags_storage.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "ui/native_theme/native_theme.h"

#include "prefs/vivaldi_pref_names.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace vivaldi {

const char* ThemeIsDarkPref(const Profile* profile) {
  return profile->IsOffTheRecord() ? vivaldiprefs::kThemeIsDarkPrivate
                                   : vivaldiprefs::kThemeIsDark;
}

std::optional<ui::NativeTheme::PreferredColorScheme>
ResolveWebColorSchemeForProfile(const Profile* profile) {
  switch (g_browser_process->local_state()->GetInteger(
      vivaldiprefs::kVivaldiPreferredColorScheme)) {
    case NativeWebThemeObserver::PreferredColorScheme::Auto: {
      // VB-132143 - With VivaldiFollowTheme off, "Auto" follows the OS scheme.
      if (!base::FeatureList::IsEnabled(vivaldi_features::kFollowTheme)) {
        const auto system =
            ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme();
        return system == ui::NativeTheme::PreferredColorScheme::kDark
                   ? ui::NativeTheme::PreferredColorScheme::kDark
                   : ui::NativeTheme::PreferredColorScheme::kLight;
      }
      // "Auto" follows the theme in use, not the OS. Each profile (including
      // the off-the-record one) keeps its own darkness export in its own
      // store; the prefs bridge routes private UI writes to it.
      const char* is_dark_pref = ThemeIsDarkPref(profile);
      const PrefService::Preference* is_dark =
          profile->GetPrefs()->FindPreference(is_dark_pref);
      if (is_dark && !is_dark->IsDefaultValue()) {
        return profile->GetPrefs()->GetBoolean(is_dark_pref)
                   ? ui::NativeTheme::PreferredColorScheme::kDark
                   : ui::NativeTheme::PreferredColorScheme::kLight;
      }
      // VB-132143 - Guest stores lack the theme pref; resolve via the owner.
      const Profile* original = profile->GetOriginalProfile();
      if (original && original != profile) {
        return ResolveWebColorSchemeForProfile(original);
      }
      // No export yet (fresh store, or pre-profile UI like the profile
      // picker): the theme has no say and must not force a light scheme.
      return std::nullopt;
    }
    case NativeWebThemeObserver::PreferredColorScheme::Light:
      return ui::NativeTheme::PreferredColorScheme::kLight;
    case NativeWebThemeObserver::PreferredColorScheme::Dark:
      return ui::NativeTheme::PreferredColorScheme::kDark;
    default:
      return ui::NativeTheme::PreferredColorScheme::kLight;
  }
}

blink::mojom::PreferredColorScheme ToMojomPreferredColorScheme(
    ui::NativeTheme::PreferredColorScheme scheme) {
  return scheme == ui::NativeTheme::PreferredColorScheme::kDark
             ? blink::mojom::PreferredColorScheme::kDark
             : blink::mojom::PreferredColorScheme::kLight;
}

blink::mojom::PreferredColorScheme OverrideWebColorScheme(
    content::WebContents* web_contents,
    blink::mojom::PreferredColorScheme computed) {
  if (!vivaldi::IsVivaldiRunning() || !web_contents) {
    return computed;
  }
  // VB-132143 - The theme owns the content scheme, not the browser color
  // mode. Stores with no export yet keep the computed (system) scheme.
  const auto scheme = ResolveWebColorSchemeForProfile(
      Profile::FromBrowserContext(web_contents->GetBrowserContext()));
  return scheme ? ToMojomPreferredColorScheme(*scheme) : computed;
}

NativeWebThemeObserver::NativeWebThemeObserver(content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)) {
  ::about_flags::GetStorage(
      profile_,
      base::BindOnce(&NativeWebThemeObserver::OnAboutFlagsStorageRecieved,
                     base::Unretained(this)));

  local_state_change_registrar.Init(g_browser_process->local_state());
  local_state_change_registrar.Add(
      vivaldiprefs::kVivaldiPreferredColorScheme,
      base::BindRepeating(&NativeWebThemeObserver::UpdateWebTheme,
                          base::Unretained(this)));

  // Every profile watches its own darkness export; a change re-resolves the
  // shared fallback value (normal profile only) and signals every WebContents
  // to re-check the value it stored in its WebPreferences.
  pref_change_registrar.Init(profile_->GetPrefs());
  pref_change_registrar.Add(
      vivaldiprefs::kAppearanceForceDarkModeTheme,
      base::BindRepeating(&NativeWebThemeObserver::OnForceDarkThemeChange,
                          base::Unretained(this)));
  pref_change_registrar.Add(
      ThemeIsDarkPref(profile_.get()),
      base::BindRepeating(&NativeWebThemeObserver::UpdateWebTheme,
                          base::Unretained(this)));

  UpdateWebTheme();
}

NativeWebThemeObserver::~NativeWebThemeObserver() = default;

void NativeWebThemeObserver::UpdateWebTheme() {
  // The shared NativeTheme keeps the system scheme for native views; web
  // content gets the scheme resolved from its own profile instead.

  // Every WebContents observes the web theme; on a notification the
  // embedder's color-related-state check (see
  // VivaldiContentBrowserClient) compares each tab's stored value against its
  // own profile's resolved scheme and recomputes when stale. Notifying
  // without a shared-value change is how a (private) profile pushes its own
  // differing scheme; tabs already in sync skip the work.
  ui::NativeTheme::GetInstanceForWeb()->NotifyOnNativeThemeUpdated();

  OnForceDarkThemeChange();
}

void NativeWebThemeObserver::OnForceDarkThemeChange() {
  auto* prefs = profile_->GetPrefs();
  const auto* local_state = g_browser_process->local_state();
  if (flags_storage_ && prefs && local_state) {
    const auto preferredColorScheme =
        local_state->GetInteger(vivaldiprefs::kVivaldiPreferredColorScheme);
    auto shouldForceDarkTheme =
        prefs->GetBoolean(vivaldiprefs::kAppearanceForceDarkModeTheme);

    // Force-dark keys off the same signal as "Auto".
    if (preferredColorScheme == PreferredColorScheme::Auto) {
      if (base::FeatureList::IsEnabled(vivaldi_features::kFollowTheme)) {
        shouldForceDarkTheme &=
            prefs->GetBoolean(ThemeIsDarkPref(profile_.get()));
      } else {
        // Flag off: the pre-Follow-Theme signal was the system scheme.
        shouldForceDarkTheme &= ui::NativeTheme::GetInstanceForNativeUi()
                                    ->preferred_color_scheme() ==
                                ui::NativeTheme::PreferredColorScheme::kDark;
      }
    } else {
      shouldForceDarkTheme &=
          preferredColorScheme == PreferredColorScheme::Dark;
    }

    ::about_flags::SetFeatureEntryEnabled(
        flags_storage_.get(),
        // "Enabled with selective inversion of non-image elements" or
        // "Default"
        shouldForceDarkTheme ? "enable-force-dark@6" : "enable-force-dark@0",
        true);

    prefs->SetBoolean(prefs::kWebKitForceDarkModeEnabled, shouldForceDarkTheme);
  }
}

void NativeWebThemeObserver::OnAboutFlagsStorageRecieved(
    std::unique_ptr<flags_ui::FlagsStorage> storage,
    flags_ui::FlagAccess) {
  flags_storage_ = std::move(storage);
}

static base::LazyInstance<extensions::BrowserContextKeyedAPIFactory<
    NativeWebThemeObserver>>::DestructorAtExit g_crashreport_observer_factory =
    LAZY_INSTANCE_INITIALIZER;

extensions::BrowserContextKeyedAPIFactory<NativeWebThemeObserver>*
NativeWebThemeObserver::GetFactoryInstance() {
  return g_crashreport_observer_factory.Pointer();
}

}  // namespace vivaldi
