// Copyright (c) 2015-2018 Vivaldi Technologies AS. All rights reserved

#include "extraparts/vivaldi_browser_main_extra_parts.h"

#include <string>

#include "base/base64.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/path_service.h"
#include "base/vivaldi_switches.h"
#include "browser/ad_blocker/adblock_rule_service_factory.h"
#include "browser/stats_reporter.h"
#include "browser/translate/vivaldi_translate_client.h"
#include "build/build_config.h"
#include "calendar/calendar_service_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_manager_observer.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_switches.h"
#include "components/adverse_adblocking/adverse_ad_filter_list_factory.h"
#include "components/content_settings/core/browser/content_settings_info.h"
#include "components/content_settings/core/browser/content_settings_registry.h"
#include "components/content_settings/core/browser/content_settings_utils.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/db/mail_client/mail_client_service_factory.h"
#include "components/favicon/core/favicon_service.h"
#include "components/omnibox/omnibox_service_factory.h"
#include "components/page_actions/page_actions_service_factory.h"
#include "components/request_filter/request_filter_manager_factory.h"
#include "components/request_filter/request_filter_proxying_url_loader_factory.h"
#include "components/request_filter/request_filter_proxying_websocket.h"
#include "components/request_filter/request_filter_proxying_webtransport_shutdown_notifier_factory.h"
#include "components/translate/core/browser/translate_language_list.h"

#include "components/user_agent/vivaldi_user_agent_config_service_factory.h"

#include "content/public/browser/web_ui_controller_factory.h"
#include "content/public/common/content_switches.h"
#include "extensions/browser/api/content_settings/content_settings_helpers.h"
#include "extensions/buildflags/buildflags.h"
#include "installer/mini_installer/util/google_update_settings.h"
#include "installer/util/vivaldi_install_constants.h"
#include "media/base/media_switches.h"
#include "menus/context_menu_service_factory.h"
#include "menus/main_menu_service_factory.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "sessions/index_service_factory.h"
#include "sync/note_sync_service_factory.h"
#include "thirdparty/brave/components/debounce/core/browser/debounce_service_factory.h"
#include "thirdparty/brave/components/query_filter/query_filter_service_factory.h"
#include "thirdparty/brave/components/url_sanitizer/url_sanitizer_service_factory.h"
#include "translate_history/th_service_factory.h"
#include "ui/lazy_load_service_factory.h"
#include "ui/window_registry_service_factory.h"
#include "update/vivaldi_update_service_factory.h"

#include "app/vivaldi_apptools.h"
#include "browser/search_engines/vivaldi_search_engines_updater.h"
#include "components/browser/vivaldi_brand_select.h"
#include "components/search_engines/search_engines_managers_factory.h"

#include "components/datasource/vivaldi_image_store.h"
#include "components/notes/notes_factory.h"
#include "contact/contact_service_factory.h"
#include "prefs/vivaldi_pref_names.h"
#include "ui/webui/vivaldi_web_ui_controller_factory.h"
#include "vivaldi_status/vivaldi_status_factory.h"

#include "components/direct_match/direct_match_service_factory.h"
#include "vivaldi_status/vivaldi_status_factory.h"

