// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "browser/chrome_webstore/chrome_webstore_injection_provider.h"

#include <string_view>
#include <utility>

#include "base/memory/ptr_util.h"
#include "components/content_injection/content_injection_service.h"
#include "components/content_injection/content_injection_service_factory.h"
#include "components/webstore/vivaldi_webstore_urls.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "url/gurl.h"

namespace vivaldi {

namespace {
const char kUserDataKey[] = "vivaldi_chrome_webstore_injection_provider";
const char kInjectionKey[] = "vivaldi_chrome_webstore_rebrand";
const char kCssInjectionKey[] = "vivaldi_chrome_webstore_mobile_layout";
const char kJavascriptWorldStableID[] = "vivaldi_chrome_webstore";
const char kJavascriptWorldName[] = "Vivaldi Chrome Web Store";

// VAB-13514: the desktop user agent gets us the desktop DOM under the
// store's own max-width: 450px rules. Selectors are structural. No
// generated class names, no localized labels.
constexpr std::string_view kMobileLayoutCss = R"CSS(
@media (max-width: 700px) {
  /* Otherwise the page lays out at ~1249px and has to be panned. */
  body,
  header[role="banner"],
  main {
    min-width: 0 !important;
  }

  /* The category sidebar. */
  div:has(> main) > section {
    display: none !important;
  }

  main {
    width: 100% !important;
    padding-left: 12px !important;
    padding-right: 12px !important;
    box-sizing: border-box !important;
  }

  /* The header row is pinned to 50px but still holds the nav row, and
     nothing offsets <main> under it while it is fixed. */
  header[role="banner"] {
    position: static !important;
    height: auto !important;
    padding: 8px 12px !important;
    box-sizing: border-box !important;
  }

  header[role="banner"] > div:has([role="search"]) {
    height: auto !important;
  }

  /* min-width: auto stops the field shrinking, which pushes the menu,
     apps and account buttons off screen. */
  header[role="banner"] [role="search"] {
    width: auto !important;
    min-width: 0 !important;
    flex: 1 1 auto !important;
  }

  header[role="banner"] [role="search"] div:has(input) {
    width: auto !important;
    min-width: 0 !important;
  }

  /* Crowds out the search field. */
  header[role="banner"] a:has(img) {
    display: none !important;
  }

  /* The Google apps launcher. The href path is locale independent. */
  header[role="banner"] a[href*="/about/products"] {
    display: none !important;
  }

  /* The grid is two levels above each item link. */
  main div:has(> div > a[href*="/detail/"]) {
    grid-template-columns: repeat(2, minmax(0, 1fr)) !important;
  }

  /* The desktop row leaves the text column ~48px. The img + div pair
     matches result rows only, not the grid cards. */
  main div:has(> img + div) {
    flex-direction: column !important;
    align-items: stretch !important;
  }

  main div:has(> img + div) > img {
    width: 100% !important;
    height: auto !important;
  }

  /* VAB-13696: the promo banners reserve 412px for desktop artwork. */
  main section:has(> a[href*="/collection/"]) {
    width: 100% !important;
    max-width: 100% !important;
    align-self: stretch !important;
    aspect-ratio: auto !important;
    padding: 20px 16px !important;
    box-sizing: border-box !important;
  }

  img,
  video,
  iframe {
    max-width: 100% !important;
  }
}
)CSS";

// VAB-13386: makes the Chrome Web Store say Vivaldi and hides the prompts
// asking the user to install Chrome.
constexpr std::string_view kRebrandScript = R"JS(
(function () {
  if (window.__vivaldiWebStoreRebrandInstalled) {
    return;
  }
  window.__vivaldiWebStoreRebrandInstalled = true;

  const CHROME_RE = /(?:Google\s+)?Chrome/g;
  const BUTTONS = 'button, a[role="button"]';
  const CONTROLS = 'button, a[role="button"], a[href]';
  const DIALOGS = 'dialog, [role="dialog"], [role="alertdialog"]';
  const PROMO_HIDDEN_ATTR = "data-vivaldi-promo-hidden";
  const MAX_PROMO_DEPTH = 5;
  const MAX_DIALOG_DEPTH = 5;
  const MAX_PROMO_TEXT_LENGTH = 300;
  const MIN_PROMO_PROSE_LENGTH = 20;

  function replaceInTextNodes(root) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      if (node.nodeValue && node.nodeValue.includes("Chrome")) {
        node.nodeValue = node.nodeValue.replace(CHROME_RE, "Vivaldi");
      }
    }
  }

  // Buttons only, so the store's own name is left alone.
  function rebrandButtons(root) {
    for (const button of root.querySelectorAll(BUTTONS)) {
      if (button.closest("[" + PROMO_HIDDEN_ATTR + "]")) {
        continue;
      }
      const label = button.getAttribute("aria-label");
      if (label && label.includes("Chrome")) {
        button.setAttribute("aria-label", label.replace(CHROME_RE, "Vivaldi"));
      }
      if (button.textContent && button.textContent.includes("Chrome")) {
        replaceInTextNodes(button);
      }
    }
  }

  // Language neutral: the promo is the only Chrome control sitting alone in a
  // small container beside a sentence. Returns null for anything else.
  function promoContainer(cta) {
    let container = cta;
    for (let depth = 0; depth < MAX_PROMO_DEPTH; depth++) {
      const parent = container.parentElement;
      if (!parent || parent === document.body) {
        break;
      }
      if ((parent.textContent || "").length > MAX_PROMO_TEXT_LENGTH) {
        break;
      }
      if (parent.querySelectorAll(CONTROLS).length > 1) {
        break;
      }
      container = parent;
    }
    const prose =
      (container.textContent || "").length - (cta.textContent || "").length;
    return prose >= MIN_PROMO_PROSE_LENGTH ? container : null;
  }

