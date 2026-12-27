// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "ios/url_sanitizer/query_filter_service_factory.h"

#include "brave/components/query_filter/query_filter_service.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace query_filter {

// static
QueryFilterService* QueryFilterServiceFactory::GetForProfile(
    ProfileIOS* profile) {
  return GetInstance()->GetServiceForProfileAs<QueryFilterService>(
      profile, /*create=*/true);
}

// static
QueryFilterService* QueryFilterServiceFactory::GetForProfileIfExists(
    ProfileIOS* profile) {
  if (!GetInstance()->IsServiceCreated(profile)) {
    return nullptr;
  }
  return GetInstance()->GetServiceForProfileAs<QueryFilterService>(
      profile, /*create=*/false);
}

// static
QueryFilterServiceFactory* QueryFilterServiceFactory::GetInstance() {
  static base::NoDestructor<QueryFilterServiceFactory> instance;
  return instance.get();
}

QueryFilterServiceFactory::QueryFilterServiceFactory()
    : ProfileKeyedServiceFactoryIOS("QueryFilterService",
                                    ProfileSelection::kRedirectedInIncognito,
                                    TestingCreation::kNoServiceForTests) {}

QueryFilterServiceFactory::~QueryFilterServiceFactory() = default;

std::unique_ptr<KeyedService>
QueryFilterServiceFactory::BuildServiceInstanceFor(ProfileIOS* profile) const {
  auto service = std::make_unique<QueryFilterService>();
  service->Load(profile->GetSharedURLLoaderFactory(), profile->GetStatePath());
  return service;
}

}  // namespace query_filter