#if !BUILDFLAG(ENABLE_EXTENSIONS)
// Vivaldi VAB-12623
#include "extraparts/vivaldi_browser_component_wrapper_stub.h"
#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)
#include "extensions/vivaldi_extensions_init.h"
#endif
#endif

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "browser/vivaldi_browser_component_wrapper_impl.h"
#include "browser/vivaldi_extension_handover_impl.h"
#ifndef VIVALDI_SPARKLE_DISABLED
#include "extensions/api/autoupdate/autoupdate_api.h"
#endif
#include "extensions/api/bookmark_context_menu/bookmark_context_menu_api.h"
#include "extensions/api/bookmarks_private/bookmarks_private_api.h"
#include "extensions/api/calendar/calendar_api.h"
#include "extensions/api/contacts/contacts_api.h"
#include "extensions/api/content_blocking/content_blocking_api.h"
#include "extensions/api/direct_match/direct_match_api.h"
#include "extensions/api/events/vivaldi_ui_events.h"
#include "extensions/api/extension_action_utils/extension_action_utils_api.h"
#include "extensions/api/history_private/history_private_api.h"
#include "extensions/api/import_data/import_data_api.h"
#include "extensions/api/mail_private/mail_private_api.h"
#include "extensions/api/menu_content/menu_content_api.h"
#include "extensions/api/menubar_menu/menubar_menu_api.h"
#include "extensions/api/notes/notes_api.h"
#include "extensions/api/omnibox_private/omnibox_private_api.h"
#include "extensions/api/page_actions/page_actions_api.h"
#include "extensions/api/prefs/prefs_api.h"
#include "extensions/api/reading_list_private/reading_list_private_api.h"
#include "extensions/api/runtime_private/runtime_private_api.h"
#include "extensions/api/search_engines/search_engines_api.h"
#include "extensions/api/settings/settings_api.h"
#include "extensions/api/site_permissions/site_permissions_api.h"
#include "extensions/api/sync/sync_api.h"
#include "extensions/api/tabs_private/tabs_private_api.h"
#include "extensions/api/theme_private/theme_private_api.h"
#include "extensions/api/translate_history/translate_history_api.h"
#include "extensions/api/vivaldi_account/vivaldi_account_api.h"
#include "extensions/api/vivaldi_sessions/vivaldi_sessions_api.h"
#include "extensions/api/vivaldi_utilities/vivaldi_utilities_api.h"
#include "extensions/api/window_private/window_private_api.h"
#include "extensions/api/zoom/zoom_api.h"
#include "extensions/vivaldi_extensions_init.h"
#include "ui/devtools/devtools_connector.h"
#include "ui/vivaldi_rootdocument_handler.h"
#endif

#if BUILDFLAG(IS_LINUX)
#include "base/environment.h"
#include "base/nix/xdg_util.h"
#endif

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
#include "components/crashreport/crashreport_observer.h"
#include "components/theme/native_web_theme_observer.h"
#include "permissions/vivaldi_permission_handler_impl.h"
#endif

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "extensions/ext_data/stack_group_mapping.h"
#endif

#if BUILDFLAG(IS_WIN)
#include "components/crash/core/app/crashpad.h"
#endif

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "ui/ui_bindings/vivaldi_extension_bridge_factory.h"
#endif

namespace vivaldi {
void StartGitIgnoreCheck();
}

VivaldiBrowserMainExtraParts::VivaldiBrowserMainExtraParts() {}

VivaldiBrowserMainExtraParts::~VivaldiBrowserMainExtraParts() {}

// Overridden from ChromeBrowserMainExtraParts:
void VivaldiBrowserMainExtraParts::PostEarlyInitialization() {
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC)
  base::FilePath messaging(
  // Hardcoded from chromium/chrome/common/chrome_paths.cc
#if BUILDFLAG(IS_MAC)
      FILE_PATH_LITERAL("/Library/Google/Chrome/NativeMessagingHosts")
#else   // IS_MAC
      FILE_PATH_LITERAL("/etc/opt/chrome/native-messaging-hosts")
#endif  // IS_MAC
  );
  base::PathService::Override(chrome::DIR_NATIVE_MESSAGING, messaging);
#endif
}

