// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

// VB-131312: Roundtrip tests for media (microphone/camera) permissions
// through the Vivaldi permission handler chain.
//
// Vivaldi does not use Chromium's native permission UI. Media permission
// requests must flow through:
//
//   MediaStreamDevicePermissionContext::DecidePermission
//     -> ContentSettingPermissionContextBase::DecidePermission
//     -> PermissionRequestManager::AddRequest
//     -> PermissionRequestManager::VivaldiHandleAddRequest (Vivaldi hook)
//     -> vivaldi::permissions::HandlePermissionRequest
//     -> VivaldiPermissionHandlerBase::HandlePermissionRequest
//     -> SitePermissionsAPI -> JS permission prompt
//
// The upstream CL b971da6d5a2ba added a DecidePermission override that
// decided <webview>/extension-page media requests before they reached
// PermissionRequestManager, silently bypassing the Vivaldi JS prompt
// (microphone requests were auto-granted). The fix (chromium, "VB-131312
// disable autogrant via extension registry for media permissions") skips
// that short-circuit when the Vivaldi routing is active (vivaldi::
// IsVivaldiRunning() || vivaldi::ForcedVivaldiRunning()).
//
// This file clones the fixture from the chromium-tree test
// chrome/browser/media/webrtc/media_stream_device_permission_context_unittest.cc
// (kept pristine so it survives bumps) and verifies, with a fake at the
// Vivaldi handoff boundary (VivaldiPermissionHandlerBase, which
// self-registers through its constructor exactly like the real
// VivaldiPermissionHandlerImpl):
//
//   1. A mic/camera request is NOT decided upstream: it is forwarded to
//      the Vivaldi handler and stays pending.
//   2. Answering "allow" (as the JS UI would, via
//      sitePermissions.respondToPermissionRequest) grants the request: the
//      renderer-side callback observes GRANTED and the decision is
//      persisted.
//   3. Answering "deny" denies the request: the
//      renderer-side callback observes DENIED.
//   4. The Vivaldi hook sits in PermissionRequestManager::AddRequest and
//      intercepts every permission type, so the same forwarding contract
//      (request reaches the handler with the right RequestType, stays
//      pending, and the handler's allow/deny answer propagates to the
//      decision callback) is verified for a set of other permission
//      types at the manager level.

#include "chrome/browser/media/webrtc/media_stream_device_permission_context.h"

#include "app/vivaldi_apptools.h"
#include "app/vivaldi_constants.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/clipboard/chrome_clipboard_permission_context_delegate.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/guest_view/chrome_guest_view_manager_delegate.h"
#include "chrome/browser/notifications/notification_permission_context.h"
#include "chrome/test/base/chrome_render_view_host_test_harness.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/guest_view/browser/guest_view_base.h"
#include "components/guest_view/browser/guest_view_manager.h"
#include "components/permissions/contexts/clipboard_permission_context_delegate.h"
#include "components/permissions/contexts/clipboard_read_write_permission_context.h"
#include "components/permissions/contexts/geolocation_permission_context.h"
#include "components/permissions/contexts/midi_sysex_permission_context.h"
#include "components/permissions/permission_decision.h"
#include "components/permissions/permission_prompt_decision.h"
#include "components/permissions/permission_request.h"
#include "components/permissions/permission_request_data.h"
#include "components/permissions/permission_request_id.h"
#include "components/permissions/request_type.h"
#include "components/permissions/vivaldi_permission_handler_base.h"
#include "content/public/browser/permission_descriptor_util.h"
#include "content/public/browser/permission_result.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_features.h"
#include "content/public/test/web_contents_tester.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "extensions/browser/guest_view/web_view/web_view_permission_helper.h"
#include "extensions/browser/process_map.h"
#include "extensions/browser/renderer_startup_helper.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/mojom/permissions/permission_status.mojom.h"
#include "url/origin.h"

#include <optional>
#include <string>

#if !BUILDFLAG(IS_ANDROID)
#include "components/permissions/permission_request_manager.h"
#endif

namespace {

using PermissionStatus = blink::mojom::PermissionStatus;

// Cloned from media_stream_device_permission_context_unittest.cc.
class TestPermissionContext : public MediaStreamDevicePermissionContext {
 public:
  TestPermissionContext(Profile* profile,
                        const ContentSettingsType content_settings_type)
      : MediaStreamDevicePermissionContext(profile, content_settings_type) {}

