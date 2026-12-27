//
// Copyright (c) 2015-2018 Vivaldi Technologies AS. All rights reserved.
//

#include "extensions/api/vivaldi_utilities/vivaldi_utilities_api.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "app/vivaldi_apptools.h"
#include "app/vivaldi_version_info.h"
#include "base/base64.h"
#include "base/command_line.h"
#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/lazy_instance.h"
#include "base/power_monitor/power_monitor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "base/task/current_thread.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "base/vivaldi_switches.h"
#include "browser/translate/vivaldi_translate_server_request.h"
#include "browser/vivaldi_browser_finder.h"
#include "build/build_config.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/custom_handlers/protocol_handler_registry_factory.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/extensions/api/downloads/download_extension_errors.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_event_router.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_event_router_factory.h"
#include "chrome/browser/extensions/extension_service.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/extension_util.h"
#include "chrome/browser/first_run/first_run.h"
#include "chrome/browser/history/top_sites_factory.h"
#include "chrome/browser/icon_manager.h"
#include "chrome/browser/media/router/media_router_feature.h"
#include "chrome/browser/net/proxy_service_factory.h"
#include "chrome/browser/permissions/permission_decision_auto_blocker_factory.h"
#include "chrome/browser/permissions/system/system_permission_settings.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/prefs/session_startup_pref.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/exit_type_service.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_select_file_dialog_controller.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/qrcode_generator/qrcode_generator_bubble_controller.h"
#include "chrome/browser/ui/tab_dialogs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/passwords/password_bubble_view_base.h"
#include "chrome/browser/ui/webui/certificate_manager/chrome_root_store_cert_source.h"
#include "chrome/browser/ui/webui/certificate_manager/enterprise_cert_sources.h"
#include "chrome/browser/ui/webui/certificate_manager/platform_cert_sources.h"
#include "chrome/browser/ui/webui/certificate_manager/user_cert_sources.h"
#include "chrome/browser/ui/webui/settings/settings_utils.h"
#include "chrome/browser/ui/webui/settings/site_settings_helper.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/vivaldi_bookmark_kit.h"
#include "components/content_settings/core/browser/content_settings_info.h"
#include "components/content_settings/core/browser/content_settings_registry.h"
#include "components/content_settings/core/browser/content_settings_utils.h"
#include "components/content_settings/core/browser/cookie_settings.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/crash/core/app/crashpad.h"
#include "components/custom_handlers/protocol_handler_registry.h"
#include "components/datasource/vivaldi_data_url_utils.h"
#include "components/datasource/vivaldi_image_store.h"
#include "components/download/public/common/download_item.h"
#include "components/history/core/browser/top_sites.h"
#include "components/language/core/browser/pref_names.h"
#include "components/locale/locale_kit.h"
#include "components/media_router/browser/media_router_dialog_controller.h"
#include "components/media_router/browser/media_router_metrics.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/permissions/permission_decision_auto_blocker.h"
#include "components/permissions/permission_uma_util.h"
#include "components/prefs/pref_service.h"
#include "components/qr_code_generator/bitmap_generator.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/version_utils/vivaldi_version_utils.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "extensions/api/runtime_private/runtime_private_api.h"
#include "extensions/api/vivaldi_utilities/drag_download_items.h"
#include "extensions/browser/extension_system.h"
#include "extensions/helper/file_selection_options.h"
#include "extensions/schema/vivaldi_utilities.h"
#include "extensions/tools/vivaldi_tools.h"
#include "extensions/vivaldi_browser_component_wrapper.h"
#include "extensions/vivaldi_silent_extension_installer.h"
#include "net/base/data_url.h"
#include "net/base/filename_util.h"
#include "net/base/mime_util.h"
#include "prefs/vivaldi_gen_prefs.h"
#include "prefs/vivaldi_pref_names.h"
#include "sync/file_sync/file_store.h"
#include "sync/file_sync/file_store_factory.h"
#include "third_party/blink/public/mojom/frame/user_activation_notification_type.mojom.h"
#if !BUILDFLAG(IS_IOS)
#include "thirdparty/brave/common/url_cleaning.h"
#endif  // BUILDFLAG(IS_IOS)
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/display/screen.h"
#include "ui/lights/razer_chroma_handler.h"
#include "ui/vivaldi_browser_window.h"
#include "ui/vivaldi_skia_utils.h"
#include "ui/vivaldi_ui_utils.h"
#include "ui/webui/privacy_report_dialog.h"
#include "vivaldi_status/vivaldi_status_factory.h"

#if BUILDFLAG(IS_WIN)

#include <Windows.h>

#include "chrome/updater/util/win_util.h"

#if !defined(NTDDI_WIN10_19H1)
#error Windows 10.0.18362.0 SDK or higher required.
#endif

#include <mfapi.h>
#include "base/win/windows_version.h"

#elif BUILDFLAG(IS_MAC)

#include "base/mac/mac_util.h"
#include "chrome/browser/password_manager/password_manager_util_mac.h"

#endif

using content_settings::CookieControlsMode;

namespace extensions {

namespace {
constexpr char kMutexNameKey[] = "name";
constexpr char kMutexReleaseTokenKey[] = "release_token";

}  // namespace

VivaldiUtilitiesAPI::VivaldiUtilitiesAPI(content::BrowserContext* context)
    : browser_context_(context) {
  EventRouter* event_router = EventRouter::Get(browser_context_);
  event_router->RegisterObserver(this,
                                 vivaldi::utilities::OnScroll::kEventName);
  event_router->RegisterObserver(
      this, vivaldi::utilities::OnDownloadManagerReady::kEventName);

  auto* power_monitor = base::PowerMonitor::GetInstance();
  power_monitor->AddPowerSuspendObserver(this);
  power_monitor->AddPowerStateObserver(this);

  razer_chroma_handler_.reset(
      new RazerChromaHandler(Profile::FromBrowserContext(context)));

  VivaldiBrowserComponentWrapper::GetInstance()->TopSitesFactoryAddObserver(
      context, this);

  vivaldi_status::VivaldiStatusFactory::GetForBrowserContext(context)
      ->AddObserver(this);

  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &VivaldiUtilitiesAPI::OnEncryptorReady, base::Unretained(this)));
}

void VivaldiUtilitiesAPI::OnEncryptorReady(
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  encryptor_ = std::move(encryptor);
  for (auto& request : pending_requests_) {
    std::move(request).Run();
  }
  pending_requests_.clear();
}

void VivaldiUtilitiesAPI::AddPendingRequest(base::OnceClosure request) {
  if (encryptor_) {
    std::move(request).Run();
  } else {
    pending_requests_.push_back(std::move(request));
  }
}

void VivaldiUtilitiesAPI::PostProfileSetup() {
  // This call requires that ProfileKey::GetProtoDatabaseProvider() has
  // been initialized. That does not happen until *after*
  // the constructor of this object has been called.
  Profile* profile = Profile::FromBrowserContext(browser_context_);
  content::DownloadManager* manager =
      profile->GetOriginalProfile()->GetDownloadManager();
  manager->AddObserver(this);
}

VivaldiUtilitiesAPI::~VivaldiUtilitiesAPI() {}

void VivaldiUtilitiesAPI::Shutdown() {
  auto* power_monitor = base::PowerMonitor::GetInstance();
  power_monitor->RemovePowerStateObserver(this);
  power_monitor->RemovePowerSuspendObserver(this);

  if (razer_chroma_handler_ && razer_chroma_handler_->IsAvailable()) {
    razer_chroma_handler_->Shutdown();
  }

  VivaldiBrowserComponentWrapper::GetInstance()->TopSitesFactoryRemoveObserver(
      browser_context_, this);

  vivaldi_status::VivaldiStatusFactory::GetForBrowserContext(browser_context_)
      ->RemoveObserver(this);
}

static base::LazyInstance<BrowserContextKeyedAPIFactory<VivaldiUtilitiesAPI>>::
    DestructorAtExit g_factory_utils = LAZY_INSTANCE_INITIALIZER;

// static
BrowserContextKeyedAPIFactory<VivaldiUtilitiesAPI>*
VivaldiUtilitiesAPI::GetFactoryInstance() {
  return g_factory_utils.Pointer();
}

// static
void VivaldiUtilitiesAPI::ScrollType(content::BrowserContext* browser_context,
                                     int scrollType) {
  ::vivaldi::BroadcastEvent(vivaldi::utilities::OnScroll::kEventName,
                            vivaldi::utilities::OnScroll::Create(scrollType),
                            browser_context);
}

void VivaldiUtilitiesAPI::OnListenerAdded(const EventListenerInfo& details) {
  EventRouter::Get(browser_context_)->UnregisterObserver(this);
  if (details.event_name ==
      vivaldi::utilities::OnDownloadManagerReady::kEventName) {
    Profile* profile = Profile::FromBrowserContext(browser_context_);
    content::DownloadManager* manager =
        profile->GetOriginalProfile()->GetDownloadManager();
    if (manager->IsManagerInitialized()) {
      ::vivaldi::BroadcastEvent(
          vivaldi::utilities::OnDownloadManagerReady::kEventName,
          vivaldi::utilities::OnDownloadManagerReady::Create(),
          browser_context_);
    }
  }
}

// Returns true if the key didn't not exist previously, false if it updated
// an existing value
bool VivaldiUtilitiesAPI::SetSharedData(const std::string& key,
                                        base::Value value) {
  return key_to_values_map_.insert_or_assign(key, std::move(value)).second;
}

// Looks up an existing key/value pair, returns nullptr if the key does not
// exist.
const base::Value* VivaldiUtilitiesAPI::GetSharedData(const std::string& key) {
  auto it = key_to_values_map_.find(key);
  if (it != key_to_values_map_.end()) {
    return &it->second;
  }
  return nullptr;
}

VivaldiUtilitiesAPI::MutexData::MutexData(int release_token)
    : release_token(release_token) {}
VivaldiUtilitiesAPI::MutexData::MutexData(MutexData&&) = default;
VivaldiUtilitiesAPI::MutexData& VivaldiUtilitiesAPI::MutexData::operator=(
    MutexData&&) = default;
VivaldiUtilitiesAPI::MutexData::~MutexData() = default;

bool VivaldiUtilitiesAPI::TakeMutex(const std::string& name,
                                    bool wait,
                                    MutexAvailableCallback callback) {
  // These tokens are just a precaution to prevent accidental release due to
  // coding errors. They only need to be unique-ish over the lifetime of the
  // application.
  static int next_release_token = 1;
  auto mutex = mutexes_.find(name);
  if (mutex != mutexes_.end()) {
    if (!wait)
      return false;
    mutex->second.wait_list.emplace(
        std::make_pair(next_release_token++, std::move(callback)));
    return false;
  }

  int release_token = next_release_token++;
  mutexes_.emplace(name, MutexData(release_token));
  std::move(callback).Run(release_token);
  return true;
}

bool VivaldiUtilitiesAPI::ReleaseMutex(const std::string& name,
                                       int release_token) {
  auto mutex = mutexes_.find(name);
  if (mutex == mutexes_.end() || mutex->second.release_token != release_token)
    return false;

  if (mutex->second.wait_list.empty()) {
    mutexes_.erase(mutex);
    return true;
  }

  int next_release_token = mutex->second.wait_list.front().first;
  mutex->second.release_token = next_release_token;
  std::move(mutex->second.wait_list.front().second).Run(next_release_token);
  mutex->second.wait_list.pop();
  return true;
}

bool VivaldiUtilitiesAPI::SetDialogPostion(int window_id,
                                           const std::string& dialog,
                                           const gfx::Rect& rect,
                                           const std::string& flow_direction) {
  bool retval = true;
  for (auto it = dialog_to_point_list_.begin();
       it != dialog_to_point_list_.end(); ++it) {
    if ((*it)->window_id() == window_id && dialog == (*it)->dialog_name()) {
      dialog_to_point_list_.erase(it);
      retval = false;
      break;
    }
  }
  dialog_to_point_list_.push_back(std::make_unique<DialogPosition>(
      window_id, dialog, rect, flow_direction));
  return retval;
}

gfx::Rect VivaldiUtilitiesAPI::GetDialogPosition(int window_id,
                                                 const std::string& dialog,
                                                 std::string* flow_direction) {
  for (auto& item : dialog_to_point_list_) {
    if (item->window_id() == window_id && dialog == item->dialog_name()) {
      if (flow_direction) {
        *flow_direction = item->flow_direction();
      }
      return item->rect();
    }
  }
  return gfx::Rect();
}

void VivaldiUtilitiesAPI::TimeoutCall() {
  Profile* profile = Profile::FromBrowserContext(browser_context_);
  PasswordsPrivateEventRouter* router =
      PasswordsPrivateEventRouterFactory::GetForProfile(profile);
  if (router)
    router->OnPasswordManagerAuthTimeout();
}

bool VivaldiUtilitiesAPI::IsRazerChromaAvailable() {
  return (razer_chroma_handler_ && razer_chroma_handler_->IsAvailable());
}

bool VivaldiUtilitiesAPI::IsRazerChromaReady() {
  return (razer_chroma_handler_ && razer_chroma_handler_->IsReady());
}

// Set RGB color of the configured Razer Chroma devices.
bool VivaldiUtilitiesAPI::SetRazerChromaColors(RazerChromaColors& colors) {
  DCHECK(razer_chroma_handler_);
  if (!razer_chroma_handler_) {
    return false;
  }
  razer_chroma_handler_->SetColors(colors);
  return true;
}

