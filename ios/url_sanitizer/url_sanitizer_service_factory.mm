// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "ios/url_sanitizer/url_sanitizer_service_factory.h"

#include "brave/components/url_sanitizer/url_sanitizer_service.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace url_sanitizer {

// static
URLSanitizerService* URLSanitizerServiceFactory::GetForProfile(
    ProfileIOS* profile) {
  return GetInstance()->GetServiceForProfileAs<URLSanitizerService>(
      profile, /*create=*/true);
}

// static
URLSanitizerService* URLSanitizerServiceFactory::GetForProfileIfExists(
    ProfileIOS* profile) {
  if (!GetInstance()->IsServiceCreated(profile)) {
    return nullptr;
  }
  return GetInstance()->GetServiceForProfileAs<URLSanitizerService>(
      profile, /*create=*/false);
}

// static
URLSanitizerServiceFactory* URLSanitizerServiceFactory::GetInstance() {
  static base::NoDestructor<URLSanitizerServiceFactory> instance;
  return instance.get();
}

URLSanitizerServiceFactory::URLSanitizerServiceFactory()
    : ProfileKeyedServiceFactoryIOS("URLSanitizerService",
                                    ProfileSelection::kRedirectedInIncognito,
                                    TestingCreation::kNoServiceForTests) {}

URLSanitizerServiceFactory::~URLSanitizerServiceFactory() = default;

std::unique_ptr<KeyedService>
URLSanitizerServiceFactory::BuildServiceInstanceFor(ProfileIOS* profile) const {
  auto service = std::make_unique<URLSanitizerService>();
  service->Load(profile->GetSharedURLLoaderFactory(), profile->GetStatePath());
  return service;
}

}  // namespace url_sanitizer
