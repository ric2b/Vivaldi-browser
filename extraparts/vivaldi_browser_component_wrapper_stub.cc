// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#include "extraparts/vivaldi_browser_component_wrapper_stub.h"

#include "base/no_destructor.h"
#include "components/security_state/core/security_state.h"
#include "content/public/browser/web_contents.h"
#include "extensions/vivaldi_browser_component_wrapper.h"
#include "ui/gfx/geometry/point.h"
#include "url/gurl.h"

namespace vivaldi {
namespace {

// Vivaldi VAB-12623: The real wrapper lives in the extension APIs, which are
// not built on Android. Everything here returns an empty or default value.
class BrowserComponentWrapperStub : public VivaldiBrowserComponentWrapper {
 public:
  void AddContentSettingChangeObserver(
      content::BrowserContext* context,
      ContentSettingChangedBridge::Observer* observer) override {}
  void RemoveContentSettingChangeObserver(
      content::BrowserContext* context,
      ContentSettingChangedBridge::Observer* observer) override {}
  void AddTabResourceUsageObserver(
      TabResourceUsageCollectorBridge::Observer* observer) override {}
  void RemoveTabResourceUsageObserver(
      TabResourceUsageCollectorBridge::Observer* observer) override {}
  void AddExtensionActionDispatcherObserver(
      content::BrowserContext* context,
      ExtensionActionDispatcherBridge::Observer* observer) override {}
  void RemoveExtensionActionDispatcherObserver(
      content::BrowserContext* context,
      ExtensionActionDispatcherBridge::Observer* observer) override {}
  int BrowserListGetCount() override { return 0; }
  bool BrowserListHasActive(Profile* profile) override { return false; }
  void BrowserListInitVivaldiCommandState() override {}
  BrowserWindowInterface* FindBrowserWithTab(
      content::WebContents* tab) override {
    return nullptr;
  }
  BrowserWindowInterface* FindLastActiveBrowserWithProfile(
      Profile* profile) override {
    return nullptr;
  }
  void BrowserDoCloseContents(content::WebContents* tab) override {}
  BrowserWindowInterface* FindBrowserForEmbedderWebContents(
      content::WebContents* web_contents) override {
    return nullptr;
  }
  void ShowExtensionErrorDialog(
      BrowserWindowInterface* browser,
      extensions::ExternalInstallError* error) override {}
  void EnsureTabDialogsCreated(content::WebContents* web_contents) override {}
  content::WebContents* BrowserAddNewContents(
      BrowserWindowInterface*,
      content::WebContents* source,
      std::unique_ptr<content::WebContents> new_contents,
      const GURL& target_url,
      WindowOpenDisposition disposition,
      const blink::mojom::WindowFeatures& window_features,
      bool user_gesture,
      bool* was_blocked) override {
    return nullptr;
  }
  content::WebContents* WebViewGuestOpenUrlFromTab(
      content::WebContents* guest_webcontents,
      content::WebContents* source,
      const content::OpenURLParams& params) override {
    return nullptr;
  }
  bool HandleNonNavigationAboutURL(const GURL& url,
                                   content::WebContents* webcontents) override {
    return false;
  }
  int GetContentSetting(
      content::WebContents* contents,
      const GURL& primary_url,
      const GURL& secondary_url,
      content_settings::mojom::ContentSettingsType content_type) override {
    return 0;
  }
  void SetContentSettingCustomScope(
      content::WebContents* contents,
      bool allow,
      const ContentSettingsPattern& primary_pattern,
      const ContentSettingsPattern& secondary_pattern,
      content_settings::mojom::ContentSettingsType content_type,
      int setting) override {}
  void ProcessMediaAccessRequest(
      content::WebContents* web_contents,
      const content::MediaStreamRequest& request,
      content::MediaResponseCallback callback,
      const extensions::Extension* extension) override {}
  bool CheckMediaAccessPermission(content::RenderFrameHost* render_frame_host,
                                  const url::Origin& security_origin,
                                  blink::mojom::MediaStreamType type) override {
    return false;
  }
  std::vector<Profile*> GetLoadedProfiles() override { return {}; }
  void CloseAllDevtools() override {}
  void AttemptRestart() override {}
  void UpdateFromSystemSettings(content::WebContents* contents) override {}
  std::string GetDefaultContentSetting(content::BrowserContext* context,
                                       std::string content_setting) override {
    return {};
  }
  void SetDefaultContentSetting(content::BrowserContext* context,
                                std::string content_setting,
                                std::string default_setting) override {}
  void SetContentSettingCustomScope(
      content::BrowserContext* context,
      std::string primary_pattern_string,
      std::string secondary_pattern_string,
      std::string content_type_string,
      std::string content_setting_string) override {}
  BrowserWindowInterface* GetWorkspaceBrowser(
      const double workspace_id) override {
    return nullptr;
  }
  content::WebContents* GetFollowerTab(
      BrowserWindowInterface* browser,
      const std::string follower_ext_id) override {
    return nullptr;
  }
  int CountTabsInWorkspace(TabStripModel* tab_strip,
                           const double workspace_id) override {
    return 0;
  }
  VivaldiBrowserWindow* FindWindowForEmbedderWebContents(
      content::WebContents* contents) override {
    return nullptr;
  }
  VivaldiBrowserWindow* VivaldiBrowserWindowFromId(int id) override {
    return nullptr;
  }
  VivaldiBrowserWindow* VivaldiBrowserWindowFromBrowser(
      BrowserWindowInterface* browser) override {
    return nullptr;
  }
  int WindowPrivateCreate(
      Profile* profile,
      extensions::vivaldi::window_private::WindowType param_window_type,
      ui::mojom::WindowShowState window_state,
      const gfx::Rect& window_bounds,
      const std::string& window_key,
      const std::string& viv_ext_data,
      const std::string& tab_url,
      base::OnceCallback<void(VivaldiBrowserWindow* window)> callback)
      override {
    return 0;
  }
  BrowserWindowInterface* FindBrowserByWindowId(int32_t window_id) override {
    return nullptr;
  }
  BrowserWindowInterface* FindBrowserWindowInterfaceByWindowId(
      int32_t window_id) override {
    return nullptr;
  }
  content::WebContents* FindActiveTabContentsInThisProfile(
      content::BrowserContext* context) override {
    return nullptr;
  }
  void UpdateMuting(content::WebContents* active_web_contents,
                    vivaldiprefs::TabsAutoMutingValues mute_rule) override {}
  int GetTabId(content::WebContents* contents) override { return 0; }
  int GetWindowIdOfTab(content::WebContents* contents) override { return 0; }
  void HandleDetachedTabForWebPanel(int tab_id) override {}
  content::WebContents* GetWebContentsFromTabStrip(
      content::BrowserContext* browser_context,
      int tab_id,
      std::string* error) override {
    return nullptr;
  }
  void DoBeforeUnloadFired(content::WebContents* web_contents,
                           bool proceed,
                           bool* proceed_to_fire_unload) override {}
  void GetTabPerformanceData(content::WebContents* web_contents,
                             uint64_t& memory_usage) override {}
  void LoadTabContentsIfNecessary(content::WebContents* web_contents) override {
  }
  std::vector<tabs::TabAlert> GetTabAlertStatesForContents(
      content::WebContents* contents) override {
    return {};
  }
  std::unique_ptr<translate::TranslateUIDelegate> GetTranslateUIDelegate(
      content::WebContents* web_contents,
      std::string& original_language,
      std::string& target_language) override {
    return nullptr;
  }
  void RevertTranslation(content::WebContents* web_contents) override {}
  void ActivateWebContentsInTabStrip(
      content::WebContents* web_contents) override {}
  bool ShowGlobalError(content::BrowserContext* context,
                       int command_id,
                       int window_id) override {
    return false;
  }
  bool GetGlobalErrors(content::BrowserContext* context,
                       std::vector<ExtensionInstallError*>& jserrors) override {
    return false;
  }
  void AddGuestToTabStripModel(content::WebContents* source_content,
                               content::WebContents* guest_content,
                               int windowId,
                               bool activePage,
                               bool inherit_opener,
                               bool is_extension_host) override {}
  bool ExtensionTabUtilGetTabById(int tab_id,
                                  content::BrowserContext* browser_context,
                                  bool include_incognito,
                                  content::WebContents** contents) override {
    return false;
  }
  bool ExtensionTabUtilGetTabById(int tab_id,
                                  content::BrowserContext* browser_context,
                                  bool include_incognito,
                                  extensions::WindowController** out_window,
                                  content::WebContents** contents,
                                  int* out_tab_index) override {
    return false;
  }
  int ExtensionTabUtilGetTabId(const content::WebContents* contents) override {
    return 0;
  }
  bool TopSitesFactoryUpdateNow(
      content::BrowserContext* browser_context) override {
    return false;
  }
  void TopSitesFactoryAddObserver(
      content::BrowserContext* browser_context,
      history::TopSitesObserver* observer) override {}
  void TopSitesFactoryRemoveObserver(
      content::BrowserContext* browser_context,
      history::TopSitesObserver* observer) override {}
  bookmarks::BookmarkModel* GetBookmarkModelForBrowserContext(
      content::BrowserContext* browser_context) override {
    return nullptr;
  }
  const bookmarks::BookmarkNode* GetBookmarkNodeByID(
      bookmarks::BookmarkModel* model,
      int64_t id) override {
    return nullptr;
  }
  bool GetControllerFromWindowID(ExtensionFunction* function,
                                 int window_id,
                                 extensions::WindowController** out_controller,
                                 std::string* error) override {
    return false;
  }
  void LoadViaLifeCycleUnit(content::WebContents* contents) override {}
  bool SetTabAudioMuted(content::WebContents* contents,
                        bool mute,
                        TabMutedReason reason,
                        const std::string& extension_id) override {
    return false;
  }
  void NavigationStateChanged(VivaldiBrowserWindow* window,
                              content::WebContents* web_contents,
                              int changed_flags) override {}
  bool GetSendTabToSelfContentHasSupport(
      content::WebContents* web_contents) override {
    return false;
  }
  bool GetSendTabToSelfModelIsReady(Profile* profile) override { return false; }
  bool GetSendTabToSelfReceivedEntries(
      Profile* profile,
      std::vector<SendTabToSelfEntry*>& items) override {
    return false;
  }
  bool DeleteSendTabToSelfReceivedEntries(
      Profile* profile,
      std::vector<std::string> guids) override {
    return false;
  }
  bool DismissSendTabToSelfReceivedEntries(
      Profile* profile,
      std::vector<std::string> guids) override {
    return false;
  }
  bool GetSendTabToSelfTargets(
      Profile* profile,
      std::vector<SendTabToSelfTarget*>& items) override {
    return false;
  }
  bool SendTabToSelfAddToModel(Profile* profile,
                               GURL url,
                               std::string title,
                               std::string guid) override {
    return false;
  }
  extensions::DevtoolsConnectorItem* ConnectDevToolsWindow(
      content::BrowserContext* browser_context,
      int tab_id,
      content::WebContents* inspected_contents,
      content::WebContentsDelegate* delegate) override {
    return nullptr;
  }
  content::WebContents*
  DevToolsWindowGetDevtoolsWebContentsForInspectedWebContents(
      content::WebContents* contents) override {
    return nullptr;
  }
  content::WebContents* DevToolsWindowGetInTabWebContents(
      content::WebContents* inspected_web_contents,
      DevToolsContentsResizingStrategy* out_strategy) override {
    return nullptr;
  }
  void HandleRegisterHandlerRequest(
      content::WebContents* web_contents,
      custom_handlers::ProtocolHandler* handler) override {}
  bool IsProtocolHandlerAlreadyDecided(content::WebContents* web_contents,
                                       const std::string& protocol,
                                       const GURL& url) override {
    return false;
  }
  void AddRegistryHandlerPermissionRequest(
      content::RenderFrameHost* requesting_frame,
      const custom_handlers::ProtocolHandler& handler) override {}
  void SetOrRollbackProtocolHandler(content::WebContents* web_contents,
                                    bool allow) override {}
  extensions::VivaldiPrivateTabObserver*
  VivaldiPrivateTabObserverFromWebContents(
      content::WebContents* contents) override {
    return nullptr;
  }
  std::string GetShortcutText(content::BrowserContext* browser_context,
                              extensions::ExtensionAction* action) override {
    return {};
  }
  bool HasBrowserShortcutPriority(Profile* profile, GURL url) override {
    return false;
  }
  content::WebContents* GetActiveWebContents(
      content::BrowserContext* browser_context,
      int32_t window_id) override {
    return nullptr;
  }
  std::unique_ptr<content::EyeDropper> OpenEyeDropper(
      content::RenderFrameHost* frame,
      content::EyeDropperListener* listener) override {
    return nullptr;
  }
  content::PictureInPictureResult EnterPictureInPicture(
      content::WebContents* web_contents) override {
    return {};
  }
  void ExitPictureInPicture() override {}
  void ShowRepostFormWarningDialog(content::WebContents* source) override {}
  void AllowRunningInsecureContent(
      content::WebContents* web_contents) override {}
  void TaskManagerCreateForTabContents(
      content::WebContents* web_contents) override {}
  void PageSpecificContentSettingsCreateForTabContents(
      content::WebContents* web_contents) override {}
  void CreateWebNavigationTabObserver(
      content::WebContents* web_contents) override {}