void VivaldiUtilitiesAPI::OnBatteryPowerStatusChange(
    base::PowerStateObserver::BatteryPowerStatus battery_power_status) {
  // Implement if needed
}

void VivaldiUtilitiesAPI::OnSuspend() {
  ::vivaldi::BroadcastEvent(vivaldi::utilities::OnSuspend::kEventName,
                            vivaldi::utilities::OnSuspend::Create(),
                            browser_context_);
}

void VivaldiUtilitiesAPI::OnResume() {
  ::vivaldi::BroadcastEvent(vivaldi::utilities::OnResume::kEventName,
                            vivaldi::utilities::OnResume::Create(),
                            browser_context_);
}

// DownloadManager::Observer implementation
void VivaldiUtilitiesAPI::OnManagerInitialized() {
  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnDownloadManagerReady::kEventName,
      vivaldi::utilities::OnDownloadManagerReady::Create(), browser_context_);
}

// DownloadManager::Observer implementation
void VivaldiUtilitiesAPI::ManagerGoingDown(content::DownloadManager* manager) {
  manager->RemoveObserver(this);
}

void VivaldiUtilitiesAPI::OnDownloadCreated(content::DownloadManager* manager,
                                            download::DownloadItem* item) {
  if (item->GetState() == download::DownloadItem::IN_PROGRESS) {
    item->AddObserver(this);
  }
}

void ValidateInsecureDownload(download::DownloadItem* download) {
  download->ValidateInsecureDownload();
}

void VivaldiUtilitiesAPI::OnDownloadUpdated(download::DownloadItem* download) {
  if (download->GetInsecureDownloadStatus() !=
      download::DownloadItem::UNKNOWN) {
    // The insecure state is determined and we do not want more notifications
    // about this.
    download->RemoveObserver(this);
  }

  // For mixed content that gets block state we always show a download dialog so
  // this will always be a useraction. We return BLOCK from
  // GetInsecureDownloadStatusForDownload. VB-103844.
  if (download->GetInsecureDownloadStatus() == download::DownloadItem::BLOCK) {
    // We cannot update the downloaditem from the updateobserver so post a task
    // doing this later when the observers has been updated.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(ValidateInsecureDownload, download));
  }
}

void VivaldiUtilitiesAPI::OnPasswordIconStatusChanged(int window_id,
                                                      bool show) {
  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnPasswordIconStatusChanged::kEventName,
      vivaldi::utilities::OnPasswordIconStatusChanged::Create(window_id, show),
      browser_context_);
}

void VivaldiUtilitiesAPI::TopSitesLoaded(history::TopSites* top_sites) {}

void VivaldiUtilitiesAPI::TopSitesChanged(
    history::TopSites* top_sites,
    history::TopSitesObserver::ChangeReason change_reason) {
  ::vivaldi::BroadcastEvent(vivaldi::utilities::OnTopSitesChanged::kEventName,
                            vivaldi::utilities::OnTopSitesChanged::Create(),
                            browser_context_);
}

void VivaldiUtilitiesAPI::OnVivaldiSyncStatusUpdated(
    vivaldi_status::VivaldiStatus::Mode mode) {
  vivaldi::utilities::VivaldiStatus status;
  switch (mode) {
    case vivaldi_status::VivaldiStatus::kOperational:
      status = vivaldi::utilities::VivaldiStatus::kOperational;
      break;
    case vivaldi_status::VivaldiStatus::kMaintenance:
      status = vivaldi::utilities::VivaldiStatus::kMaintenance;
      break;
    case vivaldi_status::VivaldiStatus::kMinorOutage:
      status = vivaldi::utilities::VivaldiStatus::kMinoroutage;
      break;
    case vivaldi_status::VivaldiStatus::kMajorOutage:
      status = vivaldi::utilities::VivaldiStatus::kMajoroutage;
      break;
    default:
      return;
  }
  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnVivaldiSyncStatusUpdated::kEventName,
      vivaldi::utilities::OnVivaldiSyncStatusUpdated::Create(status),
      browser_context_);
}

void VivaldiUtilitiesAPI::OnSessionRecoveryStart() {
  on_session_recovery_done_subscription_ =
      SessionRestore::RegisterOnSessionRestoredCallback(base::BindRepeating(
          &VivaldiUtilitiesAPI::OnSessionRecoveryDone, base::Unretained(this)));

  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnSessionRecoveryStart::kEventName,
      vivaldi::utilities::OnSessionRecoveryStart::Create(), browser_context_);
}

void VivaldiUtilitiesAPI::OnSessionRecoveryDone(Profile* profile, int tabs) {
  on_session_recovery_done_subscription_ = {};

  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnSessionRecoveryDone::kEventName,
      vivaldi::utilities::OnSessionRecoveryDone::Create(), browser_context_);
}

VivaldiUtilitiesAPI::DialogPosition::DialogPosition(
    int window_id,
    const std::string& dialog_name,
    const gfx::Rect rect,
    const std::string& flow_direction)
    : window_id_(window_id),
      dialog_name_(dialog_name),
      rect_(rect),
      flow_direction_(flow_direction) {}

// Adapted from CertificateManagerPageHandler::GetCertSource, but takes in
// certificate store as a string, which gets passed in from the js side.
void VivaldiUtilitiesAPI::InitCertSource(content::WebContents* web_contents,
                                         Profile* profile,
                                         std::string source_str) {
  auto* rfhi = static_cast<content::RenderFrameHostImpl*>(
      web_contents->GetPrimaryMainFrame());

  // The chromium certificate code needs a mojo connection to work since it's
  // usually called from the chrome://settings/certificates page which lives in
  // a renderer process. We're calling it from the browser process but mojo
  // behaves the same either way, so we can just pass it in and use the methods.
  //
  // For our purposes it also doesn't matter which RenderFrameHost it belongs
  // to, so we just initialize it once we have one and then keep it alive.
  if (!certificate_manager_page_) {
    rfhi->GetRemoteInterfaces()->GetInterface(
        certificate_manager_page_.BindNewPipeAndPassReceiver());
  }

  if (source_str == "chrome_root_store") {
    cert_source_ptr_ = std::make_unique<ChromeRootStoreCertSource>();
  } else if (source_str == "platform_client_cert") {
    cert_source_ptr_ = std::make_unique<EnterpriseTrustedCertSource>(profile);
  } else if (source_str == "enterprise_trusted_certs") {
    cert_source_ptr_ = std::make_unique<EnterpriseTrustedCertSource>(profile);
  } else if (source_str == "enterprise_intermediate_certs") {
    cert_source_ptr_ =
        std::make_unique<EnterpriseIntermediateCertSource>(profile);
  } else if (source_str == "enterprise_distrusted_certs") {
    cert_source_ptr_ =
        std::make_unique<EnterpriseDistrustedCertSource>(profile);
  } else if (source_str == "platform_user_trusted_certs") {
    cert_source_ptr_ = std::make_unique<PlatformCertSource>(
        "trusted_certs", cert_verifier::mojom::CertificateTrust::kTrusted);
  } else if (source_str == "platform_user_intermediate_certs") {
    cert_source_ptr_ = std::make_unique<PlatformCertSource>(
        "intermediate_certs",
        cert_verifier::mojom::CertificateTrust::kUnspecified);
  } else if (source_str == "platform_user_distrusted_certs") {
    cert_source_ptr_ = std::make_unique<PlatformCertSource>(
        "distrusted_certs",
        cert_verifier::mojom::CertificateTrust::kDistrusted);
  } else if (source_str == "user_trusted_certs") {
    cert_source_ptr_ = std::make_unique<UserCertSource>(
        "trusted_certs",
        chrome_browser_server_certificate_database::CertificateTrust::
            CERTIFICATE_TRUST_TYPE_TRUSTED,
        profile, &certificate_manager_page_);
  } else if (source_str == "user_intermediate_certs") {
    cert_source_ptr_ = std::make_unique<UserCertSource>(
        "intermediate_certs",
        chrome_browser_server_certificate_database::CertificateTrust::
            CERTIFICATE_TRUST_TYPE_UNSPECIFIED,
        profile, &certificate_manager_page_);
  } else if (source_str == "user_distrusted_certs") {
    cert_source_ptr_ = std::make_unique<UserCertSource>(
        "distrusted_certs",
        chrome_browser_server_certificate_database::CertificateTrust::
            CERTIFICATE_TRUST_TYPE_DISTRUSTED,
        profile, &certificate_manager_page_);
  }
}

ExtensionFunction::ResponseAction UtilitiesShowPasswordDialogFunction::Run() {
  using vivaldi::utilities::ShowPasswordDialog::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (browser) {
    chrome::ManagePasswordsForPage(browser);
    return RespondNow(NoArguments());
  }
  return RespondNow(Error("No Browser instance."));
}

ExtensionFunction::ResponseAction UtilitiesPrintFunction::Run() {
  using vivaldi::utilities::Print::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (!browser) {
    return RespondNow(Error("No Browser instance."));
  }
  chrome::Print(browser);
  return RespondNow(NoArguments());
}