void VivaldiBrowserMainExtraParts::
    EnsureBrowserContextKeyedServiceFactoriesBuilt() {
#if BUILDFLAG(ENABLE_EXTENSIONS)
  vivaldi::StackGroupMapperFactory::GetInstance();
#endif
  vivaldi_status::VivaldiStatusFactory::GetInstance();
#if !BUILDFLAG(IS_ANDROID)
  vivaldi::NotesModelFactory::GetInstance();
  calendar::CalendarServiceFactory::GetInstance();
#ifndef VIVALDI_SPARKLE_DISABLED
  update::VivaldiUpdateServiceFactory::GetInstance();
#endif
  vivaldi_omnibox::OmniboxServiceFactory::GetInstance();
  contact::ContactServiceFactory::GetInstance();
  mail_client::MailClientServiceFactory::GetInstance();
  menus::MainMenuServiceFactory::GetInstance();
  menus::ContextMenuServiceFactory::GetInstance();
  sessions::IndexServiceFactory::GetInstance();
  vivaldi::permissions::VivaldiPermissionHandlerImpl::GetInstance();
#endif
  page_actions::ServiceFactory::GetInstance();
  adblock_filter::RuleServiceFactory::GetInstance();
  translate_history::TH_ServiceFactory::GetInstance();
  vivaldi::RequestFilterManagerFactory::GetInstance();
  vivaldi::RequestFilterProxyingWebTransportShutdownNotifierFactory::
      GetInstance();
  vivaldi::RequestFilterProxyingURLLoaderFactory::
      EnsureAssociatedFactoryBuilt();
  vivaldi::RequestFilterProxyingWebSocket::EnsureAssociatedFactoryBuilt();
  vivaldi::NotesModelFactory::GetInstance();
  direct_match::DirectMatchServiceFactory::GetInstance();
  query_filter::QueryFilterServiceFactory::GetInstance();
  debounce::DebounceServiceFactory::GetInstance();
  url_sanitizer::URLSanitizerServiceFactory::GetInstance();
  VivaldiImageStore::InitFactory();
  vivaldi_status::VivaldiStatusFactory::GetInstance();
#if BUILDFLAG(ENABLE_EXTENSIONS)
#ifndef VIVALDI_SPARKLE_DISABLED
  extensions::AutoUpdateAPI::GetFactoryInstance();
#endif
  extensions::BookmarkContextMenuAPI::GetFactoryInstance();
  extensions::CalendarAPI::GetFactoryInstance();
  extensions::MailAPI::GetFactoryInstance();
  extensions::ContactsAPI::GetFactoryInstance();
  extensions::ContentBlockingAPI::GetFactoryInstance();
  extensions::VivaldiBookmarksAPI::GetFactoryInstance();
  extensions::VivaldiUIEvents::InitSingleton();
  extensions::DevtoolsConnectorAPI::GetFactoryInstance();
  extensions::ExtensionActionUtilFactory::GetInstance();
  extensions::ImportDataAPI::GetFactoryInstance();
  extensions::NotesAPI::GetFactoryInstance();
  extensions::MenuContentAPI::GetFactoryInstance();
  extensions::MenubarMenuAPI::GetFactoryInstance();
  extensions::TabsPrivateAPI::Init();
  extensions::ThemePrivateAPI::GetFactoryInstance();
  extensions::SearchEnginesAPI::GetFactoryInstance();
  extensions::SyncAPI::GetFactoryInstance();
  extensions::VivaldiAccountAPI::GetFactoryInstance();
  extensions::VivaldiExtensionInit::GetFactoryInstance();
  extensions::VivaldiPrefsApiNotificationFactory::GetInstance();
  extensions::PageActionsAPI::GetFactoryInstance();
  extensions::ReadingListPrivateAPI::GetFactoryInstance();
  extensions::RuntimeAPI::Init();
  extensions::SessionsPrivateAPI::GetFactoryInstance();
  extensions::VivaldiUtilitiesAPI::GetFactoryInstance();
  extensions::VivaldiWindowsAPI::Init();
  extensions::ZoomAPI::GetFactoryInstance();
  extensions::HistoryPrivateAPI::GetFactoryInstance();
  extensions::OmniboxPrivateAPI::GetFactoryInstance();
  extensions::TranslateHistoryAPI::GetFactoryInstance();
  extensions::DirectMatchAPI::GetFactoryInstance();
  extensions::SitePermissionsAPI::GetFactoryInstance();

  extensions::VivaldiRootDocumentHandlerFactory::GetInstance();
  vivaldi::WindowRegistryServiceFactory::GetInstance();

  vivaldi_user_agent::VivaldiUserAgentConfigServiceFactory::GetInstance();

  vivaldi::VivaldiExtensionHandoverImpl::CreateImpl();

  // Create a browser-component side function wrapper that is accessed in the
  // extension module via VivaldiBrowserComponentWrapper.
  VivaldiBrowserComponentWrapper::CreateImpl();

#else
  // Vivaldi VAB-12623: The real wrapper is part of the extension APIs. Give the
  // callers a wrapper that does nothing instead of a null one.
  vivaldi::CreateBrowserComponentWrapperStub();
#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)
  extensions::VivaldiExtensionInit::GetFactoryInstance();
#endif
#endif  // ENABLE_EXTENSIONS
  VivaldiAdverseAdFilterListFactory::GetFactoryInstance();

#if !BUILDFLAG(IS_ANDROID)
  vivaldi::LazyLoadServiceFactory::GetInstance();
#endif

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  vivaldi::CrashReportObserver::GetFactoryInstance();
  vivaldi::NativeWebThemeObserver::GetFactoryInstance();
#endif

  VivaldiTranslateClient::LoadTranslationScript();
  SearchEnginesManagersFactory::GetInstance();

#if BUILDFLAG(ENABLE_EXTENSIONS)
  VivaldiExtensionBridgeFactory::GetInstance();
#endif

}