  ~TestPermissionContext() override = default;
};

// Fake Vivaldi permission handler at the Vivaldi handoff boundary.
//
// A constructed instance self-registers as the process-wide handler (see
// VivaldiPermissionHandlerBase), exactly like the real
// VivaldiPermissionHandlerImpl does at Vivaldi startup. From this point on
// the fake models what the real handler plus the JS UI do: take ownership
// of the request while the user decides, then later answer with
// RespondGranted()/RespondDenied(), mirroring
// SitePermissionsAPI::RespondToPermissionRequest.
class TestVivaldiPermissionHandler
    : public vivaldi::permissions::VivaldiPermissionHandlerBase {
 public:
  // VivaldiPermissionHandlerBase:
  bool HandlePermissionRequest(
      const content::GlobalRenderFrameHostId& source_frame_id,
      std::unique_ptr<permissions::PermissionRequest>& request) override {
    called_ = true;
    source_frame_id_ = source_frame_id;
    request_type_ = request->request_type();

    // Model the real handler taking ownership while the JS UI decides.
    request_ = std::move(request);
    return true;
  }

  // Models the JS UI answering "allow" (CONTENT_SETTING_ALLOW).
  void RespondGranted() {
    if (request_) {
      request_->PermissionGranted(std::monostate(),
                                  /*is_one_time=*/false);
    }
  }

  // Models the JS UI answering "deny" (CONTENT_SETTING_BLOCK).
  void RespondDenied() {
    if (request_) {
      request_->PermissionDenied();
    }
  }

  bool called() const { return called_; }
  bool has_pending_request() const { return request_ != nullptr; }
  content::GlobalRenderFrameHostId source_frame_id() const {
    return source_frame_id_;
  }
  permissions::RequestType request_type() const { return request_type_; }

 private:
  bool called_ = false;
  content::GlobalRenderFrameHostId source_frame_id_;
  // Only valid after called() is true.
  permissions::RequestType request_type_;
  std::unique_ptr<permissions::PermissionRequest> request_;
};

// Cloned from MediaStreamDevicePermissionContextTests in the chromium tree
// (chrome/browser/media/webrtc/media_stream_device_permission_context_unittest.cc).
class VivaldiMediaStreamPermissionContextTests
    : public ChromeRenderViewHostTestHarness {
 public:
  VivaldiMediaStreamPermissionContextTests(
      const VivaldiMediaStreamPermissionContextTests&) = delete;
  VivaldiMediaStreamPermissionContextTests& operator=(
      const VivaldiMediaStreamPermissionContextTests&) = delete;

 protected:
  VivaldiMediaStreamPermissionContextTests() = default;

  // ChromeRenderViewHostTestHarness:
  void SetUp() override {
    // The Vivaldi routing is active when vivaldi::IsVivaldiRunning() ||
    // vivaldi::ForcedVivaldiRunning() (see
    // PermissionRequestManager::VivaldiHandleAddRequest). Some test
    // environments report Vivaldi as already running; force the side
    // channel so the routing is active in either case. These tests must
    // exercise the Vivaldi routing.
    vivaldi::ForceVivaldiRunning(true);
    EXPECT_TRUE(vivaldi::ForcedVivaldiRunning());

    ChromeRenderViewHostTestHarness::SetUp();
#if !BUILDFLAG(IS_ANDROID)
    permissions::PermissionRequestManager::CreateForWebContents(web_contents());
#endif
  }

  void TearDown() override {
    // Restore the unit test default (non-Vivaldi) for other tests.
    vivaldi::ForceVivaldiRunning(false);

    ChromeRenderViewHostTestHarness::TearDown();
  }

  // Returns the content setting persisted for the test origin, for
  // |content_settings_type|.
  ContentSetting GetContentSetting(ContentSettingsType content_settings_type) {
    const GURL origin("https://www.example.com");
    return HostContentSettingsMapFactory::GetForProfile(profile())
        ->GetContentSetting(origin.DeprecatedGetOriginAsURL(),
                            origin.DeprecatedGetOriginAsURL(),
                            content_settings_type);
  }
};

// A microphone request must be forwarded to the Vivaldi permission handler
// and must stay pending. This is the VB-131312 regression: the upstream
// DecidePermission override used to auto-grant/decide the request before it
// ever reached PermissionRequestManager.
TEST_F(VivaldiMediaStreamPermissionContextTests,
       VivaldiMicrophoneRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  const GURL origin("https://www.example.com");
  content::WebContentsTester::For(web_contents())->NavigateAndCommit(origin);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_MIC);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::AUDIO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin, origin);

  bool callback_called = false;
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called, content::PermissionResult result) {
            *callback_called = true;
          },
          &callback_called));

  // The request reached the Vivaldi handoff, not an upstream decider.
  EXPECT_TRUE(permission_handler.called());
  EXPECT_EQ(main_rfh()->GetGlobalId(), permission_handler.source_frame_id());
  EXPECT_EQ(permissions::RequestType::kMicStream,
            permission_handler.request_type());

  // The request remains pending for the JavaScript UI; Chromium must not
  // auto-approve it.
  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(callback_called);
  EXPECT_EQ(CONTENT_SETTING_ASK,
            GetContentSetting(ContentSettingsType::MEDIASTREAM_MIC));
}

// Same as the microphone test, but for the camera.
TEST_F(VivaldiMediaStreamPermissionContextTests,
       VivaldiCameraRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  const GURL origin("https://www.example.com");
  content::WebContentsTester::For(web_contents())->NavigateAndCommit(origin);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_CAMERA);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::VIDEO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin, origin);

  bool callback_called = false;
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called, content::PermissionResult result) {
            *callback_called = true;
          },
          &callback_called));

  EXPECT_TRUE(permission_handler.called());
  EXPECT_EQ(main_rfh()->GetGlobalId(), permission_handler.source_frame_id());
  EXPECT_EQ(permissions::RequestType::kCameraStream,
            permission_handler.request_type());

  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(callback_called);
  EXPECT_EQ(CONTENT_SETTING_ASK,
            GetContentSetting(ContentSettingsType::MEDIASTREAM_CAMERA));
}

// Full roundtrip, allow direction: the request is forwarded to the Vivaldi
// handler, the (JS UI side) response is "allow", and the renderer-side
// callback observes the grant. The decision is persisted as well, just like
// SitePermissionsAPI::RespondToPermissionRequest does in production.
TEST_F(VivaldiMediaStreamPermissionContextTests,
       VivaldiMicrophoneRequestAllowIsGranted) {
  TestVivaldiPermissionHandler permission_handler;

  const GURL origin("https://www.example.com");
  content::WebContentsTester::For(web_contents())->NavigateAndCommit(origin);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_MIC);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::AUDIO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin, origin);

  bool callback_called = false;
  content::PermissionResult result(
      PermissionStatus::ASK, content::PermissionStatusSource::UNSPECIFIED);
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called, content::PermissionResult* result,
             content::PermissionResult decided) {
            *callback_called = true;
            *result = decided;
          },
          &callback_called, &result));

  // Still pending until the JS UI answers.
  EXPECT_TRUE(permission_handler.called());
  EXPECT_FALSE(callback_called);

  // The JS UI answers "allow".
  permission_handler.RespondGranted();

  EXPECT_TRUE(callback_called);
  EXPECT_EQ(PermissionStatus::GRANTED, result.status);
  EXPECT_EQ(CONTENT_SETTING_ALLOW,
            GetContentSetting(ContentSettingsType::MEDIASTREAM_MIC));
}

// Full roundtrip, deny direction (fresh request): the request is forwarded
// to the Vivaldi handler, the (JS UI side) response is "deny", and the
// renderer-side callback observes the denial.
TEST_F(VivaldiMediaStreamPermissionContextTests,
       VivaldiMicrophoneRequestDenyIsDenied) {
  TestVivaldiPermissionHandler permission_handler;

  const GURL origin("https://www.example.com");
  content::WebContentsTester::For(web_contents())->NavigateAndCommit(origin);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_MIC);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::AUDIO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin, origin);

  bool callback_called = false;
  content::PermissionResult result(
      PermissionStatus::ASK, content::PermissionStatusSource::UNSPECIFIED);
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called, content::PermissionResult* result,
             content::PermissionResult decided) {
            *callback_called = true;
            *result = decided;
          },
          &callback_called, &result));

  EXPECT_TRUE(permission_handler.called());
  EXPECT_FALSE(callback_called);

  // The JS UI answers "deny".
  permission_handler.RespondDenied();

  EXPECT_TRUE(callback_called);
  EXPECT_EQ(PermissionStatus::DENIED, result.status);
}