// This function is meant for code that clears cache and next reloads the page
// in inspect mode (reloading does not happen here). It may be useful for other
// tasks, but behavior should not be tweaked as we expect same behavior as
// chrome for this combined action.
ExtensionFunction::ResponseAction UtilitiesClearCacheFunction::Run() {
  namespace Results = vivaldi::utilities::ClearCache::Results;
  using vivaldi::utilities::ClearCache::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (!browser) {
    return RespondNow(Error("No Browser instance."));
  }

  chrome::ClearCache(browser);
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction
UtilitiesClearAllRecentlyClosedSessionsFunction::Run() {
  namespace Results =
      vivaldi::utilities::ClearAllRecentlyClosedSessions::Results;

  sessions::TabRestoreService* tab_restore_service =
      TabRestoreServiceFactory::GetForProfile(
          Profile::FromBrowserContext(browser_context()));
  bool result = false;
  if (tab_restore_service) {
    result = true;
    tab_restore_service->ClearEntries();
  }
  return RespondNow(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction
UtilitiesClearRecentlyClosedTabsFunction::Run() {
  using vivaldi::utilities::ClearRecentlyClosedTabs::Params;
  namespace Results = vivaldi::utilities::ClearRecentlyClosedTabs::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  sessions::TabRestoreService* tab_restore_service =
      TabRestoreServiceFactory::GetForProfile(
          Profile::FromBrowserContext(browser_context()));
  bool result = false;
  if (tab_restore_service) {
    result = true;
    for (std::string id : params->ids) {
      int num_removed = tab_restore_service->VivaldiRemoveEntryById(
          SessionID::FromSerializedValue(std::stoi(id)));
      if (num_removed == 0) {
        result = false;
        break;
      }
      tab_restore_service->VivaldiRequestSave(num_removed);
    }
  }
  return RespondNow(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction UtilitiesIsTabInLastSessionFunction::Run() {
  using vivaldi::utilities::IsTabInLastSession::Params;
  namespace Results = vivaldi::utilities::IsTabInLastSession::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  content::WebContents* web_contents =
      ::vivaldi::ui_tools::GetWebContentsFromTabStrip(
          params->tab_id, browser_context(), &error);
  if (!web_contents)
    return RespondNow(Error(error));

  // Both the profile and navigation entries are marked if they are
  // loaded from a session, so check both.
  bool is_in_session = false;
  if (Profile::FromBrowserContext(browser_context())->restored_last_session()) {
    content::NavigationEntry* entry =
        web_contents->GetController().GetVisibleEntry();
    is_in_session = entry && entry->IsRestored();
  }
  return RespondNow(ArgumentList(Results::Create(is_in_session)));
}

ExtensionFunction::ResponseAction UtilitiesIsUrlValidFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesCanOpenUrlExternallyFunction::Run() {
  using vivaldi::utilities::CanOpenUrlExternally::Params;
  namespace Results = vivaldi::utilities::CanOpenUrlExternally::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  GURL url(params->url);

  bool result = false;
  do {
    if (!url.is_valid())
      break;

    // Check first if the user already decided to show or block the URL. If the
    // user has blocked it, return false to treat the blocked scheme as unknown
    // and send the url to the search engine rather than showing it. If the user
    // has accepted it, then presume that the scheme shows something useful and
    // return true.
    ExternalProtocolHandler::BlockState block_state =
        ExternalProtocolHandler::GetBlockState(
            url.GetScheme(), nullptr,
            Profile::FromBrowserContext(browser_context()));
    if (block_state != ExternalProtocolHandler::UNKNOWN) {
      result = (block_state == ExternalProtocolHandler::DONT_BLOCK);
      break;
    }

    // Ask OS if something handles the url. On Linux this always return
    // xdg-open, so there we effectively treat URL with any scheme as openable
    // until the user blocks it. But on Mac and Windows the behavior is more
    // sensible.
    std::u16string application_name =
        shell_integration::GetApplicationNameForScheme(url);
    if (!application_name.empty()) {
      result = true;
      break;
    }

    // As the last resort check if the browser handles the protocol itself
    // perhaps via an installed extension or something.
    //
    // TODO(igor@vivaldi.com): Figure out if this check is really necessary
    // given the above GetApplicationNameForProtocol() check?
    auto default_protocol_worker =
        base::MakeRefCounted<shell_integration::DefaultSchemeClientWorker>(
            url.GetScheme());

    // StartCheckIsDefault takes ownership and releases everything once all
    // background activities finishes
    default_protocol_worker->StartCheckIsDefault(
        base::BindOnce(&UtilitiesCanOpenUrlExternallyFunction::
                           OnDefaultProtocolClientWorkerFinished,
                       this));
    return RespondLater();
  } while (false);

  return RespondNow(ArgumentList(Results::Create(result)));
}

// Based on OnDefaultProtocolClientWorkerFinished in
// external_protocol_handler.cc
void UtilitiesCanOpenUrlExternallyFunction::
    OnDefaultProtocolClientWorkerFinished(
        shell_integration::DefaultWebClientState state) {
  namespace Results = vivaldi::utilities::CanOpenUrlExternally::Results;

  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);

  bool can_open_with_browser = (state == shell_integration::IS_DEFAULT);
  Respond(ArgumentList(Results::Create(can_open_with_browser)));
}

ExtensionFunction::ResponseAction UtilitiesGetUrlFragmentsFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesCalculateFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesUrlToThumbnailTextFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesGetSelectedTextFunction::Run() {
  using vivaldi::utilities::GetSelectedText::Params;
  namespace Results = vivaldi::utilities::GetSelectedText::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  content::WebContents* web_contents =
      ::vivaldi::ui_tools::GetWebContentsFromTabStrip(
          params->tab_id, browser_context(), &error);
  if (!web_contents)
    return RespondNow(Error(error));

  std::string text;
  content::RenderWidgetHostView* rwhv = web_contents->GetRenderWidgetHostView();
  if (rwhv) {
    text = base::UTF16ToUTF8(rwhv->GetSelectedText());
  }

  return RespondNow(ArgumentList(Results::Create(text)));
}

ExtensionFunction::ResponseAction UtilitiesSelectFileFunction::Run() {
  using vivaldi::utilities::SelectFile::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  FileSelectionOptions options(params->options.window_id);
  options.SetTitle(params->options.title);
  switch (params->options.type) {
    case vivaldi::utilities::SelectFileDialogType::kFolder:
      options.SetType(ui::SelectFileDialog::SELECT_EXISTING_FOLDER);
      break;
    case vivaldi::utilities::SelectFileDialogType::kFile:
      options.SetType(ui::SelectFileDialog::SELECT_OPEN_FILE);
      break;
    case vivaldi::utilities::SelectFileDialogType::kSaveFile:
      options.SetType(ui::SelectFileDialog::SELECT_SAVEAS_FILE);
      break;
    default:
      NOTREACHED();
  }

  if (params->options.type !=
      vivaldi::utilities::SelectFileDialogType::kFolder) {
    if (params->options.accepts) {
      for (const auto& item : *params->options.accepts) {
        options.AddExtension(item.ext);
      }
    }
    options.SetIncludeAllFiles();
  }

  if (params->options.default_path) {
    options.SetDefaultPath(*params->options.default_path);
  }

  std::move(options).RunDialog(
      base::BindOnce(&UtilitiesSelectFileFunction::OnFileSelected, this));

  return RespondLater();
}

void UtilitiesSelectFileFunction::OnFileSelected(base::FilePath path,
                                                 bool cancelled) {
  namespace Results = vivaldi::utilities::SelectFile::Results;

  // Presently JS does not need to distinguish between cancelled and error,
  // so just return the path.
  DCHECK(!cancelled || path.empty());
  Respond(ArgumentList(Results::Create(path.AsUTF8Unsafe())));
}

ExtensionFunction::ResponseAction UtilitiesOpenFolderFunction::Run() {
  using vivaldi::utilities::OpenFolder::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

#if BUILDFLAG(IS_WIN)
  base::FilePath path(base::UTF8ToWide(params->path));
#else
  base::FilePath path(params->path);
#endif

  Profile* profile = Profile::FromBrowserContext(browser_context());
  platform_util::OpenItem(profile, path,
                          platform_util::OpenItemType::OPEN_FOLDER,
                          platform_util::OpenOperationCallback());
  return RespondNow(NoArguments());
}

namespace {

// Common utility to parse JS input into ImagePlace. Return number of set
// parameters. The return value more than one indicate an error as only one
// parameter should be set. Both `theme_id` and `thumbnail_bookmark_id` can be
// null to indicate absence of the correspong keys in JS parameter object.
int ParseImagePlaceParams(VivaldiImageStore::ImagePlace& place,
                          const std::string& theme_id,
                          const std::string& thumbnail_bookmark_id,
                          std::string& error) {
  int case_count = 0;
  if (!thumbnail_bookmark_id.empty()) {
    if (++case_count == 1) {
      int64_t bookmark_id = 0;
      if (!base::StringToInt64(thumbnail_bookmark_id, &bookmark_id) ||
          bookmark_id <= 0) {
        error = "thumbnailBookmarkId is not a valid positive integer - " +
                thumbnail_bookmark_id;
      } else {
        place.SetBookmarkId(bookmark_id);
      }
    }
  }
  if (!theme_id.empty()) {
    if (++case_count == 1) {
      place.SetThemeId(theme_id);
    }
  }
  return case_count;
}

}  // namespace
ExtensionFunction::ResponseAction UtilitiesSelectLocalImageFunction::Run() {
  using vivaldi::utilities::SelectLocalImage::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiImageStore::ImagePlace place;
  bool profile_image = false;
  std::string error;
  int case_count = ParseImagePlaceParams(
      place, params->params.theme_id.value_or(std::string()),
      params->params.thumbnail_bookmark_id.value_or(std::string()), error);
  if (!error.empty()) {
    return RespondNow(Error(error));
  }
  if (params->params.profile_image && *params->params.profile_image) {
    if (++case_count == 1) {
      profile_image = true;
    }
  }
  if (case_count != 1) {
    return RespondNow(
        Error("Exactly one of profileImage, themeId, "
              "thumbnailBookmarkId must be given"));
  }

  FileSelectionOptions options(params->params.window_id);
  options.SetTitle(params->params.title);
  options.SetType(ui::SelectFileDialog::SELECT_OPEN_FILE);
  options.AddExtensions(VivaldiImageStore::GetAllowedImageExtensions());

  std::move(options).RunDialog(
      base::BindOnce(&UtilitiesSelectLocalImageFunction::OnFileSelected, this,
                     std::move(place), profile_image));

  return RespondLater();
}

void UtilitiesSelectLocalImageFunction::OnFileSelected(
    VivaldiImageStore::ImagePlace place,
    bool store_as_profile_image,
    base::FilePath path,
    bool cancelled) {
  // Presently JS does not need to distinguish between cancelled and error,
  // so just return false when the path is empty here.
  if (path.empty()) {
    SendResult(std::string());
    return;
  }
  std::optional<VivaldiImageStore::ImageFormat> format =
      VivaldiImageStore::FindFormatForPath(path);
  if (!format) {
    LOG(ERROR) << "Unsupported image format - " << path;
    SendResult(std::string());
    return;
  }

  if (place.IsBookmarkId()) {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::TaskPriority::USER_VISIBLE, base::MayBlock(),
         base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
        base::BindOnce(&base::ReadFileToBytes, path),
        base::BindOnce(&UtilitiesSelectLocalImageFunction::OnContentRead, this,
                       place.GetBookmarkId()));
  } else if (!place.IsEmpty()) {
    VivaldiImageStore::UpdateMapping(
        browser_context(), std::move(place), *format, std::move(path),
        base::BindOnce(&UtilitiesSelectLocalImageFunction::SendResult, this));
  } else if (store_as_profile_image) {
    Profile* profile =
        Profile::FromBrowserContext(browser_context())->GetOriginalProfile();
    std::string data_url = path.AsUTF8Unsafe();
    ::vivaldi::SetImagePathForProfilePath(
        vivaldiprefs::kVivaldiProfileImagePath, data_url,
        profile->GetPath().AsUTF8Unsafe());
    SendResult(data_url);
    RuntimeAPI::OnProfileAvatarChanged(profile);
  } else {
    NOTREACHED();
  }
}

void UtilitiesSelectLocalImageFunction::OnContentRead(
    int64_t bookmark_id,
    std::optional<std::vector<uint8_t>> content) {
  if (!content) {
    SendResult("");
    return;
  }

  auto* bookmark_model =
      BookmarkModelFactory::GetForBrowserContext(browser_context());
  const bookmarks::BookmarkNode* node =
      bookmarks::GetBookmarkNodeByID(bookmark_model, bookmark_id);
  if (!node) {
    SendResult("");
    return;
  }

  auto* synced_file_store =
      SyncedFileStoreFactory::GetForBrowserContext(browser_context());
  std::string checksum = synced_file_store->SetLocalFile(
      node->uuid(), syncer::BOOKMARKS, *content);
  vivaldi_bookmark_kit::SetBookmarkThumbnail(
      bookmark_model, bookmark_id,
      vivaldi_data_url_utils::MakeUrl(
          vivaldi_data_url_utils::PathType::kSyncedStore, checksum));
  SendResult(checksum);
}

void UtilitiesSelectLocalImageFunction::SendResult(std::string data_url) {
  namespace Results = vivaldi::utilities::SelectLocalImage::Results;

  Respond(ArgumentList(Results::Create(!data_url.empty())));
}

UtilitiesStoreImageFunction::UtilitiesStoreImageFunction() = default;
UtilitiesStoreImageFunction::~UtilitiesStoreImageFunction() = default;

UtilitiesCleanUnusedImagesFunction::UtilitiesCleanUnusedImagesFunction() =
    default;
UtilitiesCleanUnusedImagesFunction::~UtilitiesCleanUnusedImagesFunction() =
    default;

ExtensionFunction::ResponseAction UtilitiesCleanUnusedImagesFunction::Run() {
  using vivaldi::utilities::CleanUnusedImages::Params;
  int limit = 0;
  std::optional<Params> params = Params::Create(args());
  if (params) {
    limit = params->created_before;
  }
  VivaldiImageStore::ScheduleRemovalOfUnusedUrlData(browser_context(), limit);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesStoreImageFunction::Run() {
  using vivaldi::utilities::StoreImage::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  ParseImagePlaceParams(place_,
                        params->options.theme_id.value_or(std::string()),
                        std::string(), error);
  if (!error.empty())
    return RespondNow(Error(std::move(error)));

  uint32_t what_args = 0;
  constexpr uint32_t has_value = (1 << 0);
  constexpr uint32_t has_url = (1 << 1);

  if (params->options.data.has_value()) {
    what_args |= has_value;
  }

  if (params->options.url && !params->options.url->empty()) {
    what_args |= has_url;
  }

  if (what_args == has_value) {
    if (params->options.data->empty()) {
      return RespondNow(Error("blob option cannot be empty"));
    }
    if (!params->options.mime_type.has_value() ||
        params->options.mime_type->empty()) {
      return RespondNow(Error("mimeType must be given"));
    }

    image_format_ =
        VivaldiImageStore::FindFormatForMimeType(*params->options.mime_type);
    if (!image_format_) {
      return RespondNow(
          Error("unsupported mimeType - " + *params->options.mime_type));
    }
    StoreImage(base::MakeRefCounted<base::RefCountedBytes>(
        std::move(params->options.data.value())));
  } else if (what_args == has_url) {
    GURL url(*params->options.url);
    if (!url.is_valid()) {
      return RespondNow(
          Error("url is not valid - " + url.possibly_invalid_spec()));
    }
    if (url.SchemeIs("data")) {
      std::string mime, charset, data;
      if (net::DataURL::Parse(url, &mime, &charset, &data)) {
        auto bytes = base::MakeRefCounted<base::RefCountedBytes>(base::span(
            reinterpret_cast<const uint8_t*>(data.c_str()), data.size()));
        image_format_ = VivaldiImageStore::FindFormatForMimeType(mime);
        if (!image_format_) {
          return RespondNow(Error("invalid DataURL - unsupported mime type"));
        }
        StoreImage(bytes);
      } else {
        return RespondNow(Error("invalid DataURL"));
      }
    } else {
      if (!url.SchemeIsFile()) {
        return RespondNow(Error("unsupported image source URL: " + url.spec()));
      }
      base::FilePath file_path;
      if (!net::FileURLToFilePath(url, &file_path)) {
        return RespondNow(
            Error("url does not refer to a valid file path - " + url.spec()));
      }
      image_format_ = VivaldiImageStore::FindFormatForPath(file_path);
      if (!image_format_) {
        return RespondNow(Error("Unsupported image format - " +
                                file_path.BaseName().AsUTF8Unsafe()));
      }
      base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE,
          {base::TaskPriority::USER_VISIBLE, base::MayBlock(),
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
          base::BindOnce(&vivaldi_data_url_utils::ReadFileOnBlockingThread,
                         std::move(file_path), /*log_not_found=*/true),
          base::BindOnce(&UtilitiesStoreImageFunction::StoreImage, this));
    }
  } else {
    return RespondNow(Error("Exactly one of data, url must be given"));
  }

  if (did_respond())
    return AlreadyResponded();
  return RespondLater();
}

void UtilitiesStoreImageFunction::StoreImage(
    scoped_refptr<base::RefCountedMemory> data) {
  if (!data) {
    SendResult(std::string());
    return;
  }
  if (!data->size()) {
    LOG(ERROR) << "Empty image";
    SendResult(std::string());
    return;
  }
  VivaldiImageStore::StoreImage(
      browser_context(), std::move(place_), *image_format_, std::move(data),
      base::BindOnce(&UtilitiesStoreImageFunction::SendResult, this));
}

void UtilitiesStoreImageFunction::SendResult(std::string data_url) {
  namespace Results = vivaldi::utilities::StoreImage::Results;

  Respond(ArgumentList(Results::Create(data_url)));
}

ExtensionFunction::ResponseAction UtilitiesGetVersionFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesGetEnvVarsFunction::Run() {
  namespace Results = vivaldi::utilities::GetEnvVars::Results;
  using Params = vivaldi::utilities::GetEnvVars::Params;

  std::optional<Params> params = Params::Create(args());

  EXTENSION_FUNCTION_VALIDATE(params);

  std::unique_ptr<base::Environment> env(base::Environment::Create());

  vivaldi::utilities::GetEnvVarsResponse response;

  // read the environment variables into a object with additional properties
  for (const auto& key : params->keys) {
    auto value = env->GetVar(key);

    if (value.has_value()) {
      response.additional_properties.emplace(key, value.value());
    }
  }

  return RespondNow(ArgumentList(Results::Create(response)));
}

ExtensionFunction::ResponseAction UtilitiesSetSharedDataFunction::Run() {
  using vivaldi::utilities::SetSharedData::Params;
  namespace Results = vivaldi::utilities::SetSharedData::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  bool added = api->SetSharedData(params->key_value_pair.key,
                                  std::move(params->key_value_pair.value));
  // Respond before sending an event
  Respond(ArgumentList(Results::Create(added)));

  // Fetch value back from api and use in reply
  const base::Value* value = api->GetSharedData(params->key_value_pair.key);
  ::vivaldi::BroadcastEvent(vivaldi::utilities::OnSharedDataUpdated::kEventName,
                            vivaldi::utilities::OnSharedDataUpdated::Create(
                                params->key_value_pair.key,
                                value ? *value : params->key_value_pair.value),
                            browser_context());
  return AlreadyResponded();
}

ExtensionFunction::ResponseAction UtilitiesGetSharedDataFunction::Run() {
  using vivaldi::utilities::GetSharedData::Params;
  namespace Results = vivaldi::utilities::GetSharedData::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  const base::Value* value = api->GetSharedData(params->key_value_pair.key);
  return RespondNow(ArgumentList(
      Results::Create(value ? *value : params->key_value_pair.value)));
}

ExtensionFunction::ResponseAction UtilitiesTakeMutexFunction::Run() {
  using vivaldi::utilities::TakeMutex::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  bool wait = params->wait ? *params->wait : true;

  if (api->TakeMutex(
          params->name, wait,
          base::BindOnce(&UtilitiesTakeMutexFunction::OnMutexAcquired, this,
                         params->name)))
    return AlreadyResponded();
  if (!wait)
    return RespondNow(Error("Mutex already held"));
  return RespondLater();
}

void UtilitiesTakeMutexFunction::OnMutexAcquired(std::string name,
                                                 int release_token) {
  namespace Results = vivaldi::utilities::TakeMutex::Results;
  base::Value mutex_handle(base::Value::Type::DICT);
  mutex_handle.GetDict().Set(kMutexNameKey, std::move(name));
  mutex_handle.GetDict().Set(kMutexReleaseTokenKey, release_token);
  Respond(ArgumentList(Results::Create(std::move(mutex_handle))));
}

ExtensionFunction::ResponseAction UtilitiesReleaseMutexFunction::Run() {
  using vivaldi::utilities::ReleaseMutex::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string* name;
  std::optional<int> release_token;

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  auto is_valid_handle = [&name, &release_token](base::Value* handle) {
    if (!handle->is_dict())
      return false;
    name = handle->GetDict().FindString(kMutexNameKey);
    if (!name)
      return false;
    release_token = handle->GetDict().FindInt(kMutexReleaseTokenKey);
    if (!release_token)
      return false;
    return true;
  };

  if (!is_valid_handle(&params->handle) ||
      !api->ReleaseMutex(*name, *release_token)) {
    return RespondNow(Error("Invalid token"));
  }

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesGetSystemDateFormatFunction::Run() {
  namespace Results = vivaldi::utilities::GetSystemDateFormat::Results;

  vivaldi::utilities::DateFormats date_formats;
  if (!ReadDateFormats(&date_formats)) {
    return RespondNow(
        Error("Error reading date formats or not implemented on "
              "mac/linux yet"));
  } else {
    return RespondNow(ArgumentList(Results::Create(date_formats)));
  }
}

ExtensionFunction::ResponseAction UtilitiesGetSystemCountryFunction::Run() {
  namespace Results = vivaldi::utilities::GetSystemCountry::Results;

  std::string country = locale_kit::GetUserCountry();
  return RespondNow(ArgumentList(Results::Create(country)));
}

ExtensionFunction::ResponseAction UtilitiesSetLanguageFunction::Run() {
  using vivaldi::utilities::SetLanguage::Params;
  namespace Results = vivaldi::utilities::SetLanguage::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string& language_code = params->locale;

  DCHECK(!language_code.empty());
  if (language_code.empty()) {
    return RespondNow(Error("Empty language code."));
  }
  PrefService* pref_service = g_browser_process->local_state();
  pref_service->SetString(language::prefs::kApplicationLocale, language_code);

  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction UtilitiesGetLanguageFunction::Run() {
  namespace Results = vivaldi::utilities::GetLanguage::Results;

  PrefService* pref_service = g_browser_process->local_state();
  std::string language_code =
      pref_service->GetString(language::prefs::kApplicationLocale);
  if (language_code.empty()) {
    // NOTE(igor@vivaldi.com) The user has never set the language
    // explicitly, so use one deduced from the system default settings.
    language_code = g_browser_process->GetApplicationLocale();
  }

  DCHECK(!language_code.empty());
  if (language_code.empty()) {
    return RespondNow(Error("Empty language code."));
  }
  return RespondNow(ArgumentList(Results::Create(language_code)));
}

UtilitiesSetVivaldiAsDefaultBrowserFunction::
    ~UtilitiesSetVivaldiAsDefaultBrowserFunction() {
  if (!did_respond()) {
    Respond(Error("no reply"));
  }
}

void UtilitiesSetVivaldiAsDefaultBrowserFunction::
    OnDefaultBrowserWorkerFinished(
        shell_integration::DefaultWebClientState state) {
  namespace Results = vivaldi::utilities::SetVivaldiAsDefaultBrowser::Results;

  Respond(
      ArgumentList(Results::Create(state == shell_integration::IS_DEFAULT)));
}

ExtensionFunction::ResponseAction
UtilitiesSetVivaldiAsDefaultBrowserFunction::Run() {
  auto default_browser_worker =
      base::MakeRefCounted<shell_integration::DefaultBrowserWorker>();
  // StartSetAsDefault takes ownership and releases everything once all
  // background activities finishes.
  default_browser_worker->StartSetAsDefault(
      base::BindOnce(&UtilitiesSetVivaldiAsDefaultBrowserFunction::
                         OnDefaultBrowserWorkerFinished,
                     this));
  return RespondLater();
}

UtilitiesIsVivaldiDefaultBrowserFunction::
    ~UtilitiesIsVivaldiDefaultBrowserFunction() {
  if (!did_respond()) {
    Respond(Error("no reply"));
  }
}

ExtensionFunction::ResponseAction
UtilitiesIsVivaldiDefaultBrowserFunction::Run() {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  namespace Results = vivaldi::utilities::IsVivaldiDefaultBrowser::Results;
  if (command_line.HasSwitch(switches::kNoDefaultBrowserCheck)) {
    // Pretend we are default already which will surpress the dialog
    // on startup.
    return RespondNow(ArgumentList(Results::Create(true)));
  }

  auto default_browser_worker =
      base::MakeRefCounted<shell_integration::DefaultBrowserWorker>();
  // StartCheckIsDefault takes ownership and releases everything once all
  // background activities finishes.
  default_browser_worker->StartCheckIsDefault(base::BindOnce(
      &UtilitiesIsVivaldiDefaultBrowserFunction::OnDefaultBrowserWorkerFinished,
      this));
  return RespondLater();
}

// shell_integration::DefaultWebClientObserver implementation.
void UtilitiesIsVivaldiDefaultBrowserFunction::OnDefaultBrowserWorkerFinished(
    shell_integration::DefaultWebClientState state) {
  namespace Results = vivaldi::utilities::IsVivaldiDefaultBrowser::Results;

  Respond(
      ArgumentList(Results::Create(state == shell_integration::IS_DEFAULT)));
}

ExtensionFunction::ResponseAction
UtilitiesLaunchNetworkSettingsFunction::Run() {
  using vivaldi::utilities::LaunchNetworkSettings::Params;
  namespace Results = vivaldi::utilities::LaunchNetworkSettings::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  settings_utils::ShowNetworkProxySettings(window->web_contents());

  return RespondNow(ArgumentList(Results::Create("")));
}

ExtensionFunction::ResponseAction UtilitiesSavePageFunction::Run() {
  using vivaldi::utilities::SavePage::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  content::WebContents* web_contents =
      ::vivaldi::ui_tools::GetWebContentsFromTabStrip(
          params->tab_id, browser_context(), &error);
  if (!web_contents)
    return RespondNow(Error(error));

  web_contents->OnSavePage();

  namespace Results = vivaldi::utilities::SavePage::Results;
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction UtilitiesOpenPageFunction::Run() {
  using vivaldi::utilities::OpenPage::Params;
  namespace Results = vivaldi::utilities::OpenPage::Results;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (!browser) {
    return RespondNow(Error("No browser with the supplied ID."));
  }
  BrowserSelectFileDialogController::From(browser)->OpenFile();
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction UtilitiesBroadcastMessageFunction::Run() {
  using vivaldi::utilities::BroadcastMessage::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  ::vivaldi::BroadcastEvent(
      vivaldi::utilities::OnBroadcastMessage::kEventName,
      vivaldi::utilities::OnBroadcastMessage::Create(params->message),
      browser_context());

  namespace Results = vivaldi::utilities::BroadcastMessage::Results;
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction
UtilitiesSetDefaultContentSettingsFunction::Run() {
  using vivaldi::utilities::SetDefaultContentSettings::Params;
  namespace Results = vivaldi::utilities::SetDefaultContentSettings::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string& content_settings = params->content_setting;
  std::string& value = params->value;

  ContentSetting default_setting;
  content_settings::ContentSettingFromString(value, &default_setting);
  ContentSettingsType content_type =
      site_settings::ContentSettingsTypeFromGroupName(content_settings);

  const content_settings::ContentSettingsInfo* info =
      content_settings::ContentSettingsRegistry::GetInstance()->Get(
          content_type);

  bool is_valid_settings_value = info->IsDefaultSettingValid(default_setting);
  DCHECK(is_valid_settings_value);
  if (is_valid_settings_value) {
    VivaldiBrowserComponentWrapper::GetInstance()->SetDefaultContentSetting(
        browser_context(), content_settings, value);
  }

  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction
UtilitiesGetDefaultContentSettingsFunction::Run() {
  using vivaldi::utilities::GetDefaultContentSettings::Params;
  namespace Results = vivaldi::utilities::GetDefaultContentSettings::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string& content_settings = params->content_setting;
  std::string setting =
      VivaldiBrowserComponentWrapper::GetInstance()->GetDefaultContentSetting(
          browser_context(), content_settings);

  return RespondNow(ArgumentList(Results::Create(setting)));
}

namespace {
CookieControlsMode ToCookieControlsMode(
    vivaldi::utilities::CookieMode cookie_mode) {
  switch (cookie_mode) {
    case vivaldi::utilities::CookieMode::kOff:
      return CookieControlsMode::kOff;
    case vivaldi::utilities::CookieMode::kBlockThirdParty:
      return CookieControlsMode::kBlockThirdParty;
    case vivaldi::utilities::CookieMode::kBlockThirdPartyIncognitoOnly:
      return CookieControlsMode::kIncognitoOnly;
    default:
      NOTREACHED() << "Incorrect cookie mode to the API";
      // return CookieControlsMode::kBlockThirdParty;
  }
}

vivaldi::utilities::CookieMode ToCookieMode(CookieControlsMode mode) {
  using vivaldi::utilities::CookieMode;

  switch (mode) {
    case CookieControlsMode::kOff:
      return CookieMode::kOff;
    case CookieControlsMode::kBlockThirdParty:
      return CookieMode::kBlockThirdParty;
    case CookieControlsMode::kIncognitoOnly:
      return CookieMode::kBlockThirdPartyIncognitoOnly;
    default:
      NOTREACHED() << "Incorrect cookie controls mode to the API";
      // return CookieMode::kBlockThirdParty;
  }
}

}  // namespace

ExtensionFunction::ResponseAction
UtilitiesSetBlockThirdPartyCookiesFunction::Run() {
  using vivaldi::utilities::SetBlockThirdPartyCookies::Params;
  namespace Results = vivaldi::utilities::SetBlockThirdPartyCookies::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile = Profile::FromBrowserContext(browser_context());
  PrefService* service = profile->GetOriginalProfile()->GetPrefs();
  CookieControlsMode mode = ToCookieControlsMode(params->cookie_mode);

  service->SetInteger(prefs::kCookieControlsMode, static_cast<int>(mode));

  return RespondNow(ArgumentList(Results::Create(true)));
}

ExtensionFunction::ResponseAction
UtilitiesGetBlockThirdPartyCookiesFunction::Run() {
  namespace Results = vivaldi::utilities::GetBlockThirdPartyCookies::Results;

  Profile* profile = Profile::FromBrowserContext(browser_context());
  PrefService* service = profile->GetOriginalProfile()->GetPrefs();
  CookieControlsMode mode = static_cast<CookieControlsMode>(
      service->GetInteger(prefs::kCookieControlsMode));

  vivaldi::utilities::CookieMode cookie_mode = ToCookieMode(mode);

  return RespondNow(ArgumentList(Results::Create(cookie_mode)));
}

ExtensionFunction::ResponseAction UtilitiesOpenTaskManagerFunction::Run() {
  using vivaldi::utilities::OpenTaskManager::Params;
  namespace Results = vivaldi::utilities::OpenTaskManager::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  chrome::OpenTaskManager(window->browser());
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction UtilitiesGetStartupActionFunction::Run() {
  namespace Results = vivaldi::utilities::GetStartupAction::Results;

  Profile* profile = Profile::FromBrowserContext(browser_context());
  const SessionStartupPref startup_pref = SessionStartupPref::GetStartupPref(
      profile->GetOriginalProfile()->GetPrefs());

  std::string startupRes;
  switch (startup_pref.type) {
    default:
    case SessionStartupPref::LAST:
      startupRes = "last";
      break;
    case SessionStartupPref::VIVALDI_HOMEPAGE:
      startupRes = "homepage";
      break;
    case SessionStartupPref::DEFAULT:
      startupRes = "speeddial";
      break;
    case SessionStartupPref::URLS:
      startupRes = "urls";
      break;
  }
  return RespondNow(ArgumentList(Results::Create(startupRes)));
}

ExtensionFunction::ResponseAction UtilitiesSetStartupActionFunction::Run() {
  using vivaldi::utilities::SetStartupAction::Params;
  namespace Results = vivaldi::utilities::SetStartupAction::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string& content_settings = params->startup;
  SessionStartupPref startup_pref(SessionStartupPref::LAST);

  if (content_settings == "last") {
    startup_pref.type = SessionStartupPref::LAST;
  } else if (content_settings == "homepage") {
    startup_pref.type = SessionStartupPref::VIVALDI_HOMEPAGE;
  } else if (content_settings == "speeddial") {
    startup_pref.type = SessionStartupPref::DEFAULT;
  } else if (content_settings == "urls") {
    startup_pref.type = SessionStartupPref::URLS;
  }

  // SessionStartupPref will erase existing urls regardless of applied type so
  // we need to specify the list for the "url" type every time.
  for (size_t i = 0; i < params->urls.size(); ++i) {
    startup_pref.urls.push_back(GURL(params->urls[i]));
  }

  Profile* profile = Profile::FromBrowserContext(browser_context());
  PrefService* prefs = profile->GetOriginalProfile()->GetPrefs();

  SessionStartupPref::SetStartupPref(prefs, startup_pref);

  return RespondNow(ArgumentList(Results::Create(content_settings)));
}

ExtensionFunction::ResponseAction UtilitiesCanShowWhatsNewPageFunction::Run() {
  namespace Results = vivaldi::utilities::CanShowWhatsNewPage::Results;
  vivaldi::utilities::WhatsNewResults results;

  results.show = false;
  results.firstrun = false;

  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  const base::CommandLine* command_line =
      base::CommandLine::ForCurrentProcess();
  bool force_first_run = command_line->HasSwitch(switches::kForceFirstRun);
  bool no_first_run = command_line->HasSwitch(switches::kNoFirstRun);

  results.firstrun =
      // Don't set firsturn if it's forcefully disabled AND the
      // release is beta or stable
      !no_first_run && ::vivaldi::ReleaseKind() >= ::vivaldi::Release::kBeta &&
      // Set to true if forcefully enabled or version stored in prefs is default
      // (empty) - meaning we never had a change to update it to correct
      // version.
      (force_first_run || profile->GetPrefs()
                              ->GetString(vivaldiprefs::kStartupLastSeenVersion)
                              .empty());

  const std::string_view version = ::vivaldi::GetVivaldiVersionString();
  const base::Version last_seen_version = base::Version(
      profile->GetPrefs()->GetString(vivaldiprefs::kStartupLastSeenVersion));
  // The main version only changes if we had a valid version before in the
  // profile (we don't want to show the What's New page to new users)
  const bool major_version_changed =
      last_seen_version.IsValid() &&
      ::vivaldi::version::HasMajorVersionChanged(last_seen_version);
  // Save version as last seen version on any change, or if
  // last_seen_version is invalid.
  const bool version_changed =
      !last_seen_version.IsValid() ||
      ::vivaldi::version::HasVersionChanged(last_seen_version);
  if (version_changed) {
    profile->GetPrefs()->SetString(vivaldiprefs::kStartupLastSeenVersion,
                                   version);
  }
  // Show new features tab only for official final builds when major version
  // changed or forcing behavior with switch.
  results.show = (major_version_changed || force_first_run) && !no_first_run &&
                 ::vivaldi::ReleaseKind() >= ::vivaldi::Release::kBeta;

  return RespondNow(ArgumentList(Results::Create(results)));
}

ExtensionFunction::ResponseAction UtilitiesSetDialogPositionFunction::Run() {
  using vivaldi::utilities::SetDialogPosition::Params;
  namespace Results = vivaldi::utilities::SetDialogPosition::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  gfx::Rect rect(params->position.left, params->position.top,
                 params->position.width, params->position.height);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  bool found = api->SetDialogPostion(
      params->window_id, vivaldi::utilities::ToString(params->dialog_name),
      rect, vivaldi::utilities::ToString(params->flow_direction));

  return RespondNow(ArgumentList(Results::Create(found)));
}

ExtensionFunction::ResponseAction
UtilitiesIsRazerChromaAvailableFunction::Run() {
  namespace Results = vivaldi::utilities::IsRazerChromaAvailable::Results;

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  bool available = api->IsRazerChromaAvailable();
  return RespondNow(ArgumentList(Results::Create(available)));
}

ExtensionFunction::ResponseAction UtilitiesIsRazerChromaReadyFunction::Run() {
  namespace Results = vivaldi::utilities::IsRazerChromaReady::Results;

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  bool available = api->IsRazerChromaReady();
  return RespondNow(ArgumentList(Results::Create(available)));
}

ExtensionFunction::ResponseAction UtilitiesSetRazerChromaColorFunction::Run() {
  using vivaldi::utilities::SetRazerChromaColor::Params;
  namespace Results = vivaldi::utilities::SetRazerChromaColor::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  RazerChromaColors colors;
  for (size_t i = 0; i < params->colors.size(); i++) {
    colors.push_back(SkColorSetRGB(params->colors[i].red,
                                   params->colors[i].green,
                                   params->colors[i].blue));
  }
  bool success = api->SetRazerChromaColors(colors);
  return RespondNow(ArgumentList(Results::Create(success)));
}

ExtensionFunction::ResponseAction
UtilitiesIsDownloadManagerReadyFunction::Run() {
  namespace Results = vivaldi::utilities::IsDownloadManagerReady::Results;

  content::DownloadManager* manager =
      Profile::FromBrowserContext(browser_context())
          ->GetOriginalProfile()
          ->GetDownloadManager();

  bool initialized = manager->IsManagerInitialized();
  return RespondNow(ArgumentList(Results::Create(initialized)));
}

ExtensionFunction::ResponseAction UtilitiesSetContentSettingsFunction::Run() {
  using vivaldi::utilities::SetContentSettings::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string primary_pattern_string = params->details.primary_pattern;
  std::string secondary_pattern_string;
  if (params->details.secondary_pattern) {
    secondary_pattern_string = *params->details.secondary_pattern;
  }
  std::string content_type_string = params->details.type;
  std::string content_setting_string = params->details.value;
  bool incognito = false;
  if (params->details.incognito) {
    incognito = *params->details.incognito;
  }

  ContentSettingsType content_type =
      site_settings::ContentSettingsTypeFromGroupName(content_type_string);
  ContentSetting setting;
  CHECK(content_settings::ContentSettingFromString(content_setting_string,
                                                   &setting));

  Profile* profile = Profile::FromBrowserContext(browser_context());
  if (incognito) {
    if (!profile->HasOffTheRecordProfile(Profile::OTRProfileID::PrimaryID())) {
      return RespondNow(NoArguments());
    }
    profile = profile->GetOffTheRecordProfile(
        Profile::OTRProfileID::PrimaryID(), false);
  }

  ContentSettingsPattern primary_pattern =
      ContentSettingsPattern::FromString(primary_pattern_string);
  ContentSettingsPattern secondary_pattern =
      secondary_pattern_string.empty()
          ? ContentSettingsPattern::Wildcard()
          : ContentSettingsPattern::FromString(secondary_pattern_string);

  // Clear any existing embargo status if the new setting isn't block.
  if (setting != CONTENT_SETTING_BLOCK) {
    GURL url(primary_pattern.ToString());
    if (url.is_valid()) {
      PermissionDecisionAutoBlockerFactory::GetForProfile(profile)
          ->RemoveEmbargoAndResetCounts(url, content_type);
    }
  }

  permissions::PermissionUmaUtil::ScopedRevocationReporter
      scoped_revocation_reporter(
          profile, primary_pattern, secondary_pattern, content_type,
          permissions::PermissionSourceUI::SITE_SETTINGS);

  VivaldiBrowserComponentWrapper::GetInstance()->SetContentSettingCustomScope(
      browser_context(), primary_pattern_string, secondary_pattern_string,
      content_type_string, content_setting_string);

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesIsDialogOpenFunction::Run() {
  using vivaldi::utilities::IsDialogOpen::Params;
  namespace Results = vivaldi::utilities::IsDialogOpen::Results;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  bool visible = false;

  switch (params->dialog_name) {
    case vivaldi::utilities::DialogName::kPassword:
      if (PasswordBubbleViewBase::manage_password_bubble()) {
        visible =
            PasswordBubbleViewBase::manage_password_bubble()->GetVisible();
      }
      break;

    default:
    case vivaldi::utilities::DialogName::kChromecast:
      break;
  }
  return RespondNow(ArgumentList(Results::Create(visible)));
}

ExtensionFunction::ResponseAction UtilitiesFocusDialogFunction::Run() {
  using vivaldi::utilities::FocusDialog::Params;
  namespace Results = vivaldi::utilities::FocusDialog::Results;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  bool focused = false;

  switch (params->dialog_name) {
    case vivaldi::utilities::DialogName::kPassword:
      if (PasswordBubbleViewBase::manage_password_bubble()) {
        if (PasswordBubbleViewBase::manage_password_bubble()->CanActivate()) {
          PasswordBubbleViewBase::manage_password_bubble()->ActivateBubble();
          focused = true;
        }
      }
      break;

    default:
    case vivaldi::utilities::DialogName::kChromecast:
      break;
  }
  return RespondNow(ArgumentList(Results::Create(focused)));
}

ExtensionFunction::ResponseAction UtilitiesStartChromecastFunction::Run() {
  using vivaldi::utilities::StartChromecast::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  if (media_router::MediaRouterEnabled(browser_context())) {
    BrowserWindowInterface* browser =
        ::vivaldi::FindBrowserByWindowId(params->window_id);
    if (!browser) {
      return RespondNow(Error("No Browser instance."));
    }
    content::WebContents* current_tab =
        browser->tab_strip_model()->GetActiveWebContents();
    media_router::MediaRouterDialogController* dialog_controller =
        media_router::MediaRouterDialogController::GetOrCreateForWebContents(
            current_tab);
    if (dialog_controller) {
      dialog_controller->ShowMediaRouterDialog(
          media_router::MediaRouterDialogActivationLocation::PAGE);
    }
  }
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesGetMediaAvailableStateFunction::Run() {
  namespace Results = vivaldi::utilities::GetMediaAvailableState::Results;
  bool is_available = true;
#if BUILDFLAG(IS_WIN)
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  if (!command_line.HasSwitch(switches::kAutoTestMode)) {
    if (const std::optional<OSVERSIONINFOEX> current_os_version =
            updater::GetOSVersion();
        current_os_version) {
      DWORD os_type = 0;
      ::GetProductInfo(current_os_version->dwMajorVersion,
                       current_os_version->dwMinorVersion, 0, 0, &os_type);

      // Only present on Vista+. All these 'N' versions of Windows come
      // without a media player or codecs.
      switch (os_type) {
        case PRODUCT_HOME_BASIC_N:
        case PRODUCT_BUSINESS_N:
        case PRODUCT_ENTERPRISE_N:
        case PRODUCT_ENTERPRISE_N_EVALUATION:
        case PRODUCT_ENTERPRISE_SUBSCRIPTION_N:
        case PRODUCT_ENTERPRISE_S_N:
        case PRODUCT_ENTERPRISE_S_N_EVALUATION:
        case PRODUCT_EDUCATION_N:
        case PRODUCT_PRO_FOR_EDUCATION_N:
        case PRODUCT_HOME_PREMIUM_N:
        case PRODUCT_ULTIMATE_N:
        case PRODUCT_PROFESSIONAL_N:
        case PRODUCT_PROFESSIONAL_S_N:
        case PRODUCT_PROFESSIONAL_STUDENT_N:
        case PRODUCT_STARTER_N:
        case PRODUCT_CORE_N:
          is_available = false;
          break;
      }
      if (!is_available) {
        // MFStartup triggers a delayload which crashes on startup if the
        // dll is not available, so ensure the dll is present first.
        HMODULE dll =
            ::LoadLibraryExW(L"mfplat.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
        if (dll) {
          // Only check N versions for media framework, otherwise just
          // assume all is fine and proceed.
          HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
          if (SUCCEEDED(hr)) {
            is_available = true;
            MFShutdown();
          }
          ::FreeLibrary(dll);
        }
      }
    }
  }
#endif
  return RespondNow(ArgumentList(Results::Create(is_available)));
}

UtilitiesGenerateQRCodeFunction::~UtilitiesGenerateQRCodeFunction() {}

UtilitiesGenerateQRCodeFunction::UtilitiesGenerateQRCodeFunction() {}

ExtensionFunction::ResponseAction UtilitiesGenerateQRCodeFunction::Run() {
  using vivaldi::utilities::GenerateQRCode::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  const PrefService* local_state = g_browser_process->local_state();
  if (local_state &&
      !local_state->GetBoolean(prefs::kQRCodeGeneratorEnabled)) {
    RespondOnUiThread("");
    return AlreadyResponded();
  }

  if (params->destination ==
      vivaldi::utilities::CaptureQRDestination::kPopup) {
    if (!params->tab_id) {
      return RespondNow(Error("tabId is required for the 'popup' destination"));
    }
    std::string error;
    content::WebContents* web_contents =
        ::vivaldi::ui_tools::GetWebContentsFromTabStrip(
            *params->tab_id, browser_context(), &error);
    if (!web_contents)
      return RespondNow(Error(error));
    qrcode_generator::QRCodeGeneratorBubbleController* bubble_controller =
        qrcode_generator::QRCodeGeneratorBubbleController::Get(web_contents);
    content::NavigationEntry* entry =
        web_contents->GetController().GetLastCommittedEntry();
    bubble_controller->ShowBubble(entry->GetURL());
    RespondOnUiThread("");
    return AlreadyResponded();
  }

  base::expected<SkBitmap, qr_code_generator::Error> qr_code;
  qr_code = qr_code_generator::GenerateBitmap(
      base::as_byte_span(params->data),
      qr_code_generator::ModuleStyle::kCircles,
      qr_code_generator::LocatorStyle::kRounded,
      qr_code_generator::CenterImage::kNoCenterImage,
      qr_code_generator::QuietZone::kIncluded);
  if (!qr_code.has_value()) {
    RespondOnUiThread("");
  } else {
    switch (params->destination) {
      case vivaldi::utilities::CaptureQRDestination::kClipboard: {
        ui::ScopedClipboardWriter scw(ui::ClipboardBuffer::kCopyPaste);
        scw.Reset();
        scw.WriteImage(qr_code.value());
        RespondOnUiThread("");
        break;
      }
      case vivaldi::utilities::CaptureQRDestination::kFile: {
        base::FilePath path = DownloadPrefs::GetDefaultDownloadDirectory();
        if (path.empty()) {
          RespondOnUiThread("");
          break;
        }
        Profile* profile = Profile::FromBrowserContext(browser_context());
        PrefService* service = profile->GetOriginalProfile()->GetPrefs();
        std::string save_file_pattern =
            service->GetString(vivaldiprefs::kWebpagesCaptureSaveFilePattern);
        base::ThreadPool::PostTaskAndReplyWithResult(
            FROM_HERE,
            {base::TaskPriority::USER_VISIBLE, base::MayBlock(),
             base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
            base::BindOnce(&::vivaldi::skia_utils::EncodeBitmapToFile,
                           std::move(path), std::move(qr_code.value()),
                           ::vivaldi::skia_utils::ImageFormat::kPNG, 90),
            base::BindOnce(
                &UtilitiesGenerateQRCodeFunction::RespondOnUiThreadForFile,
                this));
        break;
      }
      case vivaldi::utilities::CaptureQRDestination::kDataurl:
      default: {
        std::string dataurl = ::vivaldi::skia_utils::EncodeBitmapAsDataUrl(
            qr_code.value(), ::vivaldi::skia_utils::ImageFormat::kPNG, 90);
        RespondOnUiThread(dataurl);
        break;
      }
    }
  }
  return AlreadyResponded();
}

void UtilitiesGenerateQRCodeFunction::RespondOnUiThreadForFile(
    base::FilePath path) {
  namespace Results = vivaldi::utilities::GenerateQRCode::Results;

  if (path.empty()) {
    return Respond(Error("Failed to save QR code to file"));
  } else {
    Profile* profile = Profile::FromBrowserContext(browser_context());
    platform_util::ShowItemInFolder(profile, path);
    Respond(ArgumentList(Results::Create(path.AsUTF8Unsafe())));
  }
}

void UtilitiesGenerateQRCodeFunction::RespondOnUiThread(
    std::string image_data) {
  namespace Results = vivaldi::utilities::GenerateQRCode::Results;

  Respond(ArgumentList(Results::Create(image_data)));
}

ExtensionFunction::ResponseAction UtilitiesGetGAPIKeyFunction::Run() {
#ifdef VIVALDI_GOOGLE_TASKS_API_KEY
  namespace Results = vivaldi::utilities::GetGAPIKey::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_GOOGLE_TASKS_API_KEY)));
#else
  return RespondNow(Error("No G API key defined"));
#endif  // VIVALDI_GOOGLE_TASKS_API_KEY
}

ExtensionFunction::ResponseAction UtilitiesGetGOAuthClientIdFunction::Run() {
#ifdef VIVALDI_GOOGLE_OAUTH_API_CLIENT_ID
  namespace Results = vivaldi::utilities::GetGOAuthClientId::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_GOOGLE_OAUTH_API_CLIENT_ID)));
#else
  return RespondNow(Error("No G client id defined"));
#endif  // VIVALDI_GOOGLE_OAUTH_API_CLIENT_ID
}

ExtensionFunction::ResponseAction
UtilitiesGetGOAuthClientSecretFunction::Run() {
#ifdef VIVALDI_GOOGLE_OAUTH_API_CLIENT_SECRET
  namespace Results = vivaldi::utilities::GetGOAuthClientSecret::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_GOOGLE_OAUTH_API_CLIENT_SECRET)));
#else
  return RespondNow(Error("No G client secret defined"));
#endif  // VIVALDI_GOOGLE_OAUTH_API_CLIENT_SECRET
}

ExtensionFunction::ResponseAction UtilitiesGetMOAuthClientIdFunction::Run() {
#ifdef VIVALDI_MICROSOFT_OAUTH_API_CLIENT_ID
  namespace Results = vivaldi::utilities::GetMOAuthClientId::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_MICROSOFT_OAUTH_API_CLIENT_ID)));
#else
  return RespondNow(Error("No M client id defined"));
#endif  // VIVALDI_MICROSOFT_OAUTH_API_CLIENT_ID
}

ExtensionFunction::ResponseAction UtilitiesGetYOAuthClientIdFunction::Run() {
#ifdef VIVALDI_YAHOO_OAUTH_API_CLIENT_ID
  namespace Results = vivaldi::utilities::GetYOAuthClientId::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_YAHOO_OAUTH_API_CLIENT_ID)));
#else
  return RespondNow(Error("No Y client id defined"));
#endif  // VIVALDI_YAHOO_OAUTH_API_CLIENT_ID
}