  function hideChromePromos(root) {
    for (const cta of root.querySelectorAll(BUTTONS)) {
      if (!(cta.textContent || "").includes("Chrome")) {
        continue;
      }
      const container = promoContainer(cta);
      if (!container) {
        continue;
      }
      container.setAttribute(PROMO_HIDDEN_ATTR, "");
      container.style.display = "none";
    }
  }

  // VAB-13549: the scrim is a sibling of the dialog, so hide the wrapper
  // holding both. Styling is not checked, the store restyles it later.
  function dialogOverlay(dialog) {
    const textLength = (dialog.textContent || "").length;
    let overlay = dialog;
    for (let depth = 0; depth < MAX_DIALOG_DEPTH; depth++) {
      const parent = overlay.parentElement;
      if (!parent || parent === document.body) {
        break;
      }
      if ((parent.textContent || "").length !== textLength) {
        break;
      }
      overlay = parent;
    }
    return overlay;
  }

  function hideChromeDialogs(root) {
    for (const dialog of root.querySelectorAll(DIALOGS)) {
      if (!(dialog.textContent || "").includes("Chrome")) {
        continue;
      }
      const overlay = dialogOverlay(dialog);
      overlay.setAttribute(PROMO_HIDDEN_ATTR, "");
      overlay.style.display = "none";
    }
  }

  function apply() {
    const root = document.body;
    if (!root) {
      return;
    }
    // Hide first, rebranding would rewrite the "Chrome" that identifies it.
    hideChromePromos(root);
    hideChromeDialogs(root);
    rebrandButtons(root);
  }

  function start() {
    const root = document.body || document.documentElement;
    if (!root) {
      return;
    }

    apply();

    let scheduled = false;
    const observer = new MutationObserver(function () {
      // VAB-13549: hide dialogs here, a deferred pass leaves the scrim
      // painted.
      if (document.body) {
        hideChromeDialogs(document.body);
      }
      if (scheduled) {
        return;
      }
      scheduled = true;
      requestAnimationFrame(function () {
        scheduled = false;
        apply();
      });
    });
    observer.observe(root, {
      attributeFilter: ["aria-label", "href"],
      attributes: true,
      characterData: true,
      childList: true,
      subtree: true,
    });
  }

  if (document.body) {
    start();
  } else {
    document.addEventListener("DOMContentLoaded", start, { once: true });
  }
})();
)JS";

}  // namespace

// static
void ChromeWebStoreInjectionProvider::CreateForBrowserContext(
    content::BrowserContext* context) {
  if (context->GetUserData(kUserDataKey)) {
    return;
  }
  context->SetUserData(
      kUserDataKey,
      base::WrapUnique(new ChromeWebStoreInjectionProvider(context)));
}

ChromeWebStoreInjectionProvider::ChromeWebStoreInjectionProvider(
    content::BrowserContext* context) {
  content_injection::Service* service =
      content_injection::ServiceFactory::GetInstance()->GetForBrowserContext(
          context);
  if (!service) {
    return;
  }

  content_injection::mojom::JavascriptWorldInfoPtr world_info =
      content_injection::mojom::JavascriptWorldInfo::New();
  world_info->stable_id = kJavascriptWorldStableID;
  world_info->name = kJavascriptWorldName;
  javascript_world_id_ =
      service->RegisterWorldForJSInjection(std::move(world_info));
  if (!javascript_world_id_) {
    return;
  }

  content_injection::StaticInjectionItem& item = static_content_[kInjectionKey];
  item.content = kRebrandScript;
  item.metadata.type = content_injection::mojom::ItemType::kJS;
  item.metadata.javascript_world_id = javascript_world_id_.value();
  // The script needs a document to walk, and installs its own observer.
  item.metadata.run_time = content_injection::mojom::ItemRunTime::kDocumentEnd;

  content_injection::StaticInjectionItem& css =
      static_content_[kCssInjectionKey];
  css.content = kMobileLayoutCss;
  css.metadata.type = content_injection::mojom::ItemType::kCSS;
  // User origin, so that these !important rules win over the page's own.
  css.metadata.stylesheet_origin =
      content_injection::mojom::StylesheetOrigin::kUser;
  css.metadata.run_time = content_injection::mojom::ItemRunTime::kDocumentStart;

  service->AddProvider(this);
}

ChromeWebStoreInjectionProvider::~ChromeWebStoreInjectionProvider() = default;

content_injection::mojom::InjectionsForFramePtr
ChromeWebStoreInjectionProvider::GetInjectionsForFrame(
    const GURL& url,
    content::RenderFrameHost* frame) {
  content_injection::mojom::InjectionsForFramePtr result =
      content_injection::mojom::InjectionsForFrame::New();

  if (static_content_.empty() || !IsChromeWebStoreUrl(url)) {
    return result;
  }

  // The store UI lives in the main frame.
  if (frame->GetParentOrOuterDocument()) {
    return result;
  }

  content_injection::mojom::EnabledStaticInjectionPtr injection =
      content_injection::mojom::EnabledStaticInjection::New();
  injection->key = kInjectionKey;
  result->static_injections.push_back(std::move(injection));

  content_injection::mojom::EnabledStaticInjectionPtr css_injection =
      content_injection::mojom::EnabledStaticInjection::New();
  css_injection->key = kCssInjectionKey;
  result->static_injections.push_back(std::move(css_injection));

  return result;
}

const std::map<std::string, content_injection::StaticInjectionItem>&
ChromeWebStoreInjectionProvider::GetStaticContent() {
  return static_content_;
}

}  // namespace vivaldi