void VivaldiBrowserMainExtraParts::PreProfileInit() {
  EnsureBrowserContextKeyedServiceFactoriesBuilt();

  vivaldi::ConfigureClientHintsOverrides();
}

void VivaldiBrowserMainExtraParts::PostProfileInit(Profile* profile,
                                                   bool is_initial_profile) {
#if BUILDFLAG(IS_WIN)
  // If we have been launched by the installer and crashlogging was enabled
  // there.
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(
          vivaldi::constants::kVivaldiEnableCrashlogUpload)) {
    const auto switch_value =
        base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII(
            vivaldi::constants::kVivaldiEnableCrashlogUpload);
    bool crashlog_upload_allowed = switch_value == "1";
    PrefService* pref_service = g_browser_process->local_state();
    pref_service->SetBoolean(vivaldiprefs::kVivaldiCrashReportingConsentGranted,
                             crashlog_upload_allowed);

    // The crash-reporter is not guaranteed to be running, but try to update the
    // internal setting. Note that this will also be updated through
    // |MetricsServicesManager::UpdateRunningServices|. Was VB-124679.
    crash_reporter::SetUploadConsent(crashlog_upload_allowed);
  }
#endif  // IS_WIN

  content::WebUIControllerFactory::RegisterFactory(
      vivaldi::VivaldiWebUIControllerFactory::GetInstance());

  if (vivaldi::IsVivaldiRunning()) {
    translate_language_list_ =
        std::make_unique<translate::VivaldiTranslateLanguageList>();
  }

#if !BUILDFLAG(IS_ANDROID)
  base::CommandLine& cmd_line = *base::CommandLine::ForCurrentProcess();

  if (cmd_line.HasSwitch(switches::kAppId)) {
    std::string extension_app_id =
        cmd_line.GetSwitchValueASCII(switches::kAppId);
    if (vivaldi::IsVivaldiApp(extension_app_id)) {
      // --app-id with our appId breaks a lot of stuff, so
      // catch it early and remove it.
      cmd_line.RemoveSwitch(switches::kAppId);
    }
  }

  // Sanetize contentsettings visible in our web-ui.
  std::list<ContentSettingsType> ui_exposed_settings = {
      ContentSettingsType::AUTOPLAY,
      ContentSettingsType::BLUETOOTH_SCANNING,
      ContentSettingsType::GEOLOCATION,
      ContentSettingsType::MEDIASTREAM_CAMERA,
      ContentSettingsType::MEDIASTREAM_MIC,
      ContentSettingsType::MIDI_SYSEX,
      ContentSettingsType::NOTIFICATIONS,
      ContentSettingsType::POPUPS,
      ContentSettingsType::SENSORS,
      ContentSettingsType::SOUND};

  HostContentSettingsMap* content_settings_map =
      HostContentSettingsMapFactory::GetForProfile(profile);

  std::list<ContentSettingsType>::iterator it;
  for (it = ui_exposed_settings.begin(); it != ui_exposed_settings.end();
       it++) {
    ContentSettingsType content_type = *it;
    ContentSetting default_setting =
        HostContentSettingsMapFactory::GetForProfile(profile)
            ->GetDefaultContentSetting(content_type, nullptr);
    const content_settings::ContentSettingsInfo* info =
        content_settings::ContentSettingsRegistry::GetInstance()->Get(
            content_type);

    bool is_valid_settings_value = info->IsDefaultSettingValid(default_setting);
    if (!is_valid_settings_value) {
      LOG(INFO)
          << "Vivaldi changed invalid default setting "
          << extensions::content_settings_helpers::ContentSettingsTypeToString(
                 content_type);
      default_setting = CONTENT_SETTING_DEFAULT;
      content_settings_map->SetDefaultContentSetting(content_type,
                                                     default_setting);
    }
  }

  auto* image_store = VivaldiImageStore::FromBrowserContext(profile);
  DCHECK(image_store);
  if (image_store) {
    image_store->ScheduleThumbnalSanitizer();
  }