ExtensionFunction::ResponseAction UtilitiesGetAOLOAuthClientIdFunction::Run() {
#ifdef VIVALDI_AOL_OAUTH_API_CLIENT_ID
  namespace Results = vivaldi::utilities::GetAOLOAuthClientId::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_AOL_OAUTH_API_CLIENT_ID)));
#else
  return RespondNow(Error("No AOL client id defined"));
#endif  // VIVALDI_AOL_OAUTH_API_CLIENT_ID
}

ExtensionFunction::ResponseAction
UtilitiesGetAOLOAuthClientSecretFunction::Run() {
#ifdef VIVALDI_AOL_OAUTH_API_CLIENT_SECRET
  namespace Results = vivaldi::utilities::GetAOLOAuthClientSecret::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_AOL_OAUTH_API_CLIENT_SECRET)));
#else
  return RespondNow(Error("No AOL client secret defined"));
#endif  // VIVALDI_AOL_OAUTH_API_CLIENT_SECRET
}

ExtensionFunction::ResponseAction
UtilitiesGetYOAuthClientSecretFunction::Run() {
#ifdef VIVALDI_YAHOO_OAUTH_API_CLIENT_SECRET
  namespace Results = vivaldi::utilities::GetYOAuthClientSecret::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_YAHOO_OAUTH_API_CLIENT_SECRET)));
