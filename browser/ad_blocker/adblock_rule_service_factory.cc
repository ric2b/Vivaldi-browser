// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "browser/ad_blocker/adblock_rule_service_factory.h"

#include "app/vivaldi_apptools.h"
#include "browser/ad_blocker/adblock_rule_service_client.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/global_features.h"
#include "chrome/browser/profiles/incognito_helpers.h"
#include "chrome/browser/profiles/profile.h"
#include "components/ad_blocker/content/adblock_rule_service_impl.h"
#include "components/application_locale_storage/application_locale_storage.h"
#include "components/keyed_service/content/browser_context_dependency_manager.h"
#include "components/request_filter/request_filter_manager.h"
#include "components/request_filter/request_filter_manager_factory.h"

#if BUILDFLAG(IS_ANDROID)
// Must come after other includes, because FromJniType() uses Profile.
#include "vivaldi/browser/ad_blocker/adblock_factory_jni_headers/AdblockServiceFactory_jni.h"
#endif  // BUILDFLAG(IS_ANDROID)

namespace adblock_filter {

// static
RuleService* RuleServiceFactory::GetForBrowserContext(
    content::BrowserContext* context) {
  return static_cast<RuleService*>(
      GetInstance()->GetServiceForBrowserContext(context, true));
}

// static
RuleServiceFactory* RuleServiceFactory::GetInstance() {
  static base::NoDestructor<RuleServiceFactory> factory;
  return factory.get();
}

RuleServiceFactory::RuleServiceFactory()
    : BrowserContextKeyedServiceFactory(
          "AdBlocker",
          BrowserContextDependencyManager::GetInstance()) {
  DependsOn(vivaldi::RequestFilterManagerFactory::GetInstance());
}

RuleServiceFactory::~RuleServiceFactory() {}

content::BrowserContext* RuleServiceFactory::GetBrowserContextToUse(
    content::BrowserContext* context) const {
  return GetBrowserContextRedirectedInIncognito(context);
}

std::unique_ptr<KeyedService>
RuleServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  std::string locale =
      g_browser_process->GetFeatures()->application_locale_storage()->Get();

  std::unique_ptr<RuleServiceImpl> rule_service =
      std::make_unique<RuleServiceImpl>(
          std::make_unique<vivaldi::AdblockRuleServiceClient>(), context,
          locale);
  // Avoid actually loading the service during unit tests.
  if (vivaldi::IsVivaldiRunning())
    rule_service->Load(
        vivaldi::RequestFilterManagerFactory::GetForBrowserContext(context),
        Profile::FromBrowserContext(context)->GetPrefs());
  return rule_service;
}

#if BUILDFLAG(IS_ANDROID)
static RuleService* JNI_AdblockServiceFactory_GetForProfile(JNIEnv* env,
                                                            Profile* profile) {
  DCHECK(profile);
  return RuleServiceFactory::GetInstance()->GetForBrowserContext(profile);
}
#endif  // BUILDFLAG(IS_ANDROID)
}  // namespace adblock_filter

#if BUILDFLAG(IS_ANDROID)
DEFINE_JNI(AdblockServiceFactory)
#endif  // BUILDFLAG(IS_ANDROID)