// Regression coverage for the exact frame type behind VB-131312: upstream
// CL b971da6d5a2ba made MediaStreamDevicePermissionContext::DecidePermission
// auto-grant media requests from extension pages/apps declaring the
// audioCapture/videoCapture API permissions, before the request ever reached
// PermissionRequestManager and the Vivaldi hook (this is what surfaced as
// "microphone requests silently auto-granted"). Install a fake extension
// with those API permissions, drive a mic/camera request from a frame on
// its origin, and verify the request still reaches the Vivaldi handler.
class VivaldiExtensionPageMediaPermissionTests
    : public VivaldiMediaStreamPermissionContextTests {
 public:
  using VivaldiMediaStreamPermissionContextTests::
      VivaldiMediaStreamPermissionContextTests;

 protected:
  // Installs a fake platform app with the media API permissions into the
  // profile's extension registry. A platform app type is required because
  // audioCapture/videoCapture are allowlisted for regular web extensions and
  // silently dropped from their permission set at manifest-parse time.
  // AddEnabled() is a plain set insert, so the RendererStartupHelper has to
  // be told about the load explicitly (same recipe as the upstream
  // MediaStreamDevicePermissionContextTests).
  scoped_refptr<const extensions::Extension> InstallMediaExtension() {
    scoped_refptr<const extensions::Extension> extension =
        extensions::ExtensionBuilder(
            "Media Test App", extensions::ExtensionBuilder::Type::PLATFORM_APP)
            .AddAPIPermission("audioCapture")
            .AddAPIPermission("videoCapture")
            .Build();
    if (!extension) {
      return nullptr;
    }

    extensions::ExtensionRegistry* registry =
        extensions::ExtensionRegistry::Get(profile());
    if (!registry) {
      return nullptr;
    }
    registry->AddEnabled(extension);
    extensions::RendererStartupHelperFactory::GetForBrowserContext(profile())
        ->OnExtensionLoaded(*extension);

    return extension;
  }

  // Reproduces the preconditions of the upstream auto-grant short-circuit in
  // MediaStreamDevicePermissionContext::DecidePermission, one by one. These
  // are ASSERTs: if any of them fails the bypass is not actually exercised
  // and the test must fail, not pass vacuously.
  void ExpectAutoGrantPreconditionsMet(
      const scoped_refptr<const extensions::Extension>& extension,
      std::optional<extensions::mojom::APIPermissionID> permission_id) {
    const url::Origin origin = main_rfh()->GetLastCommittedOrigin();
    ASSERT_EQ(url::Origin::Create(extension->url()), origin)
        << "Test frame must be committed on the extension origin.";

    ASSERT_EQ(extension.get(), extensions::ExtensionRegistry::Get(profile())
                                   ->enabled_extensions()
                                   .GetExtensionOrAppByURL(origin.GetURL()));

    if (permission_id.has_value()) {
      ASSERT_TRUE(extension->permissions_data()->HasAPIPermission(*permission_id))
          << "The extension must retain its media API permission after "
             "manifest parsing.";
    }

    ASSERT_TRUE(extensions::ProcessMap::Get(profile())->Contains(
        extension->id(), main_rfh()->GetGlobalId().child_id));
  }
};

TEST_F(VivaldiExtensionPageMediaPermissionTests,
       ExtensionPageMicrophoneRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  scoped_refptr<const extensions::Extension> extension =
      InstallMediaExtension();
  ASSERT_TRUE(extension);
  extensions::SetViewType(
      web_contents(), extensions::mojom::ViewType::kExtensionBackgroundPage);
  content::WebContentsTester::For(web_contents())
      ->NavigateAndCommit(extension->url());
  extensions::ProcessMap::Get(profile())->Insert(
      extension->id(), main_rfh()->GetGlobalId().child_id);

  const url::Origin origin = main_rfh()->GetLastCommittedOrigin();
  ExpectAutoGrantPreconditionsMet(
      extension, extensions::mojom::APIPermissionID::kAudioCapture);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_MIC);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::AUDIO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin.GetURL(), origin.GetURL());

  bool callback_called = false;
  std::optional<blink::mojom::PermissionStatus> decided_status;
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called,
             std::optional<blink::mojom::PermissionStatus>* decided_status,
             content::PermissionResult result) {
            *callback_called = true;
            *decided_status = result.status;
          },
          &callback_called, &decided_status));

  // The request must reach the Vivaldi handoff despite the extension having
  // the audioCapture API permission: the user has to be asked.
  EXPECT_TRUE(permission_handler.called())
      << "Request never reached the Vivaldi permission handler.";
  EXPECT_EQ(permissions::RequestType::kMicStream,
            permission_handler.request_type());
  EXPECT_TRUE(permission_handler.has_pending_request());
  // The VB-131312 regression, stated as its observable result: the
  // renderer callback fires GRANTED although the user was never asked.
  EXPECT_FALSE(callback_called)
      << "Permission was decided without asking the user: "
      << (*decided_status == blink::mojom::PermissionStatus::GRANTED ? "GRANTED"
                                                                     : "DENIED")
      << " (auto-granted by the upstream extension bypass).";
}

TEST_F(VivaldiExtensionPageMediaPermissionTests,
       ExtensionPageCameraRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  scoped_refptr<const extensions::Extension> extension =
      InstallMediaExtension();
  ASSERT_TRUE(extension);
  extensions::SetViewType(
      web_contents(), extensions::mojom::ViewType::kExtensionBackgroundPage);
  content::WebContentsTester::For(web_contents())
      ->NavigateAndCommit(extension->url());
  extensions::ProcessMap::Get(profile())->Insert(
      extension->id(), main_rfh()->GetGlobalId().child_id);

  const url::Origin origin = main_rfh()->GetLastCommittedOrigin();
  ExpectAutoGrantPreconditionsMet(
      extension, extensions::mojom::APIPermissionID::kVideoCapture);

  TestPermissionContext permission_context(
      profile(), ContentSettingsType::MEDIASTREAM_CAMERA);

  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      content::PermissionDescriptorUtil::
          CreatePermissionDescriptorForPermissionType(
              blink::PermissionType::VIDEO_CAPTURE),
      request_id,
      /*user_gesture=*/true, origin.GetURL(), origin.GetURL());

  bool callback_called = false;
  std::optional<blink::mojom::PermissionStatus> decided_status;
  permission_context.DecidePermission(
      std::move(request_data),
      base::BindOnce(
          [](bool* callback_called,
             std::optional<blink::mojom::PermissionStatus>* decided_status,
             content::PermissionResult result) {
            *callback_called = true;
            *decided_status = result.status;
          },
          &callback_called, &decided_status));

  // Same as the microphone test, but for the videoCapture API permission:
  // the user has to be asked, and the renderer callback must stay pending.
  EXPECT_TRUE(permission_handler.called())
      << "Request never reached the Vivaldi permission handler.";
  EXPECT_EQ(permissions::RequestType::kCameraStream,
            permission_handler.request_type());
  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(callback_called)
      << "Permission was decided without asking the user: "
      << (*decided_status == blink::mojom::PermissionStatus::GRANTED ? "GRANTED"
                                                                     : "DENIED")
      << " (auto-granted by the upstream extension bypass).";
}