#else
  return RespondNow(Error("No Y client secret defined"));
#endif  // VIVALDI_YAHOO_OAUTH_API_CLIENT_SECRET
}

ExtensionFunction::ResponseAction
UtilitiesGetVivaldiNetOAuthClientSecretFunction::Run() {
#ifdef VIVALDI_NET_OAUTH_CLIENT_SECRET
  namespace Results =
      vivaldi::utilities::GetVivaldiNetOAuthClientSecret::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_NET_OAUTH_CLIENT_SECRET)));
#else
  return RespondNow(Error("No Vivaldi.net client secret defined"));
#endif  // VIVALDI_NET_OAUTH_CLIENT_SECRET
}

ExtensionFunction::ResponseAction
UtilitiesGetVivaldiNetOAuthClientIdFunction::Run() {
#ifdef VIVALDI_NET_OAUTH_CLIENT_ID
  namespace Results = vivaldi::utilities::GetVivaldiNetOAuthClientId::Results;
  return RespondNow(ArgumentList(Results::Create(VIVALDI_NET_OAUTH_CLIENT_ID)));
#else
  return RespondNow(Error("No Vivaldi.net client id defined"));
#endif  // VIVALDI_NET_OAUTH_CLIENT_ID
}

ExtensionFunction::ResponseAction UtilitiesGetFOAuthClientIdFunction::Run() {
#ifdef VIVALDI_FASTMAIL_OAUTH_CLIENT_ID
  namespace Results = vivaldi::utilities::GetFOAuthClientId::Results;
  return RespondNow(
      ArgumentList(Results::Create(VIVALDI_FASTMAIL_OAUTH_CLIENT_ID)));
#else
  return RespondNow(Error("No Fastmail client id defined"));
#endif  // VIVALDI_FASTMAIL_OAUTH_CLIENT_ID
}

