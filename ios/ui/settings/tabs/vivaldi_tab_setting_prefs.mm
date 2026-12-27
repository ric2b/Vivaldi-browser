// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#import "ios/ui/settings/tabs/vivaldi_tab_setting_prefs.h"

#import "base/strings/sys_string_conversions.h"
#import "base/strings/utf_string_conversions.h"
#import "components/omnibox/browser/omnibox_pref_names.h"
#import "components/pref_registry/pref_registry_syncable.h"
#import "components/prefs/pref_registry_simple.h"
#import "components/prefs/pref_service.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/tabs/model/inactive_tabs/features.h"
#import "prefs/ios/vivaldi_ios_pref_names.h"

namespace {
NSString* const kShouldMigrateTabStackStylePref =
    @"kShouldMigrateTabStackStylePref";
}  // namespace

@implementation VivaldiTabSettingPrefs

static PrefService* _prefService = nil;

// Static variable to store prefService
+ (PrefService*)prefService {
  return _prefService;
}

// Static method to set the PrefService, must be set before calling any method
// of this class.
+ (void)setPrefService:(PrefService*)pref {
  _prefService = pref;
}

+ (void)registerBrowserStatePrefs:(user_prefs::PrefRegistrySyncable*)registry {
  registry->RegisterBooleanPref(vivaldiprefs::kVivaldiDesktopTabsEnabled, NO);
  registry->RegisterBooleanPref(vivaldiprefs::kVivaldiTabStackEnabled, NO);
  registry->RegisterIntegerPref(vivaldiprefs::kVivaldiTabStackStyle,
                                VivaldiTabStackStyleTwoLevel);
  registry->RegisterBooleanPref(
      vivaldiprefs::kVivaldiReverseSearchResultsEnabled, NO);
  registry->RegisterBooleanPref(
      vivaldiprefs::kVivaldiShowXButtonBackgroundTabsEnabled, NO);
  registry->RegisterBooleanPref(
      vivaldiprefs::kVivaldiOpenNTPOnClosingLastTabEnabled, YES);
  registry->RegisterBooleanPref(vivaldiprefs::kVivaldiFocusOmniboxOnNTPEnabled,
                                YES);
  registry->RegisterBooleanPref(vivaldiprefs::kVivaldiSwipeToCloseTabEnabled,
                                NO);
  registry->RegisterStringPref(vivaldiprefs::kVivaldiNewTabURL, "");
  registry->RegisterIntegerPref(vivaldiprefs::kVivaldiNewTabSetting,
                                VivaldiNTPTypeStartpage);
}

+ (void)registerLocalStatePrefs:(PrefRegistrySimple*)registry {
  registry->RegisterIntegerPref(vivaldiprefs::kVivaldiNewTabPosition,
                                VivaldiNewTabPositionAsLastTab);
}

+ (void)migratePrefsIfNeeded:(PrefService*)prefs
                isNewProfile:(BOOL)isNewProfile {
  // Added 03/2026.
  // New installs should use two-level tab stacks by default, but existing users
  // who previously relied on the old default should keep accordion.
  //
  // Only migrate once per app install and only for non-new-profile users whose
  // stack style pref is still at default value (meaning they never changed it).
  const bool migrationKeyExists =
      [[NSUserDefaults standardUserDefaults]
          objectForKey:kShouldMigrateTabStackStylePref] != nil;
  if (migrationKeyExists) {
    return;
  }

  const auto* tabStackStylePref =
      prefs->FindPreference(vivaldiprefs::kVivaldiTabStackStyle);
  if (!isNewProfile && tabStackStylePref &&
      tabStackStylePref->IsDefaultValue()) {
    prefs->SetInteger(vivaldiprefs::kVivaldiTabStackStyle,
                      VivaldiTabStackStyleAccordion);
  }

  [[NSUserDefaults standardUserDefaults]
      setBool:NO
       forKey:kShouldMigrateTabStackStylePref];
  [[NSUserDefaults standardUserDefaults] synchronize];
}

/// Returns the desktop style tab status
+ (BOOL)getDesktopTabsModeWithPrefService:(PrefService*)prefService {
  return prefService->GetBoolean(vivaldiprefs::kVivaldiDesktopTabsEnabled);
  ;
}
/// Returns the setting for tab stack
+ (BOOL)getUseTabStackWithPrefService:(PrefService*)prefService {
  return prefService->GetBoolean(vivaldiprefs::kVivaldiTabStackEnabled);
  ;
}

/// Returns the tab stack style.
+ (VivaldiTabStackStyle)getTabStackStyleWithPrefService:
    (PrefService*)prefService {
  return static_cast<VivaldiTabStackStyle>(
      prefService->GetInteger(vivaldiprefs::kVivaldiTabStackStyle));
}

