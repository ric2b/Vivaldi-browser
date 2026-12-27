// Copyright (c) 2019-2020 Vivaldi Technologies AS. All rights reserved

#include "extraparts/vivaldi_content_browser_client.h"

#include "build/build_config.h"
#include "chrome/browser/chrome_browser_main.h"
#include "chrome/browser/profiles/profile.h"
#include "components/translate/content/common/translate.mojom.h"
#include "content/public/browser/browser_main_parts.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"

#include "app/vivaldi_apptools.h"
#include "browser/ad_blocker/adblock_rule_service_factory.h"
#include "browser/translate/vivaldi_translate_frame_binder.h"
#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/content/adblock_state_and_logs.h"
#include "components/ad_blocker/public/content/adblock_tab_state_and_logs.h"
#include "components/ad_blocker/public/content/mojom/adblock_cosmetic_filter.mojom.h"
#include "components/adverse_adblocking/adverse_ad_filter_list.h"
#include "components/adverse_adblocking/adverse_ad_filter_list_factory.h"
#include "components/adverse_adblocking/vivaldi_subresource_filter_throttle_manager.h"
#include "components/content_injection/frame_injection_helper.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "components/content_injection/mojom/content_injection.mojom.h"
#include "content/public/browser/site_instance.h"
#include "extraparts/vivaldi_browser_main_extra_parts.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"

#if !BUILDFLAG(IS_ANDROID)
#include "components/navigation_throttle/follower_tab_throttle.h"
#include "components/navigation_throttle/pinned_tab_throttle.h"
#include "components/theme/native_web_theme_observer.h"
#include "extensions/helper/vivaldi_frame_host_service_impl.h"
#endif

#if BUILDFLAG(IS_LINUX)
#include "apps/switches.h"
#include "base/vivaldi_switches.h"
#include "sandbox/policy/switches.h"
#endif

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
#include "ui/ui_bindings/interface_impl.h"
#include "ui/ui_bindings/vivaldi_ui_bindings.mojom.h"
#endif

#include "ui/content/vivaldi_tab_check.h"

VivaldiContentBrowserClient::VivaldiContentBrowserClient()
    : ChromeContentBrowserClient() {}

VivaldiContentBrowserClient::~VivaldiContentBrowserClient() {}

std::unique_ptr<content::BrowserMainParts>
VivaldiContentBrowserClient::CreateBrowserMainParts(bool is_integration_test) {
  std::unique_ptr<content::BrowserMainParts> main_parts =
      ChromeContentBrowserClient::CreateBrowserMainParts(is_integration_test);

  ChromeBrowserMainParts* main_parts_actual =
      static_cast<ChromeBrowserMainParts*>(main_parts.get());

  if (vivaldi::IsVivaldiRunning() || vivaldi::ForcedVivaldiRunning()) {
    main_parts_actual->AddParts(VivaldiBrowserMainExtraParts::Create());
  } else {
    main_parts_actual->AddParts(VivaldiBrowserMainExtraPartsSmall::Create());
  }
  return main_parts;
}

void VivaldiContentBrowserClient::CreateThrottlesForNavigation(
    content::NavigationThrottleRegistry& registry) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::NavigationHandle* handle = &registry.GetNavigationHandle();
#if !BUILDFLAG(IS_ANDROID)

  if (VivaldiTabCheck::IsVivaldiTab(handle->GetWebContents())) {
    registry.AddThrottle(std::make_unique<PinnedTabsThrottle>(registry));
    registry.AddThrottle(std::make_unique<FollowerTabThrottle>(registry));
  }
#endif  // !IS_ANDROID

  ChromeContentBrowserClient::CreateThrottlesForNavigation(registry);

#if !BUILDFLAG(IS_ANDROID)
  AdverseAdFilterListService* adblock_list =
      VivaldiAdverseAdFilterListFactory::GetForProfile(
          Profile::FromBrowserContext(
              handle->GetStartingSiteInstance()->GetBrowserContext()));

  if ((vivaldi::IsVivaldiRunning() || vivaldi::ForcedVivaldiRunning()) &&
      adblock_list->has_sites()) {
    content::WebContents* web_contents = handle->GetWebContents();
    if (auto* vivaldi_subresource_throttle_manager =
            VivaldiSubresourceFilterAdblockingThrottleManager::FromWebContents(
                web_contents)) {
      vivaldi_subresource_throttle_manager->MaybeAppendNavigationThrottles(
          handle, registry);
    }
  }