ExtensionFunction::ResponseAction
UtilitiesGetOSGeolocationStateFunction::Run() {
#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
  namespace Results = vivaldi::utilities::GetOSGeolocationState::Results;
  return RespondNow(
      ArgumentList(Results::Create(system_permission_settings::IsAllowed(
          ContentSettingsType::GEOLOCATION))));
#else
  return RespondNow(Error("System not supported"));
#endif
}

ExtensionFunction::ResponseAction
UtilitiesOpenOSGeolocationSettingsFunction::Run() {
#if BUILDFLAG(IS_MAC)
  base::mac::OpenSystemSettingsPane(
      base::mac::SystemSettingsPane::kPrivacySecurity_LocationServices,
      std::string());
  namespace Results = vivaldi::utilities::OpenOSGeolocationSettings::Results;
  return RespondNow(ArgumentList(Results::Create()));
#else
  return RespondNow(Error("System not supported"));
#endif
}

UtilitiesGetCommandLineValueFunction::~UtilitiesGetCommandLineValueFunction() {}

UtilitiesGetCommandLineValueFunction::UtilitiesGetCommandLineValueFunction() {}

ExtensionFunction::ResponseAction UtilitiesGetCommandLineValueFunction::Run() {
  namespace Results = vivaldi::utilities::GetCommandLineValue::Results;
  using vivaldi::utilities::GetCommandLineValue::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string result;
  const base::CommandLine& cmd_line = *base::CommandLine::ForCurrentProcess();
  result = cmd_line.GetSwitchValueASCII(params->value);

  return RespondNow(ArgumentList(Results::Create(result)));
}

UtilitiesOsCryptFunction::UtilitiesOsCryptFunction() {}
UtilitiesOsCryptFunction::~UtilitiesOsCryptFunction() {}

ExtensionFunction::ResponseAction UtilitiesOsCryptFunction::Run() {
  std::optional<vivaldi::utilities::OsCrypt::Params> params(
      vivaldi::utilities::OsCrypt::Params::Create(args()));

  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());
  std::string plain = params->plain;

  if (api->GetEncryptor()) {
    DoEncrypt(api, std::move(plain));
    return AlreadyResponded();
  }

  api->AddPendingRequest(base::BindOnce(&UtilitiesOsCryptFunction::DoEncrypt,
                                        this, api, std::move(plain)));
  return RespondLater();
}

void UtilitiesOsCryptFunction::DoEncrypt(VivaldiUtilitiesAPI* api,
                                         std::string plain) {
  namespace Results = vivaldi::utilities::OsCrypt::Results;
  std::string encrypted;
  if (!api->GetEncryptor()->EncryptString(plain, &encrypted)) {
    Respond(Error("Encryption failed"));
    return;
  }

  std::string encoded = base::Base64Encode(encrypted);
  Respond(ArgumentList(Results::Create(encoded)));
}

UtilitiesOsDecryptFunction::UtilitiesOsDecryptFunction() {}
UtilitiesOsDecryptFunction::~UtilitiesOsDecryptFunction() {}

ExtensionFunction::ResponseAction UtilitiesOsDecryptFunction::Run() {
  std::optional<vivaldi::utilities::OsDecrypt::Params> params(
      vivaldi::utilities::OsDecrypt::Params::Create(args()));

  EXTENSION_FUNCTION_VALIDATE(params);

  std::string encrypted;
  if (!base::Base64Decode(params->encrypted, &encrypted)) {
    return RespondNow(Error("Invalid base64 input"));
  }

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());
  std::string ciphertext = encrypted;

  if (api->GetEncryptor()) {
    DoDecrypt(api, std::move(ciphertext));
    return AlreadyResponded();
  }

  api->AddPendingRequest(base::BindOnce(&UtilitiesOsDecryptFunction::DoDecrypt,
                                        this, api, std::move(ciphertext)));
  return RespondLater();
}

