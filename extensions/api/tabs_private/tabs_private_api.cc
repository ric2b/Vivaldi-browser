// Copyright (c) 2016-2021 Vivaldi Technologies AS. All rights reserved

#include "extensions/api/tabs_private/tabs_private_api.h"

#include <math.h>
#include <memory>
#include <utility>
#include <vector>

#include "app/vivaldi_apptools.h"
#include "app/vivaldi_constants.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_string_value_serializer.h"
#include "base/json/json_writer.h"
#include "base/json/string_escape.h"
#include "base/numerics/clamped_math.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/vivaldi_switches.h"
#include "browser/menus/vivaldi_device_menu_controller.h"
#include "browser/related_tab_strip_helper.h"
#include "browser/startup_vivaldi_browser.h"
#include "browser/tab_probe.h"
#include "browser/tab_strip_sanitizer.h"
#include "browser/translate/vivaldi_translate_client.h"
#include "browser/vivaldi_browser_finder.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/extensions/api/tabs/tabs_constants.h"
#include "chrome/browser/extensions/browser_extension_window_controller.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/performance_manager/public/user_tuning/user_performance_tuning_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_external.h"
#include "chrome/browser/resource_coordinator/tab_manager.h"
#include "chrome/browser/resource_coordinator/utils.h"
#include "chrome/browser/sync/device_info_sync_service_factory.h"
#include "chrome/browser/sync/send_tab_to_self_sync_service_factory.h"
#include "chrome/browser/ui/performance_controls/tab_resource_usage_tab_helper.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/tabs/tab_utils.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/capture/capture_page.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/embedder_support/user_agent_utils.h"
#include "components/ext_data/tab_ext_data.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/permissions/permission_util.h"
#include "components/prefs/pref_service.h"
#include "components/send_tab_to_self/send_tab_to_self_sync_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tabs/public/tab_alert.h"
#include "components/translate/core/browser/translate_ui_delegate.h"
#include "components/user_agent/vivaldi_user_agent.h"
#include "components/version_info/version_info.h"
#include "components/zoom/zoom_controller.h"
#include "content/browser/renderer_host/render_view_host_delegate_view.h"  // nogncheck
#include "content/browser/web_contents/web_contents_impl.h"  // nogncheck
#include "content/public/browser/child_process_security_policy.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/picture_in_picture_window_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/video_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/url_constants.h"
#include "extensions/api/extension_action_utils/extension_action_utils_api.h"
#include "extensions/api/site_permissions/site_permissions_api.h"
#include "extensions/api/tabs_private/tabs_motion_helper.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/helper/ext_data_helper.h"
#include "extensions/schema/tabs_private.h"
#include "extensions/schema/vivaldi_utilities.h"
#include "extensions/schema/window_private.h"
#include "extensions/tools/vivaldi_tools.h"
#include "extensions/vivaldi_associated_tabs.h"
#include "extensions/vivaldi_browser_component_wrapper.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "prefs/vivaldi_gen_pref_enums.h"
#include "prefs/vivaldi_gen_prefs.h"
#include "prefs/vivaldi_tab_zoom_pref.h"
#include "services/device/public/cpp/geolocation/geoposition.h"
#include "services/device/public/mojom/geolocation_context.mojom.h"
#include "services/device/public/mojom/geoposition.mojom.h"
#include "third_party/cld_3/src/src/nnet_language_identifier.h"
#include "ui/base/dragdrop/os_exchange_data.h"
#include "ui/content/vivaldi_event_hooks.h"
#include "ui/content/vivaldi_tab_check.h"
#include "ui/display/screen.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/views/drag_utils.h"
#include "ui/vivaldi_browser_window.h"
#include "ui/vivaldi_ui_utils.h"
#include "url/origin.h"

using content::WebContents;

#include "browser/related_tab_strip_helper.h"
#include "browser/tab_probe.h"
#include "extensions/ext_data/stack_group_mapping.h"

#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"

namespace vivaldi {
bool ToLocalParams(
    const extensions::vivaldi::tabs_private::Move::Params& params,
    ::vivaldi::TabsMotionHelper::LocalParams* local,
    std::string *error) {
  using extensions::vivaldi::tabs_private::SpecialWorkspace;
  CHECK(local);
  CHECK(error);
  const auto& move_properties = params.move_properties;
  if (move_properties.target.as_string) {
    local->target = *move_properties.target.as_string;
  } else if (move_properties.target.as_integer) {
    local->target = *move_properties.target.as_integer;
  } else {
    *error = "unknown target";
    return false;
  }

  if (move_properties.tab_ids) {
    if (move_properties.tab_ids->as_integers) {
      local->tab_ids = *move_properties.tab_ids->as_integers;
    } else {
      local->tab_ids.push_back(*move_properties.tab_ids->as_integer);
    }
  }

  if (move_properties.ext_ids) {
    if (move_properties.ext_ids->as_strings) {
      local->tab_ext_ids = *move_properties.ext_ids->as_strings;
    } else {
      local->tab_ext_ids.push_back(*move_properties.ext_ids->as_string);
    }
  }

  if (move_properties.tweaks) {
    local->tweaks = *move_properties.tweaks;
  }

  local->debug = move_properties.debug;
  if (move_properties.workspace_id) {
    if (move_properties.workspace_id->as_number) {
      local->workspace_id = move_properties.workspace_id->as_number;
    } else if (move_properties.workspace_id->as_special_workspace ==
               SpecialWorkspace::kWindow) {
      local->workspace_id = 0;
    }
  }
  local->window_id = move_properties.window_id;
  return true;
}
}  // namespace vivaldi

namespace extensions {

namespace {

// Default argument for VivaldiMoveTabToWindow
static constexpr bool kAllowOtherWindowTypes = true;

void Unstack(::vivaldi::TabExtData* ext_data) {
  ext_data->Ungroup();
}

}  // namespace

const int& VivaldiPrivateTabObserver::kUserDataKey =
    VivaldiTabCheck::kVivaldiTabObserverContextKey;

namespace tabs_private = vivaldi::tabs_private;
namespace related_tabs = ::vivaldi::related_tabs;
namespace tab_probe = ::vivaldi::tab_probe;
using ::extensions::vivaldi::tabs_private::TabMotionTweaks;
using ::vivaldi::TabExtData;
using ::vivaldi::TabExtKey;

namespace {

class JSDialogObserver : public javascript_dialogs::AppModalDialogObserver {
 public:
  JSDialogObserver() = default;

  // This is never called
  ~JSDialogObserver() override = default;

  static void Init() {
    // There could be at max one AppModalDialogObserver, so use a static
    // singleton for the implementation.
    static base::NoDestructor<JSDialogObserver> instance;
  }

  // javascript_dialogs::AppModalDialogObserver implementation
  void Notify(javascript_dialogs::AppModalDialogController* dialog) override {
    if (!dialog->is_before_unload_dialog())
      return;

    // We notify the UI which tab opened a beforeunload dialog so
    // it can make the tab active.
    int id = sessions::SessionTabHelper::IdForTab(dialog->web_contents()).id();
    BrowserWindowInterface* browser =
        VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserWithTab(
            dialog->web_contents());
    int window_id = 0;
    if (browser) {
      window_id = browser->GetSessionID().id();
    }
    ::vivaldi::BroadcastEvent(
        vivaldi::window_private::OnBeforeUnloadDialogOpened::kEventName,
        vivaldi::window_private::OnBeforeUnloadDialogOpened::Create(window_id,
                                                                    id),
        dialog->web_contents()->GetBrowserContext());
  }
};

static const std::vector<tabs_private::TabAlertState> ConvertTabAlertState(
    const std::vector<tabs::TabAlert>& states) {
  std::vector<tabs_private::TabAlertState> types;

  for (auto status : states) {
    switch (status) {
      case tabs::TabAlert::kMediaRecording:
        types.push_back(tabs_private::TabAlertState::kRecording);
        break;
      case tabs::TabAlert::kTabCapturing:
        types.push_back(tabs_private::TabAlertState::kCapturing);
        break;
      case tabs::TabAlert::kAudioPlaying:
        types.push_back(tabs_private::TabAlertState::kPlaying);
        break;
      case tabs::TabAlert::kAudioMuting:
        types.push_back(tabs_private::TabAlertState::kMuting);
        break;
      case tabs::TabAlert::kBluetoothConnected:
        types.push_back(tabs_private::TabAlertState::kBluetooth);
        break;
      case tabs::TabAlert::kUsbConnected:
        types.push_back(tabs_private::TabAlertState::kUsb);
        break;
      case tabs::TabAlert::kPipPlaying:
        types.push_back(tabs_private::TabAlertState::kPip);
        break;
      case tabs::TabAlert::kDesktopCapturing:
        types.push_back(tabs_private::TabAlertState::kDesktopCapturing);
        break;
      case tabs::TabAlert::kVrPresentingInHeadset:
        types.push_back(tabs_private::TabAlertState::kVrPresentingInHeadset);
        break;
      case tabs::TabAlert::kSerialConnected:
        types.push_back(tabs_private::TabAlertState::kSerialConnected);
        break;
      case tabs::TabAlert::kBluetoothScanActive:
        types.push_back(tabs_private::TabAlertState::kBluetoothScan);
        break;
      case tabs::TabAlert::kHidConnected:
        types.push_back(tabs_private::TabAlertState::kHidConnected);
        break;
      case tabs::TabAlert::kAudioRecording:
        types.push_back(tabs_private::TabAlertState::kAudioRecording);
        break;
      case tabs::TabAlert::kVideoRecording:
        types.push_back(tabs_private::TabAlertState::kVideoRecording);
        break;
#if BUILDFLAG(GOOGLE_CHROME_BRANDING)
      case tabs::TabAlert::kGlicAccessing:
        types.push_back(tabs_private::TabAlertState::kCapturing);
        break;
      case tabs::TabAlert::kGlicSharing:
        types.push_back(tabs_private::TabAlertState::kCapturing);
        break;
      case tabs::TabAlert::kActorAccessing:
        types.push_back(tabs_private::TabAlertState::kCapturing);
        break;
      case tabs::TabAlert::kActorWaitingOnUser:
        types.push_back(tabs_private::TabAlertState::kCapturing);
        break;
#endif
      case tabs::TabAlert::kNone:
        types.push_back(tabs_private::TabAlertState::kNone);
        break;

    }
  }

  return types;
}

}  // namespace

class TabMutingHandler : public VivaldiBrowserComponentWrapper::
                             ContentSettingChangedBridge::Observer {
  using TabsAutoMutingValues = vivaldiprefs::TabsAutoMutingValues;

  const raw_ptr<Profile> profile_;
  PrefChangeRegistrar prefs_registrar_;
  TabsAutoMutingValues muteRule_ = TabsAutoMutingValues::kOff;

  // VivaldiBrowserComponentWrapper::ContentSettingChangedBridge::Observer
  void OnContentSettingChanged(const ContentSettingsPattern& primary_pattern,
                               const ContentSettingsPattern& secondary_pattern,
                               int type) override {
    ContentSettingsType content_type = static_cast<ContentSettingsType>(type);

    if (content_type != ContentSettingsType::SOUND)
      return;

    UpdateMuting();
  }

  void OnPrefsChanged(const std::string& path) {
    if (path == vivaldiprefs::kTabsAutoMuting) {
      UpdateMuting();
    }
  }

 public:
  TabMutingHandler(Profile* profile) : profile_(profile) {
    VivaldiBrowserComponentWrapper::GetInstance()
        ->AddContentSettingChangeObserver(profile_, this);

    prefs_registrar_.Init(profile_->GetPrefs());
    // NOTE(andre@vivaldi.com) : Unretained is safe as this will live along
    // prefs_registrar_.
    prefs_registrar_.Add(vivaldiprefs::kTabsAutoMuting,
                         base::BindRepeating(&TabMutingHandler::OnPrefsChanged,
                                             base::Unretained(this)));
  }
  virtual ~TabMutingHandler() {
    VivaldiBrowserComponentWrapper::GetInstance()
        ->RemoveContentSettingChangeObserver(profile_, this);
  }

  void NotifyTabSelectionChange(WebContents* active_contents) {
    UpdateMuting(active_contents);
  }

  // Called when a tabs audio-state might have changed, or when the active tab
  // is changed.
  void UpdateMuting(WebContents* active_contents = nullptr) {
    if (!active_contents) {
      active_contents = VivaldiBrowserComponentWrapper::GetInstance()
                            ->FindActiveTabContentsInThisProfile(profile_);
    }

    const TabsAutoMutingValues muteRule = static_cast<TabsAutoMutingValues>(
        profile_->GetPrefs()->GetInteger(vivaldiprefs::kTabsAutoMuting));
    // active muteRule
    if ((muteRule_ == TabsAutoMutingValues::kOff && (muteRule_ == muteRule)) ||
        !active_contents) {
      return;
    }
    muteRule_ = muteRule;

    VivaldiBrowserComponentWrapper::GetInstance()->UpdateMuting(active_contents,
                                                                muteRule_);
  }
};

// static
TabsPrivateAPI* TabsPrivateAPI::FromBrowserContext(
    content::BrowserContext* browser_context) {
  TabsPrivateAPI* api = GetFactoryInstance()->Get(browser_context);
  DCHECK(api);
  return api;
}

// static
BrowserContextKeyedAPIFactory<TabsPrivateAPI>*
TabsPrivateAPI::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<TabsPrivateAPI>>
      instance;
  return instance.get();
}

