// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "ios/url_sanitizer/debounce_service_factory.h"

#include "brave/components/debounce/core/browser/debounce_service.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace debounce {

// static
DebounceService* DebounceServiceFactory::GetForProfile(ProfileIOS* profile) {
  return GetInstance()->GetServiceForProfileAs<DebounceService>(
      profile, /*create=*/true);
}

// static
DebounceService* DebounceServiceFactory::GetForProfileIfExists(
    ProfileIOS* profile) {
  if (!GetInstance()->IsServiceCreated(profile)) {
    return nullptr;
  }
  return GetInstance()->GetServiceForProfileAs<DebounceService>(
      profile, /*create=*/false);
}

// static
DebounceServiceFactory* DebounceServiceFactory::GetInstance() {
  static base::NoDestructor<DebounceServiceFactory> instance;
  return instance.get();
}

DebounceServiceFactory::DebounceServiceFactory()
    : ProfileKeyedServiceFactoryIOS("DebounceService",
                                    ProfileSelection::kRedirectedInIncognito,
                                    TestingCreation::kNoServiceForTests) {}

DebounceServiceFactory::~DebounceServiceFactory() = default;

std::unique_ptr<KeyedService> DebounceServiceFactory::BuildServiceInstanceFor(
    ProfileIOS* profile) const {
  auto service = std::make_unique<DebounceService>(profile->GetPrefs());
  service->Load(profile->GetSharedURLLoaderFactory(), profile->GetStatePath());
  return service;
}

}  // namespace debounce