void UtilitiesOsDecryptFunction::DoDecrypt(VivaldiUtilitiesAPI* api,
                                           std::string ciphertext) {
  namespace Results = vivaldi::utilities::OsCrypt::Results;
  std::string decrypted;
  if (!api->GetEncryptor()->DecryptString(ciphertext, &decrypted)) {
    Respond(Error("Decryption failed"));
    return;
  }

  Respond(ArgumentList(Results::Create(decrypted)));
}

UtilitiesTranslateTextFunction::UtilitiesTranslateTextFunction() {}
UtilitiesTranslateTextFunction::~UtilitiesTranslateTextFunction() {}

ExtensionFunction::ResponseAction UtilitiesTranslateTextFunction::Run() {
  using vivaldi::utilities::TranslateText::Params;

  std::optional<Params> params(Params::Create(args()));
  EXTENSION_FUNCTION_VALIDATE(params);

  request_ = std::make_unique<::vivaldi::VivaldiTranslateServerRequest>(
      Profile::FromBrowserContext(browser_context())->GetWeakPtr(),
      base::BindOnce(&UtilitiesTranslateTextFunction::OnTranslateFinished,
                     this));

  request_->StartRequest(params->source_text, params->source_language_code,
                         params->destination_language_code);

  return RespondLater();
}

namespace {
vivaldi::utilities::TranslateError ConvertTranslateErrorCodeToAPIErrorCode(
    ::vivaldi::TranslateError error) {
  switch (error) {
    case ::vivaldi::TranslateError::kNoError:
      return vivaldi::utilities::TranslateError::kNoError;
    case ::vivaldi::TranslateError::kNetwork:
      return vivaldi::utilities::TranslateError::kNetwork;
    case ::vivaldi::TranslateError::kUnknownLanguage:
      return vivaldi::utilities::TranslateError::kUnknownLanguage;
    case ::vivaldi::TranslateError::kUnsupportedLanguage:
      return vivaldi::utilities::TranslateError::kUnsupportedLanguage;
    case ::vivaldi::TranslateError::kTranslationError:
      return vivaldi::utilities::TranslateError::kError;
    case ::vivaldi::TranslateError::kTranslationTimeout:
      return vivaldi::utilities::TranslateError::kTimeout;
  }
}
}  // namespace

void UtilitiesTranslateTextFunction::OnTranslateFinished(
    ::vivaldi::TranslateError error,
    std::string detected_source_language,
    std::vector<std::string> sourceText,
    std::vector<std::string> translatedText) {
  namespace Results = vivaldi::utilities::TranslateText::Results;

  vivaldi::utilities::TranslateTextResponse result;

  result.detected_source_language = detected_source_language;
  result.source_text = std::move(sourceText);
  result.translated_text = std::move(translatedText);
  result.error = ConvertTranslateErrorCodeToAPIErrorCode(error);

  Respond(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction UtilitiesImportSSLCertificateFunction::Run() {
  using vivaldi::utilities::ImportSSLCertificate::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile = Profile::FromBrowserContext(browser_context());
  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  api->InitCertSource(window->web_contents(), profile, params->cert_store);
  api->CertSource()->ImportCertificate(
      window->web_contents()->GetWeakPtr(),
      base::BindOnce(&UtilitiesImportSSLCertificateFunction::CertImported,
                     this));

  return RespondLater();
}

void UtilitiesImportSSLCertificateFunction::CertImported(
    certificate_manager::mojom::ActionResultPtr action_result) {
  namespace Results = vivaldi::utilities::ImportSSLCertificate::Results;

  if (action_result.get() && action_result.get()->is_error()) {
    Respond(Error(action_result.get()->get_error()));
    return;
  }

  if (!action_result.get()) {
    Respond(Error("User did not complete import"));
    return;
  }

  Respond(ArgumentList(Results::Create("")));
}

ExtensionFunction::ResponseAction UtilitiesGetSSLCertificatesFunction::Run() {
  using vivaldi::utilities::GetSSLCertificates::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile = Profile::FromBrowserContext(browser_context());
  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  api->InitCertSource(window->web_contents(), profile, params->cert_store);
  api->CertSource()->GetCertificateInfos(base::BindOnce(
      &UtilitiesGetSSLCertificatesFunction::CertsReceived, this));

  return RespondLater();
}

void UtilitiesGetSSLCertificatesFunction::CertsReceived(
    std::vector<certificate_manager::mojom::SummaryCertInfoPtr> cert_infos) {
  namespace Results = vivaldi::utilities::GetSSLCertificates::Results;
  std::vector<std::string> certs;
  for (auto const& cert_info : cert_infos) {
    certs.push_back(cert_info->display_name);
  }
  Respond(ArgumentList(Results::Create(certs)));
}

ExtensionFunction::ResponseAction
UtilitiesExportSSLCertificatesFunction::Run() {
  using vivaldi::utilities::ExportSSLCertificates::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile = Profile::FromBrowserContext(browser_context());
  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  VivaldiUtilitiesAPI* api =
      VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());

  api->InitCertSource(window->web_contents(), profile, params->cert_store);
  api->CertSource()->ExportCertificates(window->web_contents()->GetWeakPtr());

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesShowManageSSLCertificatesFunction::Run() {
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
  using vivaldi::utilities::ShowManageSSLCertificates::Params;
  namespace Results = vivaldi::utilities::ShowManageSSLCertificates::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }
  settings_utils::ShowManageSSLCertificates(window->web_contents());

  return RespondNow(ArgumentList(Results::Create()));
#else
  return RespondNow(Error("API not available on this platform"));
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
}

ExtensionFunction::ResponseAction UtilitiesSetProtocolHandlingFunction::Run() {
  std::optional<vivaldi::utilities::SetProtocolHandling::Params> params(
      vivaldi::utilities::SetProtocolHandling::Params::Create(args()));
  EXTENSION_FUNCTION_VALIDATE(params);

  bool enabled = params->enabled;
  Profile* profile = Profile::FromBrowserContext(browser_context());

  custom_handlers::ProtocolHandlerRegistry* registry =
      ProtocolHandlerRegistryFactory::GetForBrowserContext(profile);

  if (enabled) {
    registry->Enable();
  } else {
    registry->Disable();
  }
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesBrowserWindowReadyFunction::Run() {
  namespace Results = vivaldi::utilities::BrowserWindowReady::Results;
  std::optional<vivaldi::utilities::BrowserWindowReady::Params> params(
      vivaldi::utilities::BrowserWindowReady::Params::Create(args()));
  EXTENSION_FUNCTION_VALIDATE(params);
  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (window) {
    window->OnUIReady();
    return RespondNow(ArgumentList(Results::Create(true)));
  } else {
    return RespondNow(ArgumentList(Results::Create(false)));
  }
}

bool UtilitiesReadImageFunction::ReadFileAndMimeType(base::FilePath file_path,
                                                     std::vector<uint8_t>* data,
                                                     std::string* mimeType) {
  if (!base::PathExists(file_path) || !data || !mimeType) {
    return false;
  }
  if (const auto bytes = base::ReadFileToBytes(file_path)) {
    *data = *bytes;
  }
  net::GetMimeTypeFromFile(file_path, mimeType);
  return !(data->empty() || mimeType->empty());
}

void UtilitiesReadImageFunction::SendResult(
    std::unique_ptr<std::vector<uint8_t>> data,
    std::unique_ptr<std::string> mimeType,
    bool result) {
  namespace Results = vivaldi::utilities::ReadImage::Results;
  if (!result || !data || !mimeType) {
    Respond(Error("Could not get the data."));
  } else {
    std::vector<int> transData;
    std::transform(data->begin(), data->end(), std::back_inserter(transData),
                   [](const uint8_t& it) { return static_cast<int>(it); });

    vivaldi::utilities::ReadImageData resp;
    resp.data = transData;
    resp.type = *mimeType;
    Respond(ArgumentList(Results::Create(resp)));
  }
}

ExtensionFunction::ResponseAction UtilitiesReadImageFunction::Run() {
  std::optional<vivaldi::utilities::ReadImage::Params> params(
      vivaldi::utilities::ReadImage::Params::Create(args()));
  EXTENSION_FUNCTION_VALIDATE(params);

  GURL gurl(params->url);

  if (gurl.is_empty() || !gurl.is_valid()) {
    return RespondNow(Error("Empty or invalid url."));
  }
  base::FilePath filePath;
  if (!net::FileURLToFilePath(gurl, &filePath)) {
    return RespondNow(
        Error("URL does not refer to a valid file path - " + gurl.spec()));
  }

  auto fileBytes = std::make_unique<std::vector<uint8_t>>();
  // |fileBytes_ptr| is expected to be valid as long as |fileBytes| is valid,
  // which should be at least until SendResult is called. So, it should be
  // safe to use during ReadFileAndMimeType - the explicit variable is required
  // to work on Windows
  std::vector<uint8_t>* fileBytes_ptr = fileBytes.get();

  auto mimeType = std::make_unique<std::string>();
  // |mimeType_ptr| is expected to be valid as long as |mimeType| is valid,
  // which should be at least until SendResult is called. So, it should be
  // safe to use during ReadFileAndMimeType - the explicit variable is required
  // to work on Windows
  std::string* mimeType_ptr = mimeType.get();

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::TaskPriority::USER_VISIBLE, base::MayBlock(),
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&UtilitiesReadImageFunction::ReadFileAndMimeType, this,
                     filePath, fileBytes_ptr, mimeType_ptr),
      base::BindOnce(&UtilitiesReadImageFunction::SendResult, this,
                     std::move(fileBytes), std::move(mimeType)));
  return RespondLater();
}

ExtensionFunction::ResponseAction UtilitiesIsRTLFunction::Run() {
  return RespondNow(Error("Unexpected call to the browser process"));
}

ExtensionFunction::ResponseAction UtilitiesEmulateUserInputFunction::Run() {
  using vivaldi::utilities::EmulateUserInput::Params;
  namespace Results = vivaldi::utilities::EmulateUserInput::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserWindow* window =
      VivaldiBrowserComponentWrapper::GetInstance()->VivaldiBrowserWindowFromId(
          params->window_id);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  window->web_contents()->GetPrimaryMainFrame()->NotifyUserActivation(
      blink::mojom::UserActivationNotificationType::kInteraction);
  return RespondNow(ArgumentList(Results::Create(true)));
}

void UtilitiesIsVivaldiPinnedToLaunchBarFunction::SendResult(
    std::optional<bool> isPinned) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  namespace Results = vivaldi::utilities::IsVivaldiPinnedToLaunchBar::Results;
  if (isPinned.has_value())
    Respond(ArgumentList(Results::Create(isPinned.value())));
  else
    Respond(Error("Vivaldi cannot be pinned in the current environment."));
}

ExtensionFunction::ResponseAction
UtilitiesIsVivaldiPinnedToLaunchBarFunction::Run() {
  // This will be bound to this thread, UI.
  auto current_thread_callback = base::BindPostTaskToCurrentDefault(
      base::BindOnce(&UtilitiesIsVivaldiPinnedToLaunchBarFunction::SendResult,
                     base::RetainedRef(this)));

  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(
          &UtilitiesIsVivaldiPinnedToLaunchBarFunction::CheckIsPinned,
          base::RetainedRef(this), std::move(current_thread_callback)));

  return RespondLater();
}

void UtilitiesPinVivaldiToLaunchBarFunction::SendResult(bool success) {
  CHECK_CURRENTLY_ON(content::BrowserThread::UI);
  namespace Results = vivaldi::utilities::PinVivaldiToLaunchBar::Results;
  Respond(ArgumentList(Results::Create(success)));
}

ExtensionFunction::ResponseAction
UtilitiesPinVivaldiToLaunchBarFunction::Run() {
  // This will be bound to this thread, UI.
  auto current_thread_callback = base::BindPostTaskToCurrentDefault(
      base::BindOnce(&UtilitiesPinVivaldiToLaunchBarFunction::SendResult,
                     base::RetainedRef(this)));

  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&UtilitiesPinVivaldiToLaunchBarFunction::PinToLaunchBar,
                     base::RetainedRef(this),
                     std::move(current_thread_callback)));

  return RespondLater();
}