TabsPrivateAPI::TabsPrivateAPI(content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)) {
  tabmuting_handler_.reset(new TabMutingHandler(profile_));
}

TabsPrivateAPI::~TabsPrivateAPI() {}

void TabsPrivateAPI::UpdateMuting(
    content::WebContents* active_contents = nullptr) {
  tabmuting_handler_->UpdateMuting(active_contents);
}

void TabsPrivateAPI::NotifyTabSelectionChange(
    content::WebContents* active_contents) {
  // |active_contents| will be null if opening a settingswindow.
  if (active_contents) {
    tabmuting_handler_->NotifyTabSelectionChange(active_contents);
  }
}

void TabsPrivateAPI::NotifyTabChange(content::WebContents* web_contents) {
  if (!web_contents || !static_cast<content::WebContentsImpl*>(web_contents)
                            ->GetPrimaryMainFrame()
                            ->GetProcess()) {
    return;
  }
  // Sound state might have changed, check if any tabs should play or be muted.
  UpdateMuting();

  std::vector<tabs_private::TabAlertState> states =
      ConvertTabAlertState(VivaldiBrowserComponentWrapper::GetInstance()
                               ->GetTabAlertStatesForContents(web_contents));

  if (web_contents->IsBeingCaptured()) {
    states.push_back(tabs_private::TabAlertState::kCapturing);
  }

  int tabId =
      VivaldiBrowserComponentWrapper::GetInstance()->GetTabId(web_contents);
  int windowId =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWindowIdOfTab(
          web_contents);

  ::vivaldi::BroadcastEvent(
      tabs_private::OnMediaStateChanged::kEventName,
      tabs_private::OnMediaStateChanged::Create(tabId, windowId, states),
      web_contents->GetBrowserContext());
}

// static
void TabsPrivateAPI::Init() {
  TabsPrivateAPI::GetFactoryInstance();
  JSDialogObserver::Init();
}

// ============================================================================

VivaldiPrivateTabObserver::VivaldiPrivateTabObserver(
    content::WebContents* web_contents)
    : WebContentsObserver(web_contents),
      WebContentsUserData<VivaldiPrivateTabObserver>(*web_contents) {
  VivaldiBrowserComponentWrapper::GetInstance()->AddTabResourceUsageObserver(
      this);
}

VivaldiPrivateTabObserver::~VivaldiPrivateTabObserver() {
  VivaldiBrowserComponentWrapper::GetInstance()->RemoveTabResourceUsageObserver(
      this);
}

void VivaldiPrivateTabObserver::OnJavascriptDialogClosed(bool success) {
  if (!success) {
    namespace OnDialogCanceled =
        ::extensions::vivaldi::utilities::OnDialogCanceled;
    ::vivaldi::BroadcastEvent(OnDialogCanceled::kEventName,
                              OnDialogCanceled::Create(),
                              web_contents()->GetBrowserContext());
  }
}

void VivaldiPrivateTabObserver::WebContentsDestroyed() {
  // Clean up any pending permission requests for this tab.
  int tab_id =
      VivaldiBrowserComponentWrapper::GetInstance()->GetTabId(web_contents());
  if (tab_id != -1) {
    extensions::SitePermissionsAPI* api =
        extensions::SitePermissionsAPI::FromBrowserContext(
            web_contents()->GetBrowserContext());
    if (api) {
      api->CleanupRequestsForTab(tab_id);
    }
  }
}

void VivaldiPrivateTabObserver::OnTabResourceMetricsRefreshed() {
  int id = sessions::SessionTabHelper::IdForTab(web_contents()).id();

  tabs_private::TabPerformanceData info;
  info.tab_id = id;
  uint64_t memory_usage;  // TabPerformanceData::memory_usage is int.
  VivaldiBrowserComponentWrapper::GetInstance()->GetTabPerformanceData(
      web_contents(), memory_usage);
  info.memory_usage = memory_usage;
  ::vivaldi::BroadcastEvent(
      tabs_private::OnTabResourceMetricsRefreshed::kEventName,
      tabs_private::OnTabResourceMetricsRefreshed::Create(info),
      web_contents()->GetBrowserContext());
}

/* static */
void VivaldiPrivateTabObserver::BroadcastTabInfo(
    tabs_private::UpdateTabInfo& info,
    content::WebContents* web_contents) {
  const SessionID sessionId =
      sessions::SessionTabHelper::IdForTab(web_contents);
  if (sessionId == SessionID::InvalidValue()) {
    // Not a tab, do we want to have a separate ui for this?
    return;
  }

  int id = sessionId.id();

  // todo: check sessionId.window_id()
  int windowId =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWindowIdOfTab(
          web_contents);

  ::vivaldi::BroadcastEvent(
      tabs_private::OnTabUpdated::kEventName,
      tabs_private::OnTabUpdated::Create(id, windowId, info),
      web_contents->GetBrowserContext());
}

const int kThemeColorBufferSize = 8;

void VivaldiPrivateTabObserver::DidChangeThemeColor() {
  std::optional<SkColor> theme_color = web_contents()->GetThemeColor();
  if (!theme_color)
    return;

  char rgb_buffer[kThemeColorBufferSize];
  base::snprintf(rgb_buffer, kThemeColorBufferSize, "#%02x%02x%02x",
                 SkColorGetR(*theme_color), SkColorGetG(*theme_color),
                 SkColorGetB(*theme_color));
  int tab_id =
      VivaldiBrowserComponentWrapper::GetInstance()->GetTabId(web_contents());
  ::vivaldi::BroadcastEvent(
      tabs_private::OnThemeColorChanged::kEventName,
      tabs_private::OnThemeColorChanged::Create(tab_id, rgb_buffer),
      web_contents()->GetBrowserContext());
}

bool ValueToJSONString(const base::Value& value, std::string& json_string) {
  JSONStringValueSerializer serializer(&json_string);
  return serializer.Serialize(value);
}

std::optional<base::Value> GetDictValueFromVivExtData(
    std::string& viv_extdata) {
  base::JSONParserOptions options = base::JSON_PARSE_RFC;
  std::optional<base::Value> value =
      base::JSONReader::Read(viv_extdata, options);
  if (value && value->is_dict()) {
    return value;
  }
  return std::nullopt;
}

void VivaldiPrivateTabObserver::DidFinishLoad(
    content::RenderFrameHost* render_frame_host,
    const GURL& validated_url) {
  SetContentsMimeType(web_contents()->GetContentsMimeType());
  tabs_private::UpdateTabInfo info;
  info.mime_type = contents_mime_type();
  BroadcastTabInfo(info, web_contents());
}

