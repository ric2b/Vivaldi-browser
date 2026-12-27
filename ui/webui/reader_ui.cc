// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "ui/webui/reader_ui.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/vivaldi_constants.h"
#include "app/vivaldi_resources.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "extensions/buildflags/buildflags.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "url/gurl.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

#if BUILDFLAG(ENABLE_EXTENSIONS) && !BUILDFLAG(IS_ANDROID)
#include "extensions/schema/tabs_private.h"
#include "extensions/tools/vivaldi_tools.h"
#endif

namespace {

using content::BrowserThread;

constexpr size_t kMaxReaderFetchSize =
    network::SimpleURLLoader::kMaxBoundedStringDownloadSize;

content::WebUIDataSource* CreateReaderUIDataSource(content::WebUI* web_ui) {
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), vivaldi::kVivaldiReaderHost);

  source->AddResourcePath("reader.css", IDR_VIVALDI_READER_CSS);
  source->AddResourcePath("reader.js", IDR_VIVALDI_READER_JS);
  source->AddResourcePath("readability.js", IDR_VIVALDI_READER_READABILITY);
  source->SetDefaultResource(IDR_VIVALDI_READER_HTML);

  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ScriptSrc,
      "script-src chrome://reader chrome://resources 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ImgSrc, "img-src 'self' data: https:;");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ConnectSrc, "connect-src 'none';");
  // 'self' blocks remote CSS; 'unsafe-inline' is for one style attribute on the
  // serif button in reader.html. TODO: put that rule in reader.css and drop
  // 'unsafe-inline'.
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::StyleSrc,
      "style-src 'self' 'unsafe-inline';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::FontSrc, "font-src 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::MediaSrc, "media-src 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::FormAction, "form-action 'none';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::RequireTrustedTypesFor,
      "require-trusted-types-for 'script';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::TrustedTypes,
      "trusted-types reader-html-policy;");

  return source;
}

// Holds colors for a single tab. Falls back to defaults in reader.css if
// multiple themes are used at the same time (private windows can use a
// different theme). See READER_THEME_VARS in ReaderModeActions.js.
constexpr std::string_view kStylePageIdKey = "themePageId";
constexpr std::string_view kStylePerTabKeys[] = {
    "--colorBg", "--colorFg", "--colorHighlightBg", kStylePageIdKey};

// Returns the style preference as it applies to |web_contents|. The preference
// is shared profile wide while the colors in it belong to the tab that wrote
// them, so those of another tab are dropped - the last writer wins.
base::Value StyleForTab(const PrefService* prefs,
                        const content::WebContents* web_contents) {
  base::Value style =
      prefs->GetValue(vivaldiprefs::kWebpagesReaderStyle).Clone();
  base::DictValue* dict = style.GetIfDict();
  if (!dict) {
    return style;
  }

  // A tab id of 0 is never real, so null |web_contents| drops the keys too.
  const int tab_id =
      web_contents ? sessions::SessionTabHelper::IdForTab(web_contents).id()
                   : 0;
  if (dict->FindInt(kStylePageIdKey).value_or(-1) != tab_id) {
    for (std::string_view key : kStylePerTabKeys) {
      dict->Remove(key);
    }
  }
  return style;
}

class ReaderHandler final : public content::WebUIMessageHandler {
 public:
  explicit ReaderHandler(content::WebUI* web_ui)
      : profile_(Profile::FromWebUI(web_ui)) {}

  ReaderHandler(const ReaderHandler&) = delete;
  ReaderHandler& operator=(const ReaderHandler&) = delete;

  ~ReaderHandler() override {}

  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "fetchPage", base::BindRepeating(&ReaderHandler::HandleFetchPage,
                                         base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getReaderStyle",
        base::BindRepeating(&ReaderHandler::HandleGetReaderStyle,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openLink", base::BindRepeating(&ReaderHandler::HandleOpenLink,
                                        base::Unretained(this)));
#if BUILDFLAG(ENABLE_EXTENSIONS) && !BUILDFLAG(IS_ANDROID)
    web_ui()->RegisterMessageCallback(
        "translateDone",
        base::BindRepeating(&ReaderHandler::HandleTranslateDone,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "translateText",
        base::BindRepeating(&ReaderHandler::HandleTranslateText,
                            base::Unretained(this)));
#endif
  }

