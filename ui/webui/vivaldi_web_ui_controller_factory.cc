// Copyright (c) 2013-2020 Vivaldi Technologies AS. All rights reserved

#include "ui/webui/vivaldi_web_ui_controller_factory.h"

#include <memory>

#include "app/vivaldi_constants.h"
#include "app/vivaldi_resources.h"
#include "base/memory/ref_counted_memory.h"
#include "build/build_config.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/common/url_constants.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/webui/game_ui.h"
#include "ui/webui/privacy_report_ui.h"
#include "ui/webui/reader_ui.h"
#include "url/gurl.h"

namespace vivaldi {

namespace {

// A function for creating a new WebUI. The caller owns the return value.
using WebUIFactoryFunction =
    std::unique_ptr<content::WebUIController> (*)(content::WebUI* web_ui,
                                                  const GURL& url);

// Template for defining WebUIFactoryFunction.
template <class T>
std::unique_ptr<content::WebUIController> NewVivaldiWebUI(
    content::WebUI* web_ui,
    const GURL& url) {
  return std::make_unique<T>(web_ui);
}

// Returns a function that can be used to create the right type of WebUI for a
// tab, based on its URL. Returns nullptr if the URL doesn't have WebUI
// associated with it.
WebUIFactoryFunction GetVivaldiWebUIFactoryFunction(const GURL& url) {
  if (!url.SchemeIs(content::kChromeUIScheme))
    return nullptr;

#if !defined(OEM_MERCEDES_BUILD)
  if (url.host() == vivaldi::kVivaldiGameHost)
    return &NewVivaldiWebUI<GameUI>;
#endif

  if (url.host() == vivaldi::kVivaldiReaderHost)
    return &NewVivaldiWebUI<ReaderUI>;

#if BUILDFLAG(IS_ANDROID)
  if (url.host() == vivaldi::kVivaldiPrivacyReportHost) {
    return &NewVivaldiWebUI<PrivacyReportUI>;
  }
#endif

  return nullptr;
}

}  // namespace

content::WebUI::TypeID VivaldiWebUIControllerFactory::GetWebUIType(
    content::BrowserContext* browser_context,
    const GURL& url) {
  WebUIFactoryFunction function = GetVivaldiWebUIFactoryFunction(url);
  return function ? reinterpret_cast<content::WebUI::TypeID>(function)
                  : content::WebUI::kNoWebUI;
}

bool VivaldiWebUIControllerFactory::UseWebUIForURL(
    content::BrowserContext* browser_context,
    const GURL& url) {
  return GetWebUIType(browser_context, url) != content::WebUI::kNoWebUI;
}

std::unique_ptr<content::WebUIController>
VivaldiWebUIControllerFactory::CreateWebUIControllerForURL(
    content::WebUI* web_ui,
    const GURL& url) {
  WebUIFactoryFunction function = GetVivaldiWebUIFactoryFunction(url);
  if (!function)
    return nullptr;

  return (*function)(web_ui, url);
}

VivaldiWebUIControllerFactory* VivaldiWebUIControllerFactory::GetInstance() {
  return base::Singleton<VivaldiWebUIControllerFactory>::get();
}

VivaldiWebUIControllerFactory::VivaldiWebUIControllerFactory() {}

VivaldiWebUIControllerFactory::~VivaldiWebUIControllerFactory() {}

// static
scoped_refptr<base::RefCountedMemory>
VivaldiWebUIControllerFactory::GetFaviconResourceBytes(
    const GURL& page_url,
    ui::ResourceScaleFactor scale_factor) {
  if (page_url.host() == vivaldi::kVivaldiGameHost) {
    return ui::ResourceBundle::GetSharedInstance()
        .LoadDataResourceBytesForScale(IDR_VIVALDI_GAME_FAVICON, scale_factor);
  }
  if (page_url.host() == vivaldi::kVivaldiPrivacyReportHost) {
    return ui::ResourceBundle::GetSharedInstance()
        .LoadDataResourceBytesForScale(IDR_VIVALDI_PRIVACY_REPORT_FAVICON,
                                       scale_factor);
  }
  return nullptr;
}

}  // namespace vivaldi
