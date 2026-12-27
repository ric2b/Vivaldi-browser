// Copyright (c) 2015 Vivaldi Technologies AS. All rights reserved.

#include "clientparts/vivaldi_content_browser_client_parts.h"

#include "app/vivaldi_apptools.h"
#include "app/vivaldi_constants.h"
#include "base/strings/string_number_conversions.h"
#include "browser/features/vivaldi_features.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/platform_locale_settings.h"
#include "components/browser/vivaldi_brand_select.h"
#include "components/embedder_support/user_agent_utils.h"
#include "components/ext_data/tab_ext_data.h"
#include "components/prefs/pref_service.h"
#include "components/request_filter/request_filter_manager.h"
#if !BUILDFLAG(IS_ANDROID)
// Used only under !IS_ANDROID below. On Android this header would drag in
// generated extensions mojom headers that //vivaldi/clientparts must not
// depend on (they are not in its deps with enable_extensions=false).
#include "components/theme/native_web_theme_observer.h"
#endif  // !IS_ANDROID
#include "components/user_agent/vivaldi_user_agent.h"
#include "content/public/browser/browser_url_handler.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "extensions/buildflags/buildflags.h"
#include "third_party/blink/public/common/renderer_preferences/renderer_preferences.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "ui/base/l10n/l10n_util.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "browser/vivaldi_webcontents_util.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "extensions/helper/vivaldi_app_helper.h"
#include "ui/content/vivaldi_tab_check.h"
#endif

#ifdef VIVALDI_V8_CONTEXT_SNAPSHOT
#include "apps/switches.h"
#include "base/command_line.h"
#include "base/vivaldi_switches.h"
#include "content/public/browser/render_process_host.h"
#include "extensions/browser/process_map.h"
#if BUILDFLAG(IS_LINUX)
#include "content/public/common/content_switches.h"
#endif  // IS_LINUX
#endif  // VIVALDI_V8_CONTEXT_SNAPSHOT

namespace vivaldi {

bool HandleVivaldiURLRewrite(GURL* url,
                             content::BrowserContext* browser_context) {
  if (url->SchemeIs(vivaldi::kVivaldiUIScheme)) {
    // If we get here, it means a vivaldi: url not handled in js was
    // entered. Since we do not have vivaldi: as a valid scheme in chromium,
    // we change it to chrome:
    GURL::Replacements replacements;
    replacements.SetSchemeStr(content::kChromeUIScheme);
#if BUILDFLAG(IS_ANDROID)
    // NOTE(jarle@vivaldi.com): Rewrite vivaldi://about
    if (url->host() == chrome::kChromeUIAboutHost) {
      replacements.SetHostStr(chrome::kChromeUIVersionHost);
    }
#endif  //  IS_ANDROID
    *url = url->ReplaceComponents(replacements);
    return true;
  }
  // Rewrite chrome://newtab
  if (url->SchemeIs(content::kChromeUIScheme) &&
      url->host() == chrome::kChromeUINewTabHost) {
    // Rewrite the url to our startpage.
    *url = GURL(kVivaldiNewTabURL);
    return true;
  }
  return false;
}

}  // namespace vivaldi

void VivaldiContentBrowserClientParts::BrowserURLHandlerCreated(
    content::BrowserURLHandler* handler) {
  // rewrite vivaldi: links to long links, and reverse
  if (vivaldi::IsVivaldiRunning()) {
    handler->AddHandlerPair(&vivaldi::HandleVivaldiURLRewrite,
                            content::BrowserURLHandler::null_handler());
  }
}

