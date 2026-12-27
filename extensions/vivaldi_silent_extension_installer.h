// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#ifndef EXTRAPARTS_VIVALDI_SILENT_EXTENSION_INSTALLER_H
#define EXTRAPARTS_VIVALDI_SILENT_EXTENSION_INSTALLER_H

#include "chrome/browser/extensions/extension_service.h"
#include "chrome/browser/extensions/webstore_standalone_installer.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/webstore_installer.h"

namespace vivaldi {

class SilentWebstoreInstaller : public extensions::WebstoreStandaloneInstaller {
 public:
  static void Install(const std::string& id,
                      Profile* profile,
                      Callback callback) {
    scoped_refptr<SilentWebstoreInstaller> installer =
        new SilentWebstoreInstaller(id, profile, std::move(callback));
    installer->BeginInstall();
  }

  static void SetExtensionEnabled(const std::string& id,
                                  bool enabled,
                                  Profile* profile) {
    extensions::ExtensionRegistry* registry =
        extensions::ExtensionRegistry::Get(profile);

    const extensions::Extension* installed_extension =
        registry->GetExtensionById(
            id, extensions::ExtensionRegistry::ENABLED |
                    extensions::ExtensionRegistry::DISABLED |
                    extensions::ExtensionRegistry::BLOCKLISTED);
    if (installed_extension) {
      extensions::ExtensionRegistrar* extension_registrar =
          extensions::ExtensionRegistrar::Get(profile);
      DCHECK(extension_registrar);
      if (enabled) {
        extension_registrar->EnableExtension(id);
      } else {
        extension_registrar->DisableExtension(
            id, {extensions::disable_reason::DISABLE_USER_ACTION});
      }
    }
  }

 private:
  SilentWebstoreInstaller(const std::string& id,
                          Profile* profile,
                          Callback callback)
      : WebstoreStandaloneInstaller(id, profile, std::move(callback)),
        dummy_web_contents_(content::WebContents::Create(
            content::WebContents::CreateParams(profile))) {
    dummy_web_contents_->SetOwnerLocationForDebug(FROM_HERE);
    set_install_source(extensions::WebstoreInstaller::INSTALL_SOURCE_OTHER);
  }
  ~SilentWebstoreInstaller() override = default;

  bool CheckRequestorAlive() const override { return true; }
  content::WebContents* GetWebContents() const override {
    return dummy_web_contents_.get();
  }
  std::unique_ptr<extensions::InstallPromptData> CreateInstallPrompt()
      const override {
    return nullptr;
  }
  bool ShouldShowPostInstallUI() const override { return false; }

  void CompleteInstall(extensions::webstore_install::Result result,
                       const std::string& error) override {
    if (result == extensions::webstore_install::SUCCESS) {
      extensions::ExtensionSystem* system =
          extensions::ExtensionSystem::Get(profile());
      if (!system || !system->extension_service()) {
        extensions::WebstoreStandaloneInstaller::CompleteInstall(result, error);
        return;
      }

      // Disable the extension after successfull install.
      SetExtensionEnabled(id(), false /* disable */, profile());
    }

    extensions::WebstoreStandaloneInstaller::CompleteInstall(result, error);
  }

  std::unique_ptr<content::WebContents> dummy_web_contents_;
};

}  // namespace vivaldi

#endif /* EXTRAPARTS_VIVALDI_SILENT_EXTENSION_INSTALLER_H */
