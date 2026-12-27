//
// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved.
//

#include "ui/vivaldi_browser_ui_data.h"

#include "base/check_deref.h"
#include "build/build_config.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
// Vivaldi VAB-12623: these desktop-only headers pull in browser.h; the Browser /
// SessionService logic that uses them is Android-guarded below.
#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_init_state.h"
#endif

namespace vivaldi {

DEFINE_USER_DATA(VivaldiBrowserUiData);

VivaldiBrowserUiData::VivaldiBrowserUiData(BrowserWindowInterface* browser)
    : browser_interface_(CHECK_DEREF(browser)),
      scoped_data_holder_(browser->GetUnownedUserDataHost(), *this) {
  // Vivaldi VAB-12623: BrowserInitState / Browser are desktop-only; the initial
  // viv_ext_data from create_params only applies to desktop windows.
#if !BUILDFLAG(IS_ANDROID)
  if (!BrowserInitState::From(browser)
           ->create_params()
           .viv_ext_data.empty()) {
    set_viv_ext_data(
        BrowserInitState::From(browser)->create_params().viv_ext_data);
  }
#endif
}

/*static*/
VivaldiBrowserUiData* VivaldiBrowserUiData::From(
    BrowserWindowInterface* browser_window_interface) {
  return ui::ScopedUnownedUserData<VivaldiBrowserUiData>::Get(
      browser_window_interface->GetUnownedUserDataHost());
}

void VivaldiBrowserUiData::set_viv_ext_data(const std::string& viv_ext_data) {
  viv_ext_data_ = viv_ext_data;

  // Vivaldi VAB-12623: SessionService is desktop-only; window session ext data
  // is not persisted on Android.
#if !BUILDFLAG(IS_ANDROID)
  SessionService* session_service =
      SessionServiceFactory::GetForProfile(browser_interface_->GetProfile());
  if (session_service) {
    session_service->SetWindowVivExtData(browser_interface_->GetSessionID(),
                                         viv_ext_data_);
  }
#endif
}

}  // namespace vivaldi
