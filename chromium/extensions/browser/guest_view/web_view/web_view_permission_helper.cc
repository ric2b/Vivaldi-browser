// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "extensions/browser/guest_view/web_view/web_view_permission_helper.h"

#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/metrics/user_metrics.h"
#include "base/metrics/user_metrics_action.h"
#include "base/task/single_thread_task_runner.h"
#include "base/values.h"
#include "components/guest_view/browser/guest_view_event.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "extensions/browser/api/extensions_api_client.h"
#include "extensions/browser/guest_view/web_view/web_view_constants.h"
#include "extensions/browser/guest_view/web_view/web_view_guest.h"
#include "extensions/browser/guest_view/web_view/web_view_permission_helper_delegate.h"
#include "extensions/browser/guest_view/web_view/web_view_permission_types.h"
#include "extensions/common/extension_features.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"

#include "app/vivaldi_apptools.h"
#include "base/command_line.h"
#include "build/build_config.h"
// Vivaldi VAB-12623: browser finder pulls in desktop-only browser.h; unused here and
// unavailable on (desktop-)Android.
#if !BUILDFLAG(IS_ANDROID)
#include "browser/vivaldi_browser_finder.h"
#endif
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/extensions/api/tab_capture/tab_capture_registry.h"
#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/extensions/extension_constants.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings_pattern.h"
// Vivaldi VAB-13437
#if !BUILDFLAG(IS_ANDROID)
#include "extensions/api/tabs_private/tabs_private_api.h"
#endif
#include "extensions/browser/guest_view/mime_handler_view/mime_handler_view_guest.h"
// Vivaldi VAB-13437
#if !BUILDFLAG(IS_ANDROID)
#include "extensions/helper/vivaldi_app_helper.h"
#endif
#include "extensions/vivaldi_browser_component_wrapper.h"
#include "ui/content/vivaldi_tab_check.h"

// VB-111008
#include "components/permissions/vivaldi_permission_persistence.h"

using base::UserMetricsAction;
using content::BrowserPluginGuestDelegate;
using guest_view::GuestViewEvent;