#else
  // Disable background media suspend
  PrefService* prefs = profile->GetPrefs();
  if (prefs->GetBoolean(vivaldiprefs::kBackgroundMediaPlaybackAllowed)) {
    base::CommandLine& cmd_line = *base::CommandLine::ForCurrentProcess();
    cmd_line.AppendSwitch(switches::kDisableBackgroundMediaSuspend);
  }
#endif  // IS_ANDROID

  vivaldi::StartGitIgnoreCheck();
}

void VivaldiBrowserMainExtraParts::PreMainMessageLoopRun() {
  // The stats reporter must not be initialized earlier than this, because
  // some platforms may not have their screen information available before this
  // point.
  base::CommandLine& cmd_line = *base::CommandLine::ForCurrentProcess();
  if (!cmd_line.HasSwitch(switches::kAutoTestMode))
    stats_reporter_ = vivaldi::StatsReporter::CreateInstance();

  vivaldi::SearchEnginesUpdater::UpdateSearchEngines(
      g_browser_process->shared_url_loader_factory());
  vivaldi::SearchEnginesUpdater::UpdateSearchEnginesPrompt(
      g_browser_process->shared_url_loader_factory());
}

void VivaldiBrowserMainExtraParts::PostMainMessageLoopRun() {}

void VivaldiBrowserMainExtraParts::PostDestroyThreads() {
#if BUILDFLAG(ENABLE_EXTENSIONS) && !defined(VIVALDI_SPARKLE_DISABLED)
  // this has to be done after threads are destroyed,
  // as there is an ENV variable manipulation code inside
  extensions::AutoUpdateAPI::HandleRestartPreconditions();
#endif  // ENABLE_EXTENSIONS
}

VivaldiBrowserMainExtraPartsSmall::~VivaldiBrowserMainExtraPartsSmall() =
    default;

void VivaldiBrowserMainExtraPartsSmall::
    EnsureBrowserContextKeyedServiceFactoriesBuilt() {
  CHECK(!vivaldi::IsVivaldiRunning() || !vivaldi::ForcedVivaldiRunning());

  // Need to initialize this because it is used in ChromeSyncClient.
  vivaldi::NoteSyncServiceFactory::GetInstance();
  // VivaldiInitProfile
  page_actions::ServiceFactory::GetInstance();
  adblock_filter::RuleServiceFactory::GetInstance();
  query_filter::QueryFilterServiceFactory::GetInstance();
  debounce::DebounceServiceFactory::GetInstance();
  url_sanitizer::URLSanitizerServiceFactory::GetInstance();
  vivaldi::RequestFilterManagerFactory::GetInstance();
  vivaldi::RequestFilterProxyingWebTransportShutdownNotifierFactory::
      GetInstance();

#if BUILDFLAG(ENABLE_EXTENSIONS)
  // Create a browser-component side function wrapper that is accessed in the
  // extension module via VivaldiBrowserComponentWrapper.
  VivaldiBrowserComponentWrapper::CreateImpl();
#endif
}

void VivaldiBrowserMainExtraPartsSmall::PostEarlyInitialization() {}
void VivaldiBrowserMainExtraPartsSmall::PreProfileInit() {
  EnsureBrowserContextKeyedServiceFactoriesBuilt();
}

void VivaldiBrowserMainExtraPartsSmall::PostProfileInit(
    Profile* profile,
    bool is_initial_profile) {}

void VivaldiBrowserMainExtraPartsSmall::PreMainMessageLoopRun() {}
void VivaldiBrowserMainExtraPartsSmall::PostMainMessageLoopRun() {}

void VivaldiBrowserMainExtraPartsSmall::PostDestroyThreads() {}

// static
std::unique_ptr<VivaldiBrowserMainExtraPartsSmall>
VivaldiBrowserMainExtraPartsSmall::Create() {
  return std::make_unique<VivaldiBrowserMainExtraPartsSmall>();
}