#endif  // !IS_ANDROID
  if (vivaldi::IsVivaldiRunning()) {
    adblock_filter::RuleServiceFactory::GetForBrowserContext(
        handle->GetWebContents()->GetBrowserContext())
        ->GetStateAndLogs()
        ->GetTabHelper(handle->GetWebContents())
        ->MaybeAddNavigationThrottle(registry);
  }
}

#if !BUILDFLAG(IS_ANDROID)
bool VivaldiContentBrowserClient::CanCommitURL(
    content::RenderProcessHost* process_host,
    const GURL& url) {
  if (vivaldi::IsVivaldiRunning())
    return true;

  return ChromeContentBrowserClient::CanCommitURL(process_host, url);
}

#endif  // !IS_ANDROID

#ifdef VIVALDI_V8_CONTEXT_SNAPSHOT
#if BUILDFLAG(IS_LINUX)
void VivaldiContentBrowserClient::AppendExtraCommandLineSwitches(
    base::CommandLine* command_line,
    int child_process_id) {
  const base::CommandLine& browser_command_line =
      *base::CommandLine::ForCurrentProcess();
  if (!browser_command_line.HasSwitch(apps::kLoadAndLaunchApp)) {
    std::string process_type = command_line->GetSwitchValueASCII(
        sandbox::policy::switches::kProcessType);
    if (process_type == sandbox::policy::switches::kZygoteProcessType) {
      bool is_gpu_zygote =
          command_line->HasSwitch(sandbox::policy::switches::kNoZygoteSandbox);
      if (!is_gpu_zygote) {
        command_line->AppendSwitch(switches::kVivaldiSnapshotProcess);
      }
    }
  }
  return ChromeContentBrowserClient::AppendExtraCommandLineSwitches(
      command_line, child_process_id);
}
#endif  // VIVALDI_V8_CONTEXT_SNAPSHOT
#endif  // IS_LINUX

void BindCosmeticFilter(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<adblock_filter::mojom::CosmeticFilter> receiver) {
  mojo::MakeSelfOwnedReceiver(
      adblock_filter::RuleServiceFactory::GetForBrowserContext(
          frame->GetProcess()->GetBrowserContext())
          ->MakeCosmeticFilter(frame),
      std::move(receiver));
}

void VivaldiContentBrowserClient::RegisterBrowserInterfaceBindersForFrame(
    content::RenderFrameHost* render_frame_host,
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {

  map->Add<adblock_filter::mojom::CosmeticFilter>(
      base::BindRepeating(BindCosmeticFilter));
  map->Add<content_injection::mojom::FrameInjectionHelper>(
      base::BindRepeating(&content_injection::FrameInjectionHelper::Create));

  ChromeContentBrowserClient::RegisterBrowserInterfaceBindersForFrame(
      render_frame_host, map);

  // Register these bindings after Chromium bindings, so we can
  // replace them with our own, if needed.

  map->Add<translate::mojom::ContentTranslateDriver>(
      base::BindRepeating(&vivaldi::BindVivaldiContentTranslateDriver));
}

void VivaldiContentBrowserClient::OnWebContentsCreated(
    content::WebContents* web_contents) {
  ChromeContentBrowserClient::OnWebContentsCreated(web_contents);
  // Ensures that the ad-blocker is aware of every WebContent and, consequently,
  // every navigation.
  if (vivaldi::IsVivaldiRunning()) {
    adblock_filter::RuleServiceFactory::GetForBrowserContext(
        web_contents->GetBrowserContext())
        ->GetStateAndLogs()
        ->CreateTabHelper(web_contents);
  }
}

#if !BUILDFLAG(IS_ANDROID)
bool VivaldiContentBrowserClient::
    WebPreferencesNeedUpdateForColorRelatedStateChanges(
        content::WebContents& web_contents,
        const content::SiteInstance& main_frame_site) const {
  if (ChromeContentBrowserClient::
          WebPreferencesNeedUpdateForColorRelatedStateChanges(
              web_contents, main_frame_site)) {
    return true;
  }
  if (!vivaldi::IsVivaldiRunning()) {
    return false;
  }
  // The shared NativeTheme value compared above cannot see transitions where
  // only one profile's scheme changes (e.g. the private theme). Compare the
  // value stored in the tab against the scheme its own profile resolves.
  auto* profile =
      Profile::FromBrowserContext(web_contents.GetBrowserContext());
  const auto scheme = vivaldi::ResolveWebColorSchemeForProfile(profile);
  if (!scheme) {
    // No export in this store; the stored value came from elsewhere.
    return false;
  }
  return web_contents.GetOrCreateWebPreferences().preferred_color_scheme !=
         vivaldi::ToMojomPreferredColorScheme(*scheme);
}
#endif  // !IS_ANDROID