namespace extensions {

namespace {
static std::string PermissionTypeToString(WebViewPermissionType type) {
  switch (type) {
    case WEB_VIEW_PERMISSION_TYPE_DOWNLOAD:
      return webview::kPermissionTypeDownload;
    case WEB_VIEW_PERMISSION_TYPE_FILESYSTEM:
      return webview::kPermissionTypeFileSystem;
    case WEB_VIEW_PERMISSION_TYPE_FULLSCREEN:
      return webview::kPermissionTypeFullscreen;
    case WEB_VIEW_PERMISSION_TYPE_GEOLOCATION:
      return webview::kPermissionTypeGeolocation;
    case WEB_VIEW_PERMISSION_TYPE_HID:
      return webview::kPermissionTypeHid;
    case WEB_VIEW_PERMISSION_TYPE_JAVASCRIPT_DIALOG:
      return webview::kPermissionTypeDialog;
    case WEB_VIEW_PERMISSION_TYPE_LOAD_PLUGIN:
      return webview::kPermissionTypeLoadPlugin;
    case WEB_VIEW_PERMISSION_TYPE_MEDIA:
      return webview::kPermissionTypeMedia;
    case WEB_VIEW_PERMISSION_TYPE_NEW_WINDOW:
      return webview::kPermissionTypeNewWindow;
    case WEB_VIEW_PERMISSION_TYPE_POINTER_LOCK:
      return webview::kPermissionTypePointerLock;
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_READ_WRITE:
      return webview::kPermissionTypeClipboardReadWrite;
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_SANITIZED_WRITE:
      return webview::kPermissionTypeClipboardSanitizedWrite;

    // Vivaldi
    case WEB_VIEW_PERMISSION_TYPE_NOTIFICATION:
      return "notifications";
    case WEB_VIEW_PERMISSION_TYPE_CAMERA:
      return "camera";
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD:
      return "clipboard";
    case WEB_VIEW_PERMISSION_TYPE_MICROPHONE:
      return "microphone";
    case WEB_VIEW_PERMISSION_TYPE_MICROPHONE_AND_CAMERA:
      return "microphone_and_camera";
    case WEB_VIEW_PERMISSION_TYPE_MIDI_SYSEX:
      return "midi-sysex";
    case WEB_VIEW_PERMISSION_TYPE_MULTIPLE_DOWNLOADS:
      return "multiple_downloads";
    case WEB_VIEW_PERMISSION_TYPE_IDLE_DETECTION:
      return "idle_detection";
    case WEB_VIEW_PERMISSION_TYPE_SENSORS:
      return "sensors";
    case WEB_VIEW_PROTOCOL_HANDLING:
      return "protocol_handling";
    // End Vivaldi

    default:
      NOTREACHED();
  }
}

// static
void RecordUserInitiatedUMA(
    const WebViewPermissionHelper::PermissionResponseInfo& info,
    bool allow) {
  if (allow) {
    // Note that |allow| == true means the embedder explicitly allowed the
    // request. For some requests they might still fail. An example of such
    // scenario would be: an embedder allows geolocation request but doesn't
    // have geolocation access on its own.
    switch (info.permission_type) {
      case WEB_VIEW_PERMISSION_TYPE_DOWNLOAD:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.Download"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_FILESYSTEM:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.FileSystem"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_FULLSCREEN:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.Fullscreen"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_GEOLOCATION:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.Geolocation"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_HID:
        base::RecordAction(UserMetricsAction("WebView.PermissionAllow.HID"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_JAVASCRIPT_DIALOG:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.JSDialog"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_LOAD_PLUGIN:
        base::RecordAction(
            UserMetricsAction("WebView.Guest.PermissionAllow.PluginLoad"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_MEDIA:
        base::RecordAction(UserMetricsAction("WebView.PermissionAllow.Media"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_NEW_WINDOW:
        base::RecordAction(
            UserMetricsAction("BrowserPlugin.PermissionAllow.NewWindow"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_POINTER_LOCK:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.PointerLock"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_READ_WRITE:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionAllow.ClipboardReadWrite"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_SANITIZED_WRITE:
        base::RecordAction(UserMetricsAction(
            "WebView.PermissionAllow.ClipboardSanitizedWrite"));
        break;
      default:
        break;
    }
  } else {
    switch (info.permission_type) {
      case WEB_VIEW_PERMISSION_TYPE_DOWNLOAD:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.Download"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_FILESYSTEM:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.FileSystem"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_FULLSCREEN:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.Fullscreen"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_GEOLOCATION:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.Geolocation"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_HID:
        base::RecordAction(UserMetricsAction("WebView.PermissionDeny.HID"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_JAVASCRIPT_DIALOG:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.JSDialog"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_LOAD_PLUGIN:
        base::RecordAction(
            UserMetricsAction("WebView.Guest.PermissionDeny.PluginLoad"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_MEDIA:
        base::RecordAction(UserMetricsAction("WebView.PermissionDeny.Media"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_NEW_WINDOW:
        base::RecordAction(
            UserMetricsAction("BrowserPlugin.PermissionDeny.NewWindow"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_POINTER_LOCK:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.PointerLock"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_READ_WRITE:
        base::RecordAction(
            UserMetricsAction("WebView.PermissionDeny.ClipboardReadWrite"));
        break;
      case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_SANITIZED_WRITE:
        base::RecordAction(UserMetricsAction(
            "WebView.PermissionDeny.ClipboardSanitizedWrite"));
        break;
      default:
        break;
    }
  }
}

} // namespace

WebViewPermissionHelper::WebViewPermissionHelper(WebViewGuest* web_view_guest)
    : next_permission_request_id_(guest_view::kInstanceIDNone),
      web_view_guest_(web_view_guest) {
  web_view_permission_helper_delegate_ =
      ExtensionsAPIClient::Get()->CreateWebViewPermissionHelperDelegate(this);
}

WebViewPermissionHelper::~WebViewPermissionHelper() {
}

// static
WebViewPermissionHelper* WebViewPermissionHelper::FromRenderFrameHost(
    content::RenderFrameHost* render_frame_host) {
  WebViewGuest* web_view_guest =
      WebViewGuest::FromRenderFrameHost(render_frame_host);
  return web_view_guest ? web_view_guest->web_view_permission_helper()
                        : nullptr;
}

// static
WebViewPermissionHelper* WebViewPermissionHelper::FromRenderFrameHostId(
    const content::GlobalRenderFrameHostId& render_frame_host_id) {

  // This can be a MimeHandlerViewGuest, used to show PDFs. In that case use the
  // owner webcontents which will give us a WebViewGuest.
  // Vivaldi VAB-12623: MimeHandlerViewGuest is not linked into this target on
  // Android; fall through to the plain WebViewGuest lookup below.
#if !BUILDFLAG(IS_ANDROID)
  MimeHandlerViewGuest* mime_view_guest =
      MimeHandlerViewGuest::FromRenderFrameHostId(render_frame_host_id);
  if (mime_view_guest) {
    WebViewGuest* web_view_guest =
        WebViewGuest::FromWebContents(mime_view_guest->owner_web_contents());
    return web_view_guest->web_view_permission_helper();
  }
#endif

  WebViewGuest* web_view_guest =
      WebViewGuest::FromRenderFrameHostId(render_frame_host_id);
  return web_view_guest ? web_view_guest->web_view_permission_helper()
                        : nullptr;
}

void WebViewPermissionHelper::RequestMediaAccessPermission(
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {
  // Vivaldi
  auto source = web_view_guest()->web_contents();
  Profile* profile = Profile::FromBrowserContext(source->GetBrowserContext());
  const extensions::Extension* extension =
      extensions::ExtensionRegistry::Get(profile)->enabled_extensions().GetByID(
          std::string(request.security_origin.host()));
  // Let the extension requesting permission handle this as it already has
  // permission.
  if (extension) {
    VivaldiBrowserComponentWrapper::GetInstance()->ProcessMediaAccessRequest(
        source, request, std::move(callback), extension);
    return;
  }

  // The block below will allow or deny access when the permission has been set.
  // Vivaldi VAB-13437
#if !BUILDFLAG(IS_ANDROID)
  extensions::VivaldiAppHelper* helper = web_view_guest()->attached() ?
    extensions::VivaldiAppHelper::FromWebContents(
      web_view_guest()->embedder_web_contents()) : nullptr;
  if (helper)
    do {

      ContentSetting audio_setting = CONTENT_SETTING_DEFAULT;
      ContentSetting camera_setting = CONTENT_SETTING_DEFAULT;

      if (request.audio_type != blink::mojom::MediaStreamType::NO_SERVICE) {
        audio_setting = static_cast<ContentSetting>(
            VivaldiBrowserComponentWrapper::GetInstance()->GetContentSetting(
                source, request.security_origin, GURL(),
                ContentSettingsType::MEDIASTREAM_MIC));


        if (audio_setting != CONTENT_SETTING_ALLOW &&
            audio_setting != CONTENT_SETTING_BLOCK)
          break;

      }
      if (request.video_type != blink::mojom::MediaStreamType::NO_SERVICE) {
        camera_setting = static_cast<ContentSetting>(
            VivaldiBrowserComponentWrapper::GetInstance()->GetContentSetting(
                source, request.security_origin, GURL(),
                ContentSettingsType::MEDIASTREAM_CAMERA));

        if (camera_setting != CONTENT_SETTING_ALLOW &&
            camera_setting != CONTENT_SETTING_BLOCK)
          break;

      }

      // Only default (not requested), allow and block allowed.
      // Others are "always ask".
      if (audio_setting == CONTENT_SETTING_BLOCK ||
          camera_setting == CONTENT_SETTING_BLOCK) {
        std::move(callback).Run(
            blink::mojom::StreamDevicesSet(),
            blink::mojom::MediaStreamRequestResult::PERMISSION_DENIED,
            std::unique_ptr<content::MediaStreamUI>());
        return;
      }

      if (audio_setting == CONTENT_SETTING_ALLOW ||
          camera_setting == CONTENT_SETTING_ALLOW) {
        web_view_guest()
            ->embedder_web_contents()
            ->GetDelegate()
            ->RequestMediaAccessPermission(
                web_view_guest()->embedder_web_contents(), request,
                std::move(callback));
        return;
      }
    } while (false);
#endif

  WebViewPermissionType request_type = WEB_VIEW_PERMISSION_TYPE_MEDIA;
  if (::vivaldi::IsVivaldiRunning()) {
    // camera , microphone and microphone_and_camera
    if (request.audio_type ==
            blink::mojom::MediaStreamType::DEVICE_AUDIO_CAPTURE &&
        request.video_type ==
            blink::mojom::MediaStreamType::DEVICE_VIDEO_CAPTURE) {
      request_type = WEB_VIEW_PERMISSION_TYPE_MICROPHONE_AND_CAMERA;
    } else if (request.video_type ==
               blink::mojom::MediaStreamType::DEVICE_VIDEO_CAPTURE) {
      request_type = WEB_VIEW_PERMISSION_TYPE_CAMERA;
    } else if (request.audio_type ==
               blink::mojom::MediaStreamType::DEVICE_AUDIO_CAPTURE) {
      request_type = WEB_VIEW_PERMISSION_TYPE_MICROPHONE;
    }
  }
  // End Vivaldi

  base::DictValue request_info;
  request_info.Set(guest_view::kUrl, request.security_origin.spec());
  RequestPermission(
      request_type, std::move(request_info),
      base::BindOnce(&WebViewPermissionHelper::OnMediaPermissionResponse,
                     weak_factory_.GetWeakPtr(), request, std::move(callback)),
      /*allowed_by_default=*/false);
}

void WebViewPermissionHelper::RequestMediaAccessPermissionForControlledFrame(
    content::WebContents* source,
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {
  web_view_permission_helper_delegate_
      ->RequestMediaAccessPermissionForControlledFrame(source, request,
                                                       std::move(callback));
}

bool WebViewPermissionHelper::CheckMediaAccessPermission(
    content::RenderFrameHost* render_frame_host,
    const url::Origin& security_origin,
    blink::mojom::MediaStreamType type) {
  if (!web_view_guest()->attached() ||
      !web_view_guest()->embedder_web_contents()->GetDelegate()) {
    return false;
  }
  // NOTE(andre@vivaldi.com) : We cannot use the embedding frame to decide
  // permission as a webview in Vivaldi is used in the tabstrip.
  if (VivaldiTabCheck::IsVivaldiTab(web_view_guest()->web_contents())) {
    return web_view_guest()
        ->embedder_web_contents()
        ->GetDelegate()
        ->CheckMediaAccessPermission(render_frame_host, security_origin, type);
  }

  return web_view_guest()
      ->embedder_web_contents()
      ->GetDelegate()
      ->CheckMediaAccessPermission(web_view_guest()
                                       ->GetGuestMainFrame()
                                       ->GetParentOrOuterDocumentOrEmbedder(),
                                   security_origin, type);
}

bool WebViewPermissionHelper::CheckMediaAccessPermissionForControlledFrame(
    content::RenderFrameHost* render_frame_host,
    const url::Origin& security_origin,
    blink::mojom::MediaStreamType type) {
  return web_view_permission_helper_delegate_
      ->CheckMediaAccessPermissionForControlledFrame(render_frame_host,
                                                     security_origin, type);
}

void WebViewPermissionHelper::OnMediaPermissionResponse(
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback,
    bool allow,
    const std::string& user_input) {
  ContentSettingsPattern primary_pattern =
      ContentSettingsPattern::FromURLNoWildcard(request.security_origin);

  // Vivaldi VAB-13437
#if !BUILDFLAG(IS_ANDROID)
  extensions::VivaldiAppHelper* helper =
      extensions::VivaldiAppHelper::FromWebContents(
          web_view_guest()->embedder_web_contents());
  if (helper) {
    if (request.audio_type != blink::mojom::MediaStreamType::NO_SERVICE) {
      VivaldiBrowserComponentWrapper::GetInstance()
          ->SetContentSettingCustomScope(
            web_view_guest()->web_contents(), allow,
              primary_pattern, ContentSettingsPattern::Wildcard(),
              ContentSettingsType::MEDIASTREAM_MIC,
              allow ? CONTENT_SETTING_ALLOW
                    : CONTENT_SETTING_BLOCK);
    }
    if (request.video_type  != blink::mojom::MediaStreamType::NO_SERVICE) {
      VivaldiBrowserComponentWrapper::GetInstance()
          ->SetContentSettingCustomScope(
              web_view_guest()->web_contents(), allow, primary_pattern,
              ContentSettingsPattern::Wildcard(),
              ContentSettingsType::MEDIASTREAM_CAMERA,
              allow ? CONTENT_SETTING_ALLOW
                    : CONTENT_SETTING_BLOCK);
    }
  }
#endif

  if (!allow) {
    std::move(callback).Run(blink::mojom::StreamDevicesSet(),
                            blink::mojom::MediaStreamRequestResult::
                                PERMISSION_DENIED_BY_EMBEDDER_CONTEXT,
                            std::unique_ptr<content::MediaStreamUI>());
    return;
  }
  if (!web_view_guest()->attached()) {
    std::move(callback).Run(blink::mojom::StreamDevicesSet(),
                            blink::mojom::MediaStreamRequestResult::
                                FAILED_DUE_TO_SHUTDOWN_WEB_VIEW_NOT_ATTACHED,
                            std::unique_ptr<content::MediaStreamUI>());
    return;
  }

  if (!web_view_guest()->embedder_web_contents()->GetDelegate()) {
    std::move(callback).Run(blink::mojom::StreamDevicesSet(),
                            blink::mojom::MediaStreamRequestResult::
                                FAILED_DUE_TO_SHUTDOWN_NO_WEB_VIEW_DELEGATE,
                            std::unique_ptr<content::MediaStreamUI>());
    return;
  }

  content::RenderFrameHost* embedder_rfh = web_view_guest()->embedder_rfh();
  const url::Origin& embedder_origin = embedder_rfh->GetLastCommittedOrigin();
  if (web_view_permission_helper_delegate_
          ->ForwardEmbeddedMediaPermissionChecksAsEmbedder(embedder_origin)) {
    content::MediaStreamRequest embedder_request = request;
    content::GlobalRenderFrameHostId embedder_rfh_id =
        embedder_rfh->GetGlobalId();
    // TODO(crbug.com/379869738) Remove GetUnsafeValue.
    embedder_request.render_process_id =
        embedder_rfh_id.child_id.GetUnsafeValue();
    embedder_request.render_frame_id = embedder_rfh_id.frame_routing_id;
    embedder_request.url_origin = embedder_origin;
    embedder_request.security_origin = embedder_origin.GetURL();

    web_view_guest()
        ->embedder_web_contents()
        ->GetDelegate()
        ->RequestMediaAccessPermission(
            web_view_guest()->embedder_web_contents(), embedder_request,
            std::move(callback));
    return;
  }

  web_view_guest()
      ->embedder_web_contents()
      ->GetDelegate()
      ->RequestMediaAccessPermission(web_view_guest()->embedder_web_contents(),
                                     request, std::move(callback));
}

void WebViewPermissionHelper::CanDownload(
    const GURL& url,
    const std::string& request_method,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_->SetDownloadInformation(download_info_);
  web_view_permission_helper_delegate_->CanDownload(url, request_method,
                                                    std::move(callback));
}

void WebViewPermissionHelper::RequestPointerLockPermission(
    bool user_gesture,
    bool last_unlocked_by_target,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_->RequestPointerLockPermission(
      user_gesture, last_unlocked_by_target, std::move(callback));
}

void WebViewPermissionHelper::RequestMediaPermission(
    ContentSettingsType type,
    const GURL& requesting_frame_origin,
    bool user_gesture,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_->RequestMediaPermission(
      type, requesting_frame_origin, user_gesture, std::move(callback));
}

void WebViewPermissionHelper::RequestGeolocationPermission(
    const GURL& requesting_frame_url,
    bool user_gesture,
    base::OnceCallback<void(bool)> callback) {
  // VB-111008: Wrap callback with geolocation persistence
  auto wrapped_callback = base::BindOnce(
      [](base::WeakPtr<WebViewPermissionHelper> helper,
         base::OnceCallback<void(bool)> original_callback, bool allow) {
        if (helper && ::vivaldi::IsVivaldiRunning()) {
          ::vivaldi::PersistGeolocationPermission(helper->web_view_guest(),
                                                  allow);
        }
        std::move(original_callback).Run(allow);
      },
      weak_factory_.GetWeakPtr(), std::move(callback));

  web_view_permission_helper_delegate_->RequestGeolocationPermission(
      requesting_frame_url, user_gesture, std::move(wrapped_callback));
}

void WebViewPermissionHelper::RequestHidPermission(
    const GURL& requesting_frame_url,
    base::OnceCallback<void(bool)> callback) {
  if (!base::FeatureList::IsEnabled(
          extensions_features::kEnableWebHidInWebView)) {
    std::move(callback).Run(false);
    return;
  }

  web_view_permission_helper_delegate_->RequestHidPermission(
      requesting_frame_url, std::move(callback));
}

void WebViewPermissionHelper::RequestFileSystemPermission(
    const GURL& url,
    bool allowed_by_default,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_->RequestFileSystemPermission(
      url, allowed_by_default, std::move(callback));
}

void WebViewPermissionHelper::RequestFullscreenPermission(
    const url::Origin& requesting_origin,
    PermissionResponseCallback callback) {
  web_view_permission_helper_delegate_->RequestFullscreenPermission(
      requesting_origin, std::move(callback));
}

void WebViewPermissionHelper::RequestClipboardReadWritePermission(
    const GURL& requesting_frame_url,
    bool user_gesture,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_->RequestClipboardReadWritePermission(
      requesting_frame_url, user_gesture, std::move(callback));
}

void WebViewPermissionHelper::RequestClipboardSanitizedWritePermission(
    const GURL& requesting_frame_url,
    base::OnceCallback<void(bool)> callback) {
  web_view_permission_helper_delegate_
      ->RequestClipboardSanitizedWritePermission(requesting_frame_url,
                                                 std::move(callback));
}

bool WebViewPermissionHelper::HasClipboardPermission(
    WebViewPermissionType type,
    const url::Origin& requesting_origin) const {
  switch (type) {
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_READ_WRITE:
      return granted_clipboard_read_write_origins_.contains(requesting_origin);
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_SANITIZED_WRITE:
      return granted_clipboard_sanitized_write_origins_.contains(
          requesting_origin);
    default:
      return false;
  }
}

void WebViewPermissionHelper::GrantClipboardPermission(
    WebViewPermissionType type,
    const url::Origin& requesting_origin) {
  switch (type) {
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_READ_WRITE:
      granted_clipboard_read_write_origins_.insert(requesting_origin);
      break;
    case WEB_VIEW_PERMISSION_TYPE_CLIPBOARD_SANITIZED_WRITE:
      granted_clipboard_sanitized_write_origins_.insert(requesting_origin);
      break;
    default:
      break;
  }
}

std::optional<content::PermissionResult>
WebViewPermissionHelper::OverridePermissionResult(ContentSettingsType type) {
  return web_view_permission_helper_delegate_->OverridePermissionResult(type);
}

void WebViewPermissionHelper::RequestPermission(
    WebViewPermissionType permission_type,
    base::DictValue request_info,
    PermissionResponseCallback callback,
    bool allowed_by_default) {
  // If there are too many pending permission requests then reject this request.
  if (pending_permission_requests_.size() >=
      webview::kMaxOutstandingPermissionRequests) {
    // Let the stack unwind before we deny the permission request so that
    // objects held by the permission request are not destroyed immediately
    // after creation. This is to allow those same objects to be accessed again
    // in the same scope without fear of use after freeing.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(callback), allowed_by_default, std::string()));
    return;
  }

  // A chrome-untrusted embedder can't be trusted to approve permissions.
  // New Window and Dialog are excluded, since they reuse this path but aren't
  // really permissions.
  if (permission_type != WEB_VIEW_PERMISSION_TYPE_NEW_WINDOW &&
      permission_type != WEB_VIEW_PERMISSION_TYPE_JAVASCRIPT_DIALOG &&
      web_view_guest_->GetOwnerSiteURL().SchemeIs(
          content::kChromeUIUntrustedScheme)) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(callback), allowed_by_default, std::string()));
    return;
  }

  int request_id = next_permission_request_id_++;
  pending_permission_requests_[request_id] = PermissionResponseInfo(
      std::move(callback), permission_type, allowed_by_default);
  base::DictValue args;
  args.Set(webview::kRequestInfo, std::move(request_info));
  args.Set(webview::kRequestId, request_id);
  switch (permission_type) {
    case WEB_VIEW_PERMISSION_TYPE_NEW_WINDOW: {
      web_view_guest_->DispatchEventToView(std::make_unique<GuestViewEvent>(
          webview::kEventNewWindow, std::move(args)));
      break;
    }
    case WEB_VIEW_PERMISSION_TYPE_JAVASCRIPT_DIALOG: {
      web_view_guest_->DispatchEventToView(std::make_unique<GuestViewEvent>(
          webview::kEventDialog, std::move(args)));
      break;
    }
    default: {
      args.Set(webview::kPermission, PermissionTypeToString(permission_type));
      web_view_guest_->DispatchEventToView(std::make_unique<GuestViewEvent>(
          webview::kEventPermissionRequest, std::move(args)));
      break;
    }
  }
}

WebViewPermissionHelper::SetPermissionResult
WebViewPermissionHelper::SetPermission(
    int request_id,
    PermissionResponseAction action,
    const std::string& user_input) {
  auto request_itr = pending_permission_requests_.find(request_id);

  if (request_itr == pending_permission_requests_.end())
    return SET_PERMISSION_INVALID;

  PermissionResponseInfo& info = request_itr->second;
  bool allow = (action == ALLOW) ||
      ((action == DEFAULT) && info.allowed_by_default);

  std::move(info.callback).Run(allow, user_input);

  // Only record user initiated (i.e. non-default) actions.
  if (action != DEFAULT)
    RecordUserInitiatedUMA(info, allow);

  pending_permission_requests_.erase(request_itr);

  return allow ? SET_PERMISSION_ALLOWED : SET_PERMISSION_DENIED;
}

WebViewPermissionHelper::PermissionResponseInfo::PermissionResponseInfo()
    : permission_type(WEB_VIEW_PERMISSION_TYPE_UNKNOWN),
      allowed_by_default(false) {
}

WebViewPermissionHelper::PermissionResponseInfo::PermissionResponseInfo(
    PermissionResponseCallback callback,
    WebViewPermissionType permission_type,
    bool allowed_by_default)
    : callback(std::move(callback)),
      permission_type(permission_type),
      allowed_by_default(allowed_by_default) {}

WebViewPermissionHelper::PermissionResponseInfo&
WebViewPermissionHelper::PermissionResponseInfo::operator=(
    WebViewPermissionHelper::PermissionResponseInfo&& other) = default;

WebViewPermissionHelper::PermissionResponseInfo::~PermissionResponseInfo() =
    default;

}  // namespace extensions
