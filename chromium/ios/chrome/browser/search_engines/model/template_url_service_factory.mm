// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/search_engines/model/template_url_service_factory.h"

#import "base/check_deref.h"
#import "base/functional/bind.h"
#import "base/functional/callback.h"
#import "base/no_destructor.h"
#import "components/keyed_service/core/service_access_type.h"
#import "components/search_engines/default_search_manager.h"
#import "components/search_engines/template_url_service.h"
#import "ios/chrome/browser/history/model/history_service_factory.h"
#import "ios/chrome/browser/metrics/model/ios_profile_metrics_service_factory.h"
#import "ios/chrome/browser/regional_capabilities/model/regional_capabilities_service_factory.h"
#import "ios/chrome/browser/search_engines/model/search_engine_choice_service_factory.h"
#import "ios/chrome/browser/search_engines/model/template_url_prepopulate_data_resolver_factory.h"
#import "ios/chrome/browser/search_engines/model/template_url_service_client_impl.h"
#import "ios/chrome/browser/search_engines/model/ui_thread_search_terms_data.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/browser/webdata_services/model/web_data_service_factory.h"
#import "rlz/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_RLZ)
#import "components/rlz/rlz_tracker.h"  // nogncheck
#endif

//Vivaldi
#import "components/application_locale_storage/application_locale_storage.h"
#import "components/search_engines/vivaldi_pref_names.h"
#import "components/prefs/pref_service.h"
#import "components/pref_registry/pref_registry_syncable.h"
#import "ios/chrome/browser/shared/model/application_context/application_context.h"
//End Vivaldi

namespace ios {
namespace {

base::RepeatingClosure GetDefaultSearchProviderChangedCallback() {
#if BUILDFLAG(ENABLE_RLZ)
  return base::BindRepeating(
      base::IgnoreResult(&rlz::RLZTracker::RecordProductEvent), rlz_lib::CHROME,
      rlz::RLZTracker::ChromeOmnibox(), rlz_lib::SET_TO_GOOGLE);
#else
  return base::RepeatingClosure();
#endif
}

std::unique_ptr<KeyedService> BuildTemplateURLService(ProfileIOS* profile) {

  // Vivaldi
  if (!profile->GetPrefs()->HasPrefPath(prefs::kLanguageAtInstall))
    profile->GetPrefs()->SetString(prefs::kLanguageAtInstall,
        GetApplicationContext()->GetApplicationLocaleStorage()->Get());
  //End Vivaldi

  return std::make_unique<TemplateURLService>(
      CHECK_DEREF(profile->GetPrefs()),
      CHECK_DEREF(
          ios::SearchEngineChoiceServiceFactory::GetForProfile(profile)),
      CHECK_DEREF(ios::TemplateURLPrepopulateDataResolverFactory::GetForProfile(
          profile)),
      CHECK_DEREF(
          ios::RegionalCapabilitiesServiceFactory::GetForProfile(profile)),
      CHECK_DEREF(IOSProfileMetricsServiceFactory::GetForProfile(profile)),
#if defined(VIVALDI_BUILD)
      std::make_unique<ios::UIThreadSearchTermsData>(
          profile->GetOriginalProfile()),
#else
      std::make_unique<ios::UIThreadSearchTermsData>(),
#endif  // End Vivaldi
      ios::WebDataServiceFactory::GetKeywordWebDataForProfile(
          profile, ServiceAccessType::EXPLICIT_ACCESS),
      std::make_unique<ios::TemplateURLServiceClientImpl>(
          ios::HistoryServiceFactory::GetForProfile(
              profile, ServiceAccessType::EXPLICIT_ACCESS)),
      GetDefaultSearchProviderChangedCallback());
}

}  // namespace

// static
TemplateURLService* TemplateURLServiceFactory::GetForProfile(
    ProfileIOS* profile) {
  return GetInstance()->GetServiceForProfileAs<TemplateURLService>(
      profile, /*create=*/true);
}

// static
TemplateURLServiceFactory* TemplateURLServiceFactory::GetInstance() {
  static base::NoDestructor<TemplateURLServiceFactory> instance;
  return instance.get();
}

// static
TemplateURLServiceFactory::TestingFactory
TemplateURLServiceFactory::GetDefaultFactory() {
  return base::BindOnce(&BuildTemplateURLService);
}

TemplateURLServiceFactory::TemplateURLServiceFactory()
    : ProfileKeyedServiceFactoryIOS("TemplateURLService",
                                    ProfileSelection::kRedirectedInIncognito,
                                    TestingCreation::kNoServiceForTests) {
  DependsOn(ios::HistoryServiceFactory::GetInstance());
  DependsOn(ios::WebDataServiceFactory::GetInstance());
  DependsOn(ios::SearchEngineChoiceServiceFactory::GetInstance());
  DependsOn(ios::TemplateURLPrepopulateDataResolverFactory::GetInstance());
  DependsOn(ios::RegionalCapabilitiesServiceFactory::GetInstance());
  DependsOn(IOSProfileMetricsServiceFactory::GetInstance());
}

TemplateURLServiceFactory::~TemplateURLServiceFactory() {}

void TemplateURLServiceFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  DefaultSearchManager::RegisterProfilePrefs(registry);
  TemplateURLService::RegisterProfilePrefs(registry);
}

std::unique_ptr<KeyedService>
TemplateURLServiceFactory::BuildServiceInstanceFor(ProfileIOS* profile) const {
  return BuildTemplateURLService(profile);
}

}  // namespace ios