  // The browser UI owns the style, so this page follows the preference it
  // writes (reader.js: vivaldiReaderApplyStyle). Allowed again per message.
  void OnJavascriptAllowed() override {
    if (pref_registrar_.IsObserved(vivaldiprefs::kWebpagesReaderStyle)) {
      return;
    }
    pref_registrar_.Init(profile_->GetPrefs());
    pref_registrar_.Add(vivaldiprefs::kWebpagesReaderStyle,
                        base::BindRepeating(&ReaderHandler::PushReaderStyle,
                                            base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override { pref_registrar_.RemoveAll(); }

 private:
  void PushReaderStyle() {
    web_ui()->CallJavascriptFunctionUnsafe(
        "vivaldiReaderApplyStyle",
        StyleForTab(profile_->GetPrefs(), web_ui()->GetWebContents()));
  }

  // Fetches `url`'s raw HTML in the browser process and resolves the JS
  // callback with the document text (or null on failure).
  void HandleFetchPage(const base::ListValue& args) {
    AllowJavascript();
    DCHECK_CURRENTLY_ON(BrowserThread::UI);

    const std::string* callback_id =
        args.empty() ? nullptr : args[0].GetIfString();
    const std::string* url_string =
        args.size() < 2 ? nullptr : args[1].GetIfString();
    if (!callback_id || !url_string) {
      return;
    }
    GURL url(*url_string);
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      ResolveJavascriptCallback(*callback_id, base::Value());
      return;
    }

    auto resource_request = std::make_unique<network::ResourceRequest>();
    resource_request->url = url;
    resource_request->method = "GET";
    // Match the previous behaviour (a cross-origin fetch without cookies).
    resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

    net::NetworkTrafficAnnotationTag traffic_annotation =
        net::DefineNetworkTrafficAnnotation("vivaldi_reader_page_fetch", R"(
          semantics {
            sender: "Vivaldi Reader Mode"
            description:
              "Fetches the raw HTML of a page so it can be rendered in Reader "
              "Mode without executing the page's JavaScript."
            trigger: "When the user enables Reader Mode for a page."
            data: "The HTML document of the requested page."
            destination: USER
          }
          policy {
            cookies_allowed: NO
            setting: "Reader Mode can be disabled in Settings > Webpages."
          }
        )");

    auto url_loader = network::SimpleURLLoader::Create(
        std::move(resource_request), traffic_annotation);
    url_loader->SetAllowHttpErrorResults(true);

    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory =
        profile_->GetDefaultStoragePartition()
            ->GetURLLoaderFactoryForBrowserProcess();
    if (!url_loader_factory) {
      ResolveJavascriptCallback(*callback_id, base::Value());
      return;
    }

    StartRequest(std::move(url_loader), *callback_id, url_loader_factory.get(),
                 &ReaderHandler::OnFetchPageResponse);
  }

  void OnFetchPageResponse(const std::string& callback_id,
                           std::optional<std::string> response_body) {
    AllowJavascript();
    url_loaders_.erase(callback_id);
    if (!response_body) {
      ResolveJavascriptCallback(callback_id, base::Value());
      return;
    }
    ResolveJavascriptCallback(callback_id, base::Value(*response_body));
  }

  using RequestCompleteCallback =
      void (ReaderHandler::*)(const std::string& callback_id,
                              std::optional<std::string> response_body);

  void StartRequest(std::unique_ptr<network::SimpleURLLoader> url_loader,
                    const std::string& callback_id,
                    network::mojom::URLLoaderFactory* url_loader_factory,
                    RequestCompleteCallback on_complete) {
    url_loaders_[callback_id] = std::move(url_loader);
    network::SimpleURLLoader* loader = url_loaders_[callback_id].get();
    loader->DownloadToString(
        url_loader_factory,
        base::BindOnce(on_complete, weak_factory_.GetWeakPtr(), callback_id),
        kMaxReaderFetchSize);
  }

  void HandleGetReaderStyle(const base::ListValue& args) {
    AllowJavascript();
    DCHECK_CURRENTLY_ON(BrowserThread::UI);
    const std::string* callback_id =
        args.empty() ? nullptr : args[0].GetIfString();
    if (!callback_id) {
      return;
    }

    ResolveJavascriptCallback(
        *callback_id,
        StyleForTab(profile_->GetPrefs(), web_ui()->GetWebContents()));
  }

  // Navigates the tab to `url` (the article's own links). The page uses
  // sendWithPromise, so args[0] is the callback ID and args[1] the URL.
  void HandleOpenLink(const base::ListValue& args) {
    AllowJavascript();
    DCHECK_CURRENTLY_ON(BrowserThread::UI);
    const std::string* callback_id =
        args.empty() ? nullptr : args[0].GetIfString();
    const std::string* url_string =
        args.size() < 2 ? nullptr : args[1].GetIfString();
    if (url_string) {
      GURL url(*url_string);
      if (url.is_valid() && url.SchemeIsHTTPOrHTTPS()) {
        content::WebContents* web_contents = web_ui()->GetWebContents();
        if (web_contents) {
          content::NavigationController::LoadURLParams params(url);
          web_contents->GetController().LoadURLWithParams(params);
        }
      }
    }
    if (callback_id) {
      ResolveJavascriptCallback(*callback_id, base::Value(true));
    }
  }

#if BUILDFLAG(ENABLE_EXTENSIONS) && !BUILDFLAG(IS_ANDROID)
  // The reader page reports here after finishing a translation (or a revert).
  // Broadcasts the corresponding tabsPrivate events so the
  // TranslationStateStore (and thus the translate button state) stays in sync
  // with the reader page.
  void HandleTranslateDone(const base::ListValue& args) {
    AllowJavascript();
    DCHECK_CURRENTLY_ON(BrowserThread::UI);
    // sendWithPromise puts the callback id in args[0] and the payload in
    // args[1].
    const std::string* callback_id =
        args.empty() ? nullptr : args[0].GetIfString();
    const base::Value* result = args.size() < 2 ? nullptr : &args[1];
    if (!result || result->type() != base::Value::Type::DICT) {
      if (callback_id) {
        ResolveJavascriptCallback(*callback_id, base::Value());
      }
      return;
    }
    const base::DictValue& dict = result->GetDict();
    std::string kind = "translate";
    std::string original_lang;
    std::string translated_lang;
    std::string error = "no_error";
    auto read_string = [&dict](const char* key, std::string* out) {
      if (const std::string* value = dict.FindString(key)) {
        *out = *value;
      }
    };
    read_string("kind", &kind);
    read_string("originalLang", &original_lang);
    read_string("translatedLang", &translated_lang);
    read_string("error", &error);

    if (content::WebContents* web_contents = web_ui()->GetWebContents()) {
      const int tab_id =
          sessions::SessionTabHelper::IdForTab(web_contents).id();
      if (tab_id) {
        content::BrowserContext* browser_context =
            web_contents->GetBrowserContext();
        namespace tabs_private = extensions::vivaldi::tabs_private;
        if (kind == "revert") {
          // On revert only the translated-state-change event is fired, matching
          // the normal translate pipeline (OnPageTranslated is not fired on
          // revert).
          ::vivaldi::BroadcastEvent(
              tabs_private::OnIsPageTranslatedChanged::kEventName,
              tabs_private::OnIsPageTranslatedChanged::Create(tab_id, false),
              browser_context);
        } else {
          // Translate (success or failure): fire the main event. The store
          // derives the actual translated state from the error code (a
          // non-"no_error" value marks the page as not translated).
          ::vivaldi::BroadcastEvent(
              tabs_private::OnPageTranslated::kEventName,
              tabs_private::OnPageTranslated::Create(
                  tab_id, original_lang, translated_lang,
                  tabs_private::ParseTranslateError(error)),
              browser_context);
        }
      }
    }
    if (callback_id) {
      ResolveJavascriptCallback(*callback_id, base::Value(true));
    }
  }

  // The reader page cannot fetch cross-origin itself (WebUI pages are subject
  // to CORS and the chrome:// origin is not allowed), so the translate request
  // is made here in the browser process instead. The page posts the extracted
  // text units; this handler posts them to the translate service and resolves
  // the JS callback with the parsed response (or null on failure).
  void HandleTranslateText(const base::ListValue& args) {
    AllowJavascript();
    DCHECK_CURRENTLY_ON(BrowserThread::UI);
    const std::string* callback_id =
        args.empty() ? nullptr : args[0].GetIfString();
    const base::Value* params = args.size() < 2 ? nullptr : &args[1];
    if (!params || params->type() != base::Value::Type::DICT) {
      if (callback_id) {
        ResolveJavascriptCallback(*callback_id, base::Value());
      }
      return;
    }
    const base::DictValue& dict = params->GetDict();
    const std::string* from = dict.FindString("from");
    const std::string* to = dict.FindString("to");
    const std::string* server_url = dict.FindString("serverUrl");
    const base::ListValue* texts = dict.FindList("texts");
    if (!from || !to || !server_url || !texts) {
      if (callback_id) {
        ResolveJavascriptCallback(*callback_id, base::Value());
      }
      return;
    }

    // Build the request body in the format the translate service expects
    // (see generateJSON in the translate extension): {target, q, source?}.
    base::DictValue body;
    body.Set("target", to->empty() ? std::string("en") : *to);
    body.Set("q", texts->Clone());
    if (!from->empty()) {
      body.Set("source", *from);
    }
    std::string body_str;
    base::JSONWriter::Write(body, &body_str, 200);

    GURL url(*server_url);
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      if (callback_id) {
        ResolveJavascriptCallback(*callback_id, base::Value());
      }
      return;
    }

    auto resource_request = std::make_unique<network::ResourceRequest>();
    resource_request->url = url;
    resource_request->method = "POST";
    resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

    net::NetworkTrafficAnnotationTag traffic_annotation =
        net::DefineNetworkTrafficAnnotation("vivaldi_reader_translate", R"(
          semantics {
            sender: "Vivaldi Reader Mode"
            description:
              "Translates the reader page content by posting the extracted "
              "text to the Vivaldi translate service."
            trigger: "When the user clicks Translate in Reader Mode."
            data:
              "The text content of the article and the source/target languages."
            destination: SENDER
          }
          policy {
            cookies_allowed: NO
            setting: "Translation can be disabled in Settings."
          }
        )");

    auto url_loader = network::SimpleURLLoader::Create(
        std::move(resource_request), traffic_annotation);
    url_loader->SetAllowHttpErrorResults(true);
    url_loader->AttachStringForUpload(body_str, "application/json");

    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory =
        profile_->GetDefaultStoragePartition()
            ->GetURLLoaderFactoryForBrowserProcess();
    if (!url_loader_factory) {
      if (callback_id) {
        ResolveJavascriptCallback(*callback_id, base::Value());
      }
      return;
    }

    StartRequest(std::move(url_loader), *callback_id, url_loader_factory.get(),
                 &ReaderHandler::OnTranslateTextResponse);
  }

  void OnTranslateTextResponse(const std::string& callback_id,
                               std::optional<std::string> response_body) {
    AllowJavascript();
    url_loaders_.erase(callback_id);
    if (!response_body) {
      ResolveJavascriptCallback(callback_id, base::Value());
      return;
    }
    std::optional<base::Value> response =
        base::JSONReader::Read(*response_body, base::JSON_PARSE_RFC, 200);
    if (response && response->type() == base::Value::Type::DICT) {
      ResolveJavascriptCallback(callback_id, std::move(*response));
    } else {
      // Fall back to the raw response body so the page can surface the error.
      ResolveJavascriptCallback(callback_id, base::Value(*response_body));
    }
  }
#endif

  Profile* profile_;

  PrefChangeRegistrar pref_registrar_;
  std::map<std::string, std::unique_ptr<network::SimpleURLLoader>> url_loaders_;
  // Must be last: invalidates the WeakPtrs handed to pending requests before
  // any of the other members are torn down.
  base::WeakPtrFactory<ReaderHandler> weak_factory_{this};
};

}  // namespace

namespace vivaldi {

ReaderUI::ReaderUI(content::WebUI* web_ui) : WebUIController(web_ui) {
  web_ui->AddMessageHandler(std::make_unique<ReaderHandler>(web_ui));
  CreateReaderUIDataSource(web_ui);
}

ReaderUI::~ReaderUI() {}

}  // namespace vivaldi