void VivaldiPrivateTabObserver::GetAccessKeys(JSAccessKeysCallback callback) {
  DCHECK(callback);
  auto* rfhi = static_cast<content::RenderFrameHostImpl*>(
      web_contents()->GetPrimaryMainFrame());
  rfhi->GetVivaldiFrameService()->GetAccessKeysForPage(
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&VivaldiPrivateTabObserver::AccessKeysReceived,
                         weak_ptr_factory_.GetWeakPtr(), std::move(callback)),
          std::vector<::vivaldi::mojom::AccessKeyPtr>()));
}

void VivaldiPrivateTabObserver::AccessKeysReceived(
    JSAccessKeysCallback callback,
    std::vector<::vivaldi::mojom::AccessKeyPtr> access_keys) {
  std::move(callback).Run(std::move(access_keys));
}

void VivaldiPrivateTabObserver::AccessKeyAction(std::string access_key) {
  auto* rfh = static_cast<content::RenderFrameHostImpl*>(
      web_contents()->GetPrimaryMainFrame());
  rfh->GetVivaldiFrameService()->AccessKeyAction(access_key);
}

void VivaldiPrivateTabObserver::MoveSpatnavRect(
    ::vivaldi::mojom::SpatnavDirection direction,
    JSSpatnavRectCallback callback) {
  auto* rfhi = static_cast<content::RenderFrameHostImpl*>(
      web_contents()->GetPrimaryMainFrame());
  rfhi->GetVivaldiFrameService()->MoveSpatnavRect(
      direction,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&VivaldiPrivateTabObserver::SpatnavRectReceived,
                         weak_ptr_factory_.GetWeakPtr(), std::move(callback)),
          ::vivaldi::mojom::SpatnavRect::New()));
}

void VivaldiPrivateTabObserver::SpatnavRectReceived(
    JSSpatnavRectCallback callback,
    ::vivaldi::mojom::SpatnavRectPtr rect) {
  std::move(callback).Run(std::move(rect));
}

void VivaldiPrivateTabObserver::DetermineTextLanguage(
    const std::string& text,
    JSDetermineTextLanguageCallback callback) {
  DCHECK(callback);
  auto* rfhi = static_cast<content::RenderFrameHostImpl*>(
      web_contents()->GetPrimaryMainFrame());
  rfhi->GetVivaldiFrameService()->DetermineTextLanguage(
      text,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&VivaldiPrivateTabObserver::DetermineTextLanguageDone,
                         weak_ptr_factory_.GetWeakPtr(), std::move(callback)),
          chrome_lang_id::NNetLanguageIdentifier::kUnknown));
}

void VivaldiPrivateTabObserver::DetermineTextLanguageDone(
    JSDetermineTextLanguageCallback callback,
    const std::string& langCode) {
  std::move(callback).Run(std::move(langCode));
}

void VivaldiPrivateTabObserver::BeforeUnloadFired(bool proceed) {
  int tab_id =
      VivaldiBrowserComponentWrapper::GetInstance()->GetTabId(web_contents());
  BrowserWindowInterface* browser =
      VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserWithTab(
          web_contents());
  int window_id = browser->GetSessionID().id();

  ::vivaldi::BroadcastEvent(
      tabs_private::OnBeforeUnloadDialogClosed::kEventName,
      tabs_private::OnBeforeUnloadDialogClosed::Create(window_id, tab_id,
                                                       proceed),
      web_contents()->GetBrowserContext());
}

VivaldiPrivateTabObserver* VivaldiPrivateTabObserver::FromTabId(
    content::BrowserContext* browser_context,
    int tab_id,
    std::string* error) {
  content::WebContents* tabstrip_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context, tab_id, error);
  if (!tabstrip_contents)
    return nullptr;

  VivaldiPrivateTabObserver* observer =
      VivaldiPrivateTabObserver::FromWebContents(tabstrip_contents);
  if (!observer) {
    *error = "Cannot locate VivaldiPrivateTabObserver for tab " +
             std::to_string(tab_id);
    return nullptr;
  }

  return observer;
}

void VivaldiPrivateTabObserver::NavigationEntryCommitted(
    const content::LoadCommittedDetails& load_details) {
  TabsPrivateAPI::FromBrowserContext(web_contents()->GetBrowserContext())
      ->UpdateMuting();
}

void VivaldiPrivateTabObserver::ActivateTab(
    content::WebContents* web_contents) {
  VivaldiBrowserComponentWrapper::GetInstance()->ActivateWebContentsInTabStrip(
      web_contents);
  BrowserWindowInterface* browser =
      VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserWithTab(
          web_contents);
  if (!browser) {
    return;
  }
  browser->GetWindow()->Activate();
}
void VivaldiPrivateTabObserver::CaptureStarted() {
  TabsPrivateAPI::FromBrowserContext(web_contents()->GetBrowserContext())
      ->NotifyTabChange(web_contents());
}

void VivaldiPrivateTabObserver::CaptureFinished() {
  TabsPrivateAPI::FromBrowserContext(web_contents()->GetBrowserContext())
      ->NotifyTabChange(web_contents());
}

void VivaldiPrivateTabObserver::MediaPictureInPictureChanged(
    bool is_picture_in_picture) {
  content::PictureInPictureWindowController* pip_controller =
      content::PictureInPictureWindowController::
          GetOrCreateVideoPictureInPictureController(web_contents());
  DCHECK(pip_controller);
  pip_controller->SetVivaldiDelegate(weak_ptr_factory_.GetWeakPtr());
}

///////////////////////////////////////////////////////////////////////////////

namespace {
::vivaldi::mojom::VivaldiFrameService* GetPrimaryFrameService(
    ExtensionFunction* function,
    int tab_id,
    std::string* error) {
  content::WebContents* tabstrip_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          function->browser_context(), tab_id, error);
  if (!tabstrip_contents)
    return nullptr;

  auto* primary_frame = static_cast<content::RenderFrameHostImpl*>(
      tabstrip_contents->GetPrimaryMainFrame());
  return primary_frame->GetVivaldiFrameService().get();
}

std::optional<std::string> ChooseParent(TabExtData* before, TabExtData* after) {
  if (!before) {
    return std::nullopt;
  }

  if (!after || before == after) {
    return before->GetParentExtId();
  }

  if (after->GetParentExtId() == before->GetExtId()) {
    // Between parend and child follows the parent.
    return before->GetExtId();
  }

  return after->GetParentExtId();
}

TabExtData* GetExtDataSafe(const std::optional<::vivaldi::TabProbe>& probe) {
  if (!probe || !TabExtData::Has(probe->contents))
    return nullptr;
  return TabExtData::Get(probe->contents);
}
}  // namespace

ExtensionFunction::ResponseAction TabsPrivateCloneFunction::Run() {
  using tabs_private::Clone::Params;
  using ::vivaldi::TabProbe;
  namespace Results = tabs_private::Clone::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  BrowserWindowInterface* target_browser =
      VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserByWindowId(
          params->window_id);
  if (!target_browser) {
    return RespondNow(Error("Illegal window identifier"));
  }
  std::string error;
  std::vector<api::tabs::Tab> tabs;
  int target_index = params->index;
  const std::optional<TabProbe> probe =
      tab_probe::TabLookup(target_index, target_browser->tab_strip_model());
  using ::vivaldi::TabExtData;
  TabExtData* target_ext = GetExtDataSafe(probe);
  TabExtData* after_target_ext = nullptr;

  if (params->after) {
    if (probe) {
      std::optional<TabProbe> after_probe = tab_probe::GetNext(*probe);
      if (after_probe) {
        target_index = after_probe->index;
        after_target_ext = GetExtDataSafe(after_probe);
      } else {
        target_index++;
      }
    } else {
      target_index++;
    }
  }

  for (const auto& id : params->ids) {
    int src_tab_index = -1;
    int new_tab_index = -1;
    TabListInterface* new_tab_list = nullptr;
    content::WebContents* new_contents = nullptr;
    WindowController* src_window_controller = nullptr;
    content::WebContents* src_web_contents = nullptr;
    bool is_last = tabs.size() + 1 == params->ids.size();
    int add_types = (is_last ? AddTabTypes::ADD_ACTIVE : 0) |
                    AddTabTypes::ADD_INHERIT_OPENER |
                    (params->pinned ? AddTabTypes::ADD_PINNED : 0);

    if (!tabs_internal::GetTabById(id, browser_context(),
                                   include_incognito_information(),
                                   &src_window_controller, &src_web_contents,
                                   &src_tab_index, &error)) {
      return RespondNow(Error(std::move(error)));
    }
    if (!src_window_controller) {
      return RespondNow(Error("Failed to look up source window"));
    }

    if (!ExtensionTabUtil::IsTabStripEditable(*target_browser->GetProfile())) {
      return RespondNow(Error("Tab strip is not editable"));
    }

    BrowserWindowInterface* source_browser =
        VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserByWindowId(
            src_window_controller->GetWindowId());
    if (!source_browser) {
      return RespondNow(Error("Failed to look up source browser"));
    }

    new_contents = ::vivaldi::ui_tools::CloneTab(source_browser, target_browser,
                                                 src_tab_index, &target_index,
                                                 add_types, &error);
    if (!new_contents) {
      return RespondNow(Error(std::move(error)));
    }

    if (target_ext) {
      // Set parent for the new tab.
      TabExtData *new_ext = TabExtData::Get(new_contents);
      if (tab_probe::GetGroupId(*probe)) {
        new_ext->JoinGroup(*target_ext);
      }
      std::optional<std::string> parent =
          ChooseParent(target_ext, after_target_ext);
      if (parent) {
        new_ext->Set(TabExtKey::kParentExtId, *parent);
      }
      new_ext->Set(TabExtKey::kWorkspaceId, params->workspace_id);
    }

    if (!ExtensionTabUtil::GetTabListInterface(*new_contents, &new_tab_list,
                                               &new_tab_index)) {
      return RespondNow(Error("Failed to fetch new tab list"));
    }
    ExtensionTabUtil::ScrubTabBehavior scrub_tab_behavior =
        ExtensionTabUtil::GetScrubTabBehavior(
            extension(), source_context_type(), new_contents);
    target_browser->tab_strip_model()->SetTabPinned(new_tab_index,
                                                    params->pinned);
    auto info = ExtensionTabUtil::CreateTabObject(
        new_contents, scrub_tab_behavior, extension(), new_tab_list,
        new_tab_index);
    tabs.push_back(std::move(info));
    target_index++;
  }

  std::vector<tabs_private::CloneTabInfo> clone_info_list;
  for (const auto& tab : tabs) {
    tabs_private::CloneTabInfo info;
    info.id = tab.id.has_value() ? tab.id.value() : -1;
    info.index = tab.index;
    clone_info_list.push_back(std::move(info));
  }
  return RespondNow(ArgumentList(Results::Create(clone_info_list)));
}