// Maps the parameterized request types to their content settings types
// (the same pairing the permission request manager uses internally).
ContentSettingsType RequestTypeToSettingsType(permissions::RequestType type) {
  switch (type) {
    case permissions::RequestType::kMicStream:
      return ContentSettingsType::MEDIASTREAM_MIC;
    case permissions::RequestType::kCameraStream:
      return ContentSettingsType::MEDIASTREAM_CAMERA;
    case permissions::RequestType::kGeolocation:
      return ContentSettingsType::GEOLOCATION;
    case permissions::RequestType::kNotifications:
      return ContentSettingsType::NOTIFICATIONS;
    case permissions::RequestType::kClipboard:
      return ContentSettingsType::CLIPBOARD_READ_WRITE;
    case permissions::RequestType::kMidiSysex:
      return ContentSettingsType::MIDI_SYSEX;
    case permissions::RequestType::kIdleDetection:
      return ContentSettingsType::IDLE_DETECTION;
    case permissions::RequestType::kMultipleDownloads:
      return ContentSettingsType::AUTOMATIC_DOWNLOADS;
    default:
      NOTREACHED();
  }
}

// Generalizes the silent-accept guard of the extension page tests above to
// every permission type the Vivaldi UI handles: a request of any type from
// an extension page must reach the Vivaldi handler and stay pending. The
// media types reproduce the VB-131312 regression (proven red with the fix
// reverted); the other types are a guard against the same class of
// regression reappearing or spreading to other request types in the future.
// Passthrough geolocation delegate: never overrides the context's own
// DecidePermission logic, so the production path runs.
class PassthroughGeolocationPermissionContextDelegate
    : public permissions::GeolocationPermissionContext::Delegate {
 public:
  bool DecidePermission(
      const permissions::PermissionRequestData& request_data,
      permissions::BrowserPermissionCallback* callback,
      permissions::GeolocationPermissionContext* context) override {
    return false;
  }
};

// Passthrough clipboard delegate: never overrides the context's own
// DecidePermission or status logic, so the production path runs.
class PassthroughClipboardPermissionContextDelegate
    : public permissions::ClipboardPermissionContextDelegate {
 public:
  bool DecidePermission(
      const permissions::PermissionRequestData& request_data,
      permissions::BrowserPermissionCallback callback) override {
    return false;
  }

  std::optional<ContentSetting> GetPermissionStatusForWebview(
      content::RenderFrameHost* render_frame_host,
      const GURL& requesting_origin) const override {
    return std::nullopt;
  }

  std::optional<ContentSetting> GetPermissionStatusForWorker(
      content::BrowserContext* render_frame_host,
      const GURL& requesting_origin) const override {
    return std::nullopt;
  }
};

// Drives the parameterized request through the real permission context of
// its type, using the public RequestPermission entry point (DecidePermission
// is protected on these classes, and RequestPermission funnels into it for a
// fresh ASK setting). Media is handled by the caller, since
// TestPermissionContext (like the production media context) is driven
// directly through DecidePermission, which is exactly where the VB-131312
// bypass lived.
void RunSilentAcceptRequestThroughContext(
    permissions::RequestType request_type,
    ContentSettingsType settings_type,
    content::BrowserContext* browser_context,
    content::RenderFrameHost* render_frame_host,
    const url::Origin& origin) {
  permissions::PermissionRequestID request_id(
      render_frame_host, permissions::PermissionRequestID::RequestLocalId(1));

  auto request_data = std::make_unique<permissions::PermissionRequestData>(
      request_type, /*user_gesture=*/true, origin.GetURL());
  // The RequestType-based constructor bakes in a placeholder
  // GlobalRenderFrameHostId(0, 0). Substitute the real id so the context can
  // resolve the request's RenderFrameHost.
  request_data->id = request_id;

  bool callback_called = false;
  std::optional<blink::mojom::PermissionStatus> decided_status;

  auto callback = base::BindOnce(
      [](bool* callback_called,
         std::optional<blink::mojom::PermissionStatus>* decided_status,
         content::PermissionResult result) {
        *callback_called = true;
        *decided_status = result.status;
      },
      &callback_called, &decided_status);

  std::unique_ptr<permissions::PermissionContextBase> context;

  switch (settings_type) {
    case ContentSettingsType::GEOLOCATION:
      context = std::make_unique<permissions::GeolocationPermissionContext>(
          browser_context,
          std::make_unique<PassthroughGeolocationPermissionContextDelegate>());
      break;
    case ContentSettingsType::NOTIFICATIONS:
      context =
          std::make_unique<NotificationPermissionContext>(browser_context);
      break;
    case ContentSettingsType::CLIPBOARD_READ_WRITE:
      context = std::make_unique<
          permissions::ClipboardReadWritePermissionContext>(
          browser_context,
          std::make_unique<PassthroughClipboardPermissionContextDelegate>());
      break;
    case ContentSettingsType::MIDI_SYSEX:
      context = std::make_unique<permissions::MidiSysexPermissionContext>(
          browser_context);
      break;
    default:
      NOTREACHED() << "Unhandled content settings type: " << settings_type;
  }

  context->RequestPermission(std::move(request_data), std::move(callback));

  // The VB-131312 regression, stated as its observable result: the renderer
  // callback fires a decision although the user was never asked.
  EXPECT_FALSE(callback_called)
      << "Permission was decided without asking the user: "
      << (*decided_status == blink::mojom::PermissionStatus::GRANTED ? "GRANTED"
                                                                     : "DENIED")
      << " (auto-granted by the upstream extension bypass).";
}

class VivaldiExtensionPageSilentAcceptTests
    : public VivaldiExtensionPageMediaPermissionTests,
      public testing::WithParamInterface<permissions::RequestType> {
 public:
  VivaldiExtensionPageSilentAcceptTests(
      const VivaldiExtensionPageSilentAcceptTests&) = delete;
  VivaldiExtensionPageSilentAcceptTests& operator=(
      const VivaldiExtensionPageSilentAcceptTests&) = delete;

 protected:
  VivaldiExtensionPageSilentAcceptTests() = default;
};