/// Returns Homepage Url
+ (NSString*)getHomepageUrlWithPrefService:(PrefService*)prefService {
  NSString* url = base::SysUTF8ToNSString(
      prefService->GetString(vivaldiprefs::kVivaldiHomepageURL));
  return url;
}

/// Get new tab settings
+ (VivaldiNTPType)getNewTabSettingWithPrefService:(PrefService*)prefService {
  int settingIndex =
      prefService->GetInteger(vivaldiprefs::kVivaldiNewTabSetting);
  switch (settingIndex) {
    case 0:
      return VivaldiNTPTypeStartpage;
    case 1:
      return VivaldiNTPTypeHomepage;
    case 2:
      return VivaldiNTPTypeBlankpage;
    case 3:
      return VivaldiNTPTypeURL;
    default:
      return VivaldiNTPTypeStartpage;
  }
}

+ (VivaldiNewTabPosition)getNewTabPositionWithPrefService:
    (PrefService*)prefService {
  return static_cast<VivaldiNewTabPosition>(
      prefService->GetInteger(vivaldiprefs::kVivaldiNewTabPosition));
}

/// Returns Newtab Url
+ (NSString*)getNewTabUrlWithPrefService:(PrefService*)prefService {
  NSString* url = base::SysUTF8ToNSString(
      prefService->GetString(vivaldiprefs::kVivaldiNewTabURL));
  return url;
}

/// Returns YES when swipe-to-close is enabled in tab switcher.
+ (BOOL)swipeToCloseTabEnabled {
  PrefService* prefService = [VivaldiTabSettingPrefs prefService];
  if (!prefService) {
    return NO;
  }
  return prefService->GetBoolean(vivaldiprefs::kVivaldiSwipeToCloseTabEnabled);
}

/// Returns the tab stack style.
+ (VivaldiTabStackStyle)tabStackStyle {
  PrefService* prefService = [VivaldiTabSettingPrefs prefService];
  if (!prefService) {
    return VivaldiTabStackStyleTwoLevel;
  }
  return static_cast<VivaldiTabStackStyle>(
      prefService->GetInteger(vivaldiprefs::kVivaldiTabStackStyle));
}

/// Sets the desktop style tab mode.
+ (void)setDesktopTabsMode:(BOOL)enabled
            inPrefServices:(PrefService*)prefService {
  prefService->SetBoolean(vivaldiprefs::kVivaldiDesktopTabsEnabled, enabled);
}
/// Sets the setting for tab stack
+ (void)setUseTabStack:(BOOL)enabled inPrefServices:(PrefService*)prefService {
  prefService->SetBoolean(vivaldiprefs::kVivaldiTabStackEnabled, enabled);
}

/// Sets the tab stack style
+ (void)setTabStackStyle:(VivaldiTabStackStyle)style
          inPrefServices:(PrefService*)prefService {
  prefService->SetInteger(vivaldiprefs::kVivaldiTabStackStyle, style);
}

/// Sets the bottom omnibox.
+ (void)setBottomOmniboxEnabled:(BOOL)enabled
                 inPrefServices:(PrefService*)prefService {
  prefService->SetBoolean(omnibox::kIsOmniboxInBottomPosition, enabled);
}

/// Sets the reverse search suggestion for bottom omnibox.
+ (void)setReverseSearchSuggestionsEnabled:(BOOL)enabled
                            inPrefServices:(PrefService*)prefService {
  prefService->SetBoolean(vivaldiprefs::kVivaldiReverseSearchResultsEnabled,
                          enabled);
}

/// Sets Homepage Url
+ (void)setHomepageUrlWithPrefService:(NSString*)url
                       inPrefServices:(PrefService*)prefService {
  prefService->SetString(vivaldiprefs::kVivaldiHomepageURL,
                         base::SysNSStringToUTF8(url));
}

/// Save the new tab setting
+ (void)setNewTabSettingWithPrefService:(PrefService*)prefService
                             andSetting:(VivaldiNTPType)setting
                                withURL:(NSString*)url {
  prefService->SetInteger(vivaldiprefs::kVivaldiNewTabSetting, setting);
  prefService->SetString(vivaldiprefs::kVivaldiNewTabURL,
                         base::SysNSStringToUTF8(url));
}

+ (void)setNewTabPosition:(VivaldiNewTabPosition)position
          inPrefService:(PrefService*)prefService {
  prefService->SetInteger(vivaldiprefs::kVivaldiNewTabPosition, position);
}

@end