ExtensionFunction::ResponseAction TabsPrivateUpdateFunction::Run() {
  using tabs_private::Update::Params;
  namespace Results = tabs_private::Update::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  tabs_private::UpdateTabInfo* info = &params->tab_info;
  std::string error;
  VivaldiGuestViewContentObserver* guestviewcontentobserver =
      VivaldiGuestViewContentObserver::FromTabId(browser_context(),
                                                 params->tab_id, &error);
  if (!guestviewcontentobserver) {
    return RespondNow(Error(error));
  }

  if (info->show_images.has_value()) {
    guestviewcontentobserver->SetShowImages(info->show_images.value());
  }
  if (info->load_from_cache_only.has_value()) {
    guestviewcontentobserver->SetLoadFromCacheOnly(
        info->load_from_cache_only.value());
  }
  if (info->mute_tab.has_value()) {
    guestviewcontentobserver->SetMuted(info->mute_tab.value());
  }
  // Set the prefs.
  guestviewcontentobserver->CommitSettings();

  // Inform the JS layer.
  VivaldiPrivateTabObserver::BroadcastTabInfo(
      *info, guestviewcontentobserver->web_contents());

  return RespondNow(ArgumentList(Results::Create(*info)));
}

ExtensionFunction::ResponseAction TabsPrivateGetFunction::Run() {
  using tabs_private::Get::Params;
  namespace Results = tabs_private::Get::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  VivaldiGuestViewContentObserver* tab_api =
      VivaldiGuestViewContentObserver::FromTabId(browser_context(),
                                                 params->tab_id, &error);
  if (!tab_api)
    return RespondNow(Error(error));

  tabs_private::UpdateTabInfo info;
  info.show_images = tab_api->show_images();
  info.load_from_cache_only = tab_api->load_from_cache_only();
  return RespondNow(ArgumentList(Results::Create(info)));
}

ExtensionFunction::ResponseAction TabsPrivateInsertTextFunction::Run() {
  using tabs_private::InsertText::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  ::vivaldi::mojom::VivaldiFrameService* frame_service =
      GetPrimaryFrameService(this, params->tab_id, &error);
  if (!frame_service)
    return RespondNow(Error(error));

  frame_service->InsertText(params->text);

  return RespondNow(NoArguments());
}

TabsPrivateStartDragFunction::TabsPrivateStartDragFunction() = default;
TabsPrivateStartDragFunction::~TabsPrivateStartDragFunction() = default;

ExtensionFunction::ResponseAction TabsPrivateStartDragFunction::Run() {
  using tabs_private::StartDrag::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  SessionID::id_type window_id = params->drag_data.window_id;
  BrowserWindowInterface* browser =
      VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserByWindowId(
          window_id);
  VivaldiBrowserWindow* window = static_cast<VivaldiBrowserWindow*>(
      browser ? browser->GetWindow() : nullptr);
  if (!window) {
    return RespondNow(Error("No such window"));
  }

  const std::u16string identifier(
      base::UTF8ToUTF16(params->drag_data.mime_type));
  const std::u16string custom_data(
      base::UTF8ToUTF16(params->drag_data.custom_data));

  drop_data_.custom_data.emplace(identifier, custom_data);

  drop_data_.url_infos = {ui::ClipboardUrlInfo{
      GURL(params->drag_data.url), base::UTF8ToUTF16(params->drag_data.title)}};

  event_info_.source =
      (params->drag_data.is_from_touch && *params->drag_data.is_from_touch)
          ? ui::mojom::DragEventSource::kTouch
          : ui::mojom::DragEventSource::kMouse;
  event_info_.location = display::Screen::Get()->GetCursorScreenPoint();

  image_offset_.set_x(params->drag_data.cursor_x);
  image_offset_.set_y(params->drag_data.cursor_y);

  const url::Origin source_origin =
      url::Origin::Create(GURL(params->drag_data.url));

  double width = params->drag_data.width;
  double height = params->drag_data.height;
  if (width <= 0.0 || height <= 0.0 || width > 10000.0 || height > 10000)
    return RespondNow(Error("Invalid image size"));

  if (params->drag_data.image_data) {
    int w = static_cast<int>(width);
    int h = static_cast<int>(height);
    int size = base::ClampedNumeric<int>(w) * base::ClampedNumeric<int>(h) * 4;
    if (static_cast<size_t>(size) != params->drag_data.image_data->size())
      return RespondNow(Error("Invalid image bitmap size"));
    if (kN32_SkColorType != kRGBA_8888_SkColorType) {
      static_assert(kN32_SkColorType == kBGRA_8888_SkColorType ||
                        kN32_SkColorType == kRGBA_8888_SkColorType,
                    "only two native orders exists");
      // The native order is BGRA and we must use that to construct SkBitmap
      // that is passed to gfx::ImageSkia(). Swap red and blue.
      // TODO(igor@vivaldi.com): Find out if there is a utility in Chromium for
      // doing this conversion in place. SkOpts::RGBA_to_BGRA() is not suitable
      // as it does the conversion when copying the bytes.
      uint8_t* p = params->drag_data.image_data->data();
      for (uint8_t* end = p + size; p < end; p += 4) {
        std::swap(p[0], p[2]);
      }
    }
    SkBitmap* bitmap = new SkBitmap;
    SkImageInfo image_info = SkImageInfo::MakeN32Premul(w, h);

    // SkBitmap::installPixels takes ownership of data and calls the release
    // callback to delete them in all cases including on errors.
    using ImageVector = std::vector<uint8_t>;
    ImageVector raw_image = params->drag_data.image_data.value();
    auto release_pixels = [](void* addr, void* context) {
      // Let unique_ptr to call delete.
      std::unique_ptr<ImageVector> image_data(
          static_cast<ImageVector*>(context));
      CHECK(addr == image_data->data());
    };
    bool success = bitmap->installPixels(image_info, raw_image.data(),
                                         image_info.minRowBytes(),
                                         release_pixels, &raw_image);
    OnCaptureDone(window_id, source_origin, success, 1.0, *bitmap);
    return AlreadyResponded();
  }

  double x = params->drag_data.pos_x ? *params->drag_data.pos_x : 0.0;
  double y = params->drag_data.pos_y ? *params->drag_data.pos_y : 0.0;
  gfx::RectF rect(x, y, width, height);
  ::vivaldi::FromUICoordinates(window->web_contents(), &rect);

  ::vivaldi::CapturePage::CaptureVisible(
      window->web_contents(), rect,
      base::BindOnce(&TabsPrivateStartDragFunction::OnCaptureDone, this,
                     window_id, source_origin));

  return RespondLater();
}

void TabsPrivateStartDragFunction::OnCaptureDone(
    SessionID::id_type window_id,
    const url::Origin source_origin,
    bool success,
    float device_scale_factor,
    const SkBitmap& bitmapref) {
  SkBitmap bitmap = bitmapref;
  do {
    if (!success)
      break;

    BrowserWindowInterface* browser =
        VivaldiBrowserComponentWrapper::GetInstance()->FindBrowserByWindowId(
            window_id);
    VivaldiBrowserWindow* window = static_cast<VivaldiBrowserWindow*>(
        browser ? browser->GetWindow() : nullptr);
    if (!window) {
      // The capture finished after the user closed the browser window.
      LOG(ERROR) << "No such window";
      break;
    }

    content::RenderViewHostImpl* rvh =
        static_cast<content::RenderViewHostImpl*>(
            window->web_contents()->GetRenderViewHost());
    if (!rvh) {
      LOG(ERROR) << "RenderViewHostImpl is null";
      break;
    }

    content::RenderViewHostDelegateView* view =
        rvh->GetDelegate()->GetDelegateView();
    blink::DragOperationsMask allowed_ops =
        static_cast<blink::DragOperationsMask>(ui::mojom::DragOperation::kMove);
    gfx::ImageSkia image(gfx::ImageSkiaRep(bitmap, device_scale_factor));

    // On Linux and Windows StartDragging is synchronous, so enable tab dragging
    // mode before calling it.
    ::vivaldi::SetTabDragInProgress(true);
    view->StartDragging(*window->web_contents()->GetPrimaryMainFrame(),
                        drop_data_, allowed_ops, image, image_offset_, {},
                        event_info_);
  } while (false);

  Respond(NoArguments());
}

ExtensionFunction::ResponseAction TabsPrivateScrollPageFunction::Run() {
  using tabs_private::ScrollPage::Params;
  namespace Results = tabs_private::ScrollPage::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::optional<::vivaldi::mojom::ScrollType> scroll_type;
  static const std::pair<std::string_view, ::vivaldi::mojom::ScrollType>
      scroll_type_names[] = {
          {"up", ::vivaldi::mojom::ScrollType::kUp},
          {"down", ::vivaldi::mojom::ScrollType::kDown},
          {"left", ::vivaldi::mojom::ScrollType::kLeft},
          {"right", ::vivaldi::mojom::ScrollType::kRight},
          {"pageup", ::vivaldi::mojom::ScrollType::kPageUp},
          {"pagedown", ::vivaldi::mojom::ScrollType::kPageDown},
          {"pageleft", ::vivaldi::mojom::ScrollType::kPageLeft},
          {"pageright", ::vivaldi::mojom::ScrollType::kPageRight},
          {"top", ::vivaldi::mojom::ScrollType::kTop},
          {"bottom", ::vivaldi::mojom::ScrollType::kBottom},
      };
  for (const auto& name_value : scroll_type_names) {
    if (name_value.first == params->scroll_type) {
      scroll_type = name_value.second;
    }
  }
  if (!scroll_type)
    return RespondNow(Error("Unknown scroll_type - " + params->scroll_type));

  std::string error;
  ::vivaldi::mojom::VivaldiFrameService* frame_service =
      GetPrimaryFrameService(this, params->tab_id, &error);
  if (!frame_service)
    return RespondNow(Error(error));

  int scroll_amount = (params->scroll_amount) ? *(params->scroll_amount) : 0;
  frame_service->ScrollPage(*scroll_type, scroll_amount);
  return RespondNow(ArgumentList(Results::Create()));
}