ExtensionFunction::ResponseAction UtilitiesDownloadsDragFunction::Run() {
  using vivaldi::utilities::DownloadsDrag::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (!browser) {
    return RespondNow(Error("No Browser instance."));
  }
  Profile* profile = Profile::FromBrowserContext(browser_context());
  DCHECK(profile);

  content::DownloadManager* manager =
      profile->GetOriginalProfile()->GetDownloadManager();

  const display::Screen* const screen = display::Screen::Get();
  DCHECK(screen);

  std::vector<extensions::DraggableDownloadItem> items;
  for (const auto& id : params->download_ids) {
    download::DownloadItem* download_item = manager->GetDownload(id);
    if (!download_item ||
        download_item->GetState() != download::DownloadItem::COMPLETE) {
      continue;
    }

    // Use scale for primary display as it's more likely that the icon is cached
    gfx::Image* icon =
        g_browser_process->icon_manager()->LookupIconFromFilepath(
            download_item->GetTargetFilePath(), IconLoader::NORMAL,
            screen->GetPrimaryDisplay().device_scale_factor());
    items.push_back({download_item, icon});
  }

  content::WebContents* web_contents =
      browser->tab_strip_model()->GetActiveWebContents();
  if (!web_contents) {
    return RespondNow(Error("No active web contents."));
  }

  gfx::NativeView view = web_contents->GetNativeView();
  {
    // Enable nested tasks during DnD, while |DragDownload()| blocks.
    base::CurrentThread::ScopedAllowApplicationTasksInNativeNestedLoop allow;
    DragDownloadItems(items, view);
  }

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesHasCommandLineSwitchFunction::Run() {
  namespace Results = vivaldi::utilities::HasCommandLineSwitch::Results;
  using vivaldi::utilities::GetCommandLineValue::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  const base::CommandLine& cmd_line = *base::CommandLine::ForCurrentProcess();

  return RespondNow(
      ArgumentList(Results::Create(cmd_line.HasSwitch(params->value))));
}

ExtensionFunction::ResponseAction
UtilitiesAcknowledgeCrashedSessionFunction::Run() {
  using vivaldi::utilities::AcknowledgeCrashedSession::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  BrowserWindowInterface* browser =
      ::vivaldi::FindBrowserByWindowId(params->window_id);
  if (!browser) {
    return RespondNow(Error("No Browser instance."));
  }
  Profile* profile = Profile::FromBrowserContext(browser_context());
  DCHECK(profile);

  extensions::ExtensionService* extension_service =
      extensions::ExtensionSystem::Get(profile)->extension_service();
  DCHECK(extension_service);

  if (params->restore_session && !params->reenable_extensions) {
    // Disable all temporary blocked extensions, and unblock them (blocked
    // extensions are not visible to the user).
    extension_service->DisableUserExtensionsExcept(std::vector<std::string>());
  }

  extensions::ExtensionRegistrar::Get(profile)->UnblockAllExtensions();

  {
    // When user doesn't want to restore we still need to take crash lock to ACK
    // the crash.
    std::unique_ptr<ExitTypeService::CrashedLock> crashed_lock_;
    if (ExitTypeService* exit_type_service =
            ExitTypeService::GetInstanceForProfile(profile)) {
      crashed_lock_ = exit_type_service->CreateCrashedLock();
    }

    std::unique_ptr<ExitTypeService::CrashedLock> lock =
        std::move(crashed_lock_);
    VivaldiUtilitiesAPI* api =
        VivaldiUtilitiesAPI::GetFactoryInstance()->Get(browser_context());
    if (params->restore_session) {
      api->OnSessionRecoveryStart();
      // OnSessionRecoveryDone is going to be called here.
      SessionRestore::RestoreSessionAfterCrash(browser);
    } else {
      // We need to call OnSessionRecoveryDone, because the restore is not
      // going to happen.
      api->OnSessionRecoveryDone(profile, 0);
    }
  }

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesSilentlyInstallExtensionFunction::Run() {
  using vivaldi::utilities::SilentlyInstallExtension::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  // If the profile is off the record the extension install will crash the
  // browser.
  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  ::vivaldi::SilentWebstoreInstaller::Install(
      params->id, profile,
      base::BindOnce(
          &UtilitiesSilentlyInstallExtensionFunction::OnExtensionInstalled,
          this));

  return RespondLater();
}

void UtilitiesSilentlyInstallExtensionFunction::OnExtensionInstalled(
    bool success,
    const std::string& error,
    webstore_install::Result result) {
  namespace Results = vivaldi::utilities::SilentlyInstallExtension::Results;
  using vivaldi::utilities::ExtensionInstallResult;

  ExtensionInstallResult install_result;

  install_result.success = success;
  install_result.error = error;

  Respond(ArgumentList(Results::Create(install_result)));
}

ExtensionFunction::ResponseAction UtilitiesAllowVPNIncognitoFunction::Run() {
  Profile* profile = Profile::FromBrowserContext(browser_context());
  extensions::util::SetIsIncognitoEnabled("jplgfhpmjnbigmhklmmbgecoobifkmpa",
                                          profile, true);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesRequestVivaldiSyncStatusFunction::Run() {
  namespace Results = vivaldi::utilities::RequestVivaldiSyncStatus::Results;
  vivaldi_status::VivaldiStatus* service =
      vivaldi_status::VivaldiStatusFactory::GetForBrowserContext(
          browser_context());
  if (!service) {
    return RespondNow(Error("Service not available."));
  }
  vivaldi_status::VivaldiStatus::Mode mode;
  if (service->GetSyncMode(&mode)) {
    vivaldi::utilities::VivaldiStatus status;
    switch (mode) {
      case vivaldi_status::VivaldiStatus::kOperational:
        status = vivaldi::utilities::VivaldiStatus::kOperational;
        break;
      case vivaldi_status::VivaldiStatus::kMaintenance:
        status = vivaldi::utilities::VivaldiStatus::kMaintenance;
        break;
      case vivaldi_status::VivaldiStatus::kMinorOutage:
        status = vivaldi::utilities::VivaldiStatus::kMinoroutage;
        break;
      case vivaldi_status::VivaldiStatus::kMajorOutage:
        status = vivaldi::utilities::VivaldiStatus::kMajoroutage;
        break;
      case vivaldi_status::VivaldiStatus::kUnknown:
      default:
        status = vivaldi::utilities::VivaldiStatus::kNone;
    }
    if (status != vivaldi::utilities::VivaldiStatus::kNone) {
      return RespondNow(ArgumentList(Results::Create(status)));
    }
  }
  // Data has either not been fetched from server or is too old. Ask service to
  // fetch/refetch from server. UI will be informed by an event when it has
  // completed.
  service->Refresh(vivaldi_status::VivaldiStatus::kSync);

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesOpenPrivacyReportDialogFunction::Run() {
  ::vivaldi::PrivacyReportDialog* dialog =
      new ::vivaldi::PrivacyReportDialog(browser_context());
  dialog->Show();

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesUpdatePrimarySelectionFunction::Run() {
  using vivaldi::utilities::UpdatePrimarySelection::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  if (ui::Clipboard::IsSupportedClipboardBuffer(
          ui::ClipboardBuffer::kSelection)) {
    ui::ScopedClipboardWriter scw(ui::ClipboardBuffer::kSelection);
    std::u16string tmp = base::UTF8ToUTF16(params->text);
    scw.WriteText(std::u16string_view(tmp));
  }
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
UtilitiesShowAdditionalStartupPagesFunction::Run() {
  namespace Results = vivaldi::utilities::ShowAdditionalStartupPages::Results;
  std::vector<std::string> results;

  Profile* profile = Profile::FromBrowserContext(browser_context());
  PrefService* prefs = profile->GetPrefs();

  // Deprecation page
  std::optional<std::string> maybe_deprecation_page;
#if BUILDFLAG(IS_MAC)
  // Less than Big Sur, (e.g. Catalina and older)
  if (base::mac::MacOSVersion() < 11'00'00) {
    maybe_deprecation_page = "https://vivaldi.com/os-support-notice-10.15/";
  } else if (base::mac::MacOSVersion() < 12'00'00) {
    // Less than Monterey (e.g. Big Sur)
    maybe_deprecation_page = "https://vivaldi.com/os-support-notice-macos-11/";
  } else if (base::mac::MacOSVersion() < 13'00'00) {
    // Less than Ventura (e.g. Monterey)
    maybe_deprecation_page = "https://vivaldi.com/os-support-notice-macos-12/";
  }
#endif

#if BUILDFLAG(IS_LINUX) && defined(ARCH_CPU_ARM_FAMILY) && \
    defined(ARCH_CPU_32_BITS)
  maybe_deprecation_page = "https://vivaldi.com/os-support-notice-linux-arm32/";
#endif

  if (!(profile->IsIncognitoProfile() || profile->IsGuestSession())) {
    const auto seen_os_deprecation_page =
        prefs->GetBoolean(vivaldiprefs::kStartupSeenOsDeprecationPage);
    if (maybe_deprecation_page && !seen_os_deprecation_page) {
      // The OS is deprecated, set kStartupSeenOsDeprecationPage to true and
      // return to JS to show.
      prefs->SetBoolean(vivaldiprefs::kStartupSeenOsDeprecationPage, true);
      results.push_back(*maybe_deprecation_page);
    } else if (!maybe_deprecation_page && seen_os_deprecation_page) {
      // The OS is not deprecated anymore (it's possible if user updated).
      prefs->SetBoolean(vivaldiprefs::kStartupSeenOsDeprecationPage, false);
    }
  }

  return RespondNow(ArgumentList(Results::Create(std::move(results))));
}

ExtensionFunction::ResponseAction UtilitiesCopyToClipboardFunction::Run() {
  using vivaldi::utilities::CopyToClipboard::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  ui::ScopedClipboardWriter clipboard_writter(ui::ClipboardBuffer::kCopyPaste);

  if (params->options.confidential) {
    clipboard_writter.MarkAsConfidential();
  }
  std::u16string tmp = base::UTF8ToUTF16(params->text);
  clipboard_writter.WriteText(std::u16string_view(tmp));

  return RespondNow(NoArguments());
}

std::string UtilitiesDetectNewCrashesFunction::CheckForNewCrashes() {
  std::vector<crash_reporter::Report> reports;
  crash_reporter::GetReports(&reports);
  if (reports.empty()) {
    return "";
  }

  // Reports are sorted by capture_time
  const std::string last_seen_crash_uuid = reports.front().local_id;
  return last_seen_crash_uuid;
}

void UtilitiesDetectNewCrashesFunction::SendResult(
    const std::string& last_seen_crash_uuid) {
  namespace Results = vivaldi::utilities::DetectNewCrashes::Results;
  Profile* profile = Profile::FromBrowserContext(browser_context());
  if (!profile) {
    Respond(NoArguments());
    return;
  }

  PrefService* prefs = profile->GetOriginalProfile()->GetPrefs();
  if (!prefs) {
    Respond(NoArguments());
    return;
  }

  PrefService* local_state_prefs = g_browser_process->local_state();
  if (!local_state_prefs) {
    Respond(NoArguments());
    return;
  }

  const std::string& last_crash_report_seen_from_prefs =
      local_state_prefs->GetString(
          vivaldiprefs::kVivaldiCrashReportLastUuidSeen);

  if (last_crash_report_seen_from_prefs.empty()) {
    if (last_seen_crash_uuid.empty()) {
      // Never seen a crash before and never crashed.
    } else {
      // Crashed for the first time, save it to prefs and return early.
      local_state_prefs->SetString(
          vivaldiprefs::kVivaldiCrashReportLastUuidSeen, last_seen_crash_uuid);
    }
    Respond(NoArguments());
    return;
  }

  // Last seen crash UUID is different than stored in prefs.
  const bool has_new_crash_report =
      last_crash_report_seen_from_prefs != last_seen_crash_uuid;

  if (has_new_crash_report) {
    local_state_prefs->SetString(vivaldiprefs::kVivaldiCrashReportLastUuidSeen,
                                 last_seen_crash_uuid);
    const std::string exit_type = prefs->GetString(prefs::kSessionExitType);
    if (exit_type == "CrashedOnlyOnce" || exit_type == "Crashed") {
      // Browser crashed if last exit type is "CrashedOnlyOnce" or "Crashed".
      Respond(ArgumentList(
          Results::Create(vivaldi::utilities::CrashType::kBrowser)));
      return;
    } else {
      // Otherwise it's probably other crash.
      Respond(
          ArgumentList(Results::Create(vivaldi::utilities::CrashType::kOther)));
      return;
    }
  }
  // Otherwise no new crash.
  Respond(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesDetectNewCrashesFunction::Run() {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::TaskPriority::USER_VISIBLE, base::MayBlock(),
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&UtilitiesDetectNewCrashesFunction::CheckForNewCrashes,
                     this),
      base::BindOnce(&UtilitiesDetectNewCrashesFunction::SendResult, this));

  return RespondLater();
}

UtilitiesAcceptMixedDownloadFunction::UtilitiesAcceptMixedDownloadFunction() {}

UtilitiesAcceptMixedDownloadFunction::~UtilitiesAcceptMixedDownloadFunction() {}

ExtensionFunction::ResponseAction UtilitiesAcceptMixedDownloadFunction::Run() {
  std::optional<vivaldi::utilities::AcceptMixedDownload::Params> params(
      vivaldi::utilities::AcceptMixedDownload::Params::Create(args()));
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile = Profile::FromBrowserContext(browser_context());
  content::DownloadManager* incognito_manager = nullptr;
  content::DownloadManager* manager =
      profile->GetOriginalProfile()->GetDownloadManager();
  if (profile->HasPrimaryOTRProfile() && (profile->IsOffTheRecord())) {
    incognito_manager = profile->GetPrimaryOTRProfile(/*create_if_needed=*/true)
                            ->GetDownloadManager();
  }

  download::DownloadItem* download_item =
      manager->GetDownload(params->download_id);
  if (!download_item && incognito_manager) {
    download_item = incognito_manager->GetDownload(params->download_id);
  }

  if (!download_item) {
    std::string error = download_extension_errors::kInvalidId;
    return RespondNow(Error(std::move(error)));
  }

  if (download_item->IsInsecure()) {
    download_item->ValidateInsecureDownload();
  }
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction UtilitiesStripUrlTrackingFunction::Run() {
  namespace Results = vivaldi::utilities::StripUrlTracking::Results;

  using vivaldi::utilities::StripUrlTracking::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  const GURL original_url(params->url);
  if (!original_url.is_valid()) {
    return RespondNow(Error("Invalid URL"));
  }

  // Apply debounce, query filter, and url sanitizer pipeline.
#if BUILDFLAG(IS_IOS)
  // CleanURL is not available on iOS (depends on keyed_service/content
  // which requires use_blink).
  GURL cleaned = original_url;
#else
  Profile* profile = Profile::FromBrowserContext(browser_context());
  GURL cleaned = CleanURL(profile, original_url);
#endif  // BUILDFLAG(IS_IOS)

  return RespondNow(ArgumentList(Results::Create(cleaned.spec())));
}

}  // namespace extensions