void VivaldiContentBrowserClientParts::OverrideWebPreferences(
    content::WebContents* web_contents,
    content::SiteInstance& main_frame_site,
    blink::web_pref::WebPreferences* web_prefs) {
#if !BUILDFLAG(IS_ANDROID)
  if (!vivaldi::IsVivaldiRunning())
    return;

  if (web_contents) {
    // web_contents is nullptr on interstitial pages.
    Profile* profile =
        Profile::FromBrowserContext(web_contents->GetBrowserContext());
    PrefService* prefs = profile->GetPrefs();
    // Per-profile website color scheme; re-applied on every WebPreferences
    // recomputation, so tabs of profiles with different themes (e.g.
    // private) resolve independently. Stores with no export yet keep the
    // computed (system) scheme.
    if (auto scheme = vivaldi::ResolveWebColorSchemeForProfile(profile)) {
      web_prefs->preferred_color_scheme =
          vivaldi::ToMojomPreferredColorScheme(*scheme);
    }
    web_prefs->tabs_to_links =
        prefs->GetBoolean(vivaldiprefs::kWebpagesTabFocusesLinks);

    // Mouse gestures with the right button and rocker gestures require that
    // we show the context menu on mouse up on all platforms, not only on
    // Windows, to avoid showing it at the start of the gesture.
    if (prefs->GetBoolean(vivaldiprefs::kMouseGesturesEnabled) ||
        prefs->GetBoolean(vivaldiprefs::kMouseGesturesRockerGesturesEnabled)) {
      web_prefs->context_menu_on_mouse_up = true;
    }
    if (base::FeatureList::IsEnabled(vivaldi_features::kDoubleClickMenu) &&
        prefs->GetBoolean(vivaldiprefs::kMouseGesturesDoubleClickMenuEnabled)) {
      web_prefs->vivaldi_show_context_menu_on_double_click = true;
    }
    GURL url = web_contents->GetURL();
    if (url.SchemeIs(content::kChromeUIScheme) &&
        url.host() == vivaldi::kVivaldiGameHost) {
      // Allow sounds without a user gesture first for this specific url, but
      // this method is only called on renderer initialization so this will only
      // work when the game is started in a new tab.
      web_prefs->autoplay_policy =
          blink::mojom::AutoplayPolicy::kNoUserGestureRequired;
    }

    if (vivaldi::TabExtData::Has(web_contents) &&
        vivaldi::TabExtData::Get(web_contents)->GetFollowerExtId()) {
      web_prefs->has_vivaldi_follower_tab = true;
    }

#if BUILDFLAG(ENABLE_EXTENSIONS)
    extensions::VivaldiAppHelper* vivaldi_app_helper =
        extensions::VivaldiAppHelper::FromWebContents(web_contents);
    // Returns nullptr on regular pages, and a valid VivaldiAppHelper
    // for the WebContents used for our UI, so it's safe to use to check
    // whether we're the UI or not.
    if (vivaldi_app_helper) {
      int min_font_size = 0;
      bool success = base::StringToInt(
          l10n_util::GetStringUTF8(IDS_MINIMUM_FONT_SIZE), &min_font_size);
      if (success) {
        web_prefs->minimum_font_size = min_font_size;
      }
      // No forced dark mode for our UI.
      web_prefs->force_dark_mode_enabled = false;
    }

    // See extension_webkit_preferences::SetPreferences() where some preferences
    // are overridden for platform-apps like Vivaldi.
    extensions::WebViewGuest* guest =
        extensions::WebViewGuest::FromWebContents(web_contents);
    // Check for owner_rfh() to avoid crashes in GetOwnerSiteURL when the guest
    // is detached.
    if (guest && guest->owner_rfh()) {
      if (guest->IsNavigatingAwayFromVivaldiUI()) {
        web_prefs->local_storage_enabled = true;
        web_prefs->sync_xhr_in_documents_enabled = true;
        web_prefs->cookie_enabled = true;
        web_prefs->privileged_webgl_extensions_enabled = false;
      }

      auto owner_url = guest->GetOwnerSiteURL();

      // maybe this is an embedded webview we want to keep JS on for?
      bool owner_is_vivaldi_ui =
          (owner_url.SchemeIs(extensions::kExtensionScheme) &&
           vivaldi::IsVivaldiApp(owner_url.host()));

      // Only if the owner url indicates vivaldi ext and the webview is marked
      // as editor by name...
      // This is not enough to enable JS in the webview. The other part lives
      // in:
      // PageSpecificContentSettingsDelegate::IsFrameAllowlistedForJavaScript
      if (owner_is_vivaldi_ui && guest->IsVivaldiEditorView()) {
        web_prefs->javascript_enabled = true;
      }
    }

    // Tabs and web-panels.
    if (VivaldiTabCheck::IsVivaldiTab(web_contents) &&
        !vivaldi::IsVivaldiWebPanel(web_contents)) {
      // ["always"] | "cache" | "never"
      int imageload = prefs->GetInteger(vivaldiprefs::kPageImageLoading);
      web_prefs->images_enabled = (imageload != 2 /*never*/);

      web_prefs->allow_access_keys =
          prefs->GetBoolean(vivaldiprefs::kWebpagesAccessKeys);

      // This is needed for overriding window.navigator.
      vivaldi_user_agent::ScopedVivaldiThreadURL vivaldi_ua(
          web_contents->GetURL());
      blink::UserAgentOverride override_ua_with_metadata;
      override_ua_with_metadata.ua_string_override =
          embedder_support::GetUserAgent();
      override_ua_with_metadata.ua_metadata_override =
          embedder_support::GetUserAgentMetadata();

      // also push it to the renderer
      blink::RendererPreferences* renderer_prefs =
          web_contents->GetMutableRendererPrefs();
      renderer_prefs->user_agent_override = std::move(override_ua_with_metadata);

      web_contents->SyncRendererPrefs();

      vivaldi::ConfigureClientHintsOverrides();

    }

#endif  // ENABLE_EXTENSIONS
  }
#endif  // !IS_ANDROID
}

void VivaldiContentBrowserClientParts::AppendExtraRendererCommandLineSwitches(
    base::CommandLine* command_line,
    content::RenderProcessHost& process) {
#ifdef VIVALDI_V8_CONTEXT_SNAPSHOT
  base::CommandLine* cl = base::CommandLine::ForCurrentProcess();
  if (cl->HasSwitch(apps::kLoadAndLaunchApp)) {
    return;
  }

  if (!vivaldi::IsVivaldiRunning())
    return;

#if BUILDFLAG(IS_LINUX)
  if (!cl->HasSwitch(switches::kNoZygote)) {
    return;
  }
#endif

  Profile* profile = Profile::FromBrowserContext(process.GetBrowserContext());
  DCHECK(profile);
  if (extensions::ProcessMap::Get(profile) &&
      extensions::ProcessMap::Get(profile)->Contains(
          vivaldi::kVivaldiAppId, process.GetDeprecatedID())) {
    command_line->AppendSwitch(switches::kVivaldiSnapshotProcess);
  }
#endif  // VIVALDI_V8_CONTEXT_SNAPSHOT
}