void TabsPrivateMoveSpatnavRectFunction::SpatnavRectReceived(
    ::vivaldi::mojom::SpatnavRectPtr rect) {
  namespace Results = tabs_private::MoveSpatnavRect::Results;
  tabs_private::NavigationRect results;

  results.left = rect->x;
  results.right = rect->x + rect->width;
  results.top = rect->y;
  results.bottom = rect->y + rect->height;
  results.width = rect->width;
  results.height = rect->height;
  results.href = rect->href;

  Respond(ArgumentList(Results::Create(results)));
}

ExtensionFunction::ResponseAction TabsPrivateMoveSpatnavRectFunction::Run() {
  using tabs_private::MoveSpatnavRect::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  ::vivaldi::mojom::SpatnavDirection dir;
  switch (params->direction) {
    case vivaldi::tabs_private::NavigationDirection::kLeft:
      dir = ::vivaldi::mojom::SpatnavDirection::kLeft;
      break;
    case vivaldi::tabs_private::NavigationDirection::kRight:
      dir = ::vivaldi::mojom::SpatnavDirection::kRight;
      break;
    case vivaldi::tabs_private::NavigationDirection::kUp:
      dir = ::vivaldi::mojom::SpatnavDirection::kUp;
      break;
    case vivaldi::tabs_private::NavigationDirection::kDown:
      dir = ::vivaldi::mojom::SpatnavDirection::kDown;
      break;
    default:
      dir = ::vivaldi::mojom::SpatnavDirection::kNone;
  }

  std::string error;
  VivaldiPrivateTabObserver* tab_api = VivaldiPrivateTabObserver::FromTabId(
      browser_context(), params->tab_id, &error);
  if (!tab_api)
    return RespondNow(Error(error));
  tab_api->MoveSpatnavRect(
      dir, base::BindOnce(
               &TabsPrivateMoveSpatnavRectFunction::SpatnavRectReceived, this));
  return RespondLater();
}

ExtensionFunction::ResponseAction
TabsPrivateActivateSpatnavElementFunction::Run() {
  using tabs_private::ActivateSpatnavElement::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  int modifiers = params->modifiers;

  std::string error;
  ::vivaldi::mojom::VivaldiFrameService* frame_service =
      GetPrimaryFrameService(this, params->tab_id, &error);
  if (!frame_service)
    return RespondNow(Error(error));

  frame_service->ActivateSpatnavElement(modifiers);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
TabsPrivateCloseSpatnavOrCurrentOpenMenuFunction::Run() {
  using tabs_private::CloseSpatnavOrCurrentOpenMenu::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  ::vivaldi::mojom::VivaldiFrameService* frame_service =
      GetPrimaryFrameService(this, params->tab_id, &error);
  if (!frame_service)
    return RespondNow(Error(error));

  frame_service->CloseSpatnavOrCurrentOpenMenu(base::BindOnce(
      &TabsPrivateCloseSpatnavOrCurrentOpenMenuFunction::CloseSpatnavDone,
      this));
  return RespondLater();
}

void TabsPrivateCloseSpatnavOrCurrentOpenMenuFunction::CloseSpatnavDone(
    bool layout_changed,
    bool current_element_valid) {
  namespace Results = tabs_private::CloseSpatnavOrCurrentOpenMenu::Results;
  vivaldi::tabs_private::CloseSpatnavParams params;
  params.layout_changed = layout_changed;
  params.current_element_valid = current_element_valid;

  return Respond(ArgumentList(Results::Create(params)));
}

ExtensionFunction::ResponseAction
TabsPrivateHasBeforeUnloadOrUnloadFunction::Run() {
  using tabs_private::HasBeforeUnloadOrUnload::Params;
  namespace Results = tabs_private::HasBeforeUnloadOrUnload::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  content::WebContents* contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context(), params->tab_id, nullptr);
  return RespondNow(ArgumentList(Results::Create(
      contents && contents->NeedToFireBeforeUnloadOrUnloadEvents())));
}

namespace {
std::unique_ptr<translate::TranslateUIDelegate> GetTranslateUIDelegate(
    int tab_id,
    content::BrowserContext* context,
    std::string& original_language,
    std::string& target_language) {
  content::WebContents* web_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          context, tab_id, nullptr);

  if (web_contents) {
    return VivaldiBrowserComponentWrapper::GetInstance()
        ->GetTranslateUIDelegate(web_contents, original_language,
                                 target_language);
  }
  return nullptr;
}

bool IsReaderPageURL(const GURL& url) {
  return url.SchemeIs(content::kChromeUIScheme) &&
         url.host() == ::vivaldi::kVivaldiReaderHost;
}

std::string GetReaderTranslateServerUrl() {
  const std::string server =
      base::CommandLine::ForCurrentProcess()
          ->GetSwitchValueASCII(switches::kTranslateServerUrl);
  return server.empty() ? "https://mimir2.vivaldi.com/api/translate" : server;
}

void ExecuteInReaderPage(content::WebContents* web_contents,
                         const std::u16string& script) {
  if (!web_contents) {
    return;
  }
  content::RenderFrameHost* main_frame = web_contents->GetPrimaryMainFrame();
  if (!main_frame) {
    return;
  }
  main_frame->ExecuteJavaScript(script, base::NullCallback());
}

void TriggerReaderPageTranslate(content::WebContents* web_contents,
                                const std::string& source,
                                const std::string& dest) {
  std::string src = source;
  if (src == "auto") {
    src.clear();
  }
  const std::string script =
      "window.__readerTranslate && "
      "window.__readerTranslate.start(" + base::GetQuotedJSONString(src) + ","
      + base::GetQuotedJSONString(dest) + ","
      + base::GetQuotedJSONString(GetReaderTranslateServerUrl()) + ")";
  ExecuteInReaderPage(web_contents, base::ASCIIToUTF16(script));
}

void TriggerReaderPageRevert(content::WebContents* web_contents) {
  ExecuteInReaderPage(web_contents,
                      u"window.__readerTranslate && "
                      u"window.__readerTranslate.revert()");
}
}  // namespace

ExtensionFunction::ResponseAction TabsPrivateTranslatePageFunction::Run() {
  using tabs_private::TranslatePage::Params;
  namespace Results = tabs_private::TranslatePage::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string source = params->src_lang;
  std::string dest = params->dest_lang;

  if (dest.empty()) {
    return RespondNow(Error("Missing destination language"));
  }

  content::WebContents* reader_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context(), params->tab_id, nullptr);
  if (reader_contents && IsReaderPageURL(reader_contents->GetVisibleURL())) {
    TriggerReaderPageTranslate(reader_contents, source, dest);
    return RespondNow(ArgumentList(Results::Create(true)));
  }

  std::unique_ptr<translate::TranslateUIDelegate> ui_delegate(
      GetTranslateUIDelegate(params->tab_id, browser_context(), source, dest));

  ui_delegate->Translate();

  return RespondNow(ArgumentList(Results::Create(true)));
}

ExtensionFunction::ResponseAction
TabsPrivateRevertTranslatePageFunction::Run() {
  using tabs_private::RevertTranslatePage::Params;
  namespace Results = tabs_private::RevertTranslatePage::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  content::WebContents* web_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context(), params->tab_id, nullptr);

  if (web_contents && IsReaderPageURL(web_contents->GetVisibleURL())) {
    TriggerReaderPageRevert(web_contents);
    return RespondNow(ArgumentList(Results::Create(true)));
  }

  VivaldiBrowserComponentWrapper::GetInstance()->RevertTranslation(
      web_contents);

  return RespondNow(ArgumentList(Results::Create(true)));
}

ExtensionFunction::ResponseAction
TabsPrivateDetermineTextLanguageFunction::Run() {
  using tabs_private::DetermineTextLanguage::Params;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;
  VivaldiPrivateTabObserver* tab_api = VivaldiPrivateTabObserver::FromTabId(
      browser_context(), params->tab_id, &error);
  if (!tab_api)
    return RespondNow(Error(error));
  tab_api->DetermineTextLanguage(
      params->text,
      base::BindOnce(
          &TabsPrivateDetermineTextLanguageFunction::DetermineTextLanguageDone,
          this));

  return RespondLater();
}

void TabsPrivateDetermineTextLanguageFunction::DetermineTextLanguageDone(
    const std::string& langCode) {
  namespace Results = tabs_private::DetermineTextLanguage::Results;

  Respond(ArgumentList(Results::Create(langCode)));
}

ExtensionFunction::ResponseAction
TabsPrivateLoadViaLifeCycleUnitFunction::Run() {
  using tabs_private::LoadViaLifeCycleUnit::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  content::WebContents* tab_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context(), params->tab_id, nullptr);

  if (!tab_contents) {
    return RespondNow(Error("No tab found to load."));
  }

  VivaldiBrowserComponentWrapper::GetInstance()->LoadViaLifeCycleUnit(
      tab_contents);

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
TabsPrivateGetTabPerformanceDataFunction::Run() {
  using tabs_private::GetTabPerformanceData::Params;
  namespace Results = tabs_private::GetTabPerformanceData::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  content::WebContents* tab_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context(), params->tab_id, nullptr);
  uint64_t memory_usage = 0;
  if (tab_contents) {
    VivaldiBrowserComponentWrapper::GetInstance()->GetTabPerformanceData(
        tab_contents, memory_usage);
  }
  return RespondNow(ArgumentList(Results::Create(memory_usage)));
}