  BrowserWebContentsDelegate* GetBrowserWebContentsDelegate(
      BrowserWindowInterface* browser) override {
    return nullptr;
  }

  security_state::SecurityLevel VivaldiGetBrowserSecurityLevel(
      content::WebContents* web_contents) override {
    return security_state::NONE;
  }

  std::unique_ptr<security_state::VisibleSecurityState>
  VivaldiGetBrowserVisibleSecurityState(
      content::WebContents* web_contents) override {
    return nullptr;
  }

  security_state::MaliciousContentStatus VivaldiGetBrowserMaliciousContentStatus(
      content::WebContents* web_contents) override {
    return security_state::MALICIOUS_CONTENT_STATUS_NONE;
  }

  void OpenExtensionOptionPage(const extensions::Extension* extension,
                               BrowserWindowInterface* browser) override {}
  const std::vector<std::unique_ptr<extensions::MenuItem>>*
  GetExtensionMenuItems(content::BrowserContext* context,
                        std::string id) override {
    return nullptr;
  }
  bool ExecuteCommandMenuItem(content::BrowserContext* browser_context,
                              std::string extension_id,
                              int32_t window_id,
                              std::string menu_id) override {
    return false;
  }
  void VivaldiForBrowserShowWebsiteSettingsAt(
      BrowserWindowInterface* browser,
      Profile* profile,
      content::WebContents* web_contents,
      const GURL& url,
      gfx::Point pos) override {}

  void SetFullscreen(BrowserWindowInterface* browser,
                     bool enable,
                     int64_t display_id)
      override {}
};

}  // namespace

void CreateBrowserComponentWrapperStub() {
  static base::NoDestructor<BrowserComponentWrapperStub> stub;
  VivaldiBrowserComponentWrapper::SetInstance(stub.get());
}

}  // namespace vivaldi