TEST_P(VivaldiExtensionPageSilentAcceptTests,
       RequestFromExtensionPageIsNotSilentlyAutoApproved) {
  TestVivaldiPermissionHandler permission_handler;

  scoped_refptr<const extensions::Extension> extension =
      InstallMediaExtension();
  ASSERT_TRUE(extension);
  extensions::SetViewType(
      web_contents(), extensions::mojom::ViewType::kExtensionBackgroundPage);
  content::WebContentsTester::For(web_contents())
      ->NavigateAndCommit(extension->url());
  extensions::ProcessMap::Get(profile())->Insert(
      extension->id(), main_rfh()->GetGlobalId().child_id);

  const url::Origin origin = main_rfh()->GetLastCommittedOrigin();

  // For the media types the installed platform app also keeps its media API
  // permission, so the VB-131312 bypass conditions hold in full there.
  std::optional<extensions::mojom::APIPermissionID> media_permission_id;
  if (GetParam() == permissions::RequestType::kMicStream) {
    media_permission_id = extensions::mojom::APIPermissionID::kAudioCapture;
  } else if (GetParam() == permissions::RequestType::kCameraStream) {
    media_permission_id =
        extensions::mojom::APIPermissionID::kVideoCapture;
  }
  ExpectAutoGrantPreconditionsMet(extension, media_permission_id);

  // kMultipleDownloads has no permission context in this tree (it is
  // implemented by DownloadPermissionRequest/DownloadRequestLimiter, which
  // bypasses PermissionContext::DecidePermission). kIdleDetection resolves
  // to a BLOCKED content setting for every origin in Vivaldi builds, so
  // RequestPermission short-circuits with DENIED before
  // PermissionContext::DecidePermission runs. Both stay covered only by the
  // manager-level forwarding tests below.

  if (GetParam() == permissions::RequestType::kMicStream ||
      GetParam() == permissions::RequestType::kCameraStream) {
    // Driven through DecidePermission directly: that is the production entry
    // point for media and where the VB-131312 bypass lived.
    TestPermissionContext permission_context(
        profile(), RequestTypeToSettingsType(GetParam()));

    permissions::PermissionRequestID request_id(
        main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

    auto request_data = std::make_unique<permissions::PermissionRequestData>(
        content::PermissionDescriptorUtil::
            CreatePermissionDescriptorForPermissionType(
                GetParam() == permissions::RequestType::kMicStream
                    ? blink::PermissionType::AUDIO_CAPTURE
                    : blink::PermissionType::VIDEO_CAPTURE),
        request_id,
        /*user_gesture=*/true, origin.GetURL(), origin.GetURL());

    bool callback_called = false;
    std::optional<blink::mojom::PermissionStatus> decided_status;
    permission_context.DecidePermission(
        std::move(request_data),
        base::BindOnce(
            [](bool* callback_called,
               std::optional<blink::mojom::PermissionStatus>* decided_status,
               content::PermissionResult result) {
              *callback_called = true;
              *decided_status = result.status;
            },
            &callback_called, &decided_status));

    EXPECT_FALSE(callback_called)
        << "Permission was decided without asking the user: "
        << (*decided_status == blink::mojom::PermissionStatus::GRANTED
                ? "GRANTED"
                : "DENIED")
        << " (auto-granted by the upstream extension bypass).";
  } else {
    RunSilentAcceptRequestThroughContext(GetParam(),
                                         RequestTypeToSettingsType(GetParam()),
                                         profile(), main_rfh(), origin);
  }

  // The request must reach the Vivaldi handoff for the parameterized type.
  EXPECT_TRUE(permission_handler.called())
      << "Request never reached the Vivaldi permission handler.";
  EXPECT_EQ(GetParam(), permission_handler.request_type());
  EXPECT_TRUE(permission_handler.has_pending_request());
}

// Names for the parameterized permission types of this suite.
std::string ExtensionPageRequestTypeToTestName(
    const ::testing::TestParamInfo<permissions::RequestType>& info) {
  switch (info.param) {
    case permissions::RequestType::kMicStream:
      return "MicStream";
    case permissions::RequestType::kCameraStream:
      return "CameraStream";
    case permissions::RequestType::kGeolocation:
      return "Geolocation";
    case permissions::RequestType::kNotifications:
      return "Notifications";
    case permissions::RequestType::kClipboard:
      return "Clipboard";
    case permissions::RequestType::kMidiSysex:
      return "MidiSysex";
    case permissions::RequestType::kMultipleDownloads:
      return "MultipleDownloads";
    default:
      return "Unknown";
  }
}

INSTANTIATE_TEST_SUITE_P(
    AllPermissionTypes,
    VivaldiExtensionPageSilentAcceptTests,
    testing::Values(permissions::RequestType::kMicStream,
                    permissions::RequestType::kCameraStream,
                    permissions::RequestType::kGeolocation,
                    permissions::RequestType::kNotifications,
                    permissions::RequestType::kClipboard,
                    permissions::RequestType::kMidiSysex),
    &ExtensionPageRequestTypeToTestName);

// The async Clipboard API (navigator.clipboard.read()/writeText()) is
// decided by ClipboardReadWritePermissionContext -- the context the
// permission service registers for CLIPBOARD_READ_WRITE. These tests drive
// that production context directly from a normal web page with the default
// ASK content setting, the exact situation of the "Vivaldi never asks for
// Clipboard API permissions" regression: the request must reach the Vivaldi
// handoff and stay pending for the JS prompt, never be silently settled.
// Unlike the manager-level forwarding tests below, the entry point here is
// PermissionContext::RequestPermission, so a request that dies inside the
// context layer (never reaching PermissionRequestManager at all) fails
// these tests.
class VivaldiClipboardPermissionContextTests
    : public VivaldiMediaStreamPermissionContextTests {
 protected:
  // Drives a clipboard-read request through the production context the way
  // the permission service does, and records the settled result (if any).
  void RequestClipboardPermissionFromWebPage(
      permissions::ClipboardReadWritePermissionContext* context,
      bool* callback_called,
      content::PermissionResult* result) {
    const GURL origin("https://www.example.com");
    content::WebContentsTester::For(web_contents())->NavigateAndCommit(origin);

    permissions::PermissionRequestID request_id(
        main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

    auto request_data = std::make_unique<permissions::PermissionRequestData>(
        content::PermissionDescriptorUtil::
            CreatePermissionDescriptorForPermissionType(
                blink::PermissionType::CLIPBOARD_READ_WRITE),
        request_id,
        /*user_gesture=*/true, origin, origin);

    context->RequestPermission(
        std::move(request_data),
        base::BindOnce(
            [](bool* callback_called, content::PermissionResult* result,
               content::PermissionResult settled) {
              *callback_called = true;
              *result = settled;
            },
            callback_called, result));
  }
};

// A clipboard-read request from a web page with the default ASK setting
// must be forwarded to the Vivaldi permission handler and stay pending.
TEST_F(VivaldiClipboardPermissionContextTests,
       VivaldiClipboardReadRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  // Precondition: the async clipboard ships as ASK ("ask when a site wants
  // to read your clipboard"); nothing here may have changed that.
  ASSERT_EQ(CONTENT_SETTING_ASK,
            GetContentSetting(ContentSettingsType::CLIPBOARD_READ_WRITE));

  permissions::ClipboardReadWritePermissionContext permission_context(
      profile(),
      std::make_unique<PassthroughClipboardPermissionContextDelegate>());

  bool callback_called = false;
  content::PermissionResult result(PermissionStatus::ASK,
                                   content::PermissionStatusSource::UNSPECIFIED);
  RequestClipboardPermissionFromWebPage(&permission_context, &callback_called,
                                        &result);

  // The request reached the Vivaldi handoff, not an upstream decider.
  EXPECT_TRUE(permission_handler.called())
      << "Clipboard request never reached the Vivaldi permission handler.";
  EXPECT_EQ(main_rfh()->GetGlobalId(), permission_handler.source_frame_id());
  EXPECT_EQ(permissions::RequestType::kClipboard,
            permission_handler.request_type());

  // The request remains pending for the JavaScript UI; Chromium must not
  // settle it behind the user's back.
  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(callback_called)
      << "Clipboard request was decided without asking the user: "
      << (result.status == PermissionStatus::GRANTED ? "GRANTED" : "DENIED");
  EXPECT_EQ(CONTENT_SETTING_ASK,
            GetContentSetting(ContentSettingsType::CLIPBOARD_READ_WRITE));
}

// Full roundtrip, deny direction: the forwarded request answered "deny"
// by the JS UI settles the renderer-side callback with DENIED.
TEST_F(VivaldiClipboardPermissionContextTests,
       VivaldiClipboardRequestDenyIsPropagated) {
  TestVivaldiPermissionHandler permission_handler;

  permissions::ClipboardReadWritePermissionContext permission_context(
      profile(),
      std::make_unique<PassthroughClipboardPermissionContextDelegate>());

  bool callback_called = false;
  content::PermissionResult result(PermissionStatus::ASK,
                                   content::PermissionStatusSource::UNSPECIFIED);
  RequestClipboardPermissionFromWebPage(&permission_context, &callback_called,
                                        &result);

  ASSERT_TRUE(permission_handler.called());
  ASSERT_FALSE(callback_called);

  permission_handler.RespondDenied();

  EXPECT_TRUE(callback_called);
  EXPECT_EQ(PermissionStatus::DENIED, result.status);
}

// Vivaldi hosts normal browser tab contents in WebViewGuests owned by the
// Vivaldi UI extension. Guest-claiming permission code must not claim those
// frames: the Vivaldi UI has no <webview> onPermissionRequested listener for
// e.g. clipboard, so a claim there dies silently without prompting
// (VB-131191, the async clipboard "never asks" regression). Such requests
// must reach the Vivaldi handoff like every other frame's.
//
// Guest-claim audit (09/2026): the clipboard delegate skips its <webview>
// dispatch while Vivaldi routing is active (VB-131191), like the media
// context guest claim (VB-131312); geolocation (VB-114658) and HID claims
// are behind !defined(VIVALDI_BUILD), compiled out here. New guest-claim
// sites should add a parameter below.
class VivaldiGuestPermissionHandoffTests
    : public VivaldiMediaStreamPermissionContextTests,
      public testing::WithParamInterface<ContentSettingsType> {
 public:
  VivaldiGuestPermissionHandoffTests(const VivaldiGuestPermissionHandoffTests&) =
      delete;
  VivaldiGuestPermissionHandoffTests& operator=(
      const VivaldiGuestPermissionHandoffTests&) = delete;

 protected:
  VivaldiGuestPermissionHandoffTests() = default;

  static constexpr char kGuestPageUrl[] = "https://www.example.com";

  void SetUp() override {
    VivaldiMediaStreamPermissionContextTests::SetUp();

    // WebViewGuests need a guest view manager on the profile.
    guest_view::GuestViewManager::CreateWithDelegate(
        profile(),
        std::make_unique<extensions::ChromeGuestViewManagerDelegate>());

    // The page inside the tab. Navigate before attaching the guest:
    // Vivaldi's WebViewGuest::NavigationStateChanged() forwards through the
    // VivaldiBrowserComponentWrapper, which only exists in a real browser
    // process, so the guest must not observe any further navigation here.
    content::WebContentsTester::For(web_contents())
        ->NavigateAndCommit(GURL(kGuestPageUrl));

    // The owner frame: in Vivaldi a normal tab is hosted by the browser UI,
    // a page of the Vivaldi UI extension ("chrome-extension://<app id>/...",
    // whose site tuple -- and thus GetOwnerSiteURL() -- is the app id). The
    // unit test harness cannot commit an extension origin with its isolated-
    // context precursor tuple, so model that host with a plain https origin
    // carrying the app id as its host: the owner checks on the permission
    // path compare GetOwnerSiteURL().host() against the app id, and that is
    // exactly what is exercised here. The owner must outlive the guest.
    const GURL vivaldi_ui_url(std::string("https://") + vivaldi::kVivaldiAppId +
                              "/browser/window.html");
    owner_contents_ =
        content::WebContentsTester::CreateTestWebContents(profile(), nullptr);
    ASSERT_TRUE(owner_contents_);
    content::WebContentsTester::For(owner_contents_.get())
        ->NavigateAndCommit(vivaldi_ui_url);

    // Attach the harness WebContents to that owner as the tab's guest, like
    // Vivaldi's tab hosting does.
    guest_ = extensions::WebViewGuest::Create(
        owner_contents_->GetPrimaryMainFrame());
    guest_->InitWithWebContents(base::DictValue(), web_contents());

    // Preconditions of the buggy claim: the requesting frame is a guest and
    // the permission paths find a webview permission helper for it, yet the
    // guest's owner is the Vivaldi UI (a normal tab, not a third-party
    // extension's <webview>).
    ASSERT_TRUE(extensions::WebViewGuest::FromRenderFrameHost(main_rfh()));
    ASSERT_TRUE(extensions::WebViewPermissionHelper::FromRenderFrameHost(
        main_rfh()));
    ASSERT_EQ(vivaldi::kVivaldiAppId, guest_->GetOwnerSiteURL().host());
  }

  void TearDown() override {
    // Tear the guest down while both contents are still alive.
    guest_.reset();
    owner_contents_.reset();
    VivaldiMediaStreamPermissionContextTests::TearDown();
  }

  std::unique_ptr<content::WebContents> owner_contents_;
  // WebViewGuest::Create hands out the base type.
  std::unique_ptr<guest_view::GuestViewBase> guest_;
};

// A request from a Vivaldi-UI-owned guest frame must reach the Vivaldi
// handoff and stay pending for the JS prompt for every permission type that
// has guest-claim code in this build -- never be claimed by the webview
// embedder flow and silently denied (VB-131191 et al., see audit above).
TEST_P(VivaldiGuestPermissionHandoffTests,
       VivaldiOwnedGuestRequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  const GURL page_url(kGuestPageUrl);
  permissions::PermissionRequestID request_id(
      main_rfh(), permissions::PermissionRequestID::RequestLocalId(1));

  bool callback_called = false;
  content::PermissionResult result(
      PermissionStatus::ASK, content::PermissionStatusSource::UNSPECIFIED);
  auto callback = base::BindOnce(
      [](bool* callback_called, content::PermissionResult* result,
         content::PermissionResult settled) {
        *callback_called = true;
        *result = settled;
      },
      &callback_called, &result);

  permissions::RequestType expected_request_type =
      permissions::RequestType::kArSession;  // Set in every case below.

  switch (GetParam()) {
    case ContentSettingsType::CLIPBOARD_READ_WRITE: {
      // The production delegate's DecidePermission() claim was the exact
      // misroute, so ask the production delegate directly: while Vivaldi
      // routing is active it must decline the webview dispatch and leave
      // the request to the normal flow. The context-level hop is asserted
      // via the media params; a clipboard context cannot run its
      // RequestPermission() here because the upstream GetPermissionStatus()
      // webview branch needs a real <webview> embedder the unit-test
      // harness cannot build.
      auto delegate = std::make_unique<ChromeClipboardPermissionContextDelegate>(
          ChromeClipboardPermissionContextDelegate::Type::kReadWrite);
      bool delegate_answered = false;
      auto request_data = std::make_unique<permissions::PermissionRequestData>(
          content::PermissionDescriptorUtil::
              CreatePermissionDescriptorForPermissionType(
                  blink::PermissionType::CLIPBOARD_READ_WRITE),
          request_id, /*user_gesture=*/true, page_url, page_url);
      const bool claimed = delegate->DecidePermission(
          *request_data,
          base::BindOnce(
              [](bool* answered, content::PermissionResult result) {
                *answered = true;
                ADD_FAILURE()
                    << "delegate answered with status "
                    << static_cast<int>(result.status)
                    << " instead of leaving the request to the "
                       "Vivaldi prompt";
              },
              &delegate_answered));
      EXPECT_FALSE(claimed)
          << "The clipboard delegate claimed a request from a Vivaldi-owned "
             "guest (webview-embedder flow, VB-131191) instead of leaving it "
             "to the Vivaldi permission handler";
      EXPECT_FALSE(delegate_answered) << "clipboard delegate must not answer";
      // Nothing may have been forwarded either.
      EXPECT_FALSE(permission_handler.called());
      return;
    }
    case ContentSettingsType::MEDIASTREAM_MIC:
    case ContentSettingsType::MEDIASTREAM_CAMERA: {
      expected_request_type = GetParam() == ContentSettingsType::MEDIASTREAM_MIC
                                  ? permissions::RequestType::kMicStream
                                  : permissions::RequestType::kCameraStream;
      // Production media context through the same seam as the media tests
      // above: its WebViewPermissionHelper claim is guarded against active
      // Vivaldi routing and must not swallow this guest's request.
      TestPermissionContext permission_context(profile(), GetParam());
      auto request_data = std::make_unique<permissions::PermissionRequestData>(
          content::PermissionDescriptorUtil::
              CreatePermissionDescriptorForPermissionType(
                  GetParam() == ContentSettingsType::MEDIASTREAM_MIC
                      ? blink::PermissionType::AUDIO_CAPTURE
                      : blink::PermissionType::VIDEO_CAPTURE),
          request_id, /*user_gesture=*/true, page_url, page_url);
      permission_context.DecidePermission(std::move(request_data),
                                          std::move(callback));
      break;
    }
    default:
      NOTREACHED() << "Unhandled guest handoff parameter: " << GetParam();
  }

  // The guest request must reach the Vivaldi handoff and stay pending for
  // the JS prompt, exactly like the same request from a plain (non-guest)
  // frame. A claimed request never gets here and/or settles the renderer
  // callback without ever asking the user.
  EXPECT_TRUE(permission_handler.called())
      << "Request from a Vivaldi-owned guest never reached the Vivaldi "
         "permission handler (claimed by the webview embedder flow).";
  EXPECT_EQ(main_rfh()->GetGlobalId(), permission_handler.source_frame_id());
  EXPECT_EQ(expected_request_type, permission_handler.request_type());
  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(callback_called)
      << "Guest request was decided without asking the user: "
      << (result.status == PermissionStatus::GRANTED ? "GRANTED" : "DENIED");
}

INSTANTIATE_TEST_SUITE_P(
    VivaldiOwnedGuests,
    VivaldiGuestPermissionHandoffTests,
    testing::Values(ContentSettingsType::CLIPBOARD_READ_WRITE,
                    ContentSettingsType::MEDIASTREAM_MIC,
                    ContentSettingsType::MEDIASTREAM_CAMERA),
    [](const testing::TestParamInfo<ContentSettingsType>& info)
        -> std::string {
      switch (info.param) {
        case ContentSettingsType::CLIPBOARD_READ_WRITE:
          return "ClipboardRead";
        case ContentSettingsType::MEDIASTREAM_MIC:
          return "Mic";
        default:
          return "Camera";
      }
    });


// The Vivaldi hook (PermissionRequestManager::VivaldiHandleAddRequest)
// intercepts every permission request at the manager level, below the
// per-type permission contexts, so the forwarding contract is the same
// for all permission types. These tests drive requests straight through
// PermissionRequestManager::AddRequest -- the same entry point every
// permission context uses -- and verify the request reaches the Vivaldi
// handler with the right RequestType, stays pending for the JavaScript
// UI, and that the handler's allow/deny answer propagates to the
// decision callback. Context-specific roundtrips, including content
// setting persistence, are covered by the media stream tests above.
class VivaldiPermissionManagerForwardingTests
    : public ChromeRenderViewHostTestHarness,
      public testing::WithParamInterface<permissions::RequestType> {
 public:
  VivaldiPermissionManagerForwardingTests(
      const VivaldiPermissionManagerForwardingTests&) = delete;
  VivaldiPermissionManagerForwardingTests& operator=(
      const VivaldiPermissionManagerForwardingTests&) = delete;

 protected:
  VivaldiPermissionManagerForwardingTests() = default;

  // ChromeRenderViewHostTestHarness:
  void SetUp() override {
    // Same as the media stream fixture: force the Vivaldi routing side
    // channel so the routing is active regardless of the test environment.
    // These tests must exercise the Vivaldi routing.
    vivaldi::ForceVivaldiRunning(true);
    EXPECT_TRUE(vivaldi::ForcedVivaldiRunning());

    ChromeRenderViewHostTestHarness::SetUp();
#if !BUILDFLAG(IS_ANDROID)
    permissions::PermissionRequestManager::CreateForWebContents(web_contents());
#endif
  }

  void TearDown() override {
    // Restore the unit test default (non-Vivaldi) for other tests.
    vivaldi::ForceVivaldiRunning(false);

    ChromeRenderViewHostTestHarness::TearDown();
  }

  // Adds a request of the parameterized type through the permission
  // request manager and records the decision delivered to the decision
  // callback (the callback every permission context binds when it adds a
  // request to the manager).
  void AddRequestViaManager(
      std::optional<permissions::PermissionPromptDecision>* decision) {
    const GURL origin("https://www.example.com");
    auto request_data = std::make_unique<permissions::PermissionRequestData>(
        GetParam(), /*user_gesture=*/true, origin);

    auto decided_cb = base::BindRepeating(
        [](std::optional<permissions::PermissionPromptDecision>* decision,
           const permissions::PermissionPromptDecision& prompt_decision,
           const permissions::PermissionRequestData&) {
          *decision = prompt_decision;
        },
        decision);

    auto request = std::make_unique<permissions::PermissionRequest>(
        std::move(request_data), std::move(decided_cb));

    permissions::PermissionRequestManager* manager =
        permissions::PermissionRequestManager::FromWebContents(web_contents());
    EXPECT_NE(manager, nullptr);
    if (!manager) {
      return;
    }
    manager->AddRequest(main_rfh(), std::move(request));
  }
};

// The request must reach the Vivaldi handler with the parameterized
// RequestType and must stay pending. This is the general form of the
// VB-131312 regression: any request type must never be auto-decided
// before it reaches the Vivaldi JS prompt.
TEST_P(VivaldiPermissionManagerForwardingTests,
       RequestIsForwardedToPermissionHandler) {
  TestVivaldiPermissionHandler permission_handler;

  std::optional<permissions::PermissionPromptDecision> decision;
  AddRequestViaManager(&decision);

  EXPECT_TRUE(permission_handler.called());
  EXPECT_EQ(GetParam(), permission_handler.request_type());
  EXPECT_TRUE(permission_handler.has_pending_request());
  EXPECT_FALSE(decision.has_value());
}

// The JS UI answering "allow" must propagate a kAllow decision to the
// decision callback.
TEST_P(VivaldiPermissionManagerForwardingTests, AllowAnswerPropagatesDecision) {
  TestVivaldiPermissionHandler permission_handler;

  std::optional<permissions::PermissionPromptDecision> decision;
  AddRequestViaManager(&decision);

  EXPECT_TRUE(permission_handler.called());
  EXPECT_FALSE(decision.has_value());

  // The JS UI answers "allow".
  permission_handler.RespondGranted();

  ASSERT_TRUE(decision.has_value());
  EXPECT_EQ(PermissionDecision::kAllow, decision->overall_decision);
}

// The JS UI answering "deny" must propagate a kDeny decision to the
// decision callback.
TEST_P(VivaldiPermissionManagerForwardingTests, DenyAnswerPropagatesDecision) {
  TestVivaldiPermissionHandler permission_handler;

  std::optional<permissions::PermissionPromptDecision> decision;
  AddRequestViaManager(&decision);

  EXPECT_TRUE(permission_handler.called());
  EXPECT_FALSE(decision.has_value());

  // The JS UI answers "deny".
  permission_handler.RespondDenied();

  ASSERT_TRUE(decision.has_value());
  EXPECT_EQ(PermissionDecision::kDeny, decision->overall_decision);
}

// Names for the parameterized permission types.
std::string RequestTypeToTestName(permissions::RequestType type) {
  switch (type) {
    case permissions::RequestType::kMicStream:
      return "MicStream";
    case permissions::RequestType::kCameraStream:
      return "CameraStream";
    case permissions::RequestType::kGeolocation:
      return "Geolocation";
    case permissions::RequestType::kNotifications:
      return "Notifications";
    case permissions::RequestType::kClipboard:
      return "Clipboard";
    case permissions::RequestType::kMidiSysex:
      return "MidiSysex";
    case permissions::RequestType::kIdleDetection:
      return "IdleDetection";
    case permissions::RequestType::kMultipleDownloads:
      return "MultipleDownloads";
    default:
      return "Unknown";
  }
}

// Permission types covered by the manager-level forwarding tests. Mic and
// camera are also covered end-to-end by the media stream tests above; the
// others exercise the same hook contract for types the Vivaldi UI
// handles.
INSTANTIATE_TEST_SUITE_P(
    AllPermissionTypes,
    VivaldiPermissionManagerForwardingTests,
    testing::Values(permissions::RequestType::kMicStream,
                    permissions::RequestType::kCameraStream,
                    permissions::RequestType::kGeolocation,
                    permissions::RequestType::kNotifications,
                    permissions::RequestType::kClipboard,
                    permissions::RequestType::kMidiSysex,
                    permissions::RequestType::kIdleDetection,
                    permissions::RequestType::kMultipleDownloads),
    [](const testing::TestParamInfo<permissions::RequestType>& info) {
      return RequestTypeToTestName(info.param);
    });

}  // namespace