/// <summary>
/// VivaldiGuestViewContentObserver will make sure all renderer prefs are
/// updated when a renderer is created and navigates.
/// </summary>

VivaldiGuestViewContentObserver::VivaldiGuestViewContentObserver(
    content::WebContents* web_contents)
    : WebContentsObserver(web_contents),
      content::WebContentsUserData<VivaldiGuestViewContentObserver>(
          *web_contents) {
  auto* zoom_controller = zoom::ZoomController::FromWebContents(web_contents);
  if (zoom_controller) {
    zoom_controller->AddObserver(this);
  }
  prefs_registrar_.Init(
      Profile::FromBrowserContext(web_contents->GetBrowserContext())
          ->GetPrefs());

  prefs_registrar_.Add(
      vivaldiprefs::kGeolocationLatitude,
      base::BindRepeating(&VivaldiGuestViewContentObserver::OnPrefsChanged,
                          weak_ptr_factory_.GetWeakPtr()));
  prefs_registrar_.Add(
      vivaldiprefs::kGeolocationLongitude,
      base::BindRepeating(&VivaldiGuestViewContentObserver::OnPrefsChanged,
                          weak_ptr_factory_.GetWeakPtr()));
  prefs_registrar_.Add(
      vivaldiprefs::kGeolocationAccuracy,
      base::BindRepeating(&VivaldiGuestViewContentObserver::OnPrefsChanged,
                          weak_ptr_factory_.GetWeakPtr()));

  prefs_registrar_.Add(
      vivaldiprefs::kWebpagesFocusTrap,
      base::BindRepeating(&VivaldiGuestViewContentObserver::OnPrefsChanged,
                          weak_ptr_factory_.GetWeakPtr()));
}

VivaldiGuestViewContentObserver::~VivaldiGuestViewContentObserver() {}

void VivaldiGuestViewContentObserver::WebContentsDestroyed() {}

void VivaldiGuestViewContentObserver::OnPrefsChanged(const std::string& path) {
  if (path == vivaldiprefs::kGeolocationLatitude ||
      path == vivaldiprefs::kGeolocationLongitude ||
      path == vivaldiprefs::kGeolocationAccuracy) {
    content::WebContentsImpl* web_contents_impl =
        static_cast<content::WebContentsImpl*>(web_contents());

    auto* geolocation_context = web_contents_impl->GetGeolocationContext();

    PrefService* prefs =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext())
            ->GetPrefs();

    device::mojom::GeopositionResultPtr geoposition;
    auto position = device::mojom::Geoposition::New();
    position->latitude = prefs->GetDouble(vivaldiprefs::kGeolocationLatitude);
    ;
    position->longitude = prefs->GetDouble(vivaldiprefs::kGeolocationLongitude);
    position->accuracy = prefs->GetDouble(vivaldiprefs::kGeolocationAccuracy);
    position->timestamp = base::Time::Now();
    if (device::ValidateGeoposition(*position)) {
      geoposition =
          device::mojom::GeopositionResult::NewPosition(std::move(position));
    } else {
      geoposition = device::mojom::GeopositionResult::NewError(
          device::mojom::GeopositionError::New(
              device::mojom::GeopositionErrorCode::kPositionUnavailable,
              /*error_message=*/"", /*error_technical=*/""));
    }
    geolocation_context->SetOverride(std::move(geoposition));

  } else if (path == vivaldiprefs::kWebpagesFocusTrap) {
    UpdateAllowTabCycleIntoUI();
    CommitSettings();
  }
}

void VivaldiGuestViewContentObserver::CommitSettings() {
  // We must update from system settings otherwise many settings would fallback
  // to default values when syncing below.
  VivaldiBrowserComponentWrapper::GetInstance()->UpdateFromSystemSettings(
      web_contents());

  web_contents()->SyncRendererPrefs();
  web_contents()->OnWebPreferencesChanged();
}

void VivaldiGuestViewContentObserver::UpdateAllowTabCycleIntoUI() {
  blink::RendererPreferences* render_prefs =
      web_contents()->GetMutableRendererPrefs();
  DCHECK(render_prefs);
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  render_prefs->allow_tab_cycle_from_webpage_into_ui =
      !profile->GetPrefs()->GetBoolean(vivaldiprefs::kWebpagesFocusTrap);
}

void VivaldiGuestViewContentObserver::RenderFrameCreated(
    content::RenderFrameHost* render_frame_host) {
  if (::vivaldi::IsTabZoomEnabled(web_contents())) {
    std::optional<double> zoom =
        ::vivaldi::TabExtData::Get(web_contents())->GetTabZoom();
    if (zoom) {
      tab_zoom_level_ = *zoom;
    } else {
      content::HostZoomMap* host_zoom_map =
          content::HostZoomMap::GetDefaultForBrowserContext(
              web_contents()->GetBrowserContext());
      tab_zoom_level_ = host_zoom_map->GetDefaultZoomLevel();
    }
  }

  // This is not necessary for each RVH-change. And only set when the tab is
  // marked as muted to avoid interfering with site-settings.
  if (::vivaldi::TabExtData::Get(web_contents())->IsTabMuted()) {
    SetMuted(true);
  }

  SetLoadFromCacheOnly(load_from_cache_only_);
  UpdateAllowTabCycleIntoUI();
  CommitSettings();

  const GURL& site = render_frame_host->GetSiteInstance()
                         ->GetSecurityPrincipal()
                         .GetDeprecatedSiteURL();
  if (::vivaldi::IsVivaldiApp(site.host())) {
    auto* security_policy = content::ChildProcessSecurityPolicy::GetInstance();
    int process_id = render_frame_host->GetProcess()->GetID().value();
    security_policy->GrantRequestScheme(process_id, url::kFileScheme);
    security_policy->GrantRequestScheme(process_id, content::kViewSourceScheme);
  }
}

void VivaldiGuestViewContentObserver::RenderViewHostChanged(
    content::RenderViewHost* old_host,
    content::RenderViewHost* new_host) {
  if (::vivaldi::IsTabZoomEnabled(web_contents())) {
    content::HostZoomMap* host_zoom_map_ =
        content::HostZoomMap::GetForWebContents(web_contents());
    auto* rfhi = static_cast<content::RenderFrameHostImpl*>(
        web_contents()->GetPrimaryMainFrame());
    if (rfhi) {
      content::GlobalRenderFrameHostId rfh_id = rfhi->GetGlobalId();
      host_zoom_map_->SetTemporaryZoomLevel(rfh_id, tab_zoom_level_);
    }
  }

  // Set the renderer prefs on the new RenderViewHost too.
  SetLoadFromCacheOnly(load_from_cache_only_);
  UpdateAllowTabCycleIntoUI();
  CommitSettings();
}

void VivaldiGuestViewContentObserver::OnZoomControllerDestroyed(
    zoom::ZoomController* zoom_controller) {
  DCHECK(zoom_controller);
  zoom_controller->RemoveObserver(this);
}

void VivaldiGuestViewContentObserver::OnZoomChanged(
    const zoom::ZoomController::ZoomChangedEventData& data) {
  content::WebContents* web_contents = data.web_contents;
  content::StoragePartition* current_partition =
      web_contents->GetBrowserContext()->GetStoragePartition(
          web_contents->GetSiteInstance(), false);
  if (!::vivaldi::IsTabZoomEnabled(web_contents) || tab_zoom_level_ == -1) {
    return;
  }

  if (current_partition &&
      current_partition ==
          web_contents->GetBrowserContext()->GetDefaultStoragePartition())
    SetZoomLevelForTab(data.new_zoom_level, data.old_zoom_level);
}

void VivaldiGuestViewContentObserver::SetZoomLevelForTab(double new_level,
                                                         double old_level) {
  // Only update zoomlevel to new level if the tab_level is in sync. This was
  // added because restoring a tab from a session would fire a zoom-update when
  // the document finished loading through
  // ZoomController::DidFinishNavigation().
  if (old_level == tab_zoom_level_ && new_level != tab_zoom_level_) {
    tab_zoom_level_ = new_level;
    ::vivaldi::TabExtData::Get(web_contents())
        ->Set(::vivaldi::TabExtKey::kTabZoom, new_level);
  } else if (!called_host_zoom_ && old_level != tab_zoom_level_) {
    called_host_zoom_ = true;
    // VB-129419: OnZoomChanged triggers SetZoomLevelForTab which triggers
    // OnZoomChanged itself recursively => crash in reentracy guard in
    // zoom::ZoomController::UpdateState(). Reposting to the UI tread to avoid
    // the recursion.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(
            &VivaldiGuestViewContentObserver::SetTemporaryZoomLevelForTab,
            weak_ptr_factory_.GetWeakPtr()));
  }
}

void VivaldiGuestViewContentObserver::SetTemporaryZoomLevelForTab() {
  // Keep called_host_zoom_ set while SetTemporaryZoomLevel synchronously
  // notifies ZoomController observers.
  content::HostZoomMap* host_zoom_map =
      content::HostZoomMap::GetForWebContents(web_contents());
  host_zoom_map->SetTemporaryZoomLevel(
      web_contents()->GetPrimaryMainFrame()->GetGlobalId(), tab_zoom_level_);
  called_host_zoom_ = false;
}

void VivaldiGuestViewContentObserver::PrimaryMainDocumentElementAvailable() {
  GURL url = web_contents()->GetURL();

  if (vivaldi_user_agent::SpoofStableChromiumVersion(url)) {
    vivaldi_user_agent::ScopedVivaldiThreadURL vivaldi_ua(url);

    std::string current_useragent = embedder_support::GetUserAgent();

    std::string current_version =
        vivaldi_user_agent::UpdateChromeFullVersionString(
            version_info::GetMajorVersionNumber());

    std::string script =
        "navigator.appVersion = '" +
        current_useragent.substr(current_useragent.find('/') + 1) +
        "';"
        "navigator.userAgent = '" +
        current_useragent + "';";

    web_contents()->GetPrimaryMainFrame()->AllowInjectingJavaScript();
    web_contents()->GetPrimaryMainFrame()->ExecuteJavaScript(
        base::ASCIIToUTF16(script), base::NullCallback());
  }
}

VivaldiGuestViewContentObserver* VivaldiGuestViewContentObserver::FromTabId(
    content::BrowserContext* browser_context,
    int tab_id,
    std::string* error) {
  content::WebContents* guest_contents =
      VivaldiBrowserComponentWrapper::GetInstance()->GetWebContentsFromTabStrip(
          browser_context, tab_id, error);
  if (!guest_contents) {
    return nullptr;
  }

  VivaldiGuestViewContentObserver* guestcontent_observer =
      VivaldiGuestViewContentObserver::FromWebContents(guest_contents);
  if (!guestcontent_observer) {
    *error = "Failed to lookup VivaldiGuestViewContentObserver for id:" +
             std::to_string(tab_id);
    return nullptr;
  }

  return guestcontent_observer;
}

void VivaldiGuestViewContentObserver::SetShowImages(bool show_images) {
  if (show_images_ == show_images) {
    // Make sure we do not call SetImagesEnabled uneccesary. OnUpdated is called
    // numerous times.
    return;
  }

  show_images_ = show_images;

  // This will loop over all images and show or hide them.
  web_contents()->GetRenderViewHost()->SetImagesEnabled(show_images);
}

void VivaldiGuestViewContentObserver::SetLoadFromCacheOnly(
    bool load_from_cache_only) {
  load_from_cache_only_ = load_from_cache_only;

  blink::RendererPreferences* render_prefs =
      web_contents()->GetMutableRendererPrefs();
  DCHECK(render_prefs);
  render_prefs->serve_resources_only_from_cache = load_from_cache_only;
  web_contents()->GetRenderViewHost()->SetServeResourceFromCacheOnly(
      load_from_cache_only);
}

void VivaldiGuestViewContentObserver::SetMuted(bool mute) {
  mute_ = mute;

  ::vivaldi::TabExtData::Get(web_contents())
      ->Set(::vivaldi::TabExtKey::kVivaldiTabMuted, mute);

  if (mute_ == web_contents()->IsAudioMuted()) {
    // NOTE(andre@vivaldi.com) : contentsettings will not be used if muting
    // reason is set to extension. So only set muting reason to extension when
    // we actually change the muting state. See
    // |SoundContentSettingObserver::MuteOrUnmuteIfNecessary|
    return;
  }
  VivaldiBrowserComponentWrapper::GetInstance()->SetTabAudioMuted(
      web_contents(), mute, TabMutedReason::kExtension,
      ::vivaldi::kVivaldiAppId);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(VivaldiGuestViewContentObserver);

ExtensionFunction::ResponseAction
TabsPrivateGetSendTabToSelfEntriesFunction::Run() {
  using tabs_private::GetSendTabToSelfEntries::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  namespace Results = tabs_private::GetSendTabToSelfEntries::Results;

  std::vector<extensions::vivaldi::tabs_private::SendTabToSelfEntry> list;
  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  if (profile->IsGuestSession()) {
    // There is no SendTabToSelfModel in guest-profiles. Just bail.
    return RespondNow(ArgumentList(Results::Create(list)));
  }

  std::vector<SendTabToSelfEntry*> entries;
  bool ok = VivaldiBrowserComponentWrapper::GetInstance()
                ->GetSendTabToSelfReceivedEntries(profile, entries);
  if (ok) {
    // Copy into list
    for (auto entry : entries) {
      extensions::vivaldi::tabs_private::SendTabToSelfEntry* tmp =
          reinterpret_cast<
              extensions::vivaldi::tabs_private::SendTabToSelfEntry*>(entry);
      // list.push_back(std::move(*tmp)); - could this be possible?
      extensions::vivaldi::tabs_private::SendTabToSelfEntry item;
      item.guid = tmp->guid;
      item.url = tmp->url;
      item.title = tmp->title;
      item.device_name = tmp->device_name;
      item.shared_time = tmp->shared_time;
      list.push_back(std::move(item));
    }
  } else if (!params->silent) {
    // For simplicity we allow to mute this warning. Will happen on startup if
    // we call this function too early. Once the model loads an event is sent
    // to JS and we load again (then without silent set).
    LOG(ERROR) << "SendTabToSelf. Model not ready";
  }

  return RespondNow(ArgumentList(Results::Create(list)));
}

ExtensionFunction::ResponseAction
TabsPrivateDismissSendTabToSelfEntriesFunction::Run() {
  using tabs_private::DismissSendTabToSelfEntries::Params;
  namespace Results = tabs_private::DismissSendTabToSelfEntries::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  VivaldiBrowserComponentWrapper::GetInstance()
      ->DeleteSendTabToSelfReceivedEntries(profile, params->guids);

  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction
TabsPrivateExecSendTabToSelfActionFunction::Run() {
  using tabs_private::ExecSendTabToSelfAction::Params;
  namespace Results = tabs_private::ExecSendTabToSelfAction::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserComponentWrapper* wrapper =
      VivaldiBrowserComponentWrapper::GetInstance();
  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  switch (params->action) {
    case tabs_private::SendTabToSelfAction::kDelete:
      wrapper->DeleteSendTabToSelfReceivedEntries(profile, params->guids);
      break;
    case vivaldi::tabs_private::SendTabToSelfAction::kDismiss:
      wrapper->DismissSendTabToSelfReceivedEntries(profile, params->guids);
      break;
    case vivaldi::tabs_private::SendTabToSelfAction::kNone:
    default:
      break;
  }
  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction
TabsPrivateGetSendTabToSelfTargetsFunction::Run() {
  using tabs_private::GetSendTabToSelfTargets::Params;
  namespace Results = tabs_private::GetSendTabToSelfTargets::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  VivaldiBrowserComponentWrapper* wrapper =
      VivaldiBrowserComponentWrapper::GetInstance();
  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();

  extensions::vivaldi::tabs_private::SendTabToSelfTargets result;
  result.valid = false;

  if (!wrapper->GetSendTabToSelfModelIsReady(profile)) {
    return RespondNow(ArgumentList(Results::Create(result)));
  }

  std::string error;
  content::WebContents* web_contents = wrapper->GetWebContentsFromTabStrip(
      browser_context(), params->tab_id, &error);
  if (!web_contents) {
    return RespondNow(Error(error));
  }

  if (!wrapper->GetSendTabToSelfContentHasSupport(web_contents)) {
    return RespondNow(ArgumentList(Results::Create(result)));
  }

  std::vector<SendTabToSelfTarget*> targets;
  bool ok = wrapper->GetSendTabToSelfTargets(profile, targets);
  if (ok) {
    // Copy into list
    for (auto target : targets) {
      extensions::vivaldi::tabs_private::SendTabToSelfTarget* tmp =
          reinterpret_cast<
              extensions::vivaldi::tabs_private::SendTabToSelfTarget*>(target);
      extensions::vivaldi::tabs_private::SendTabToSelfTarget item;
      item.guid = tmp->guid;
      item.name = tmp->name;
      item.type = tmp->type;
      result.entries.push_back(std::move(item));
    }
    result.valid = true;
  }

  return RespondNow(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction
TabsPrivateSendSendTabToSelfTargetFunction::Run() {
  using tabs_private::SendSendTabToSelfTarget::Params;
  namespace Results = tabs_private::SendSendTabToSelfTarget::Results;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  Profile* profile =
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile();
  VivaldiBrowserComponentWrapper::GetInstance()->SendTabToSelfAddToModel(
      profile, GURL(params->url), params->title, params->guid);

  return RespondNow(ArgumentList(Results::Create()));
}

ExtensionFunction::ResponseAction TabsPrivateUnstackFunction::Run() {
  using tabs_private::Unstack::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    TabStripModel* tab_strip = browser->GetTabStripModel();
    for (tabs::TabInterface* tab : *tab_strip) {
      content::WebContents* contents = tab->GetContents();
      auto* ext_data = TabExtData::Get(contents);
      if (ext_data->GetExtId() == params->id) {
        Unstack(ext_data);
        continue;
      }

      auto group = ext_data->GetGroupId();
      if (group && *group == params->id) {
        Unstack(ext_data);
        continue;
      }
    }
  }

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction TabsPrivateNotifyCollapseFunction::Run() {
  using tabs_private::NotifyCollapse::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::optional<::vivaldi::TabProbe> probe =
      tab_probe::ResolveTabByExtId(params->ext_id);

  if (!probe) {
    return RespondNow(NoArguments());
  }

  TabExtData::Get(probe->contents)
      ->Set(TabExtKey::kCollapsedTab, params->collapsed);

  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
TabsPrivateNotifyActiveWorkspaceFunction::Run() {
  using tabs_private::NotifyActiveWorkspace::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::string error;

  related_tabs::VivaldiSanitizerGuard sanitizer_guard;

  const int target_window_id = params->window_id;
  TabStripModel* target_tab_strip = nullptr;
  BrowserWindowInterface* target_browser = nullptr;

  std::vector<int> tabs;

  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    TabStripModel* tab_strip = browser->GetTabStripModel();
    sanitizer_guard.Insert(tab_strip);
  }

  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    TabStripModel* tab_strip = browser->GetTabStripModel();

    int window_id = browser->GetSessionID().id();
    if (window_id == target_window_id) {
      target_tab_strip = tab_strip;
      target_browser = browser;
      continue;
    }

    if (params->workspace_id == 0) {
      continue;
    }

    for (tabs::TabInterface* tab : *tab_strip) {
      content::WebContents* contents = tab->GetContents();
      std::optional<double> workspace_id =
          TabExtData::Get(contents)->GetWorkspaceId();
      if (workspace_id && *workspace_id == params->workspace_id) {
        int tab_id =
            VivaldiBrowserComponentWrapper::GetInstance()->GetTabId(contents);
        tabs.push_back(tab_id);
      }
    }
  }

  if (!target_tab_strip || !target_browser) {
    LOG(INFO) << "target tabstrip not found";
    return RespondNow(NoArguments());
  }

  int index = 0;
  if (!tabs.empty()) {
    for (int tab_id : tabs) {
      int inserted_index = extensions::VivaldiMoveTabToWindow(
          this, tab_id, target_browser, index, kAllowOtherWindowTypes, &error);
      if (inserted_index < 0) {
        LOG(ERROR) << "cant't move tab: " << tab_id << "; " << error;
        continue;
      }
      index++;
    }
  }

  target_tab_strip->SetActiveWorkspace(params->workspace_id);
  return RespondNow(NoArguments());
}

// WARNING - Even if it looks we can use the TabProbe from the TabsMotionHelper
// here and safe some loops, this method moves the tabs. Index in the cached
// probes could become inconsistent and then we may wonder, where the tabs are
// actually landing.
bool TabsPrivateMoveFunction::MoveTab(int tab_id,
                                      int new_index,
                                      const std::optional<int>& window_id,
                                      std::string* error) {
  WindowController* source_window = nullptr;
  WebContents* contents = nullptr;
  int tab_index = -1;
  if (!tabs_internal::GetTabById(
          tab_id, browser_context(), include_incognito_information(),
          &source_window, &contents, &tab_index, error) ||
      !source_window) {
    return false;
  }

  if (DevToolsWindow::IsDevToolsWindow(contents)) {
    *error = tabs_constants::kNotAllowedForDevToolsError;
    return false;
  }

  // Don't let the extension move the tab if the user is dragging tabs.
  if (!ExtensionTabUtil::IsTabStripEditable(
          *Profile::FromBrowserContext(browser_context()))) {
    *error = ExtensionTabUtil::kTabStripNotEditableError;
    return false;
  }

  if (window_id && *window_id != ExtensionTabUtil::GetWindowIdOfTab(contents)) {
    WindowController* target_controller =
        ExtensionTabUtil::GetControllerFromWindowID(
            ChromeExtensionFunctionDetails(this), *window_id, error);
    if (!target_controller) {
      return false;
    }

    BrowserWindowInterface* target_browser = target_controller->GetBrowser();

    int inserted_index = extensions::VivaldiMoveTabToWindow(
        this, tab_id, target_browser, new_index, kAllowOtherWindowTypes, error);
    if (inserted_index < 0) {
      return false;
    }

    return true;
  }

  // Perform a simple within-window move.
  // Clamp move location to the last position.
  // This is ">=" because the move must be to an existing location.
  // -1 means set the move location to the last position.
  TabStripModel* source_tab_strip =
      source_window->GetBrowser()->tab_strip_model();
  if (new_index >= source_tab_strip->count() || new_index < 0) {
    new_index = source_tab_strip->count() - 1;
  }

  if (new_index != tab_index) {
    source_tab_strip->MoveWebContentsAt(tab_index, new_index, false);
  }

  return true;
}

ExtensionFunction::ResponseAction TabsPrivateMoveFunction::ErrorMoveResponse(
    const std::string& message) {
  vivaldi::tabs_private::VivaldiTabsMoveResult result;
  namespace Results = tabs_private::Move::Results;
  result.success = false;
  result.message = message;
  return RespondNow(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction TabsPrivateMoveFunction::Run() {
  namespace Results = tabs_private::Move::Results;
  using tabs_private::VivaldiTabsMoveResult;
  using tabs_private::Move::Params;
  using ::vivaldi::TabsMotionHelper;

  const bool verbose = false;

  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  TabsMotionHelper::LocalParams local;
  std::string error_message;
  if (!ToLocalParams(*params, &local, &error_message)) {
    return ErrorMoveResponse(error_message);
  }

  auto helper_or_error = TabsMotionHelper::Create(local, verbose);
  if (!helper_or_error.has_value()) {
    const auto& error = helper_or_error.error();
    if (verbose) {
      TabsMotionHelper::Dump(error);
    }
    return ErrorMoveResponse(error.error_message);
  }

  const TabsMotionHelper& helper = *helper_or_error.value();

  // Debug output
  if (verbose) {
    TabsMotionHelper::Dump(helper.GetDiagnostics());
  }

  // This function is responsible, disable the tab-strip sanitizer.
  related_tabs::VivaldiSanitizerGuard sanitizer_guard;
  sanitizer_guard.Insert(helper.GetTargetTabStrip());

  for (const ::vivaldi::TabProbe& probe : helper.GetExpandedProbes()) {
    sanitizer_guard.Insert(probe.tab_strip_model);
  }

  std::optional<double> target_workspace_id = helper.GetTargetWorkspaceId();
  for (auto& move : helper.GetMoves()) {
    if (target_workspace_id) {
      TabExtData::Get(move.contents)
          ->Set(TabExtKey::kWorkspaceId, *target_workspace_id);
    } else {
      TabExtData::Get(move.contents)->Remove(TabExtKey::kWorkspaceId);
    }
  }

  // Only the initial (not expanded) tabs reparens. The childen
  // move together with their parents.
  if (helper.ShouldReparent()) {
    for (auto& info : helper.GetTabProbes()) {
      auto* ext_data = TabExtData::Get(info.contents);
      if (helper.GetReparentId()) {
        ext_data->Set(::vivaldi::TabExtKey::kParentExtId,
                      *helper.GetReparentId());
      } else {
        ext_data->Remove(::vivaldi::TabExtKey::kParentExtId);
      }
    }
  }

  if (helper.Has(TabMotionTweaks::kUntile)) {
    for (const ::vivaldi::TabProbe& info : helper.GetExpandedProbes()) {
      TabExtData* ext_data = TabExtData::Get(info.contents);
      ext_data->Remove(::vivaldi::TabExtKey::kTiling);
    }
  }

  if (helper.Has(TabMotionTweaks::kOn) && helper.SuggestGroup()) {
    for (const ::vivaldi::TabProbe& info : helper.GetExpandedProbes()) {
      helper.ConfigureGroup(info);
    }
    std::optional<::vivaldi::TabProbe> probe = helper.GetTargetProbe();
    if (probe) {
      helper.ConfigureGroup(*probe);
    }
  } else {
    for (const ::vivaldi::TabProbe& info : helper.GetExpandedProbes()) {
      TabExtData* ext_data = TabExtData::Get(info.contents);

      if (helper.Has(TabMotionTweaks::kUngroup)) {
        ext_data->Ungroup();
        continue;
      }

      auto current_group = ext_data->GetGroupId();
      if (helper.Has(TabMotionTweaks::kStripUp) &&
          !helper.Has(TabMotionTweaks::kOn)) {
        if (current_group && !helper.IsEntireGroupMoving(*current_group)) {
          ext_data->Ungroup();
        }
        continue;
      }

      if (helper.SuggestGroup()) {
        helper.ConfigureGroup(info);
        continue;
      }

      if (!current_group)
        continue;

      if (helper.IsEntireGroupMoving(*current_group)) {
        continue;
      }
      ext_data->Ungroup();
    }

    if (helper.Has(TabMotionTweaks::kOn) && helper.SuggestGroup()) {
      std::optional<::vivaldi::TabProbe> probe = helper.GetTargetProbe();
      if (probe) {
        helper.ConfigureGroup(*probe);
      }
    }
  }

  // Perform the planed moves.
  // -------------------------
  // NOTE: We set the ext-data on the moving tabs first and only then move them.
  // This may look slightly counterintuitive (attributes first, actual move
  // second), but it is required due to the order of JS events. PageStore must
  // update the ext-data before the CHROME_TABS_REMOVED event. Otherwise,
  // detached tabs are not updated while being moved between windows, because
  // PageStore no longer tracks them between the REMOVE and CREATE events. The
  // correct event order for moving tabs should be:
  //  UPDATE → REMOVE → CREATE
  // However, when the tabs are moved first, the actual event order becomes:
  //  REMOVE → UPDATE → CREATE
  for (auto& move : helper.GetMoves()) {
    std::string error;
    if (!MoveTab(move.id, move.insert_index, helper.GetWindowId(), &error)) {
      return ErrorMoveResponse(error);
    }
  }

  // preserve-group tweak causes the function does not touch the groups at all.
  // However, we must keep the groups consistent. The particular case that may
  // occure is a "group split": [ g g x g g ]
  //
  // This coud be theoretically wrapped into `if
  // (helper.Has(TabMotionTweaks::kPreserveGroup))` condition since
  // tabsPrivate.move is not supposed to split the groups otherwise.
  ::vivaldi::SanitizeGroupSplit(helper.GetTargetTabStrip());

  VivaldiTabsMoveResult result;
  result.success = true;
  result.group = helper.GetNewGroupId();

  return RespondNow(ArgumentList(Results::Create(result)));
}

ExtensionFunction::ResponseAction TabsPrivateSetGroupPropertiesFunction::Run() {
  namespace ext_helper = ::vivaldi::ext_data_helper;
  namespace Results = tabs_private::SetGroupProperties::Results;
  using tabs_private::SetGroupProperties::Params;

  std::optional<Params> call_params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(call_params);

  auto& params = call_params->ext_data;

  if (params.group_title) {
    ext_helper::SetGroupTitle(params.group_ext_id, params.group_title);
  }
  if (params.group_color) {
    ext_helper::SetGroupColor(params.group_ext_id, params.group_color);
  }

  return RespondNow(ArgumentList(Results::Create("ok")));
}

ExtensionFunction::ResponseAction TabsPrivateGetGroupExtIdFunction::Run() {
  namespace Results = tabs_private::GetGroupExtId::Results;
  using tabs_private::GetGroupExtId::Params;
  std::optional<Params> params = Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  std::optional<int> group_id;
  std::optional<std::string> ext_id;
  auto* mapper = ::vivaldi::StackGroupMapperFactory::GetForBrowserContext(
      browser_context());

  if (params->group_id.as_integer) {
    group_id = *params->group_id.as_integer;
    ext_id = mapper->GetStackId(*group_id);
  }

  if (params->group_id.as_string) {
    ext_id = *params->group_id.as_string;
    group_id = mapper->StackIdToGroupId(*ext_id);
  }

  if (!ext_id || !group_id) {
    return RespondNow(Error("Not found"));
  }

  tabs_private::GroupDescriptor descr;

  descr.ext_id = *ext_id;
  descr.group_id = *group_id;

  return RespondNow(ArgumentList(Results::Create(descr)));
}

}  // namespace extensions
